#include "ui/AListDownloadPage.h"
#include "runtime/PortableLayout.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QNetworkReply>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
#include <QTreeWidget>
#include <QUrlQuery>
#include <QVBoxLayout>

namespace vsr {
namespace {
constexpr auto pathRole = Qt::UserRole;
constexpr int folderRole = pathRole + 1, fetchedRole = pathRole + 2;
constexpr auto destinationKey = "community/downloadDirectory";

bool localName(const QString &name)
{
    static const QRegularExpression forbidden(QStringLiteral(R"rx([\\/:*?"<>|\x00-\x1f]|[. ]$|^(CON|PRN|AUX|NUL|COM[1-9¹²³]|LPT[1-9¹²³])(\.|$))rx"),
        QRegularExpression::CaseInsensitiveOption);
    return !name.isEmpty() && !forbidden.match(name).hasMatch();
}

QString childPath(const QString &parent, const QString &name)
{
    return parent == "/" ? parent + name : parent + '/' + name;
}
}

AListDownloadPage::AListDownloadPage(QWidget *parent) : QWidget(parent)
{
    setObjectName("communityAListDownloads");
    auto *layout = new QVBoxLayout(this);
    location_ = new QLabel(this);
    location_->setTextFormat(Qt::PlainText);
    layout->addWidget(location_);
    tree_ = new QTreeWidget(this);
    tree_->setObjectName("communityDownloadTree");
    tree_->setHeaderLabels({tr("名称"), tr("大小"), tr("修改时间")});
    tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tree_->setContextMenuPolicy(Qt::CustomContextMenu);
    tree_->setUniformRowHeights(true);
    layout->addWidget(tree_, 1);

    auto *pathRow = new QHBoxLayout;
    auto *pathLabel = new QLabel(tr("下载位置"), this);
    destination_ = new QLineEdit(this);
    destination_->setObjectName("communityDownloadDestination");
    destination_->setAccessibleName(pathLabel->text());
    destination_->setText(QDir::toNativeSeparators(rendererSettings().value(destinationKey,
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).toString()));
    pathLabel->setBuddy(destination_);
    auto *chooseFolder = new QPushButton(tr("选择下载位置…"), this);
    pathRow->addWidget(pathLabel);
    pathRow->addWidget(destination_, 1);
    pathRow->addWidget(chooseFolder);
    layout->addLayout(pathRow);
    connect(destination_, &QLineEdit::editingFinished, this, [this] { rememberDestination(); });
    connect(chooseFolder, &QPushButton::clicked, this, [this] {
        const auto folder = QFileDialog::getExistingDirectory(this, tr("选择下载位置"), destination_->text());
        if (folder.isEmpty()) return;
        destination_->setText(folder);
        rememberDestination();
    });

    auto *actions = new QHBoxLayout;
    download_ = new QPushButton(tr("下载"), this);
    download_->setObjectName("communityDownloadSelected");
    cancel_ = new QPushButton(tr("取消下载"), this);
    for (auto *button : {download_, cancel_}) {
        actions->addWidget(button);
        button->setEnabled(false);
    }
    actions->addStretch();
    layout->addLayout(actions);
    progress_ = new QLabel(this);
    progress_->setObjectName("communityDownloadProgress");
    progress_->setTextFormat(Qt::PlainText);
    progress_->setWordWrap(true);
    layout->addWidget(progress_);
    connect(tree_, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *item) { expand(item); });
    connect(tree_, &QTreeWidget::itemSelectionChanged, this, [this] {
        const bool enabled = !downloading_ && !tree_->selectedItems().isEmpty();
        download_->setEnabled(enabled);
    });
    connect(tree_, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &point) {
        if (!download_->isEnabled() || !tree_->itemAt(point)) return;
        QMenu menu(this);
        menu.addAction(download_->text(), this, &AListDownloadPage::download);
        menu.exec(tree_->viewport()->mapToGlobal(point));
    });
    connect(download_, &QPushButton::clicked, this, &AListDownloadPage::download);
    connect(cancel_, &QPushButton::clicked, this, [this] {
        ++transfer_;
        pending_.clear();
        if (aria_.state() != QProcess::NotRunning) aria_.kill();
        else nextJob();
    });
    aria_.setProcessChannelMode(QProcess::MergedChannels);
    connect(&aria_, &QProcess::readyReadStandardOutput, this, [this] {
        const auto output = QString::fromUtf8(aria_.readAllStandardOutput());
        for (const auto &line : output.split(QRegularExpression("[\r\n]"))) {
            if (line.startsWith("[#")) progress_->setText(transferName_ + "  " + line);
        }
    });
    connect(&aria_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) jobFinished(aria_.errorString());
    });
    connect(&aria_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
        [this](int code, QProcess::ExitStatus status) {
            jobFinished(status == QProcess::NormalExit && code == 0 ? QString()
                : tr("aria2-next 已停止，返回代码 %1").arg(code));
        });
}

void AListDownloadPage::open(const QUrl &link, const QString &error)
{
    const bool valid = link.isValid() && link.scheme() == "https" && !link.host().isEmpty() && link.userInfo().isEmpty();
    if (!valid) {
        location_->setText(error.isEmpty() ? tr("无法取得公开下载站地址。") : error);
        return;
    }
    const auto origin = link.adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment);
    const auto root = link.path(QUrl::FullyDecoded).isEmpty() ? "/" : link.path(QUrl::FullyDecoded);
    if (origin_ == origin && root_ == root && tree_->topLevelItemCount()) return;
    origin_ = origin;
    root_ = root;
    ++generation_;
    tree_->clear();
    location_->setText(tr("%1 · 正在读取公开目录…").arg(origin_.host()));
    auto *item = new QTreeWidgetItem(tree_, {root_});
    item->setData(0, pathRole, root_);
    item->setData(0, folderRole, true);
    item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
    item->setExpanded(true);
}

void AListDownloadPage::request(const QUrl &origin, const QString &route, const QJsonObject &body, Response done)
{
    QNetworkRequest request(origin.resolved(QUrl(route)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    request.setTransferTimeout(20000);
    auto *reply = network_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply, done = std::move(done)] {
        reply->deleteLater();
        const auto data = QJsonDocument::fromJson(reply->readAll()).object();
        const int code = data.value("code").toInt();
        if (code >= 500) done({}, QObject::tr("下载站目录服务返回错误 %1。").arg(code));
        else if (reply->error() != QNetworkReply::NoError || code != 200)
            done({}, data.value("message").toString(reply->errorString()));
        else done(data.value("data").toObject(), {});
    });
}

void AListDownloadPage::list(const QUrl &origin, const QString &path, Directory done, int page, QJsonArray entries)
{
    request(origin, "/api/fs/list", {{"path", path}, {"password", ""}, {"page", page}, {"per_page", 200}, {"refresh", false}},
        [this, origin, path, page, entries = std::move(entries), done = std::move(done)]
        (const QJsonObject &data, const QString &error) mutable {
            if (!error.isEmpty()) { done({}, error); return; }
            const auto content = data.value("content").toArray();
            for (const auto &entry : content) entries.append(entry);
            if (!content.isEmpty() && data.value("has_more").toBool(entries.size() < data.value("total").toInt()))
                list(origin, path, std::move(done), page + 1, std::move(entries));
            else done(entries, {});
        });
}

void AListDownloadPage::expand(QTreeWidgetItem *item)
{
    if (!item->data(0, folderRole).toBool() || item->data(0, fetchedRole).toBool()) return;
    item->setData(0, fetchedRole, true);
    const auto at = generation_;
    const auto path = item->data(0, pathRole).toString();
    list(origin_, path, [this, at, item, path](const QJsonArray &entries, const QString &error) {
        if (at != generation_) return;
        if (!error.isEmpty()) {
            item->setData(0, fetchedRole, false);
            item->setExpanded(false);
            location_->setText(tr("%1 · %2。展开目录可重试。").arg(path, error));
            return;
        }
        location_->setText(tr("%1 · 公开下载目录").arg(origin_.host()));
        item->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicatorWhenChildless);
        for (const auto &entry : entries) {
            const auto value = entry.toObject();
            const auto name = value.value("name").toString();
            if (name.isEmpty() || name == "." || name == ".." || name.contains('/') || name.contains('\\')) continue;
            const bool folder = value.value("is_dir").toBool();
            const auto size = folder ? QString() : locale().formattedDataSize(value.value("size").toInteger());
            auto *child = new QTreeWidgetItem(item, {name, size, value.value("modified").toString().left(19).replace('T', ' ')});
            child->setData(0, pathRole, childPath(path, name));
            child->setData(0, folderRole, folder);
            child->setIcon(0, style()->standardIcon(folder ? QStyle::SP_DirIcon : QStyle::SP_FileIcon));
            if (folder) child->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        }
    });
}

QString AListDownloadPage::rememberDestination()
{
    const auto input = QDir::fromNativeSeparators(destination_->text().trimmed());
    if (input.isEmpty() || !QDir::isAbsolutePath(input)) return {};
    const auto folder = QDir::cleanPath(input);
    rendererSettings().setValue(destinationKey, folder);
    destination_->setText(QDir::toNativeSeparators(folder));
    return folder;
}

void AListDownloadPage::download()
{
    if (downloading_ || tree_->selectedItems().isEmpty()) return;
    const auto folder = rememberDestination();
    if (folder.isEmpty() || !QDir().mkpath(folder)) {
        progress_->setText(tr("请选择有效的下载目录。"));
        destination_->setFocus();
        return;
    }
    const auto items = tree_->selectedItems();
    for (const auto *item : items) {
        const QTreeWidgetItem *parent = item->parent();
        while (parent && !parent->isSelected()) parent = parent->parent();
        if (parent) continue;
        const auto path = item->data(0, pathRole).toString();
        const auto name = path == "/" ? origin_.host() : item->text(0);
        pending_.enqueue({path, QDir(folder).filePath(name), item->data(0, folderRole).toBool()});
    }
    ++transfer_;
    transferOrigin_ = origin_;
    completed_ = failed_ = 0;
    lastError_.clear();
    downloading_ = true;
    download_->setEnabled(false);
    cancel_->setEnabled(true);
    nextJob();
}

void AListDownloadPage::nextJob()
{
    if (pending_.isEmpty()) {
        downloading_ = false;
        cancel_->setEnabled(false);
        download_->setEnabled(!tree_->selectedItems().isEmpty());
        progress_->setText(tr("完成 %1 个文件，失败 %2 项。%3").arg(completed_).arg(failed_).arg(lastError_));
        return;
    }
    const auto job = pending_.dequeue();
    const QFileInfo target(job.local);
    const auto name = target.fileName();
    if (!localName(job.remote == "/" ? name : job.remote.section('/', -1)) || target.isSymLink()
        || (target.exists() && target.isDir() != job.directory)) {
        jobFinished(tr("无法保存到 %1").arg(job.local));
        return;
    }
    const auto id = transfer_;
    if (job.directory) {
        if (!QDir().mkpath(job.local)) { jobFinished(tr("无法创建目录 %1").arg(job.local)); return; }
        progress_->setText(tr("读取 %1…").arg(job.remote));
        list(transferOrigin_, job.remote, [this, id, job](const QJsonArray &entries, const QString &error) {
            if (id != transfer_) return;
            for (const auto &entry : entries) {
                const auto value = entry.toObject();
                const auto name = value.value("name").toString();
                if (!localName(name)) { ++failed_; lastError_ = tr("Windows 无法保存文件名 %1").arg(name); continue; }
                pending_.enqueue({childPath(job.remote, name), QDir(job.local).filePath(name), value.value("is_dir").toBool()});
            }
            if (error.isEmpty()) nextJob();
            else jobFinished(error);
        });
        return;
    }
    transferName_ = name;
    request(transferOrigin_, "/api/fs/get", {{"path", job.remote}, {"password", ""}},
        [this, id, job, target, name](const QJsonObject &data, const QString &error) {
            if (id != transfer_) return;
            if (!error.isEmpty()) { jobFinished(error); return; }
            const auto raw = data.value("raw_url").toString();
            auto url = transferOrigin_.resolved(QUrl(raw));
            if (raw.isEmpty()) {
                url.setPath("/d" + job.remote, QUrl::DecodedMode);
                const auto sign = data.value("sign").toString();
                if (!sign.isEmpty()) {
                    QUrlQuery query;
                    query.addQueryItem("sign", sign);
                    url.setQuery(query);
                }
            }
            if (!url.isValid() || url.scheme() != "https" || url.host().isEmpty() || !url.userInfo().isEmpty()) {
                jobFinished(tr("%1 的公开 HTTPS 直链不可用。").arg(name));
                return;
            }
            if (target.exists() && !QFileInfo::exists(target.filePath() + ".aria2")) {
                jobFinished(target.size() == data.value("size").toInteger(-1) ? QString()
                    : tr("目标已存在，已保留 %1。").arg(name));
                return;
            }
            const auto program = QDir(QCoreApplication::applicationDirPath()).filePath("tools/aria2-next/aria2-next.exe");
            progress_->setText(tr("下载 %1…").arg(name));
            aria_.start(program, {"--no-conf=true", "--check-certificate=true", "--continue=true", "--allow-overwrite=false",
                "--auto-file-renaming=false", "--file-allocation=none", "--max-connection-per-server=8", "--split=8",
                "--max-tries=3", "--retry-wait=2", "--connect-timeout=15", "--timeout=30", "--summary-interval=1",
                "--enable-color=false", "--follow-torrent=false", "--follow-metalink=false",
                QString("--stop-with-process=%1").arg(QCoreApplication::applicationPid()),
                "--dir=" + target.absolutePath(), "--out=" + name, url.toString(QUrl::FullyEncoded)});
        });
}

void AListDownloadPage::jobFinished(const QString &error)
{
    if (error.isEmpty()) ++completed_;
    else { ++failed_; lastError_ = error; }
    QTimer::singleShot(0, this, [this] { nextJob(); });
}
}
