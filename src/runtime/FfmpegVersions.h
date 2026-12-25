#pragma once
#include "runtime/PortableLayout.h"
#include <qt_windows.h>
#include <QStandardPaths>

namespace vsr {
inline QStringList nativeFfmpegLibraries()
{
    return {"avutil-61", "swresample-7", "swscale-10", "avcodec-63", "avformat-63", "avfilter-12"};
}

inline bool hasFfmpegLibraries(const QString &directory)
{
    for (const auto &name : nativeFfmpegLibraries())
        if (!QFileInfo(QDir(directory).filePath(name + ".dll")).isFile()) return false;
    return true;
}

inline QString ffTool(const QString &role, const QString &name)
{
    QSettings config(configFile("ffmpeg.ini"), QSettings::IniFormat);
    const auto selected = config.value(role).toString();
    const auto exe = name.endsWith(".exe") ? name : name + ".exe";
    for (const auto &dir : {selected, programRoot(), QCoreApplication::applicationDirPath(), programRoot() + "/tools/ffmpeg"}) {
        if (dir.isEmpty()) continue;
        const auto path = QDir(dir).filePath(exe);
        if (QFileInfo(path).isFile()) return path;
    }
    return QStandardPaths::findExecutable(exe);
}

// Native and the VS source share a process. Resolve a complete ABI set before either is opened.
inline bool loadFfmpegDirectory(const QString &directory)
{
    if (!QDir::isAbsolutePath(directory) || !hasFfmpegLibraries(directory)) return false;
    // Keep successful imports alive for both native backends until process exit.
    QList<HMODULE> loaded;
    for (const auto &name : nativeFfmpegLibraries()) {
        const auto file = QDir::toNativeSeparators(QDir(directory).filePath(name + ".dll")).toStdWString();
        const auto library = LoadLibraryExW(file.c_str(), nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (library) loaded.prepend(library);
        const auto symbol = (name.section('-', 0, 0) + "_version").toLatin1();
        const auto version = library ? reinterpret_cast<unsigned (*)()>(GetProcAddress(library, symbol.constData())) : nullptr;
        if (!version || int(version() >> 16) != name.section('-', 1).toInt()) {
            qWarning() << "Incompatible FFmpeg library or missing dependency" << directory << name << GetLastError();
            for (auto item : loaded) FreeLibrary(item);
            return false;
        }
    }
    return true;
}

inline bool loadFfmpegLibraries(const QString &role)
{
    return loadFfmpegDirectory(QSettings(configFile("ffmpeg.ini"), QSettings::IniFormat).value(role).toString());
}
}
