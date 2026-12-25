#include "update/SinglePlayerUpdater.h"
#include "runtime/PortableLayout.h"
#include "player/PlayerStandbyWin.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QProcess>
#include <QProgressDialog>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QVersionNumber>
#include <QtEndian>
#include <memory>

namespace vsr {
namespace {
const char replacementScript[] = R"PS(param([string]$Target,[string]$Payload,[int]$PlayerProcess,[string]$Work,[string]$Expected,[string]$Original)
$ErrorActionPreference='Stop'
$Work=[IO.Path]::GetFullPath($Work)
$Payload=[IO.Path]::GetFullPath($Payload)
$Target=[IO.Path]::GetFullPath($Target)
$parent=Split-Path -Parent $Target
if ((Split-Path -Parent $Work) -ne (Join-Path $parent 'config\temp') -or
    (Split-Path -Leaf $Work) -notmatch '^vs-single-update-[a-zA-Z0-9]{6}$' -or
    $PSScriptRoot -ne $Work -or $Payload -ne (Join-Path $Work 'VS-Player.exe') -or
    [IO.Path]::GetExtension($Target) -ne '.exe') { throw 'Invalid update directory' }
$backup=Join-Path $Work 'previous.exe'
$env:TEMP=$env:TMP=Split-Path -Parent $Work
function Get-PlayerHash([string]$Path) {
    $stream=[IO.File]::OpenRead($Path)
    $sha=[Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','') }
    finally { $stream.Dispose(); $sha.Dispose() }
}
try {
    $player=Get-Process -Id $PlayerProcess -ErrorAction SilentlyContinue
    if ($player -and !$player.WaitForExit(30000)) { throw 'Player did not exit' }
    if ((Get-PlayerHash $Payload) -ne $Expected -or
        (Get-PlayerHash $Target) -ne $Original) { throw 'Update file changed' }
    # Wait for the outer launcher to finish cleaning up and release the image.
    for ($attempt=0; $attempt -lt 100; ++$attempt) {
        try { [IO.File]::Replace($Payload,$Target,$backup); break }
        catch { if ($attempt -ge 99 -or !(Test-Path -LiteralPath $Payload)) { throw }; Start-Sleep -Milliseconds 100 }
    }
    $newPlayer=$null
    try {
        if ((Get-PlayerHash $backup) -ne $Original -or
            (Get-PlayerHash $Target) -ne $Expected) { throw 'Unexpected replacement' }
        $env:VSR_UPDATE_READY='Local\VSPlayer.Update.'+[guid]::NewGuid().ToString('N')
        $ready=[Threading.EventWaitHandle]::new($false,[Threading.EventResetMode]::ManualReset,$env:VSR_UPDATE_READY)
        $newPlayer=Start-Process -FilePath $Target -WorkingDirectory $parent -WindowStyle Normal -PassThru
        $timer=[Diagnostics.Stopwatch]::StartNew()
        while (!$ready.WaitOne(250)) {
            if ($timer.Elapsed.TotalSeconds -gt 90) { throw "启动超时，旧版备份保留在 $backup" }
            if ($newPlayer.HasExited -and !$ready.WaitOne(0)) { throw 'Updated player failed to open' }
        }
    } catch {
        if (!$newPlayer -or $newPlayer.HasExited) {
            [IO.File]::Replace($backup,$Target,$Payload)
            Start-Process -FilePath $Target -WorkingDirectory $parent -WindowStyle Normal
        }
        throw
    }
    Remove-Item -LiteralPath $backup -Force
} catch {
    $_ | Out-File -LiteralPath (Join-Path $parent 'config\update-error.txt')
    Add-Type -AssemblyName System.Windows.Forms
    [System.Windows.Forms.MessageBox]::Show($_.Exception.Message,'VS Player 更新失败')
} finally {
    if ($ready) { $ready.Dispose() }
    Remove-Item -LiteralPath $Payload,$PSCommandPath -Force -ErrorAction SilentlyContinue
    if (!(Get-ChildItem -LiteralPath $Work -Force)) { Remove-Item -LiteralPath $Work -Force }
}
)PS";

bool isSinglePlayer(QFile &exe)
{
    if (!exe.open(QIODevice::ReadOnly) || exe.read(2) != "MZ" || !exe.seek(exe.size() - 40)) return false;
    const auto footer = exe.read(40);
    if (footer.size() != 40 || !footer.startsWith("VSLITE04")) return false;
    const auto size = qFromLittleEndian<quint64>(footer.constData() + 8);
    return size && size < quint64(exe.size() - 40)
        && QRegularExpression("^[0-9a-f]{24}$").match(QString::fromLatin1(footer.mid(16))).hasMatch();
}
}

SinglePlayerUpdater::SinglePlayerUpdater(QWidget *parent) : QObject(parent), window_(parent) {}

void SinglePlayerUpdater::check(bool silent)
{
    static QPointer<SinglePlayerUpdater> active;
    const auto target = qEnvironmentVariable("VSR_SINGLE_PLAYER_PATH");
    if (active || !QFileInfo(target).isAbsolute() || !QFileInfo(target).isFile()) {
        if (!silent) QMessageBox::information(window_, "VS Player", active ? tr("正在检查或下载更新。") : tr("请从单文件启动器检查更新。"));
        deleteLater();
        return;
    }
    active = this;
    auto *network = new QNetworkAccessManager(this);
    QNetworkRequest request(QUrl("https://api.github.com/repos/user-Wing/VS-Renderer-GUI/releases/latest"));
    request.setRawHeader("User-Agent", "VS-Player-Updater");
    request.setTransferTimeout(15000);
    auto *reply = network->get(request);
    connect(reply, &QNetworkReply::finished, this, [=, this] {
        auto cleanup = qScopeGuard([this] { deleteLater(); });
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            if (!silent) QMessageBox::warning(window_, "VS Player", reply->errorString());
            return;
        }
        const auto release = QJsonDocument::fromJson(reply->readAll()).object();
        auto version = release.value("tag_name").toString();
        if (version.startsWith('v', Qt::CaseInsensitive)) version.remove(0, 1);
        if (!QRegularExpression(R"(^\d+\.\d+\.\d+$)").match(version).hasMatch()) {
            if (!silent) QMessageBox::warning(window_, "VS Player", tr("无法识别发布版本。"));
            return;
        }
        if (QVersionNumber::fromString(version) <= QVersionNumber::fromString(VSR_VERSION)) {
            if (!silent) QMessageBox::information(window_, "VS Player", tr("当前已是最新版本。"));
            return;
        }
        QJsonObject asset;
        for (const auto &item : release.value("assets").toArray()) {
            if (QRegularExpression("^VS-Player(?:[-_.]v?[0-9.]+)?\\.exe$", QRegularExpression::CaseInsensitiveOption)
                    .match(item.toObject().value("name").toString()).hasMatch()) {
                asset = item.toObject();
                break;
            }
        }
        const auto digest = asset.value("digest").toString();
        const qint64 size = asset.value("size").toInteger();
        const QUrl url(asset.value("browser_download_url").toString());
        if (!QRegularExpression("^sha256:[a-fA-F0-9]{64}$").match(digest).hasMatch()
            || size < 1024*1024 || size > 300*1024*1024 || url.scheme() != "https" || url.host() != "github.com"
            || !url.path().startsWith("/user-Wing/VS-Renderer-GUI/releases/download/", Qt::CaseInsensitive)) {
            if (!silent) QMessageBox::warning(window_, "VS Player", tr("此版本没有可验证的单文件播放器附件，无法自动更新。"));
            return;
        }
        QMessageBox prompt(QMessageBox::Information, "VS Player",
            tr("发现新版本 %1 → %2（%3 MB）").arg(VSR_VERSION, version).arg(size/1048576.0, 0, 'f', 1),
            QMessageBox::Yes | QMessageBox::No, window_);
        prompt.setTextFormat(Qt::PlainText);
        prompt.setInformativeText(tr("下载完成后将退出播放器、替换当前 EXE 并重启。保留配置和外置 FFmpeg。是否继续？"));
        prompt.setDetailedText(release.value("body").toString());
        prompt.setDefaultButton(QMessageBox::No);
        if (prompt.exec() != QMessageBox::Yes) return;

        auto work = std::make_shared<QTemporaryDir>(configFile("temp/vs-single-update-XXXXXX"));
        auto file = std::make_shared<QFile>(work->filePath("VS-Player.exe"));
        QFile current(target);
        QCryptographicHash originalHash(QCryptographicHash::Sha256);
        if (!work->isValid() || !file->open(QIODevice::WriteOnly) || !current.open(QIODevice::ReadOnly)
            || !originalHash.addData(&current)) {
            QMessageBox::warning(window_, "VS Player", tr("无法读取启动器或写入 config/temp，请检查目录权限和磁盘空间。"));
            return;
        }
        const auto original = QString::fromLatin1(originalHash.result().toHex());
        auto *progress = new QProgressDialog(tr("正在下载 VS Player %1").arg(version), tr("取消"), 0, int(size), window_);
        progress->setWindowModality(Qt::WindowModal);
        progress->setMinimumDuration(0);
        progress->setAutoReset(false);
        progress->setValue(0);
        QNetworkRequest downloadRequest(url);
        downloadRequest.setTransferTimeout(30000);
        auto *download = network->get(downloadRequest);
        auto hash = std::make_shared<QCryptographicHash>(QCryptographicHash::Sha256);
        connect(progress, &QProgressDialog::canceled, download, &QNetworkReply::abort);
        connect(download, &QNetworkReply::downloadProgress, progress, [=](qint64 bytes, qint64) {
            if (!progress->wasCanceled()) progress->setValue(int(qMin(bytes, size)));
        });
        connect(download, &QNetworkReply::readyRead, this, [=] {
            const auto data = download->readAll();
            if (file->pos() + data.size() > size || file->write(data) != data.size()) {
                download->abort();
                return;
            }
            hash->addData(data);
        });
        cleanup.dismiss();
        connect(download, &QNetworkReply::finished, this, [=, this] {
            deleteLater();
            const bool canceled = progress->wasCanceled();
            progress->hide();
            progress->deleteLater();
            file->close();
            if (canceled) return;
            const auto expected = digest.mid(7).toLower();
            if (download->error() != QNetworkReply::NoError || file->error() != QFile::NoError || file->size() != size
                || hash->result().toHex() != expected.toLatin1() || !isSinglePlayer(*file)) {
                QMessageBox::warning(window_, "VS Player", tr("下载不完整、校验失败或附件格式不正确，当前程序未修改。"));
                return;
            }
            file->close();
            QFile script(work->filePath("replace.ps1"));
            const auto contents = QByteArray("\xEF\xBB\xBF") + replacementScript;
            if (!script.open(QIODevice::WriteOnly) || script.write(contents) != contents.size() || !script.flush()) {
                QMessageBox::warning(window_, "VS Player", tr("无法写入替换脚本，当前程序未修改。"));
                return;
            }
            script.close();
            const auto powershell = qEnvironmentVariable("SystemRoot") + "/System32/WindowsPowerShell/v1.0/powershell.exe";
            if (QProcess::startDetached(powershell, {"-NoProfile", "-NonInteractive", "-WindowStyle", "Hidden",
                    "-ExecutionPolicy", "Bypass", "-File", QDir::toNativeSeparators(script.fileName()), target,
                    QDir::toNativeSeparators(file->fileName()), QString::number(QCoreApplication::applicationPid()),
                    QDir::toNativeSeparators(work->path()), expected, original}, QFileInfo(target).absolutePath())) {
                work->setAutoRemove(false);
                vspStopStandby(QDir::toNativeSeparators(target).toStdWString().c_str());
                qApp->quit();
            } else QMessageBox::warning(window_, "VS Player", tr("无法启动单文件替换程序，当前程序未修改。"));
        });
    });
}
}
