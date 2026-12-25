#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include "runtime/RegistryCleanup.h"

namespace vsr {

inline constexpr auto playerStartupRunKey = "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";
#ifdef VSR_LITE_PLAYER
inline constexpr bool playerSessionDefault = false;
inline constexpr auto playerStartupName = "VS Player Single";
#else
inline constexpr bool playerSessionDefault = true;
inline constexpr auto playerStartupName = "VS Player Full";
#endif

inline QString playerStartupExecutable() {
#ifdef VSR_LITE_PLAYER
    return qEnvironmentVariable("VSR_SINGLE_PLAYER_PATH");
#else
    return QCoreApplication::applicationFilePath();
#endif
}

inline QString playerStartupCommand(const QString &exe) {
    return QStringLiteral("\"%1\" --standby").arg(QDir::toNativeSeparators(exe));
}

// The old initializer used the same marker for both automatic and manual
// opt-ins. Only retire entries pointing at this exact installation.
inline void removeLegacyPlayerStartup() {
    QSettings software("HKEY_CURRENT_USER\\Software", QSettings::NativeFormat);
    const auto key=QStringLiteral("VSPlayer/Startup/")+playerStartupName;
    if (!software.contains(key)) return;
    QSettings entries(playerStartupRunKey, QSettings::NativeFormat);
    const auto command=entries.value(playerStartupName).toString();
    if (!command.isEmpty()) {
        if (command.compare(playerStartupCommand(playerStartupExecutable()),Qt::CaseInsensitive)) return;
        entries.remove(playerStartupName);
        entries.sync();
        if (entries.status()!=QSettings::NoError) return;
    }
    software.remove(key);
    removeEmptyKey(software,"VSPlayer/Startup");
    removeEmptyKey(software,"VSPlayer");
}
}
