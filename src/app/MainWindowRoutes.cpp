#include "runtime/PortableLayout.h"
#include "app/MainWindow.h"
#include "app/RenderRoute.h"
#include "ui/CompareView.h"
#include "ui/ExportWindow.h"
#include "graph/PresetStore.h"
#include "graph/HlslPreview.h"
#include "graph/FilterCatalog.h"
#include "render/ShaderPackage.h"
#include "backend/FrameTimeline.h"
#include <QComboBox>
#include <QListWidget>
#include "ui/ParameterEditor.h"
#include <QCheckBox>
#include <QStackedWidget>
#include <QPushButton>
#include <QLineEdit>
#include <QDir>
#include <QFileInfo>
#include <QFileDialog>
#include <QSettings>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSignalBlocker>
#include <QFutureWatcher>
#include <QMessageBox>
#include <QtConcurrentRun>
#include <functional>
#include <algorithm>
namespace vsr {
void MainWindow::updateRouteChoices(){
    const QSignalBlocker blocker(routeChoice_);
    routeChoice_->clear();
    for (int i = 0; i < routes_.size(); ++i)
        routeChoice_->addItem(tr("路 %1 · %2").arg(i + 1).arg(routes_[i].visible ? tr("显示") : tr("隐藏")));
    for (int i = 0; i < int(differenceRoutes_.size()); ++i) {
        const auto &route = differenceRoutes_[i];
        const int index = routes_.size() + i;
        routeChoice_->addItem(tr("路 %1 · %2 · %3").arg(index + 1)
            .arg(compareView_->routeDisplayed(index) ? tr("显示") : tr("隐藏"), differenceModeName(route.modified)));
    }
    routeChoice_->setCurrentIndex(differenceSelection_ >= 0 ? routes_.size() + differenceSelection_ : routeIndex_);
    addRouteButton_->setEnabled(routes_.size() < 3);
    removeRouteButton_->setEnabled(routes_.size() > 1 || differenceSelection_ >= 0);
    const bool editable = differenceSelection_ < 0;
    parameterEditor_->setEnabled(editable);
    catalogList_->setEnabled(editable);
    pipelineList_->setEnabled(editable);
}
void MainWindow::createAdditionalRoute(){
    const int index = int(additionalRoutes_.size()) + 1;
    auto *pane = compareView_->insertProcessedPane(index, routes_[index].visible);
    additionalRoutes_.push_back(std::make_unique<RenderRoute>(api_, pane, this));
    connectPreviewContextMenu(pane);
    if(syncView_->isChecked())additionalRoutes_.back()->setView(sourcePane_->zoom(),sourcePane_->pan().x(),sourcePane_->pan().y());
    applyPreviewScaling();
}
void MainWindow::confirmRemoveRoute()
{
    if (differenceSelection_ >= 0) {
        removeDifferenceRoute(differenceSelection_);
        return;
    }
    if (routes_.size() < 2) return;
    QMessageBox confirmation(QMessageBox::Question, QStringLiteral("移除当前路"),
        QStringLiteral("移除路 %1 及其处理链？").arg(routeIndex_ + 1),
        QMessageBox::Yes | QMessageBox::No, this,
        Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint | Qt::WindowSystemMenuHint | Qt::WindowCloseButtonHint);
    confirmation.setDefaultButton(QMessageBox::No);
    if (confirmation.exec() == QMessageBox::Yes)
        removeRoute();
}

void MainWindow::setRouteVisibility(bool visible)
{
    if (differenceSelection_ >= 0) {
        auto &route = differenceRoutes_[differenceSelection_];
        if (route.visible == visible) return;
        if (visible && compareView_->visibleCount() >= 4) {
            setStatus(tr("最多同时显示四个画面。可用任意画面标题的下拉框切换到该路。"), true);
            return;
        }
        route.visible = visible;
        compareView_->setRouteVisible(routes_.size() + differenceSelection_, visible);
        updateRouteChoices();
        return;
    }
    auto &route = routes_[routeIndex_];
    if (route.visible == visible) return;
    if (visible && compareView_->visibleCount() >= 4) {
        setStatus(tr("最多同时显示四个画面。可用任意画面标题的下拉框切换到该路。"), true);
        return;
    }
    route.visible = visible;
    compareView_->setRouteVisible(routeIndex_, visible);
    if (routeIndex_ > 0) {
        additionalRoutes_[routeIndex_ - 1]->setVisible(compareView_->routeDisplayed(routeIndex_));
    } else if (visible && !vsScriptReady_ && !route.previewScript.isEmpty() && !sourcePath_->text().isEmpty()) {
        validateScript();
    }
    updateRouteChoices();
    checkpointProject();
}

void MainWindow::stepPreview(int direction, bool keyframe)
{
    if (!sourcePlayer_ || sourcePath_->text().isEmpty()) return;
    sourcePlayer_->pause();
    const bool stepped = keyframe ? sourcePlayer_->stepKeyframe(direction) : sourcePlayer_->stepFrame(direction);
    if (!stepped) return;
    playing_ = false;
    requestedVsFrame_ = -1;
    vsFramePending_ = false;
}
bool MainWindow::addRoute(){
    if(routes_.size()>=3)return false;
    routes_[routeIndex_].groups=currentTimeGroups();routes_[routeIndex_].preset=activePreset_;
    routes_.append(RouteState{});
    routes_.last().visible = compareView_->visibleCount() < 4;
    createAdditionalRoute();
    additionalRoutes_.back()->reset(sourcePath_->text().isEmpty()?QStringLiteral("等待视频"):QStringLiteral("源已打开\n点击“渲染预览”生成右侧画面"));
    selectRoute(routes_.size()-1);return true;
}
void MainWindow::selectRoute(int index){
    if (index < 0 || index >= routes_.size() + int(differenceRoutes_.size())) return;
    if (index >= routes_.size()) {
        differenceSelection_ = index - routes_.size();
        updateRouteChoices();
        return;
    }
    differenceSelection_ = -1;
    routes_[routeIndex_].groups=currentTimeGroups();routes_[routeIndex_].preset=activePreset_;
    routeIndex_=index;activePreset_=routes_[index].preset;replaceTimeGroups(routes_[index].groups);updateRouteChoices();
}
void MainWindow::removeRoute()
{
    if (routes_.size() < 2) return;
    const int removed = routeIndex_;
    removeDifferenceRoutes(removed);
    for (auto &route : differenceRoutes_) if (route.sourceRoute > removed) --route.sourceRoute;

    // CompareView notifies visibility listeners as soon as it reindexes the panes.
    const int removedPane = qMax(1, removed);
    additionalRoutes_.erase(additionalRoutes_.begin() + removedPane - 1);
    routes_.removeAt(removed);
    routeIndex_ = qMin(removed, int(routes_.size()) - 1);
    activePreset_ = routes_[routeIndex_].preset;
    compareView_->removeProcessedPane(removedPane);
    replaceTimeGroups(routes_[routeIndex_].groups);

    if (removed == 0) {
        compareView_->setRouteVisible(0, routes_.first().visible);
        pendingPreview_ = false;
        frameServer_->unloadScript();
        processedPlayer_->stop();
        vsScriptReady_ = vsFramePending_ = false;
        processedPane_->setSurfaceActive(false);
        processedPane_->setPlaceholderText(QStringLiteral("源已打开\n点击“渲染预览”生成右侧画面"));
        processedPane_->setBadge(QStringLiteral("VS · 待渲染"));
    }
}
void MainWindow::renderAdditionalRoute(int index){
    if(index<1 || index>=routes_.size() || sourcePath_->text().isEmpty())return;
    auto result=currentScript();const auto fallback=result.script;QString shader;QVariantMap parameters;auto groups=currentTimeGroups();
    bool compatible=activePreset_.isEmpty() && groups.size()==1 && groups.first().script.isEmpty();
    if(!activePreset_.isEmpty()){QFile file(activePreset_);FilterGraph graph;SourceFilter filter=SourceFilter::Ffms2;compatible=file.open(QIODevice::ReadOnly) && PresetStore::verifiedGraph(QString::fromUtf8(file.readAll()),&graph,&filter);if(compatible)groups={{QStringLiteral("全片"),0,graph}};}
    if(compatible){const auto plan=hlslPreviewPlan(groups.first().graph);if(!plan.shaderPath.isEmpty() && !sourcePlayer_->snapshot().isHdrSource){const auto package=ShaderPackage::enhance(ShaderPackage::maskRegions(ShaderPackage::prepare(plan.shaderPath),plan.regions),plan.enhancements);if(!package.packagePath.isEmpty()){shader=package.packagePath;parameters=plan.parameters;groups.first().graph=plan.graph;result=VpyScriptBuilder::buildGroups(sourcePath_->text(),static_cast<SourceFilter>(sourceFilter_->currentData().toInt()),groups);}}}
    if(!result.errors.isEmpty()){setStatus(result.errors.join('\n'),true);return;}
    const auto directory=QStandardPaths::writableLocation(QStandardPaths::CacheLocation);QDir().mkpath(directory);
    const auto path=QDir(directory).filePath(QString("preview-route-%1.vpy").arg(index+1));QSaveFile file(path);if(!file.open(QIODevice::WriteOnly) || file.write(result.script.toUtf8())<0 || !file.commit()){setStatus(QStringLiteral("该路脚本写入失败。"),true);return;}
    routes_[index].previewScript=currentScript().script;
    additionalRoutes_[index-1]->setVisible(compareView_->routeDisplayed(index));
    additionalRoutes_[index-1]->load(result.script,path,shader,parameters,fallback);
}

QString MainWindow::differenceModeName(bool modified) const
{
    return modified ? tr("差异模式 1/2*") : tr("差异模式 1*/2");
}

void MainWindow::updateDisplayedRoutes()
{
    for (int i = 0; i < int(additionalRoutes_.size()); ++i)
        additionalRoutes_[i]->setVisible(compareView_->routeDisplayed(i + 1));
    for (int i = 0; i < int(differenceRoutes_.size()); ++i)
        differenceRoutes_[i].preview->setVisible(compareView_->routeDisplayed(routes_.size() + i));
}

void MainWindow::syncPreviewView(PreviewPane *from, float zoom, float x, float y)
{
    if (!syncView_->isChecked()) return;
    if (from != sourcePane_) {
        sourcePane_->adoptView(zoom, x, y);
        sourcePlayer_->setView(zoom, x, y);
    }
    if (from != processedPane_) {
        processedPane_->adoptView(zoom, x, y);
        processedPlayer_->setView(zoom, x, y);
    }
    for (auto &route : additionalRoutes_) if (route->pane() != from) route->setView(zoom, x, y);
    for (auto &route : differenceRoutes_) if (route.preview->pane() != from) route.preview->setView(zoom, x, y);
}

void MainWindow::createDifferenceRoutes(int index)
{
    const auto groups = index == routeIndex_ ? currentTimeGroups() : routes_[index].groups;
    const auto preset = index == routeIndex_ ? activePreset_ : routes_[index].preset;
    if (!preset.isEmpty()) {
        setStatus(tr("请使用可检查的滤镜链创建差异路。外部 VPY 的画幅和时间对齐无法确认。"), true);
        return;
    }
    const QStringList misaligned{"crop", "transpose", "resize", "descale", "anime4k", "ncnn_still",
        "trim", "assume_fps", "bwdif", "vivtc", "qtgmc", "znedi3", "eedi3", "sangnom", "rife", "mvtools"};
    for (const auto &group : groups) {
        for (const auto &node : group.graph.nodes()) {
            if (node.enabled && misaligned.contains(node.definitionId)) {
                setStatus(tr("差异模式要求原视频与处理路的尺寸、构图和时间对齐。"), true);
                return;
            }
        }
        if (!group.script.isEmpty()) {
            setStatus(tr("该时间组的脚本无法确认画面和时间对齐。"), true);
            return;
        }
    }
    const auto result = VpyScriptBuilder::buildGroups(sourcePath_->text(),
        static_cast<SourceFilter>(sourceFilter_->currentData().toInt()), groups);
    if (!result.errors.isEmpty()) {
        setStatus(result.errors.join('\n'), true);
        return;
    }
    const bool showPair = compareView_->visibleCount() <= 2;
    for (bool modified : {false, true}) {
        const auto existing = std::find_if(differenceRoutes_.begin(), differenceRoutes_.end(),
            [index, modified](const auto &route) { return route.sourceRoute == index && route.modified == modified; });
        if (existing != differenceRoutes_.end()) {
            existing->script = result.script;
            loadDifferenceRoute(int(existing - differenceRoutes_.begin()));
        } else {
            const int route = routes_.size() + int(differenceRoutes_.size());
            auto *pane = compareView_->insertProcessedPane(route, showPair, differenceModeName(modified));
            auto preview = std::make_unique<RenderRoute>(api_, pane, this);
            connectPreviewContextMenu(pane);
            differenceRoutes_.push_back({index, modified, showPair, Qt::white, result.script, std::move(preview)});
            loadDifferenceRoute(int(differenceRoutes_.size()) - 1);
        }
    }
    applyPreviewScaling();
    updateRouteChoices();
    setStatus(tr("差异路将在同一播放位置显示原片像素和处理后像素。"));
}

void MainWindow::loadDifferenceRoute(int index)
{
    auto &route = differenceRoutes_[index];
    const auto script = route.script + QStringLiteral(R"PY(
def _vsr_rgb_for_diff(c):
    if c.format.color_family != vs.YUV:
        return core.resize.Point(c, format=vs.RGBS)
    props = c.get_frame(0).props
    matrix = props.get('_Matrix', 2)
    if matrix == 2:
        matrix = 9 if props.get('_Primaries', 2) == 9 else 1
    return core.resize.Bicubic(c, format=vs.RGBS, matrix_in=matrix)

if (src.width, src.height, src.num_frames, src.fps) != (clip.width, clip.height, clip.num_frames, clip.fps):
    raise ValueError('Aligned source and processed frames are required')
_before = _vsr_rgb_for_diff(src)
_after = _vsr_rgb_for_diff(clip)
_pairs = [core.std.ShufflePlanes(c, p, vs.GRAY) for p in range(3) for c in (_before, _after)]
_changes = core.std.Expr(_pairs, 'x y - abs z a - abs + b c - abs + 0 > 1 0 ?')
_side = %1
_background = core.std.BlankClip(_side, color=[%2, %3, %4])
core.std.MaskedMerge(_background, _side, _changes).set_output(0)
)PY").arg(route.modified ? "_after" : "_before",
        QString::number(route.background.redF()), QString::number(route.background.greenF()), QString::number(route.background.blueF()));
    const auto directory = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(directory);
    auto *preview = route.preview.get();
    preview->setVisible(compareView_->routeDisplayed(routes_.size() + index));
    preview->load(script, QDir(directory).filePath(QString("difference-%1.vpy").arg(index)), {}, {}, {});
    if (syncView_->isChecked()) preview->setView(sourcePane_->zoom(), sourcePane_->pan().x(), sourcePane_->pan().y());
}

void MainWindow::removeDifferenceRoutes(int sourceRoute)
{
    if (differenceRoutes_.empty()) return;
    differenceSelection_ = -1;
    for (int i = int(differenceRoutes_.size()) - 1; i >= 0; --i) {
        if (sourceRoute >= 0 && differenceRoutes_[i].sourceRoute != sourceRoute) continue;
        removeDifferenceRoute(i);
    }
    updateRouteChoices();
}
void MainWindow::removeDifferenceRoute(int index)
{
    if (index < 0 || index >= int(differenceRoutes_.size())) return;
    if (differenceSelection_ == index) differenceSelection_ = -1;
    else if (differenceSelection_ > index) --differenceSelection_;
    differenceRoutes_.erase(differenceRoutes_.begin() + index);
    compareView_->removeProcessedPane(routes_.size() + index);
    updateRouteChoices();
}
void MainWindow::scanWorkingFolder(const QString &input){
    const auto folder=input.isEmpty()?QFileDialog::getExistingDirectory(this,QStringLiteral("打开工作文件夹")):input;if(folder.isEmpty())return;
    const auto scan=++folderScanGeneration_;const int depth=std::clamp(vsr::rendererSettings().value("source/scanDepth",3).toInt(),0,16);auto *watcher=new QFutureWatcher<QStringList>(this);setStatus(QStringLiteral("正在扫描工作文件夹…"));
    connect(watcher,&QFutureWatcher<QStringList>::finished,this,[this,watcher,scan]{const auto files=watcher->result();watcher->deleteLater();if(scan!=folderScanGeneration_)return;const QSignalBlocker blocker(sourceChoice_);sourceChoice_->clear();for(const auto &file:files)sourceChoice_->addItem(QFileInfo(file).fileName(),file);if(!files.isEmpty())loadSource(files.first());else setStatus(QStringLiteral("工作文件夹中未找到视频。"));});
    watcher->setFuture(QtConcurrent::run([folder,depth]{QStringList files;const QStringList suffixes{"mkv","mp4","mov","avi","webm","ts","m2ts","wmv","flv","m4v","mpg","mpeg","vob"};std::function<void(const QString&,int)> scan=[&](const QString &path,int level){for(const auto &entry:QDir(path).entryInfoList(QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks,QDir::DirsFirst|QDir::Name)){if(entry.isDir()){if(level<depth)scan(entry.absoluteFilePath(),level+1);}else if(suffixes.contains(entry.suffix().toLower()))files<<entry.absoluteFilePath();}};scan(folder,0);return files;}));
}
}
