#pragma once
#include <QSettings>

namespace vsr {
inline void removeEmptyKey(QSettings &parent, const QString &key) {
    parent.beginGroup(key);
    const bool empty = parent.childGroups().isEmpty() && parent.childKeys().isEmpty();
    parent.endGroup();
    if (empty) parent.remove(key);
}
}
