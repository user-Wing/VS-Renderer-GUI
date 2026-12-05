#pragma once

#include <QString>
#include <QStringList>
#include "graph/FilterTimeGroup.h"

namespace vsr {

class FilterGraph;

enum class SourceFilter {
    Lsmas = 0,
    Ffms2 = 1,
    Native = 2
};

struct ScriptBuildResult {
    QString script;
    QStringList requiredNamespaces;
    QStringList errors;
    bool timeGroup = false;
};

class VpyScriptBuilder final {
public:
    static ScriptBuildResult build(const QString &sourcePath, SourceFilter sourceFilter,
                                   const FilterGraph &graph);
    static ScriptBuildResult buildGroups(const QString &sourcePath, SourceFilter sourceFilter,
                                         const QList<FilterTimeGroup> &groups, int selectedGroup = -1);
    static QString pythonString(const QString &value);
    static QString cubeHelper();
    static QString upgradeSharpen(const QString &script, const FilterGraph &graph);
    static QString networkSource(const QString &script, const QString &source);
};

}
