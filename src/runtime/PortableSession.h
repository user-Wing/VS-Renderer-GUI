#pragma once
#include "runtime/PortableLayout.h"
#include <QLockFile>
#include <QTemporaryDir>
#include <QThread>
#include <qt_windows.h>
#include <optional>

namespace vsr {
// Each GUI and detached worker owns a separate scratch directory. Children such
// as WebView2 may release their files a little later than the last window.
class PortableSession {
    std::optional<QTemporaryDir> directory_;
    std::optional<QLockFile> lock_;
public:
    bool start() {
        const QDir base(configFile("temp"));
        if (QFileInfo(configFile("")).isJunction() || QFileInfo(configFile("")).isSymLink() ||
            QFileInfo(base.path()).isJunction() || QFileInfo(base.path()).isSymLink() || !base.mkpath("."))
            return false;
        for (const auto &entry : base.entryInfoList({"session-??????"}, QDir::Dirs | QDir::NoSymLinks)) {
            if (entry.isJunction()) continue;
            const auto marker = entry.filePath() + "/session.lock";
            if (!QFileInfo::exists(marker)) continue;
            QLockFile stale(marker);
            if (stale.tryLock(0)) {
                stale.unlock();
                QDir(entry.filePath()).removeRecursively();
            }
        }
        directory_.emplace(base.filePath("session-XXXXXX"));
        if (!directory_->isValid()) return false;
        lock_.emplace(directory_->filePath("session.lock"));
        if (!lock_->tryLock(0)) return false;
        const auto path = QDir::toNativeSeparators(directory_->path()).toStdWString();
        for (auto key : {L"TEMP", L"TMP", L"TMPDIR"})
            if (_wputenv_s(key, path.c_str()) || !SetEnvironmentVariableW(key, path.c_str())) return false;
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, configFile(""));
        qputenv("PYTHONDONTWRITEBYTECODE", "1");
        return true;
    }
    ~PortableSession() {
        if (!lock_ || !lock_->isLocked()) return;
        lock_->unlock();
        directory_->setAutoRemove(false);
        QDir dir(directory_->path());
        for (int i=0;i<20;++i) {
            if (dir.removeRecursively()) return;
            QThread::msleep(50);
        }
        // Leave a stale lock for the next startup if a browser still holds files.
        QFile marker(directory_->filePath("session.lock"));
        if (!marker.open(QIODevice::WriteOnly)) qWarning() << marker.errorString();
    }
};
}
