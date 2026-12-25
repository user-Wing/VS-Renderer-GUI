#include "graph/FilterGraph.h"

#include "graph/FilterCatalog.h"

#include <QUuid>
#include <cmath>

namespace vsr {

QVariantList activeFilterRegions(const QVariantMap &parameters)
{
    QVariantList active;
    if (!parameters.value("regionsEnabled", true).toBool()) return active;
    for (const auto &entry : parameters.value("regions").toList()) {
        if (entry.toMap().value("enabled", true).toBool()) active.append(entry);
    }
    return active;
}

const QList<FilterNode> &FilterGraph::nodes() const
{
    return nodes_;
}

int FilterGraph::add(const QString &definitionId)
{
    const auto *definition = FilterCatalog::find(definitionId);
    if (!definition)
        return -1;

    FilterNode node;
    node.instanceId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    node.definitionId = definitionId;
    for (const auto &parameter : definition->parameters)
        node.parameters.insert(parameter.id, parameter.defaultValue);
    nodes_.append(std::move(node));
    return nodes_.size() - 1;
}

bool FilterGraph::remove(int index)
{
    if (index < 0 || index >= nodes_.size())
        return false;
    nodes_.removeAt(index);
    return true;
}

bool FilterGraph::move(int from, int to)
{
    if (from < 0 || from >= nodes_.size() || to < 0 || to >= nodes_.size())
        return false;
    nodes_.move(from, to);
    return true;
}

bool FilterGraph::setEnabled(int index, bool enabled)
{
    auto *node = at(index);
    if (!node)
        return false;
    node->enabled = enabled;
    return true;
}

bool FilterGraph::setMode(int index, const QString &id)
{
    auto *node = at(index);
    const auto *previous = node ? FilterCatalog::find(node->definitionId) : nullptr;
    const auto *next = FilterCatalog::find(id);
    if (!previous || !next || !previous->modes.contains(id) || node->definitionId == id) return false;
    const auto values = node->parameters;
    node->definitionId = id;
    node->parameters.clear();
    for (const auto &p : next->parameters) {
        node->parameters.insert(p.id, p.defaultValue);
        for (const auto &old : previous->parameters) {
            if (old.id == p.id && old.type == p.type && (p.type == ParameterType::Numbers || old.choices == p.choices) &&
                values.contains(p.id) && values.value(p.id) != old.defaultValue)
                setParameter(index, p.id, values.value(p.id));
        }
    }
    if (FilterCatalog::supportsRegions(id)) {
        for (const auto &key : {"regions", "regionsEnabled"})
            if (values.contains(key)) node->parameters.insert(key, values.value(key));
    }
    return true;
}

bool FilterGraph::setParameter(int index, const QString &parameterId, const QVariant &value)
{
    auto *node = at(index);
    const auto *definition = node ? FilterCatalog::find(node->definitionId) : nullptr;
    if (!node || !definition)
        return false;
    if (parameterId == "regionsEnabled" && FilterCatalog::supportsRegions(node->definitionId)) {
        if (value.metaType().id() != QMetaType::Bool) return false;
        node->parameters.insert(parameterId, value);
        return true;
    }
    if (parameterId == "regions" && FilterCatalog::supportsRegions(node->definitionId)) {
        QVariantList regions;
        for (const auto &item : value.toList()) {
            const auto input = item.toMap();
            QVariantMap region{{"enabled", input.value("enabled", true).toBool()}};
            for (const auto *key : {"shape", "x1", "y1", "x2", "y2", "radius", "corner"})
                region.insert(key, qBound(0, input.value(key).toInt(), 1000000));
            if (region.value("shape").toInt() > 2 || region.value("corner").toInt() > 4) return false;
            regions.append(region);
        }
        node->parameters.insert(parameterId, regions);
        return true;
    }
    if (parameterId == "cropBox" && node->definitionId == "crop") {
        const auto box = value.toList();
        if (!box.isEmpty() && (box.size() != 4 || box[0].toInt() >= box[2].toInt() || box[1].toInt() >= box[3].toInt()))
            return false;
        node->parameters.insert(parameterId, box);
        return true;
    }
    for (const auto &parameter : definition->parameters) {
        if (parameter.id == parameterId) {
            QVariant checked=value;
            if(parameter.type==ParameterType::Choice){checked=value.toString();if(FilterCatalog::isShader(node->definitionId) && parameterId=="category" && checked.toString()=="自定义 GLSL/HLSL")checked=QStringLiteral("自定义 GLSL");if(!parameter.choices.contains(checked.toString()))return false;}
            else if(parameter.type==ParameterType::Integer || parameter.type==ParameterType::Real){bool ok=false;const double number=value.toDouble(&ok);if(!ok || !std::isfinite(number) || number<parameter.minimum || number>parameter.maximum || (parameter.type==ParameterType::Integer && std::trunc(number)!=number))return false;checked=parameter.type==ParameterType::Integer?QVariant(int(number)):QVariant(number);}
            else if(parameter.type==ParameterType::Boolean){if(value.metaType().id()!=QMetaType::Bool)return false;}
            else if (parameter.type == ParameterType::Numbers) {
                const auto text = value.toString().trimmed();
                if (!parameter.acceptsNumbers(text)) return false;
                checked = text;
            }
            else if(parameter.type==ParameterType::File || parameter.type==ParameterType::Text){if(value.metaType().id()!=QMetaType::QString || value.toString().contains(QChar(0)))return false;}
            node->parameters.insert(parameterId, checked);
            return true;
        }
    }
    return false;
}

FilterNode *FilterGraph::at(int index)
{
    return index >= 0 && index < nodes_.size() ? &nodes_[index] : nullptr;
}

const FilterNode *FilterGraph::at(int index) const
{
    return index >= 0 && index < nodes_.size() ? &nodes_[index] : nullptr;
}

}
