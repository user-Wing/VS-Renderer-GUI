#pragma once

#include <QWidget>
#include <QSize>
#include <QVariant>

class QGridLayout;
class QSpinBox;
class QCheckBox;
class QComboBox;
class QTableWidget;

namespace vsr {

struct FilterDefinition;
struct FilterNode;

class ParameterEditor final : public QWidget {
    Q_OBJECT
public:
    explicit ParameterEditor(QWidget *parent = nullptr);
    void setNode(const FilterDefinition *definition, const FilterNode *node);
    void setInputSize(QSize size);
    bool applyPreviewSelection(const QRect &box);
    bool applyPreviewCircle(QPoint center, int radius);

signals:
    void modeChanged(const QString &instance, const QString &id);
    void parameterChanged(const QString &parameterId, const QVariant &value);

protected:
    void resizeEvent(QResizeEvent *event) override;
private:
    void updateTextHeights();
    void clear();
    void buildRegionRows();
    void appendPreviewRegion(const QVariantMap &region);
    QGridLayout *form_ = nullptr;
    QSize inputSize_;
    QSpinBox *shaderWidth_ = nullptr;
    QSpinBox *shaderHeight_ = nullptr;
    QCheckBox *keepAspect_ = nullptr;
    QString dimensionAxis_;
    QTableWidget *regionTable_ = nullptr;
    QCheckBox *regionsEnabled_ = nullptr;
    QComboBox *regionShape_ = nullptr;
    QVariantList regions_;
    bool rebuildingRegionRows_ = false;
    bool cropMode_ = false;
};

}
