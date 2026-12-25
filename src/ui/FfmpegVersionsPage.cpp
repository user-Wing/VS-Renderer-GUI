#include "ui/FfmpegVersionsPage.h"
#include "runtime/FfmpegVersions.h"
#include <QComboBox>
#include <QApplication>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include "player/PlayerMenu.h"
#include <QDrag>
#include <QProcess>
#include <QResizeEvent>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace vsr {
namespace {
class VersionList final : public QTreeWidget {
public:
    std::function<void(int, int)> reorder;

    void resizeEvent(QResizeEvent *event) override {
        QTreeWidget::resizeEvent(event);
        if (manualWidths) return;
        const int space = qMax(0, viewport()->width() - 640);
        const int widths[] = {74, 108 + space/6, 180 + space/6, 164 + space/2, 114 + space/6};
        for (int i = 0; i < columnCount(); ++i) setColumnWidth(i, widths[i]);
    }
    bool manualWidths = false;

    void startDrag(Qt::DropActions) override {
        if (!currentItem() || !currentItem()->flags().testFlag(Qt::ItemIsDragEnabled)) return;
        QDrag drag(this);
        auto *mime = new QMimeData;
        mime->setText(currentItem()->text(3));
        drag.setMimeData(mime);
        drag.setPixmap(viewport()->grab(visualItemRect(currentItem())));
        drag.exec(Qt::MoveAction);
    }
    void dragEnterEvent(QDragEnterEvent *event) override {
        if (event->source() == this) event->acceptProposedAction();
        else event->ignore();
    }
    void dragMoveEvent(QDragMoveEvent *event) override {
        if (event->source() == this) event->acceptProposedAction();
        else event->ignore();
    }
    void dropEvent(QDropEvent *event) override {
        if (event->source() != this) { event->ignore(); return; }
        auto *target = itemAt(event->position().toPoint());
        reorder(indexOfTopLevelItem(currentItem()), target ? indexOfTopLevelItem(target) : topLevelItemCount());
        event->acceptProposedAction();
    }
};

struct Role { const char *key; const char *label; const char *needs; };
constexpr Role roles[] = {
    {"export", "编码导出", "ffmpeg"}, {"player", "VS Player 播放", "shared"},
    {"compare", "VSR 预览与比对", "shared"}, {"bitstream", "码流分析", "ffmpeg ffprobe"},
    {"metadata", "媒体信息与封面", "ffmpeg ffprobe"}, {"images", "图片处理", "ffmpeg ffprobe"},
    {"extract", "播放器截图", "ffmpeg"}, {"thumbnails", "时间轴缩略图", "ffmpeg"}
};
QStringList components(const QString &dir)
{
    QStringList result;
    for (const auto *name : {"ffmpeg", "ffprobe", "ffplay"})
        if (QFileInfo(QDir(dir).filePath(QString(name) + ".exe")).isFile()) result << name;
    if (hasFfmpegLibraries(dir)) result << "shared";
    return result;
}
}

class FfmpegVersionsPage::Data : public QObject {
public:
    using QObject::QObject;
    QSettings settings{configFile("ffmpeg.ini"), QSettings::IniFormat};
    QStringList custom = settings.value("directories").toStringList();
    QStringList saved = custom;
    QMap<QString, QString> original;
    QString originalEncoder;
    VersionList *list = new VersionList;
    QLineEdit *encoder = nullptr;
    QLabel *status = new QLabel;
    QMap<QString, QComboBox *> selectors;
};

FfmpegVersionsPage::FfmpegVersionsPage(QWidget *parent, bool player) : QWidget(parent), data(new Data(this))
{
    setAcceptDrops(true);
    if (!player) {
        auto uiFont = font();
        uiFont.setFamily("Microsoft YaHei UI");
        uiFont.setHintingPreference(QFont::PreferFullHinting);
        uiFont.setStyleStrategy(QFont::PreferAntialias);
        setFont(uiFont);
        data->encoder = new QLineEdit(this);
    }
    auto *layout = new QVBoxLayout(this);
    if (player) layout->setContentsMargins(10,10,10,10);
    else layout->setContentsMargins(0,0,0,0);
    auto *title = new QLabel(player ? "FFmpeg 版本管理" : "ffmpeg版本管理", this);
    auto font = title->font(); font.setBold(true); title->setFont(font);
    layout->addWidget(title);
    auto *buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    auto button = [&](const QString &text, auto action) {
        auto *b = new QPushButton(text);
        buttons->addWidget(b);
        connect(b, &QPushButton::clicked, this, action);
    };
    auto selected = [this] {
        auto *item = data->list->currentItem();
        return item ? item->text(3) : QString();
    };
    button("添加目录", [this] { addDirectory(QFileDialog::getExistingDirectory(this, "选择 FFmpeg 或 bin 目录")); });
    button("导入程序", [this] { addDirectory(QFileDialog::getOpenFileName(this, "选择本地 FFmpeg 组件", {}, "FFmpeg (ffmpeg.exe ffprobe.exe ffplay.exe avcodec-*.dll)")); });
    button("刷新", [this] { refresh(); });
    button("打开目录", [selected] { if (!selected().isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(selected())); });
    auto *list = data->list;
    list->reorder = [this, list](int from, int to) {
        if (from < 0 || from >= data->custom.size() || to < 0) return;
        to = qMin(to, int(data->custom.size())-1);
        if (from == to) return;
        data->custom.move(from, to);
        refresh();
        list->setCurrentItem(list->topLevelItem(to));
    };
    auto reset = [this, selected] {
        const auto dir = selected();
        if (dir.isEmpty()) return;
        for (auto *box : data->selectors)
            if (box->currentData().toString() == dir) box->setCurrentIndex(0);
        if (data->encoder && QFileInfo(data->encoder->text()).absolutePath() == dir) data->encoder->clear();
    };
    button("重置用途", reset);
    auto remove = [this, selected, reset] {
        if (!data->custom.removeOne(selected())) return;
        reset(); refresh();
    };
    button("移除", remove);
    buttons->addStretch();
    list->setDragDropMode(QAbstractItemView::DragDrop);
    list->setDefaultDropAction(Qt::MoveAction);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setStyleSheet(player
        ? "QTreeWidget, QHeaderView::section { font-size: 15px; } QTreeWidget::item { padding: 6px 3px; }"
        : "QTreeWidget, QHeaderView::section { font-size: 14px; } QTreeWidget::item { padding: 6px 3px; }");
    list->setObjectName("ffmpegVersions");
    list->setHeaderLabels({"来源", "版本", "组件", "目录", "用途"});
    list->setRootIsDecorated(false);
    list->setMinimumHeight(170);
    list->setTextElideMode(Qt::ElideMiddle);
    list->setAlternatingRowColors(true);
    list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(list,&QTreeWidget::customContextMenuRequested,this,[this,list,reset,remove](const QPoint &point) {
        auto *item = list->itemAt(point);
        if (!item) return;
        const auto dir = item->text(3);
        list->setCurrentItem(item);
        PlayerMenu menu(this);
        menu.setFont(list->font());
        menu.addAction("打开所在目录", this, [dir] { QDesktopServices::openUrl(QUrl::fromLocalFile(dir)); });
        menu.addSeparator();
        for (const auto &role : roles) {
            auto *box = data->selectors.value(role.key);
            if (!box) continue;
            const int index = box->findData(dir);
            auto *action = menu.addAction(role.label);
            action->setCheckable(true);
            action->setEnabled(index > 0 && !box->itemText(index).startsWith("缺失"));
            if (!action->isEnabled()) action->setToolTip(QString("需要 %1").arg(role.needs));
            action->setChecked(index == box->currentIndex());
            connect(action,&QAction::triggered,box,[box,index](bool checked) {
                box->setCurrentIndex(checked ? index : 0);
            });
        }
        menu.addSeparator();
        menu.addAction("重置本页用途", this, reset);
        menu.addAction("从列表移除", this, remove)->setEnabled(data->custom.contains(dir));
        menu.exec(list->viewport()->mapToGlobal(point));
    });
    auto *header = list->header();
    header->setSectionsMovable(true);
    header->setFirstSectionMovable(true);
    header->setStretchLastSection(false);
    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setMinimumSectionSize(70);
    connect(header, &QHeaderView::sectionResized, list, [list, header] {
        if (header->underMouse() && QApplication::mouseButtons().testFlag(Qt::LeftButton)) list->manualWidths = true;
    });
    layout->addWidget(list, 1);
    auto *help = new QLabel(player
        ? "拖入本地程序或目录，拖动自定义行排序，右键分配用途。播放需匹配的共享库，重启生效。"
        : "拖入本地程序或目录，拖动自定义行排序，右键分配用途。播放与比对需匹配的共享库，重启生效。");
    help->setWordWrap(true);
    layout->addWidget(help);
    auto *form = new QFormLayout;
    layout->addLayout(form);
    for (const auto &role : roles) {
        const QString key = role.key;
        if (player && (key == "export" || key == "compare" || key == "bitstream")) continue;
        auto *box = new QComboBox;
        box->setObjectName("ffmpegRole_" + QString(role.key));
        box->setToolTip(QString(role.needs) == "shared" ? "需要同一目录内配套的共享库，重启后生效" : "需要 " + QString(role.needs));
        box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        box->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        data->selectors.insert(role.key, box);
        form->addRow(role.label, box);
    }
    for (auto *box : data->selectors)
        connect(box, &QComboBox::currentIndexChanged, this, &FfmpegVersionsPage::showAssignments);
    if (auto *path = data->encoder) {
        path->setObjectName("rendererFfmpegExecutable");
        path->setPlaceholderText("自动选择，可单独指定改名后的编码程序");
        auto *row = new QHBoxLayout;
        row->addWidget(path);
        auto *browse = new QPushButton("浏览");
        row->addWidget(browse);
        form->addRow("导出可执行文件",row);
        auto *exportBox = data->selectors["export"];
        connect(exportBox, &QComboBox::currentIndexChanged, this, [path,exportBox] {
            const auto dir = exportBox->currentData().toString();
            path->setText(dir.isEmpty() ? QString() : QDir(dir).filePath("ffmpeg.exe"));
        });
        connect(path,&QLineEdit::textEdited,this,[this,exportBox](const QString &file) {
            const QSignalBlocker block(exportBox);
            const QFileInfo info(file);
            exportBox->setCurrentIndex(info.fileName().compare("ffmpeg.exe",Qt::CaseInsensitive) == 0 ?
                qMax(0,exportBox->findData(info.absolutePath())) : 0);
            showAssignments();
        });
        connect(browse,&QPushButton::clicked,this,[this,path,exportBox] {
            auto file = QFileDialog::getOpenFileName(this, "选择 FFmpeg", path->text(), "FFmpeg (*.exe)");
            if (!file.isEmpty()) {
                addDirectory(file);
                exportBox->setCurrentIndex(qMax(0,exportBox->findData(QFileInfo(file).absolutePath())));
                path->setText(file);
            }
        });
    }
    if (!player) {
        auto *save = new QPushButton("保存 FFmpeg 设置");
        layout->addWidget(save);
        connect(save, &QPushButton::clicked, this, [this] { this->save(); });
    }
    layout->addWidget(data->status);
}

void FfmpegVersionsPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refresh();
}

bool FfmpegVersionsPage::save()
{
    if (data->original.isEmpty()) return true;
    bool changed = data->custom != data->saved || (data->encoder && data->encoder->text().trimmed() != data->originalEncoder);
    for (auto it = data->selectors.cbegin(); it != data->selectors.cend(); ++it)
        changed |= it.value()->currentData().toString() != data->original.value(it.key());
    if (!changed) {
        data->status->setText("当前设置已保存。");
        return true;
    }
    auto &settings = data->settings;
    settings.sync();
    const auto exe = data->encoder ? data->encoder->text().trimmed() : QString();
    const bool changeEncoder = data->encoder && exe != data->originalEncoder;
    if (changeEncoder && !exe.isEmpty() && (!QFileInfo(exe).isAbsolute() || !QFileInfo(exe).isFile() ||
        QFileInfo(exe).suffix().compare("exe",Qt::CaseInsensitive))) {
        data->status->setText("请选择有效的 FFmpeg 可执行文件。");
        return false;
    }
    QStringList removed;
    for (const auto &dir : data->saved) if (!data->custom.contains(dir)) removed << dir;
    auto current = settings.value("directories").toStringList();
    if (data->saved != data->custom) {
        QStringList merged;
        for (const auto &dir : data->custom)
            if (!data->saved.contains(dir) || current.contains(dir)) merged << dir;
        for (const auto &dir : current)
            if (!data->saved.contains(dir) && !merged.contains(dir, Qt::CaseInsensitive)) merged << dir;
        settings.setValue("directories", merged);
        current = merged;
    }
    for (const auto &role : roles) {
        const QString key = role.key;
        const auto *box = data->selectors.value(key);
        const auto dir = box ? box->currentData().toString() : QString();
        if (box && dir != data->original.value(key) && (!data->saved.contains(dir) || current.contains(dir)))
            settings.setValue(key, dir);
        else if (removed.contains(settings.value(key).toString())) settings.remove(key);
    }
    bool ok = true;
    if (changeEncoder || !removed.isEmpty()) {
        QSettings renderer(configFile("renderer.ini"), QSettings::IniFormat);
        const auto key = "export/ffmpegExecutable";
        if (changeEncoder) renderer.setValue(key, exe);
        else if (removed.contains(QFileInfo(renderer.value(key).toString()).absolutePath())) renderer.remove(key);
        renderer.sync();
        ok = renderer.status() == QSettings::NoError;
    }
    settings.sync();
    ok &= settings.status() == QSettings::NoError;
    if (ok) {
        data->custom = data->saved = current;
        for (auto *box : data->selectors) { const QSignalBlocker block(box); box->clear(); }
        data->originalEncoder = exe;
        refresh();
    }
    data->status->setText(ok ? "设置已保存。" : "无法保存，请检查 config 目录权限。");
    return ok;
}

void FfmpegVersionsPage::addDirectory(const QString &path)
{
    if (path.isEmpty()) return;
    QString dir = QFileInfo(path).isDir() ? QFileInfo(path).canonicalFilePath() : QFileInfo(path).absolutePath();
    if (components(dir).isEmpty()) dir += "/bin";
    if (components(dir).isEmpty()) {data->status->setText("未找到 FFmpeg 组件。"); return;}
    if (!data->custom.contains(dir,Qt::CaseInsensitive)) data->custom.append(dir);
    refresh();
}

FfmpegVersionsPage::~FfmpegVersionsPage()
{
    stopProbes();
}

void FfmpegVersionsPage::stopProbes()
{
    for (auto *probe : findChildren<QProcess *>(QString(), Qt::FindDirectChildrenOnly)) {
        probe->disconnect(this);
        if (probe->state() != QProcess::NotRunning) {
            probe->kill();
            probe->waitForFinished(1000);
        }
        delete probe;
    }
}

void FfmpegVersionsPage::refresh()
{
    stopProbes();
    auto *list = data->list;
    data->settings.sync();
    if (data->custom == data->saved)
        data->custom = data->saved = data->settings.value("directories").toStringList();
    if (data->encoder && data->encoder->text() == data->originalEncoder) {
        QSettings renderer(configFile("renderer.ini"), QSettings::IniFormat);
        renderer.sync();
        data->originalEncoder = renderer.value("export/ffmpegExecutable").toString();
        data->encoder->setText(data->originalEncoder);
    }
    list->clear();
    QStringList dirs = data->custom;
    auto append = [&](const QString &dir) {
        if (!dir.isEmpty() && !dirs.contains(dir,Qt::CaseInsensitive) && !components(dir).isEmpty()) dirs.append(dir);
    };
    append(programRoot()); append(programRoot()+"/tools/ffmpeg");
    for (const auto &dir : qEnvironmentVariable("PATH").split(';',Qt::SkipEmptyParts))
        if (QDir::isAbsolutePath(dir) && !dir.startsWith("\\\\")) append(QDir::fromNativeSeparators(dir));
    for (const auto &role : roles) {
        auto *box = data->selectors.value(role.key);
        if (!box) continue;
        const QSignalBlocker block(box);
        auto old = box->currentData().toString();
        if (!box->count() || old == data->original.value(role.key)) {
            old = data->settings.value(role.key).toString();
            data->original[role.key] = old;
        }
        box->clear(); box->addItem(qEnvironmentVariableIsSet("VSR_SINGLE_PLAYER_PATH") ? "自动 · 同目录或 PATH" : "自动 · 优先随包",QString());
        for (const auto &dir : dirs) {
            auto found = components(dir);
            bool valid = true;
            for (const auto &need : QString(role.needs).split(' ')) valid &= found.contains(need);
            if (valid) box->addItem(QDir::toNativeSeparators(dir),dir);
        }
        if (!old.isEmpty() && box->findData(old)<0) box->addItem("缺失 · " + old,old);
        box->setCurrentIndex(qMax(0,box->findData(old)));
    }
    for (const auto &dir : dirs) {
        const auto found = components(dir);
        auto *item = new QTreeWidgetItem(list,{data->custom.contains(dir) ? "自定义" : dir.startsWith(programRoot()) ? "随包" : "PATH",
            found.isEmpty() ? "不可用" : "共享库",found.join(" · ").replace("ffprobe","probe").replace("ffplay","play").replace("shared","DLL"),dir});
        if (!data->custom.contains(dir)) item->setFlags(item->flags() & ~Qt::ItemIsDragEnabled);
        item->setToolTip(3,dir);
        item->setToolTip(2,found.join(" · "));
        if (!found.contains("ffmpeg") && !found.contains("ffprobe")) continue;
        if (!data->custom.contains(dir) && dir != programRoot() && dir != programRoot()+"/tools/ffmpeg") {
            item->setText(1,"添加后检测");
            continue;
        }
        item->setText(1,"检测中");
        auto *probe = new QProcess(this);
        connect(probe,&QProcess::finished,this,[this,probe,dir] {
            const auto version = QString::fromUtf8(probe->readLine()).section(' ',2,2).trimmed();
            for (int i=0;i<data->list->topLevelItemCount();++i) {
                auto *entry=data->list->topLevelItem(i);
                if(entry->text(3)==dir) entry->setText(1,version.isEmpty() ? "检测失败" : version);
            }
            probe->deleteLater();
        });
        connect(probe,&QProcess::errorOccurred,this,[this,probe,dir](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart) return;
            for (int i=0;i<data->list->topLevelItemCount();++i) {
                auto *entry = data->list->topLevelItem(i);
                if (entry->text(3) == dir) entry->setText(1,"无法启动");
            }
            probe->deleteLater();
        });
        QTimer::singleShot(5000,probe,[probe]{ if (probe->state()!=QProcess::NotRunning) probe->kill(); });
        probe->start(QDir(dir).filePath(found.contains("ffmpeg") ? "ffmpeg.exe" : "ffprobe.exe"),{"-version"});
    }
    showAssignments();
}

void FfmpegVersionsPage::showAssignments()
{
    for (int i=0; i<data->list->topLevelItemCount(); ++i) {
        auto *entry = data->list->topLevelItem(i);
        QStringList uses;
        for (const auto &role : roles)
            if (auto *box = data->selectors.value(role.key); box && box->currentData().toString() == entry->text(3)) uses << role.label;
        entry->setToolTip(4,uses.join("、"));
        entry->setText(4,uses.join("、"));
    }
}

void FfmpegVersionsPage::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls()) event->acceptProposedAction();
}

void FfmpegVersionsPage::dropEvent(QDropEvent *event)
{
    for (const auto &url : event->mimeData()->urls()) if (url.isLocalFile()) addDirectory(url.toLocalFile());
    event->acceptProposedAction();
}
}
