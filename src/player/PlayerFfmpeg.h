#pragma once
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace vsr {
inline QString playerFfmpeg() {
    const auto launcher = qEnvironmentVariable("VSR_SINGLE_PLAYER_PATH");
    QStringList dirs{QCoreApplication::applicationDirPath()};
    if (!launcher.isEmpty()) dirs.prepend(QFileInfo(launcher).absolutePath());
    for (const auto &dir : dirs) {
        const auto path = QDir(dir).filePath("ffmpeg.exe");
        if (QFileInfo(path).isFile()) return path;
    }
    return QStandardPaths::findExecutable("ffmpeg.exe");
}
}
