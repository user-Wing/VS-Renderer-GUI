#include "ui/ParameterEditor.h"
#include "color/CubeLut.h"

#include "graph/FilterCatalog.h"
#include "graph/FilterGraph.h"

#include <QCheckBox>
#include <QApplication>
#include <algorithm>
#include <QComboBox>
#include <QCompleter>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QAbstractItemView>
#include <QScreen>
#include <QFileInfo>
#include <QDir>
#include <QSignalBlocker>
#include <QScopedValueRollback>
#include <cmath>
#include <QTimer>
#include <QTableWidget>
#include <QToolTip>
#include <QHeaderView>
#include <QResizeEvent>

namespace vsr {

namespace {
QStringList regionShapeLabels()
{
    return {ParameterEditor::tr("矩形"), ParameterEditor::tr("直角三角形"), ParameterEditor::tr("圆形")};
}
}

ParameterEditor::ParameterEditor(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("parameterEditor"));
    form_ = new QGridLayout(this);
    form_->setContentsMargins(8, 8, 8, 8);
    form_->setHorizontalSpacing(8);
    form_->setVerticalSpacing(10);
    form_->setColumnStretch(0, 1);
    form_->setColumnStretch(1, 0);
    form_->setAlignment(Qt::AlignTop);
    clear();
    form_->addWidget(new QLabel(QStringLiteral("选择处理链中的节点以编辑参数。"), this), 0, 0, 1, 2);
    form_->setRowStretch(1, 1);
}

void ParameterEditor::setNode(const FilterDefinition *definition, const FilterNode *node)
{
    clear();
    if (!definition || !node) {
        form_->addWidget(new QLabel(QStringLiteral("选择处理链中的节点以编辑参数。"), this), 0, 0, 1, 2);
        form_->setRowStretch(1, 1);
        return;
    }

    auto *description = new QLabel(definition->description, this);
    description->setObjectName("parameterDescription");description->setWordWrap(true);
    description->setMinimumWidth(0);auto descriptionPolicy=QSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);descriptionPolicy.setHeightForWidth(true);description->setSizePolicy(descriptionPolicy);
    description->setContentsMargins(0,2,0,4);description->setAlignment(Qt::AlignTop|Qt::AlignLeft);
    description->setTextFormat(Qt::PlainText);
    form_->addWidget(description, 0, 0, 1, 2);
    int row = 1;
    if (!definition->modes.isEmpty()) {
        auto *modes = new QComboBox(this);
        modes->setObjectName("filterImplementation");
        modes->setFixedWidth(120);
        for (const auto &id : definition->modes) {
            const auto *mode = FilterCatalog::find(id);
            const auto label = id.startsWith("vs.") ? id.mid(3) : mode->name;
            modes->addItem(label, id);
            modes->setItemData(modes->count() - 1, mode->description, Qt::ToolTipRole);
        }
        modes->view()->setMinimumWidth(270);
        modes->setCurrentIndex(modes->findData(node->definitionId));
        modes->setToolTip("切换时保留同类型的已编辑参数，其余恢复默认。");
        if (!activeFilterRegions(node->parameters).isEmpty()) {
            modes->setEnabled(false);
            modes->setToolTip("请先移除选区再切换实现。");
        }
        form_->addWidget(new QLabel("实现模式", this), row, 0);
        form_->addWidget(modes, row++, 1, Qt::AlignRight);
        connect(modes, &QComboBox::activated, this, [this, modes, instance = node->instanceId](int index) {
            emit modeChanged(instance, modes->itemData(index).toString());
        });
    }

    QComboBox *shaderMode = nullptr;
    QComboBox *shaderCategory = nullptr;
    QComboBox *outputMode = nullptr;
    QComboBox *outputScale = nullptr;
    QLineEdit *shaderPath = nullptr;
    const bool shader = FilterCatalog::isShader(definition->id);
    dimensionAxis_=node->parameters.value("dimension_axis","width").toString();
    QCheckBox *advanced = nullptr;
    int shown = 0;
    for (const auto &parameter : definition->parameters) {
        QWidget *editor = nullptr;
        const QVariant value = node->parameters.value(parameter.id, parameter.defaultValue);
        const QString id = parameter.id;
        if(shader && id=="dimension_axis")continue;
        const bool numericPreset = !parameter.samples.isEmpty() &&
            (parameter.type == ParameterType::Integer || parameter.type == ParameterType::Real);
        switch (numericPreset ? ParameterType::Numbers : parameter.type) {
        case ParameterType::Integer: {
            auto *spin = new QSpinBox(this);
            spin->setRange(static_cast<int>(parameter.minimum), static_cast<int>(parameter.maximum));
            spin->setSingleStep(static_cast<int>(parameter.step));
            spin->setValue(value.toInt());
            if(shader && id=="width")shaderWidth_=spin;
            if(shader && id=="height")shaderHeight_=spin;
            connect(spin, &QSpinBox::valueChanged, this, [this, id, spin](int v) {
                if(spin==shaderWidth_ || spin==shaderHeight_){dimensionAxis_=id;emit parameterChanged("dimension_axis",id);setInputSize(inputSize_);}
                emit parameterChanged(id, v);
            });
            editor = spin;
            break;
        }
        case ParameterType::Real: {
            auto *spin = new QDoubleSpinBox(this);
            spin->setRange(parameter.minimum, parameter.maximum);
            spin->setSingleStep(parameter.step);
            spin->setDecimals(parameter.step < 0.01 ? 3 : 2);
            spin->setValue(value.toDouble());
            connect(spin, &QDoubleSpinBox::valueChanged, this, [this, id](double v) { emit parameterChanged(id, v); });
            editor = spin;
            break;
        }
        case ParameterType::Boolean: {
            auto *check = new QCheckBox(this);
            check->setChecked(value.toBool());
            if(shader && id=="keep_aspect")keepAspect_=check;
            connect(check, &QCheckBox::toggled, this, [this, id](bool v) { emit parameterChanged(id, v); });
            editor = check;
            break;
        }
        case ParameterType::Choice: {
            auto *combo = new QComboBox(this);
            if (shader && id == "mode") shaderMode = combo;
            if(shader && id=="category")shaderCategory=combo;
            if(shader && id=="output_mode")outputMode=combo;
            if(shader && id=="scale")outputScale=combo;
            combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            combo->setMinimumContentsLength(8);
            if(combo!=shaderMode){combo->addItems(parameter.choices);if(combo==shaderCategory){const int custom=combo->findText("自定义 GLSL");if(custom>=0)combo->setItemText(custom,"自定义 GLSL/HLSL");}}
            if(combo==shaderMode){combo->setEditable(true);combo->setInsertPolicy(QComboBox::NoInsert);combo->completer()->setCompletionMode(QCompleter::PopupCompletion);combo->completer()->setFilterMode(Qt::MatchContains);combo->completer()->setCaseSensitivity(Qt::CaseInsensitive);}
            int popupWidth = 0;
            for (const auto &item : parameter.choices) popupWidth = std::max(popupWidth, combo->fontMetrics().horizontalAdvance(item) + 48);
            combo->view()->setMinimumWidth(combo==shaderMode && screen()?std::min(popupWidth,screen()->availableGeometry().width()-32):popupWidth);
            if(combo==shaderMode){combo->view()->setMinimumWidth(420);combo->view()->setMaximumWidth(520);combo->view()->setTextElideMode(Qt::ElideMiddle);combo->view()->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);}
            combo->setToolTip(value.toString());
            if(combo!=shaderMode)combo->setCurrentText(value.toString());
            const auto fit = [combo, shaderMode, shaderCategory] { const int width=std::max(70, combo->fontMetrics().horizontalAdvance(combo->currentText()) + 40);combo->setFixedWidth(combo==shaderMode || combo==shaderCategory?120:std::min(width,120)); };
            fit();
            if(combo!=shaderMode)connect(combo, &QComboBox::currentTextChanged, this,
                    [this, id, combo, fit](const QString &v) { fit(); combo->setToolTip(v); emit parameterChanged(id, v==QStringLiteral("自定义 GLSL/HLSL")?QStringLiteral("自定义 GLSL"):v); });
            editor = combo;
            break;
        }
        case ParameterType::Text:
        case ParameterType::Numbers: {
            auto *combo = new QComboBox(this);
            combo->setEditable(true);
            combo->setInsertPolicy(QComboBox::NoInsert);
            combo->setCompleter(nullptr);
            combo->setFixedWidth(120);
            const auto initial = parameter.defaultValue.toString();
            const bool array = parameter.choices.value(0).endsWith("[]");
            auto *field = combo->lineEdit();
            field->setPlaceholderText("插件默认");
            const auto hint = numericPreset ? QString("%1 ～ %2").arg(parameter.minimum).arg(parameter.maximum) : parameter.choices.value(0);
            combo->setToolTip(id + " · " + hint +
                (array ? "，多个值用英文逗号分隔" : "") + "。选取常用值或直接输入，清空恢复默认。");
            combo->addItem(initial.isEmpty() ? "插件默认" : "默认 · " + initial, initial);
            for (const auto &sample : parameter.samples) {
                const auto parts = sample.split('|');
                combo->addItem(parts.size() > 1 ? parts.first() + " · " + parts.last() : parts.first(), parts.first());
            }
            combo->view()->setMinimumWidth(230);
            combo->setCurrentIndex(-1);
            field->setText(value.toString());
            field->setProperty("lastValue", value);
            const auto commit = [this, field, id, parameter, initial, numericPreset](QString text) {
                text = text.trimmed();
                if (text.isEmpty()) text = initial;
                const auto last = field->property("lastValue").toString();
                bool ok = true;
                if (numericPreset) {
                    const double v = text.toDouble(&ok);
                    ok = ok && std::isfinite(v) && v >= parameter.minimum && v <= parameter.maximum &&
                         (parameter.type != ParameterType::Integer || std::trunc(v) == v);
                }
                if (!ok || (parameter.type == ParameterType::Numbers && !parameter.acceptsNumbers(text))) {
                    field->setText(last);
                    QToolTip::showText(field->mapToGlobal(QPoint()), "请输入有效数值，已恢复原值", field);
                    return;
                }
                field->setText(text);
                if (text == last) return;
                field->setProperty("lastValue", text);
                emit parameterChanged(id, text);
            };
            connect(combo, &QComboBox::activated, this, [combo, commit](int index) {
                commit(combo->itemData(index).toString());
            });
            connect(field, &QLineEdit::editingFinished, this, [field, commit] { commit(field->text()); });
            editor = combo;
            break;
        }
        case ParameterType::File: {
            auto *container = new QWidget(this);
            auto *layout = new QHBoxLayout(container);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(4);
            auto *path = new QLineEdit(value.toString(), container);
            if (shader && id == "shader") shaderPath = path;
            auto *browse = new QPushButton(QStringLiteral("浏览…"), container);
            const bool cube = definition->id == "cube_lut";
            const auto commit = [this, id, path, cube](const QString &entered) {
                auto selected = entered;
                if (cube && !selected.isEmpty()) {
                    const QDir appDir(QCoreApplication::applicationDirPath());
                    const auto absolute = appDir.absoluteFilePath(selected);
                    QString error;
                    selected = importCubeFile(absolute, cubeLibrary(), &error);
                    if (selected.isEmpty()) {
                        path->setText(path->property("appliedCube").toString());
                        QMessageBox::warning(this, QStringLiteral("导入 Cube"), error);
                        return;
                    }
                    selected = appDir.relativeFilePath(selected);
                }
                path->setText(selected);
                if (cube) path->setProperty("appliedCube", selected);
                emit parameterChanged(id, selected);
            };
            if (cube) path->setProperty("appliedCube", value);
            connect(path, &QLineEdit::editingFinished, this,
                    [commit, path, cube] {
                        if (!cube || path->text() != path->property("appliedCube").toString()) commit(path->text());
                    });
            connect(browse, &QPushButton::clicked, this, [this, path, cube, commit, shader] {
                const auto library = cubeLibrary();
                const auto start = cube ? (library.exists() ? library.absolutePath() : QCoreApplication::applicationDirPath()) : path->text();
                const QString selected = QFileDialog::getOpenFileName(
                    this, cube ? QStringLiteral("选择 Cube LUT") : shader ? QStringLiteral("选择 GLSL/HLSL 着色器") : QStringLiteral("选择文件"), start,
                    cube ? QStringLiteral("Cube LUT (*.cube)") :
                        shader ? QStringLiteral("Shaders (*.glsl *.hook *.hlsl);;所有文件 (*.*)") : QStringLiteral("所有文件 (*.*)"));
                if (!selected.isEmpty()) commit(selected);
            });
            layout->addWidget(path, 1);
            layout->addWidget(browse);
            editor = container;
            break;
        }
        }
        auto *label = new QLabel(parameter.label, this);
        label->setObjectName(QStringLiteral("parameterLabel_") + id);
        label->setWordWrap(!parameter.label.contains("Vulkan",Qt::CaseInsensitive));
        label->setMinimumWidth(0);
        auto labelPolicy=QSizePolicy(parameter.label.contains("Vulkan",Qt::CaseInsensitive)?QSizePolicy::Minimum:QSizePolicy::Ignored,QSizePolicy::Preferred);labelPolicy.setHeightForWidth(label->wordWrap());label->setSizePolicy(labelPolicy);
        editor->setObjectName(QStringLiteral("parameter_") + id);
        if ((definition->id.startsWith("vs.") || definition->firstExtra >= 0) && ++shown > 7 && definition->parameters.size() > 9) {
            if (!advanced) {
                advanced = new QCheckBox(QString("更多参数（%1）").arg(definition->parameters.size()-7), this);
                form_->addWidget(advanced, row++, 0, 1, 2);
            }
            connect(advanced, &QCheckBox::toggled, label, &QWidget::setVisible);
            connect(advanced, &QCheckBox::toggled, editor, &QWidget::setVisible);
            if (value != parameter.defaultValue) advanced->setChecked(true);
            label->setVisible(advanced->isChecked());
            editor->setVisible(advanced->isChecked());
        }
        if (definition->id.startsWith("vs.")) label->setToolTip(id);
        if (parameter.type == ParameterType::File) {
            form_->addWidget(label, row++, 0, 1, 2);
            editor->setMinimumWidth(0);
            editor->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            form_->addWidget(editor, row++, 0, 1, 2);
        } else {
            editor->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            form_->addWidget(label, row, 0, Qt::AlignVCenter);
            form_->addWidget(editor, row++, 1, Qt::AlignRight | Qt::AlignVCenter);
        }
    }
    if (definition->id == "color_range") {
        auto *mapping = findChild<QComboBox *>("parameter_mapping");
        const auto refresh = [this](const QString &mode) {
            for (const auto &key : {QStringLiteral("input"), QStringLiteral("dither")}) {
                findChild<QComboBox *>("parameter_" + key)->setEnabled(mode == "线性映射");
                findChild<QLabel *>("parameterLabel_" + key)->setEnabled(mode == "线性映射");
            }
        };
        refresh(mapping->currentText());
        connect(mapping, &QComboBox::currentTextChanged, this, refresh);
    }
    if (definition->id == "cube_lut") {
        auto *manual = findChild<QCheckBox *>("parameter_manual_space");
        auto *space = findChild<QComboBox *>("parameter_space");
        auto *label = findChild<QLabel *>("parameterLabel_space");
        const auto showSpace = [space, label](bool visible) {
            space->setVisible(visible);
            label->setVisible(visible);
        };
        showSpace(manual->isChecked());
        connect(manual, &QCheckBox::toggled, this, showSpace);
    }
    if (shaderMode && shaderPath) {
        QStringList choices;for(const auto &p:definition->parameters)if(p.id=="mode")choices=p.choices;
        const auto populate=[shaderMode,shaderCategory,choices](const QString &selected) {
            const QSignalBlocker blocker(shaderMode);shaderMode->clear();
            for(const auto &path:choices){
                if(shaderCategory->currentText()!="全部" && FilterCatalog::shaderCategory(path)!=(shaderCategory->currentText()=="自定义 GLSL/HLSL"?QString("自定义 GLSL"):shaderCategory->currentText()))continue;
                QString label=path=="自定义 GLSL"?QString("自定义 GLSL/HLSL"):QFileInfo(path).fileName();const auto hardware=FilterCatalog::shaderHardwareLabel(path);
                if(!hardware.isEmpty())label+=" · "+hardware;
                if(path.contains('/'))label+=" · "+path.section('/',1,1)+" / "+QFileInfo(path).dir().dirName();
                shaderMode->addItem(label,path);shaderMode->setItemData(shaderMode->count()-1,path+"\n"+FilterCatalog::shaderCategory(path)+"\n"+hardware,Qt::ToolTipRole);
            }
            const int index=shaderMode->findData(selected);shaderMode->setCurrentIndex(index>=0?index:0);
            shaderMode->setToolTip(shaderMode->currentData(Qt::ToolTipRole).toString());shaderMode->lineEdit()->setCursorPosition(0);
        };
        const auto selected=node->parameters.value("shader").toString().isEmpty()?node->parameters.value("mode").toString():QString("自定义 GLSL");
        if(shaderCategory->currentText()!="全部" && shaderCategory->currentText()!=FilterCatalog::shaderCategory(selected)){const QSignalBlocker blocker(shaderCategory);shaderCategory->setCurrentText(FilterCatalog::shaderCategory(selected)=="自定义 GLSL"?QString("自定义 GLSL/HLSL"):FilterCatalog::shaderCategory(selected));}
        populate(selected);
        shaderPath->parentWidget()->setEnabled(selected=="自定义 GLSL");
        const auto select=[this,shaderPath,shaderMode] {
            const auto mode=shaderMode->currentData().toString();if(mode.isEmpty())return;
            const bool custom = mode == QStringLiteral("自定义 GLSL");
            shaderPath->parentWidget()->setEnabled(custom);
            if (!custom && !shaderPath->text().isEmpty()){shaderPath->clear();emit parameterChanged("shader",QString());}
            shaderMode->setToolTip(shaderMode->currentData(Qt::ToolTipRole).toString());shaderMode->lineEdit()->setCursorPosition(0);emit parameterChanged("mode",mode);
        };
        connect(shaderMode,qOverload<int>(&QComboBox::activated),this,[select](int){select();});
        connect(shaderCategory,&QComboBox::currentTextChanged,this,[populate,select,shaderMode](const QString &){const auto selected=shaderMode->currentData().toString();populate(selected);select();});
        connect(shaderPath,&QLineEdit::textChanged,this,[shaderCategory](const QString &path){if(!path.isEmpty())shaderCategory->setCurrentText("自定义 GLSL/HLSL");});
        auto *nativeCheck=findChild<QCheckBox *>("parameter_hlsl");
        const auto updateNative=[shaderPath,nativeCheck]{const bool native=QFileInfo(shaderPath->text()).suffix().compare("hlsl",Qt::CaseInsensitive)==0;nativeCheck->setEnabled(!native);if(native)nativeCheck->setChecked(true);};
        connect(shaderPath,&QLineEdit::textChanged,this,[updateNative]{updateNative();});updateNative();
        if (outputMode) {
            const auto updateOutput=[this,outputMode,outputScale]{const bool resolution=outputMode->currentText()=="指定分辨率";outputScale->setEnabled(!resolution);shaderWidth_->setEnabled(resolution);shaderHeight_->setEnabled(resolution);keepAspect_->setEnabled(resolution);};
            updateOutput();connect(outputMode,&QComboBox::currentTextChanged,this,[updateOutput](const QString &){updateOutput();});
            connect(keepAspect_,&QCheckBox::toggled,this,[this](bool enabled){if(enabled)setInputSize(inputSize_);});
        }
    }
    if(shader){
        auto *hint=new QLabel(QStringLiteral("勾选预览使用HLSL加速，导出仍然使用GLSL"),this);hint->setObjectName("shaderPreviewExportHint");hint->setWordWrap(true);hint->setMinimumWidth(0);
        auto policy=QSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);policy.setHeightForWidth(true);hint->setSizePolicy(policy);form_->addWidget(hint,row++,0,1,2);
    }
    if (FilterCatalog::supportsRegions(definition->id)) {
        auto *controls = new QWidget(this);
        auto *bar = new QHBoxLayout(controls);
        bar->setContentsMargins(0, 0, 0, 0);
        bar->setSpacing(4);
        auto *title = new QLabel(tr("作用范围"), controls);
        regionsEnabled_ = new QCheckBox(controls);
        regionsEnabled_->setObjectName("filterRegionsEnabled");
        regionsEnabled_->setAccessibleName(tr("启用作用范围"));
        regionsEnabled_->setToolTip(regionsEnabled_->accessibleName());
        regionsEnabled_->setChecked(node->parameters.value("regionsEnabled", !activeFilterRegions(node->parameters).isEmpty()).toBool());
        title->setBuddy(regionsEnabled_);
        bar->addWidget(title);
        bar->addWidget(regionsEnabled_);
        bar->addStretch();
        regionShape_ = new QComboBox(controls);
        regionShape_->setObjectName("filterRegionShape");
        regionShape_->setAccessibleName(tr("图形"));
        regionShape_->addItems(regionShapeLabels());
        bar->addWidget(regionShape_);
        auto *add = new QPushButton("+", controls);
        auto *remove = new QPushButton("−", controls);
        add->setObjectName("filterRegionAdd");
        remove->setObjectName("filterRegionRemove");
        add->setFixedWidth(28);
        remove->setFixedWidth(28);
        add->setToolTip(tr("添加范围"));
        remove->setToolTip(tr("移除选中的范围"));
        add->setAccessibleName(add->toolTip());
        remove->setAccessibleName(remove->toolTip());
        bar->addWidget(add);
        bar->addWidget(remove);
        form_->addWidget(controls, row++, 0, 1, 2);
        regionTable_ = new QTableWidget(0, 1, this);
        regionTable_->setObjectName("filterRegions");
        regionTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        regionTable_->horizontalHeader()->hide();
        regionTable_->verticalHeader()->hide();
        regionTable_->setShowGrid(false);
        regionTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        regionTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        regionTable_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        regionTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
        regionTable_->setSelectionMode(QAbstractItemView::SingleSelection);
        form_->addWidget(regionTable_, row++, 0, 1, 2);
        regions_ = node->parameters.value("regions").toList();
        buildRegionRows();
        remove->setEnabled(regionTable_->currentRow() >= 0);
        connect(regionTable_, &QTableWidget::currentCellChanged, remove, [remove](int current) { remove->setEnabled(current >= 0); });
        connect(qApp, &QApplication::focusChanged, regionTable_, [table = regionTable_](QWidget *, QWidget *current) {
            if (!current || !table->isAncestorOf(current)) return;
            for (auto *widget = current; widget && widget != table; widget = widget->parentWidget()) {
                const auto row = widget->property("filterRegionRow");
                if (row.isValid()) { table->selectRow(row.toInt()); break; }
                if (widget->isWindow()) break;
            }
        });
        connect(regionsEnabled_, &QCheckBox::toggled, this, [this](bool enabled) { emit parameterChanged("regionsEnabled", enabled); });
        connect(add, &QPushButton::clicked, this, [this] {
            applyPreviewSelection(QRect(0, 0, qMax(1, inputSize_.width()), qMax(1, inputSize_.height())));
        });
        connect(remove, &QPushButton::clicked, this, [this] {
            const int index = regionTable_->currentRow();
            if (index < 0) return;
            regions_.removeAt(index);
            buildRegionRows();
            if (!regions_.isEmpty()) regionTable_->selectRow(qMin(index, int(regions_.size()) - 1));
            emit parameterChanged("regions", regions_);
        });
    }
    if (definition->id == "crop") {
        cropMode_ = true;
        const auto box = node->parameters.value("cropBox").toList();
        auto *clearBox = new QPushButton(box.isEmpty() ? tr("在原视频上框选裁切")
            : tr("清除框选 (%1, %2)–(%3, %4)").arg(box[0].toInt()).arg(box[1].toInt()).arg(box[2].toInt()).arg(box[3].toInt()), this);
        clearBox->setEnabled(!box.isEmpty());
        form_->addWidget(clearBox, row++, 0, 1, 2);
        connect(clearBox, &QPushButton::clicked, this, [this, clearBox] {
            emit parameterChanged("cropBox", QVariantList{});
            clearBox->setText(tr("在原视频上框选裁切"));
            clearBox->setEnabled(false);
        });
    }
    QTimer::singleShot(0,this,[this]{updateTextHeights();});
    if (definition->parameters.isEmpty() && !regionTable_)
        form_->addWidget(new QLabel(QStringLiteral("该节点没有可调参数。"), this), row++, 0, 1, 2);
    form_->setRowStretch(row, 1);
}

void ParameterEditor::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateTextHeights();
}

void ParameterEditor::updateTextHeights()
{
    form_->activate();
    for(int i=0;i<form_->count();++i)if(auto *label=qobject_cast<QLabel*>(form_->itemAt(i)->widget());label && label->wordWrap() && label->width()>0){
        label->setMinimumHeight(0);
        label->setMinimumHeight(label->heightForWidth(label->width()));
    }
}

void ParameterEditor::clear()
{
    shaderWidth_=shaderHeight_=nullptr;keepAspect_=nullptr;
    regionTable_ = nullptr;
    regionsEnabled_ = nullptr;
    regionShape_ = nullptr;
    regions_.clear();
    cropMode_ = false;
    for (int row = 0; row < form_->rowCount(); ++row) form_->setRowStretch(row, 0);
    while (auto *item = form_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
}

bool ParameterEditor::applyPreviewSelection(const QRect &box)
{
    if (cropMode_) {
        emit parameterChanged("cropBox", QVariantList{box.x(), box.y(), box.x() + box.width(), box.y() + box.height()});
        return true;
    }
    if (!regionTable_) return false;
    const int shape = regionShape_->currentIndex();
    const bool circle = shape == 2;
    appendPreviewRegion(QVariantMap{{"enabled", true}, {"shape", shape},
        {"x1", box.x() + (circle ? box.width() / 2 : 0)}, {"y1", box.y() + (circle ? box.height() / 2 : 0)},
        {"x2", box.x() + box.width()}, {"y2", box.y() + box.height()},
        {"radius", qMax(1, qMin(box.width(), box.height()) / 2)}, {"corner", 0}});
    return true;
}

bool ParameterEditor::applyPreviewCircle(QPoint center, int radius)
{
    if (!regionTable_ || radius <= 0) return false;
    appendPreviewRegion({{"enabled", true}, {"shape", 2}, {"x1", center.x()}, {"y1", center.y()},
                         {"x2", 0}, {"y2", 0}, {"radius", radius}, {"corner", 0}});
    return true;
}

void ParameterEditor::appendPreviewRegion(const QVariantMap &region)
{
    regions_.append(region);
    buildRegionRows();
    const int row = int(regions_.size()) - 1;
    regionTable_->selectRow(row);
    regionTable_->scrollToItem(regionTable_->item(row, 0));
    emit parameterChanged("regions", regions_);
    regionsEnabled_->setChecked(true);
}

void ParameterEditor::buildRegionRows()
{
    const QScopedValueRollback rebuilding(rebuildingRegionRows_, true);
    regionTable_->setRowCount(0);
    regionTable_->setRowCount(regions_.size());
    const auto shapes = regionShapeLabels();
    int height = 0;
    for (int row = 0; row < regions_.size(); ++row) {
        const auto region = regions_[row].toMap();
        const auto update = [this, row](const QVariantMap &item) {
            if (regions_[row].toMap() == item) return;
            regions_[row] = item;
            emit parameterChanged("regions", regions_);
        };
        auto *coordinates = new QWidget(regionTable_);
        coordinates->setProperty("filterRegionRow", row);
        auto *layout = new QGridLayout(coordinates);
        layout->setContentsMargins(2, 2, 3, 2);
        layout->setSpacing(4);
        layout->setColumnStretch(2, 1);
        const int shape = region.value("shape").toInt();
        layout->addWidget(new QLabel(shapes.value(shape), coordinates), 0, 0);
        const auto point = [&](const QString &name, const QString &x, const QString &y, int line) {
            const auto display = [x, y](const QVariantMap &item) {
                return QString("(%1,%2)").arg(item.value(x).toInt()).arg(item.value(y).toInt());
            };
            auto *field = new QLineEdit(display(region), coordinates);
            field->setObjectName("filterRegionPoint_" + x);
            field->setAccessibleName(name + " (X,Y)");
            field->setPlaceholderText("(X,Y)");
            field->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
            field->setMinimumWidth(56);
            auto *label = new QLabel(name, coordinates);
            label->setBuddy(field);
            layout->addWidget(label, line, 1);
            layout->addWidget(field, line, 2);
            connect(field, &QLineEdit::editingFinished, this, [this, row, field, x, y, display, update] {
                if (!regionTable_ || rebuildingRegionRows_) return;
                static const QRegularExpression pattern(QStringLiteral(R"(^\s*[(（]?\s*(\d{1,7})\s*[,，]\s*(\d{1,7})\s*[)）]?\s*$)"));
                const auto match = pattern.match(field->text());
                auto item = regions_[row].toMap();
                if (match.hasMatch()) {
                    const int px = match.captured(1).toInt(), py = match.captured(2).toInt();
                    if (px <= 1000000 && py <= 1000000) {
                        item.insert(x, px);
                        item.insert(y, py);
                        update(item);
                    }
                }
                field->setText(display(item));
            });
        };
        point(shape == 2 ? tr("圆心") : tr("左上"), "x1", "y1", 0);
        if (shape == 2) {
            auto *radius = new QLineEdit(QString::number(region.value("radius").toInt()), coordinates);
            radius->setObjectName("filterRegionRadius");
            radius->setAccessibleName(tr("半径"));
            radius->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            radius->setFixedWidth(52);
            auto *label = new QLabel(tr("半径"), coordinates);
            label->setBuddy(radius);
            layout->addWidget(label, 0, 3);
            layout->addWidget(radius, 0, 4);
            connect(radius, &QLineEdit::editingFinished, this, [this, row, radius, update] {
                if (!regionTable_ || rebuildingRegionRows_) return;
                auto item = regions_[row].toMap();
                bool ok = false;
                const int value = radius->text().toInt(&ok);
                if (ok && value > 0 && value <= 1000000) { item.insert("radius", value); update(item); }
                radius->setText(QString::number(item.value("radius").toInt()));
            });
        } else {
            point(tr("右下"), "x2", "y2", 1);
            if (shape == 1) {
                auto *corner = new QComboBox(coordinates);
                corner->setObjectName("filterRegionCorner");
                corner->setAccessibleName(tr("直角方向"));
                corner->addItems({tr("左上"), tr("右上"), tr("左下"), tr("右下"), tr("全部")});
                corner->setCurrentIndex(region.value("corner").toInt());
                connect(corner, &QComboBox::currentIndexChanged, this, [this, row, update](int value) {
                    auto item = regions_[row].toMap();
                    item.insert("corner", value);
                    update(item);
                });
                layout->addWidget(corner, 1, 3, 1, 2);
            }
        }
        coordinates->setEnabled(region.value("enabled", true).toBool());
        regionTable_->setItem(row, 0, new QTableWidgetItem);
        regionTable_->setCellWidget(row, 0, coordinates);
        const int rowHeight = coordinates->sizeHint().height();
        regionTable_->setRowHeight(row, rowHeight);
        height += rowHeight;
    }
    regionTable_->setFixedHeight(qMin(height, 192));
    regionTable_->setVisible(!regions_.isEmpty());
}

void ParameterEditor::setInputSize(QSize size)
{
    inputSize_=size;
    if(size.isEmpty() || !shaderWidth_ || !shaderHeight_ || !keepAspect_->isChecked())return;
    const bool width=dimensionAxis_!="height";auto *other=width?shaderHeight_:shaderWidth_;
    const int computed=std::clamp(int(std::lround(width?double(shaderWidth_->value())*size.height()/size.width():double(shaderHeight_->value())*size.width()/size.height())),other->minimum(),other->maximum());
    if(other->value()==computed)return;
    const QSignalBlocker blocker(other);other->setValue(computed);emit parameterChanged(width?"height":"width",computed);
}

}
