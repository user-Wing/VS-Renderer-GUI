#include "runtime/PortableLayout.h"
#include "ui/ShortcutTable.h"
#include "app/MainWindow.h"
#include "ui/BitstreamAnalysis.h"
#include "ui/AgentPage.h"
#include "ui/CommunityPage.h"
#include "agent/AgentSession.h"
#include "agent/AgentMcp.h"
#include "agent/AgentInstructions.h"
#include "agent/AgentTaskQueue.h"
#include "agent/AgentModelCapabilities.h"
#include "app/ProjectProtection.inc"
#include "app/RenderRoute.h"
#include "ui/PageTheme.h"
#include "ui/NavigationIcons.h"
#include "ui/WrappedFileCombo.h"
#include "app/Style.h"
#include "player/PlayerLanguage.h"
#include "ui/About.h"
#include "update/ComponentDownloads.h"

#include "backend/FrameTimeline.h"
#include "ui/ExportWindow.h"
#include "ui/AnalysisPage.h"
#include "bluray/BlurayWidget.h"
#include <QProcess>
#include "graph/PresetStore.h"
#include "graph/HlslPreview.h"
#include "render/ShaderPackage.h"
#include <QStackedWidget>
#include <QToolButton>
#include <QStyle>
#include <QButtonGroup>
#include <QProgressBar>
#include <QSettings>
#include <QNetworkAccessManager>
#include "update/PortableUpdater.h"
#include <QCloseEvent>
#include <QMessageBox>
#include "backend/ThreeFpPlayer.h"
#include "backend/VapourSynthFrameServer.h"
#include "graph/FilterCatalog.h"
#include "graph/VpyScriptBuilder.h"
#include "ui/CollapsibleSection.h"
#include "ui/CompareView.h"
#include "ui/ParameterEditor.h"
#include "ui/PresetCommunityDialog.h"
#include "ui/PreviewPane.h"

#include <QAction>
#include <QAbstractItemModel>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>
#include <QPainter>
#include <QStyleOptionToolButton>

#include <algorithm>
#include <utility>

namespace vsr {
namespace {

constexpr int communityIndex = 5;
constexpr int codecScopeIndex = 6;
const QStringList rendererThemeKeys{"VSR-Main", "VSR-Compare", "VSR-Settings", "VSR-BDRemux", "VSR-Agent", "VSR-Community"};

class NavigationButton final : public QToolButton {
public:
    explicit NavigationButton(QWidget *parent):QToolButton(parent){setFixedHeight(40);setIconSize(QSize(22,22));setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);}
protected:
    void paintEvent(QPaintEvent *event) override {
        if (toolButtonStyle() == Qt::ToolButtonIconOnly) { QToolButton::paintEvent(event); return; }
        QStyleOptionToolButton option; initStyleOption(&option);
        option.text.clear(); option.icon = QIcon();
        QPainter painter(this);
        style()->drawComplexControl(QStyle::CC_ToolButton, &option, &painter, this);
        icon().paint(&painter, QRect(9, (height() - 22) / 2, 22, 22));
        painter.setPen(palette().color(QPalette::ButtonText));
        painter.drawText(QRect(38, 0, width() - 48, height()), Qt::AlignLeft | Qt::AlignVCenter, text());
    }
};

QString formatTime(std::int64_t value100ns)
{
    const auto totalMs = std::max<std::int64_t>(0, value100ns / 10000);
    const auto hours = totalMs / 3600000;
    const auto minutes = (totalMs / 60000) % 60;
    const auto seconds = (totalMs / 1000) % 60;
    const auto millis = totalMs % 1000;
    return QStringLiteral("%1:%2:%3.%4")
        .arg(hours, 2, 10, QLatin1Char('0')).arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(seconds, 2, 10, QLatin1Char('0')).arg(millis, 3, 10, QLatin1Char('0'));
}

QPushButton *compactButton(const QString &text, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    button->setFixedHeight(30);
    return button;
}

}

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    language_=std::make_unique<PlayerLanguage>(vsr::rendererSettings().value("appearance/language","zh_CN").toString());
    setWindowTitle(QStringLiteral("VS Renderer — VapourSynth 实时滤镜工作台"));
    setAcceptDrops(true);
    resize(1800, 900);
    setMinimumSize(1120, 700);
    auto *root = new QWidget(this);
    auto *rootLayout = new QVBoxLayout(root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    auto *content = content_ = new QSplitter(Qt::Horizontal, root);
    content->setHandleWidth(1);
    content->addWidget(featureOne_ = buildSidebar());
    content->addWidget(featureTwo_ = buildParameterPanel());
    content->addWidget(buildWorkspace());
    content->setSizes({280, 320, 1156});
    content->setStretchFactor(0, 0);
    content->setStretchFactor(1, 0);
    content->setStretchFactor(2, 1);
    rootLayout->addWidget(content, 1);
    auto *routeRow=new QGridLayout;
    routeRow->setContentsMargins(8, 0, 8, 0);
    routeRow->setHorizontalSpacing(6);
    routeRow->setVerticalSpacing(4);
    routeChoice_=new QComboBox(root);routeChoice_->setObjectName("rendererRouteChoice");routeRow->addWidget(routeChoice_,0,0,1,4);
    addRouteButton_=new QPushButton(QStringLiteral("加路"),root);addRouteButton_->setObjectName("rendererAddRoute");removeRouteButton_=new QPushButton(QStringLiteral("减路"),root);routeRow->addWidget(addRouteButton_,1,0);routeRow->addWidget(removeRouteButton_,1,1);
    auto *showRoute=new QPushButton(QStringLiteral("显示"),root),*hideRoute=new QPushButton(QStringLiteral("隐藏"),root);showRoute->setObjectName("rendererShowRoute");hideRoute->setObjectName("rendererHideRoute");routeRow->addWidget(showRoute,1,2);routeRow->addWidget(hideRoute,1,3);qobject_cast<QVBoxLayout*>(featureOne_->layout())->addLayout(routeRow);
    connect(addRouteButton_,&QPushButton::clicked,this,[this]{addRoute();});connect(removeRouteButton_,&QPushButton::clicked,this,&MainWindow::confirmRemoveRoute);connect(routeChoice_,&QComboBox::currentIndexChanged,this,&MainWindow::selectRoute);
    connect(showRoute,&QPushButton::clicked,this,[this]{setRouteVisibility(true);});
    connect(hideRoute,&QPushButton::clicked,this,[this]{setRouteVisibility(false);});updateRouteChoices();


    auto *shell = new QWidget(this);
    auto *shellLayout = new QHBoxLayout(shell);
    shellLayout->setContentsMargins(0, 0, 0, 0);
    shellLayout->setSpacing(0);
    navigation_ = new QWidget(shell);
    navigation_->setObjectName(QStringLiteral("pageNavigation"));
    navigation_->setFixedWidth(44);
    auto *navigationLayout = new QVBoxLayout(navigation_);
    navigationLayout->setContentsMargins(2, 4, 2, 4);
    auto *navigationToggle = new QAction(navigationIcon(NavigationGlyph::Menu), QStringLiteral("页面导航"), navigation_);
    navigationToggle->setObjectName(QStringLiteral("navigationToggle"));
    navigationToggle->setToolTip(QStringLiteral("展开 / 收起页面导航"));
    auto *toggleButton = new NavigationButton(navigation_);
    toggleButton->setObjectName(QStringLiteral("navigationToggleButton"));
    toggleButton->setDefaultAction(navigationToggle);
    toggleButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    navigationLayout->addWidget(toggleButton);
    connect(navigationToggle, &QAction::triggered, this, [this, toggleButton] {
        const bool expand = navigation_->width() == 44;
        const auto style = expand ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly;
        navigation_->setFixedWidth(expand ? 180 : 44);
        toggleButton->setToolButtonStyle(style);
        for (auto *button : navigationButtons_) button->setToolButtonStyle(style);
    });
    for (int i = 0; i < 2; ++i) {
        auto *button = new NavigationButton(navigation_);
        button->setText(i == 0 ? QStringLiteral("VS 实时渲染") : QStringLiteral("图像分析比对"));
        button->setToolTip(button->text());
        button->setIcon(navigationIcon(i==0?NavigationGlyph::Render:NavigationGlyph::Compare));
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setCheckable(true);
        button->setChecked(i == 0);
        navigationButtons_.append(button);
        navigationLayout->addWidget(button);
        connect(button, &QToolButton::clicked, this, [this, i] { selectPage(i); });
    }
    navigationLayout->addStretch();
    auto *settings = new NavigationButton(navigation_);
    settings->setObjectName(QStringLiteral("applicationSettings"));
    settings->setText(QStringLiteral("设置"));
    settings->setToolTip(settings->text());
    settings->setIcon(navigationIcon(NavigationGlyph::Settings));
    settings->setToolButtonStyle(Qt::ToolButtonIconOnly);
    settings->setCheckable(true);
    navigationButtons_.append(settings);
    navigationLayout->addWidget(settings);
    connect(settings, &QToolButton::clicked, this, &MainWindow::showSettings);
    pages_ = new QStackedWidget(shell);
    pages_->addWidget(root);
    pages_->addWidget(new QWidget(pages_)); // Reserve the lazily initialized analysis page.
    pages_->addWidget(buildSettingsPage());
    auto *bluray = new BlurayWidget(pages_);
    pages_->addWidget(bluray);
    auto *bdButton = new NavigationButton(navigation_);
    bdButton->setText(QStringLiteral("BD 一键 Remux"));
    bdButton->setToolTip(bdButton->text());
    bdButton->setIcon(navigationIcon(NavigationGlyph::Disc));
    bdButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    bdButton->setCheckable(true);
    navigationButtons_.append(bdButton);
    navigationLayout->insertWidget(3, bdButton);
    connect(bdButton, &QToolButton::clicked, this, [this] { selectPage(3); });
    initializeAgent();
    auto *agentButton = new NavigationButton(navigation_);
    agentButton->setObjectName("rendererAgentNavigation");
    agentButton->setText(QStringLiteral("Agent 智能体"));
    agentButton->setToolTip(agentButton->text());
    agentButton->setIcon(navigationIcon(NavigationGlyph::Agent));
    agentButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    agentButton->setCheckable(true);
    navigationButtons_.append(agentButton);
    navigationLayout->insertWidget(4, agentButton);
    connect(agentButton, &QToolButton::clicked, this, [this] { selectPage(4); });
    communityPage_ = new CommunityPage([this](const QString &path, bool group) { loadPreset(path, group); }, pages_);
    pages_->addWidget(communityPage_);
    auto *community = new NavigationButton(navigation_);
    community->setObjectName("rendererCommunityNavigation");
    community->setText(QStringLiteral("论坛社区"));
    community->setToolTip(community->text());
    community->setIcon(navigationIcon(NavigationGlyph::Community));
    community->setToolButtonStyle(Qt::ToolButtonIconOnly);
    community->setCheckable(true);
    navigationButtons_.append(community);
    navigationLayout->insertWidget(5, community);
    connect(community, &QToolButton::clicked, this, [this] { selectPage(communityIndex); });
    bitstreamAnalysis_ = std::make_unique<BitstreamAnalysis>(api_, pages_);
    pages_->addWidget(bitstreamAnalysis_.get());
    auto *codecScope = new NavigationButton(navigation_);
    codecScope->setObjectName("rendererBitstreamNavigation");
    codecScope->setText(tr("码流分析"));
    codecScope->setToolTip(tr("CodecScope 码流分析"));
    codecScope->setAccessibleName(codecScope->text());
    codecScope->setIcon(navigationIcon(NavigationGlyph::Bitstream));
    codecScope->setToolButtonStyle(Qt::ToolButtonIconOnly);
    codecScope->setCheckable(true);
    navigationButtons_.append(codecScope);
    navigationLayout->insertWidget(3, codecScope);
    connect(codecScope, &QToolButton::clicked, this, [this] { selectPage(codecScopeIndex); });
    connect(bluray, &BlurayWidget::playRequested, this, [this](const QVector<BlurayTitle> &titles, int index) {
        QString error;
        const auto playlist = BlurayCatalog::prepare(titles.at(index), &error);
        if (playlist.isEmpty()) { setStatus(error, true); return; }
        if (!QProcess::startDetached(QDir(QCoreApplication::applicationDirPath()).filePath("vs-player.exe"), {playlist}))
            setStatus(QStringLiteral("无法启动 VS Player"), true);
    });
    shellLayout->addWidget(navigation_);
    shellLayout->addWidget(pages_, 1);
    auto *windowBody = new QWidget(this);
    auto *windowLayout = new QVBoxLayout(windowBody);
    windowLayout->setContentsMargins(0, 0, 0, 0);
    windowLayout->setSpacing(0);
    auto *commandArea = new QWidget(windowBody);
    commandArea->setObjectName("rendererCommandArea");
    commandArea->setFixedHeight(44);
    auto *commandLayout = new QVBoxLayout(commandArea);
    commandLayout->setContentsMargins(0, 0, 0, 0);
    commandLayout->addWidget(buildToolbar());
    windowLayout->addWidget(commandArea);
    windowLayout->addWidget(shell, 1);
    setCentralWidget(windowBody);

    statusBar()->setFixedHeight(24);
    taskStatus_ = new QLabel(this);
    taskStatusTimer_=new QTimer(this);taskStatusTimer_->setSingleShot(true);taskStatusTimer_->setInterval(3000);connect(taskStatusTimer_,&QTimer::timeout,taskStatus_,&QWidget::hide);
    frameStatus_ = new QLabel(QStringLiteral("帧 --  |  VS --  |  3FP --"), this);
    statusBar()->addWidget(taskStatus_, 1);
    statusBar()->addPermanentWidget(frameStatus_);

    sourcePlayer_ = std::make_unique<ThreeFpPlayer>(api_, sourcePane_->surface(), this);
    decodeMode_ = vsr::rendererSettings().value("preview/decodeMode", 2).toUInt() == 1 ? 1 : 2;
    sourcePlayer_->setDecodeMode(decodeMode_);
    processedPlayer_ = std::make_unique<ThreeFpPlayer>(api_, processedPane_->surface(), this);
    sourcePlayer_->setScalingAlgorithms(static_cast<ThreeFpScalingAlgorithm>(7),static_cast<ThreeFpScalingAlgorithm>(7));
    processedPlayer_->setScalingAlgorithms(static_cast<ThreeFpScalingAlgorithm>(7),static_cast<ThreeFpScalingAlgorithm>(7));
    frameServer_ = std::make_unique<VapourSynthFrameServer>(this,false);

    processedPlayer_->setMuted(true);

    runtimeStatus_->setText(QStringLiteral("就绪"));
    runtimeStatus_->setToolTip(QStringLiteral("3FP: %1\nVSScript: %2")
        .arg(api_.libraryPath(), frameServer_->libraryPath()));
    setStatus(QStringLiteral("就绪；打开源并点击“渲染预览”。"));

    connectPlayback();
    populateCatalog();

    connect(frameServer_.get(), &VapourSynthFrameServer::scriptLoaded, this,
            [this](const VapourSynthClipInfo &processed, const VapourSynthClipInfo &source) {
        if(!hlslPreviewPackage_.isEmpty()){
            const auto size=hlslOutputSize(hlslPreviewParameters_,QSize(processed.width,processed.height));
            if(size.isEmpty() || !hlslAspectCompatible(hlslPreviewParameters_,QSize(processed.width,processed.height),size) || !processedPlayer_->setCustomShader(hlslPreviewPackage_,size.width(),size.height())){
                hlslPreviewRetryGlSl_=true;hlslPreviewFallback_=QStringLiteral("HLSL 输出不兼容，已回退原 GLSL。");renderPrimaryRoute();return;
            }
        }
        vsScriptReady_ = true;
        sourceTotalFrames_ = source.totalFrames;
        sourceFpsNumerator_ = source.fpsNumerator;
        sourceFpsDenominator_ = source.fpsDenominator;
        updateTimeGroupBounds();
        vsTotalFrames_ = processed.totalFrames;
        vsFpsNumerator_ = processed.fpsNumerator;
        vsFpsDenominator_ = processed.fpsDenominator;
        processedPane_->setVideoSize(QSize(processed.width, processed.height));
        requestedVsFrame_ = -1;
        lastVsFrame_ = -1;
        vsFramePending_ = false;
        processedPane_->setBadge((hlslPreviewPackage_.isEmpty()?QStringLiteral("VS"):QStringLiteral("VS + HLSL"))+QStringLiteral(" · %1 · 首帧渲染中").arg(processed.formatName));
        processedPane_->setSurfaceActive(true);
        processedPlayer_->redraw();
        setStatus(QStringLiteral("VPY 已载入：源 %1 帧，处理后 %2×%3 / %4 帧 / %5；正在定位当前帧。")
            .arg(source.totalFrames).arg(processed.width).arg(processed.height)
            .arg(processed.totalFrames).arg(processed.formatName)+(hlslPreviewFallback_.isEmpty()?QString():"\n"+hlslPreviewFallback_));
        const auto snap = sourcePlayer_->snapshot();
        requestProcessedFrame(static_cast<int>(frameAtPosition100ns(
            snap.position100ns, vsTotalFrames_, vsFpsNumerator_, vsFpsDenominator_)));
    });
    connect(frameServer_.get(), &VapourSynthFrameServer::frameReady, this,
            [this](const VapourSynthFrame &frame) {
        vsFramePending_ = false;
        if (timelineSeekPending_ || requestedVsFrame_ < 0 || frame.frameIndex != requestedVsFrame_)
            return;
        if(!hlslPreviewPackage_.isEmpty() && (frame.colorTransfer==16 || frame.colorTransfer==18 || frame.colorMatrix==9 || frame.colorMatrix==10 || (frame.colorPrimaries!=1 && frame.colorPrimaries!=2))){
            hlslPreviewRetryGlSl_=true;hlslPreviewFallback_=QStringLiteral("当前色彩设置不兼容 HLSL 预览，已回退 GLSL。");renderPrimaryRoute();return;
        }
        bool recoveredDevice = false;
        bool submitted = processedPlayer_->submitFrame(frame);
        if (!submitted && processedPlayer_->lastError().contains(QStringLiteral("DeviceFailure"))) {
            processedPane_->setSurfaceActive(true);
            if (processedPlayer_->resetVideoOutput()) {
                processedPlayer_->setMuted(true);
                submitted = processedPlayer_->submitFrame(frame);
                recoveredDevice = submitted;
            }
        }
        if(!submitted && !hlslPreviewPackage_.isEmpty()){
            hlslPreviewRetryGlSl_=true;hlslPreviewFallback_=QStringLiteral("HLSL 执行失败，已回退 GLSL：%1").arg(processedPlayer_->lastError());renderPrimaryRoute();return;
        }
        if (submitted) {
            lastVsFrame_ = static_cast<int>(frame.frameIndex);
            processedPane_->setSurfaceActive(true);
            processedPane_->setBadge((hlslPreviewPackage_.isEmpty()?QStringLiteral("VS"):QStringLiteral("VS + HLSL"))+QStringLiteral(" · 实时 · 帧 %1").arg(frame.frameIndex));
            if (recoveredDevice)
                setStatus(QStringLiteral("右侧渲染设备已重建，处理链继续实时预览。"));
            const auto source = sourcePlayer_->snapshot();
            const int latest = static_cast<int>(frameAtPosition100ns(
                source.position100ns, vsTotalFrames_, vsFpsNumerator_, vsFpsDenominator_));
            if (!timelineSeekPending_ && latest >= 0 && latest != lastVsFrame_)
                requestProcessedFrame(latest);
        } else {
            processedPane_->setPlaceholderText(processedPlayer_->lastError());
            processedPane_->setSurfaceActive(false);
        }
    });
    connect(frameServer_.get(), &VapourSynthFrameServer::errorOccurred, this,
            [this](const QString &message) {
        vsScriptReady_ = false;
        vsFramePending_ = false;
        processedPane_->setPlaceholderText(message);
        processedPane_->setSurfaceActive(false);
        processedPane_->setBadge(QStringLiteral("VS · 错误"));
        setStatus(message, true);
    });
    qApp->installEventFilter(this);

    stateTimer_ = new QTimer(this);
    stateTimer_->setInterval(33);
    connect(stateTimer_, &QTimer::timeout, this, &MainWindow::updatePlaybackState);
    stateTimer_->start();
    initializeProjectProtection();
    connect(frameServer_.get(), &VapourSynthFrameServer::initialized, this, [this](bool ok) {
        if (!pendingPreview_) return;
        pendingPreview_ = false;
        if (ok) renderPrimaryRoute();
        else setStatus(frameServer_->errorString(), true);
    });
    language_->updateWidgets(this);
    selectPage(pages_->currentIndex());
}

MainWindow::~MainWindow()
{
    if (agentPage_) agentPage_->shutdown();
    for(auto *queue:findChildren<AgentTaskQueue*>())queue->cancelAll();
    delete agentModels_;
    for(auto *queue:findChildren<AgentTaskQueue*>())delete queue;
    delete agentMcp_; delete agentInstructions_;
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (!pages_ || !isActiveWindow() || QApplication::activeModalWidget() ||
        QApplication::activePopupWidget() || isShortcutEditor(QApplication::focusWidget()) ||
        isShortcutEditor(qobject_cast<QWidget *>(watched)) ||
        (event->type() != QEvent::ShortcutOverride && event->type() != QEvent::KeyPress))
        return QMainWindow::eventFilter(watched, event);
    auto *key = static_cast<QKeyEvent *>(event);
    const bool execute = event->type() == QEvent::KeyPress;
    if (pages_->currentIndex() == 0 && handleRendererShortcut(key, execute)) {
        key->accept();
        return true;
    }
    if (pages_->currentIndex() == 1 && key->key() == Qt::Key_Space && key->modifiers() == Qt::NoModifier) {
        if (execute && !key->isAutoRepeat()) togglePlayback();
        key->accept();
        return true;
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasUrls() && !event->mimeData()->urls().isEmpty() &&
        event->mimeData()->urls().first().isLocalFile())
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    if (!event->mimeData()->hasUrls() || event->mimeData()->urls().isEmpty())
        return;
    if (pages_->currentIndex() == 1) {
        QStringList paths;
        for (const auto &url : event->mimeData()->urls()) if (url.isLocalFile()) paths.append(url.toLocalFile());
        analysisPage_->openFiles(paths);
        event->acceptProposedAction();
        return;
    }
    const QString path = event->mimeData()->urls().first().toLocalFile();
    if(QFileInfo(path).isDir()){scanWorkingFolder(path);event->acceptProposedAction();return;}
    if (!path.isEmpty() && QFileInfo(path).isFile() && loadSource(path))
        event->acceptProposedAction();
}

void MainWindow::selectPage(int index)
{
    if (index == 2) {
        if (auto *remember = pages_->widget(index)->findChild<QCheckBox *>("rendererForumRememberLogin")) {
            const QSignalBlocker guard(remember);
            remember->setChecked(vsr::rendererSettings().value("community/rememberLogin", false).toBool());
        }
    }
    QTimer::singleShot(0,this,[this,index]{if(index>=0 && index<rendererThemeKeys.size())applyPageTheme(pages_->widget(index),vsr::configFile("themes.ini"),rendererThemeKeys.value(index));});
    if (index == 1 && !analysisPage_) {
        analysisPage_ = std::make_unique<AnalysisPage>(api_);
        auto *placeholder = pages_->widget(1);
        pages_->removeWidget(placeholder);
        delete placeholder;
        pages_->insertWidget(1, analysisPage_.get());
    }
    if (index != pages_->currentIndex()) {
        if (index != 0 && sourcePlayer_ && sourcePlayer_->snapshot().state == ThreeFpState::Playing)
            sourcePlayer_->pause();
        if (index != 1 && analysisPage_) analysisPage_->pause();
        if (index != codecScopeIndex && bitstreamAnalysis_) bitstreamAnalysis_->pausePreview();
        pages_->setCurrentIndex(index);
    }
    for (int i = 0; i < navigationButtons_.size(); ++i) navigationButtons_[i]->setChecked(i == index);
    for (auto *action : vsActions_) action->setVisible(index == 0);
    frameStatus_->setVisible(index == 0);
    setStatus(index == 1 ? QStringLiteral("图像分析比对 · 最大9路 ") : navigationButtons_.at(index)->text());
}

void MainWindow::showSettings()
{
    selectPage(2);
}

QWidget *MainWindow::buildSettingsPage()
{
    auto *page = new QWidget(this);
    page->setObjectName("rendererSettingsPage");
    auto *layout = new QHBoxLayout(page);
    layout->setContentsMargins(12, 12, 12, 12);
    auto *categories = new QListWidget(page);
    categories->setObjectName("rendererSettingsCategories");
    categories->addItems({QStringLiteral("基本设置"), QStringLiteral("主题设置"), QStringLiteral("FFmpeg"),
                          QStringLiteral("论坛设置"), QStringLiteral("版本与组件")});
    categories->setFixedWidth(145);
    layout->addWidget(categories);
    auto *stack = new QStackedWidget(page);
    layout->addWidget(stack, 1);
    connect(categories, &QListWidget::currentRowChanged, stack, &QStackedWidget::setCurrentIndex);

    const auto addCategory = [stack] {
        auto *scroll = new QScrollArea(stack);
        scroll->setWidgetResizable(true);
        auto *content = new QWidget(scroll);
        scroll->setWidget(content);
        stack->addWidget(scroll);
        auto *form = new QFormLayout(content);
        form->setContentsMargins(18, 16, 18, 16);
        form->setVerticalSpacing(14);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        return form;
    };
    const auto hint = [page](QFormLayout *form, const QString &text) {
        auto *label = new QLabel(text, page);
        label->setWordWrap(true);
        form->addRow(label);
    };

    auto *basic = addCategory();
    auto *language = new QComboBox(page);
    language->setObjectName("rendererLanguage");
    language->addItem(QStringLiteral("中文"), "zh_CN");
    language->addItem("English", "en_US");
    language->setCurrentIndex(qMax(0, language->findData(vsr::rendererSettings().value("appearance/language", "zh_CN"))));
    basic->addRow(QStringLiteral("语言"), language);
    connect(language, &QComboBox::currentIndexChanged, this, [this, language] {
        const auto name = language->currentData().toString();
        vsr::rendererSettings().setValue("appearance/language", name);
        language_->setLanguage(name);
        language_->updateWidgets(this);
    });
    auto *source = new QComboBox(page);
    source->setObjectName("rendererSettingsSource");
    source->addItems({QStringLiteral("L-SMASH Works"), QStringLiteral("FFMS2"), QStringLiteral("3FP 原生（色彩保留）")});
    source->setItemData(2, QStringLiteral("保留解码像素、浮点与 HDR 元数据。首次打开会完整解码建立索引。"), Qt::ToolTipRole);
    source->setCurrentIndex(sourceFilter_->currentIndex());
    connect(sourceFilter_, &QComboBox::currentIndexChanged, source, &QComboBox::setCurrentIndex);
    basic->addRow(QStringLiteral("VapourSynth 源滤镜"), source);
    auto *scanDepth = new QSpinBox(page);
    scanDepth->setObjectName("rendererScanDepth");
    scanDepth->setRange(0, 16);
    scanDepth->setValue(vsr::rendererSettings().value("source/scanDepth", 3).toInt());
    basic->addRow(QStringLiteral("工作文件夹递归深度（0 仅当前目录）"), scanDepth);
    connect(scanDepth, &QSpinBox::valueChanged, page, [](int depth) { vsr::rendererSettings().setValue("source/scanDepth", depth); });
    auto *apply = new QPushButton(QStringLiteral("应用"), page);
    apply->setObjectName("rendererApplySettings");
    basic->addRow(apply);
    connect(apply, &QPushButton::clicked, this, [this, source] {
        sourceFilter_->setCurrentIndex(source->currentIndex());
        vsr::rendererSettings().setValue("sourceFilter", source->currentIndex());
        setStatus(QStringLiteral("设置已保存，重新生成并验证脚本后生效。"));
    });

    auto *appearance = addCategory();
    auto *theme = new QComboBox(page);
    theme->setObjectName("rendererTheme");
    theme->addItems({QStringLiteral("浅色"), QStringLiteral("深色")});
    theme->setCurrentIndex(vsr::rendererSettings().value("appearance/dark", false).toBool() ? 1 : 0);
    appearance->addRow(QStringLiteral("外观"), theme);
    connect(theme, &QComboBox::currentIndexChanged, page, [](int index) {
        vsr::rendererSettings().setValue("appearance/dark", index == 1);
        qApp->setStyleSheet(applicationStyleSheet(index == 1));
    });
    const auto skinPath = vsr::configFile("themes.ini");
    appearance->addRow(buildPageThemeEditor(page, skinPath, rendererThemeKeys + QStringList{"VSR-About"}, [this](bool ok) {
        setStatus(ok ? QStringLiteral("主题已保存。") : QStringLiteral("无法写入主题配置。"), !ok);
    }));

    auto *encoding = addCategory();
    auto *ffmpegRow = new QWidget(page);
    auto *ffmpegLayout = new QHBoxLayout(ffmpegRow);
    ffmpegLayout->setContentsMargins(0, 0, 0, 0);
    auto *ffmpeg = new QLineEdit(vsr::rendererSettings().value("export/ffmpegExecutable").toString(), ffmpegRow);
    ffmpeg->setObjectName("rendererFfmpegExecutable");
    ffmpeg->setPlaceholderText(QStringLiteral("留空自动查找"));
    ffmpegLayout->addWidget(ffmpeg, 1);
    auto *browse = new QPushButton(QStringLiteral("浏览"), ffmpegRow);
    ffmpegLayout->addWidget(browse);
    encoding->addRow(QStringLiteral("导出用 FFmpeg"), ffmpegRow);
    hint(encoding, QStringLiteral("仅应用于 VSR 导出。导出命令以有效的绝对路径开头时，使用该路径。"));
    auto *saveFfmpeg = new QPushButton(QStringLiteral("保存 FFmpeg 设置"), page);
    encoding->addRow(saveFfmpeg);
    connect(browse, &QPushButton::clicked, page, [page, ffmpeg] {
        const auto path = QFileDialog::getOpenFileName(page, QStringLiteral("选择 FFmpeg"), ffmpeg->text(), "FFmpeg (*.exe)");
        if (!path.isEmpty()) ffmpeg->setText(QDir::toNativeSeparators(path));
    });
    connect(saveFfmpeg, &QPushButton::clicked, this, [this, ffmpeg] {
        const auto path = ffmpeg->text().trimmed();
        const QFileInfo executable(path);
        if (!path.isEmpty() && (!executable.isAbsolute() || !executable.isFile() ||
            executable.suffix().compare("exe", Qt::CaseInsensitive) != 0)) {
            setStatus(QStringLiteral("请选择存在的 FFmpeg 可执行文件。"), true);
            return;
        }
        vsr::rendererSettings().setValue("export/ffmpegExecutable", path);
        setStatus(QStringLiteral("FFmpeg 设置已保存。"));
    });

    auto *forum = addCategory();
    auto *remember = new QCheckBox(QStringLiteral("记住论坛登录"), page);
    remember->setObjectName("rendererForumRememberLogin");
    remember->setChecked(vsr::rendererSettings().value("community/rememberLogin", false).toBool());
    forum->addRow(remember);
    hint(forum, QStringLiteral("Windows DPAPI 使用当前用户加密会话。密码由论坛网站处理。"));
    connect(remember, &QCheckBox::toggled, this, [this](bool enabled) { communityPage_->setRememberLogin(enabled); });
    auto *account = new QPushButton(QStringLiteral("打开论坛账号"), page);
    forum->addRow(account);
    connect(account, &QPushButton::clicked, this, [this] {
        selectPage(communityIndex);
        communityPage_->openAccount();
    });
    auto *forget = new QPushButton(QStringLiteral("清除本地论坛会话"), page);
    forum->addRow(forget);
    connect(forget, &QPushButton::clicked, this, [this] {
        communityPage_->forgetSession();
        setStatus(QStringLiteral("已清除本地论坛会话。"));
    });
    auto communityUrl = vsr::rendererSettings().value("community/sourceUrl", PresetCommunityDialog::defaultSource()).toString();
    if (communityUrl.contains("/api/v1/datasets/ARXChem/Software-List/repo/tree"))
        communityUrl = PresetCommunityDialog::defaultSource();
    auto *communitySource = new QLineEdit(communityUrl, page);
    communitySource->setObjectName("rendererCommunitySource");
    forum->addRow(QStringLiteral("预设下载源"), communitySource);
    hint(forum, QStringLiteral("支持 ModelScope 公开目录链接或 JSON 清单。"));
    auto *saveSource = new QPushButton(QStringLiteral("保存预设下载源"), page);
    forum->addRow(saveSource);
    connect(saveSource, &QPushButton::clicked, this, [this, communitySource] {
        const QUrl url(communitySource->text().trimmed());
        if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
            (url.scheme() != "http" && url.scheme() != "https")) {
            setStatus(QStringLiteral("预设源必须是有效的 HTTP / HTTPS 地址。"), true);
            return;
        }
        vsr::rendererSettings().setValue("community/sourceUrl", url.toString());
        communityPage_->resetPresetSource();
        setStatus(QStringLiteral("预设下载源已保存。"));
    });

    auto *versions = addCategory();
    versions->addRow(QStringLiteral("当前版本"), new QLabel(VSR_VERSION, page));
    auto *updates = new QPushButton(QStringLiteral("检查更新"), page);
    versions->addRow(updates);
    connect(updates, &QPushButton::clicked, page, [page] { PortableUpdater updater(page); updater.check(); updater.exec(); });
    auto *components = new ComponentDownloads(page);
    components->setMinimumHeight(360);
    versions->addRow(components);

    categories->addItem(QStringLiteral("快捷键"));
    stack->addWidget(buildShortcutSettings());
    categories->addItem(QStringLiteral("右键设置"));
    stack->addWidget(buildContextMenuSettings());
    categories->addItem(QStringLiteral("快照和恢复"));
    stack->addWidget(buildRecoverySettings());
    categories->addItem(QStringLiteral("3FUI"));
    auto *integration=addCategory();
    auto *install=new QPushButton(QStringLiteral("安装 3FUI 导出插件…"));
    integration->addRow(install);
    connect(install,&QPushButton::clicked,this,[this]{
        const auto exe=QFileDialog::getOpenFileName(this,QStringLiteral("选择 3FUI 主程序"),{},"Windows (*.exe)");
        if(exe.isEmpty())return;
        const QString name="VsrExportBridge.3fui.dll";
        QFile source(QDir(QCoreApplication::applicationDirPath()).filePath("tools/3fui-export/"+name));
        QDir root=QFileInfo(exe).dir();
        QSaveFile out(root.filePath("plugin/"+name));
        if(!source.open(QIODevice::ReadOnly) || !root.mkpath("plugin") || !out.open(QIODevice::WriteOnly) ||
           out.write(source.readAll())!=source.size() || !out.commit()){
            QMessageBox::warning(this,QStringLiteral("3FUI"),QStringLiteral("无法安装导出插件，请检查插件文件及目标目录写权限。"));return;
        }
        QMessageBox::information(this,QStringLiteral("3FUI"),QStringLiteral("导出插件已安装。请重新启动 3FUI。"));
    });
    categories->setCurrentRow(0);
    return page;
}

QToolBar *MainWindow::buildToolbar()
{
    auto *bar = new QToolBar(QStringLiteral("命令栏"), this);
    bar->setObjectName(QStringLiteral("rendererCommandBar"));
    bar->setMovable(false);
    bar->setFloatable(false);
    bar->setFixedHeight(44);
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    auto *openSourceAction = bar->addAction(QStringLiteral("打开源"));
    auto *openProjectAction = bar->addAction(QStringLiteral("打开项目"));
    auto *saveProjectAction = bar->addAction(QStringLiteral("保存项目"));
    auto *presetsAction = bar->addAction(QStringLiteral("预设管理"));
    presetsAction->setObjectName("presetManagement");
    auto *about = bar->addAction(QStringLiteral("关于"));
    connect(about,&QAction::triggered,this,[this]{
        QDialog dialog(this);dialog.setWindowTitle(QStringLiteral("关于 VS Renderer"));
        QVBoxLayout layout(&dialog);layout.addWidget(aboutLabel("VS Renderer",&dialog));applyPageTheme(&dialog,vsr::configFile("themes.ini"),"VSR-About");dialog.exec();
    });
    for(int index=0;index<2;++index){
        auto *toggle=bar->addAction(QStringLiteral("隐藏功能区%1").arg(index+1));toggle->setCheckable(true);toggle->setChecked(true);toggle->setObjectName(QString("rendererToggleArea%1").arg(index+1));
        connect(toggle,&QAction::triggered,this,[this,toggle,index](bool visible){
            auto *area=index==0?featureOne_:featureTwo_;auto sizes=content_->sizes();if(!visible)featureWidths_[index]=sizes[index];
            area->setVisible(visible);sizes[index]=visible?featureWidths_[index]:0;
            sizes[2]=qMax(200,content_->width()-sizes[0]-sizes[1]);content_->setSizes(sizes);
            toggle->setText(QStringLiteral("%1功能区%2").arg(visible?QStringLiteral("隐藏"):QStringLiteral("显示")).arg(index+1));
        });
    }
    auto *loadVpyAction = bar->addAction(QStringLiteral("导入所有时间组"));
    auto *loadGroupAction = bar->addAction(QStringLiteral("导入当前时间组"));
    connect(loadGroupAction,&QAction::triggered,this,[this]{const auto path=QFileDialog::getOpenFileName(this,QStringLiteral("导入当前时间组"),PresetStore::directory(),"VapourSynth (*.vpy)");if(!path.isEmpty())loadPreset(path,true);});
    connect(presetsAction, &QAction::triggered, this, &MainWindow::showPresets);
    connect(loadVpyAction, &QAction::triggered, this, [this] {
        const auto path = QFileDialog::getOpenFileName(this, QStringLiteral("加载 VPY"), PresetStore::directory(), "VapourSynth (*.vpy)");
        if (!path.isEmpty()) loadPreset(path);
    });
    bar->addSeparator();
    auto *viewScriptAction = bar->addAction(QStringLiteral("查看 VPY"));
    auto *validateAction = bar->addAction(QStringLiteral("生成并验证"));
    auto *previewAction = bar->addAction(QStringLiteral("渲染预览"));
    previewAction->setToolTip(QStringLiteral("通过 VSScript 载入脚本，并把当前帧直接提交给 3FP。"));
    auto *exportAction = bar->addAction(QStringLiteral("导出当前处理结果"));
    auto *bitstreamAction = bar->addAction(tr("码流分析"));
    bitstreamAction->setObjectName("rendererBitstreamAnalysis");
    connect(bitstreamAction, &QAction::triggered, this, [this] {
        selectPage(codecScopeIndex);
        bitstreamAnalysis_->openFile(sourcePath_->text());
    });
    exportAction->setToolTip(QStringLiteral("用 vspipe 输出当前 VS 处理链，再套用粘贴的 3FUI FFmpeg 参数。"));
    vsActions_ = bar->actions();
    auto *spacer = new QWidget(bar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    spacer->setMinimumHeight(1);
    bar->addWidget(spacer);

    connect(openSourceAction, &QAction::triggered, this, &MainWindow::openSource);
    connect(openProjectAction, &QAction::triggered, this, &MainWindow::openProject);
    connect(saveProjectAction, &QAction::triggered, this, &MainWindow::saveProject);
    connect(viewScriptAction, &QAction::triggered, this, &MainWindow::showScript);
    connect(validateAction, &QAction::triggered, this, &MainWindow::validateScript);
    connect(previewAction, &QAction::triggered, this, &MainWindow::validateScript);
    connect(exportAction, &QAction::triggered, this, &MainWindow::exportCurrentResult);
    return bar;
}

QWidget *MainWindow::buildSidebar()
{
    auto *sidebar = new QWidget(this);
    sidebar->setMinimumWidth(250);

    sidebar->setObjectName(QStringLiteral("processingSidebar"));
    auto *layout = new QVBoxLayout(sidebar);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(1);

    auto *input = fileInput_ = new QWidget(this);
    auto *inputLayout = new QVBoxLayout(input);
    inputLayout->setContentsMargins(0, 0, 0, 0);
    inputLayout->setSpacing(4);
    sourcePath_ = new QLineEdit(input);
    sourcePath_->setObjectName(QStringLiteral("rendererSourcePath"));
    sourcePath_->setMinimumWidth(0);
    sourcePath_->setReadOnly(true);
    sourcePath_->setAcceptDrops(false);
    sourcePath_->setPlaceholderText(QStringLiteral("选择或拖入视频"));
    fileInput_->setMinimumWidth(120);
    fileInput_->setMaximumWidth(360);
    fileInput_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    auto *inputRow = new QHBoxLayout;
    sourceFilter_ = new QComboBox(this);
    sourceFilter_->hide();
    sourceFilter_->setObjectName(QStringLiteral("sourceFilter"));
    sourceFilter_->addItem(QStringLiteral("L-SMASH Works"), static_cast<int>(SourceFilter::Lsmas));
    sourceFilter_->addItem(QStringLiteral("FFMS2"), static_cast<int>(SourceFilter::Ffms2));
    sourceFilter_->addItem(QStringLiteral("3FP 原生（色彩保留）"), static_cast<int>(SourceFilter::Native));
    sourceFilter_->setItemData(2, QStringLiteral("保留解码像素、浮点与HDR元数据；首次打开会完整解码建立索引，耗时取决于片长。不支持的格式会明确报错。"), Qt::ToolTipRole);
    auto *browse = compactButton(QStringLiteral("浏览…"), input);
    browse->setObjectName(QStringLiteral("rendererBrowse"));
    sourceFilter_->setCurrentIndex(vsr::rendererSettings().value(QStringLiteral("sourceFilter"),static_cast<int>(SourceFilter::Native)).toInt());
    sourceInputStack_=new QStackedWidget(input);sourceInputStack_->setMinimumWidth(0);sourceInputStack_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);sourceInputStack_->addWidget(sourcePath_);
    sourceChoice_=new WrappedFileCombo(input);sourceChoice_->setObjectName("rendererSourceChoice");sourceChoice_->setMinimumContentsLength(6);sourceChoice_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);sourceInputStack_->addWidget(sourceChoice_);
    inputRow->addWidget(sourceInputStack_,1);
    auto *folder=new QPushButton(QStringLiteral("打开文件夹"),input);folder->setObjectName("rendererFolderImport");connect(folder,&QPushButton::clicked,this,[this]{scanWorkingFolder();});
    connect(sourceChoice_,&QComboBox::currentIndexChanged,this,[this](int index){if(index>=0)loadSource(sourceChoice_->itemData(index).toString());});
    inputRow->setContentsMargins(0,0,0,0);
    for(auto *control:QList<QWidget*>{sourcePath_,sourceChoice_,sourceInputStack_,browse,folder})control->setFixedHeight(30);
    inputRow->addWidget(browse);inputRow->addWidget(folder);
    inputRow->addSpacing(6);
    auto *tools = new QButtonGroup(input);
    for (bool selection : {false, true}) {
        auto *button = new QToolButton(input);
        button->setObjectName(selection ? "rendererSelectionTool" : "rendererPanTool");
        button->setToolTip(selection ? tr("框选（在原视频画面上拖动）") : tr("拖动画面"));
        button->setAccessibleName(button->toolTip());
        button->setCheckable(true);
        button->setChecked(!selection);
        button->setFixedSize(30, 30);
        QPixmap icon(20, 20);
        icon.fill(Qt::transparent);
        QPainter painter(&icon);
        painter.setPen(QPen(button->palette().color(QPalette::ButtonText), 1.5, selection ? Qt::DashLine : Qt::SolidLine));
        if (selection) {
            painter.drawRect(3, 4, 14, 12);
        } else {
            painter.drawLine(3, 10, 17, 10);
            painter.drawLine(10, 3, 10, 17);
            for (int angle : {0, 90, 180, 270}) {
                painter.save();
                painter.translate(10, 10);
                painter.rotate(angle);
                painter.drawPolyline(QPolygonF{QPointF(-3, -4), QPointF(0, -7), QPointF(3, -4)});
                painter.restore();
            }
        }
        painter.end();
        button->setIcon(icon);
        tools->addButton(button, selection ? 1 : 0);
        inputRow->addWidget(button);
    }
    connect(tools, &QButtonGroup::idClicked, this, [this](int selected) {
        sourcePane_->setBoxSelection(selected == 1);
    });
    inputLayout->addLayout(inputRow);
    connect(browse, &QPushButton::clicked, this, &MainWindow::openSource);
    connect(sourceFilter_, &QComboBox::currentIndexChanged, this, [this] { setStatus(QStringLiteral("源滤镜已更改，脚本待验证。")); });

    auto *filters = new QWidget(sidebar);
    auto *filtersLayout = new QVBoxLayout(filters);
    filtersLayout->setContentsMargins(8, 8, 8, 8);
    filtersLayout->setSpacing(4);
    catalogSearch_ = new QLineEdit(filters);
    catalogSearch_->setObjectName("rendererCatalogSearch");
    catalogSearch_->setPlaceholderText(QStringLiteral("搜索滤镜"));
    catalogList_ = new QListWidget(filters);
    catalogList_->setObjectName(QStringLiteral("rendererCatalog"));
    catalogList_->setMinimumHeight(190);
    pipelineList_ = new QListWidget(filters);
    pipelineList_->setMinimumHeight(68);
    pipelineList_->setSelectionMode(QAbstractItemView::SingleSelection);
    auto *add = compactButton(QStringLiteral("添加到处理链"), filters);
    auto *nodeButtons = new QHBoxLayout;
    auto *up = compactButton(QStringLiteral("上移"), filters);
    auto *down = compactButton(QStringLiteral("下移"), filters);
    auto *remove = compactButton(QStringLiteral("删除"), filters);
    nodeButtons->addWidget(up);
    nodeButtons->addWidget(down);
    nodeButtons->addWidget(remove);
    catalogCategory_=new QComboBox(filters);catalogCategory_->setObjectName("rendererCatalogCategory");catalogCategory_->addItem(QStringLiteral("全部"));catalogCategory_->addItems(FilterCatalog::categories());
    filtersLayout->addWidget(catalogSearch_);filtersLayout->addWidget(catalogCategory_);
    filtersLayout->addWidget(catalogList_, 3);
    filtersLayout->addWidget(add);
    pipelinePanel_=new QWidget(this);pipelinePanel_->setObjectName("rendererPipelinePanel");
    auto *chainLayout=new QVBoxLayout(pipelinePanel_);chainLayout->setContentsMargins(8,8,8,8);
    chainLayout->addWidget(new QLabel(QStringLiteral("当前时间组已导入的滤镜"),pipelinePanel_));
    pipelineList_->setObjectName("rendererPipeline");chainLayout->addWidget(pipelineList_,1);chainLayout->addLayout(nodeButtons);

    const auto filterCatalog=[this]{
        const auto text=catalogSearch_->text();const auto category=catalogCategory_->currentText();
        for(int i=0;i<catalogList_->count();++i){auto *item=catalogList_->item(i);item->setHidden(!item->data(Qt::UserRole+1).toString().contains(text,Qt::CaseInsensitive) || (catalogCategory_->currentIndex()>0 && item->data(Qt::UserRole+2).toString()!=category));}
        if(catalogList_->currentItem() && catalogList_->currentItem()->isHidden())catalogList_->setCurrentRow(-1);
    };
    connect(catalogSearch_,&QLineEdit::textChanged,this,filterCatalog);connect(catalogCategory_,&QComboBox::currentTextChanged,this,filterCatalog);
    connect(add, &QPushButton::clicked, this, [this] {
        const auto *item = catalogList_->currentItem();
        if (!item || item->isHidden())
            return;
        addFilterToRoute(item->data(Qt::UserRole).toString());
    });
    connect(catalogList_, &QListWidget::itemDoubleClicked, add, &QPushButton::click);
    connect(pipelineList_, &QListWidget::currentRowChanged, this, &MainWindow::selectPipelineRow);
    connect(pipelineList_, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
        activePreset_.clear();
        graph_.setEnabled(pipelineList_->row(item), item->checkState() == Qt::Checked);checkpointProject();
        setStatus(QStringLiteral("节点状态已更改，VPY 待验证。"));
    });
    connect(up, &QPushButton::clicked, this, [this] {
        const int row = pipelineList_->currentRow();
        activePreset_.clear();
        if (row > 0 && graph_.move(row, row - 1)) refreshPipeline(row - 1);
    });
    connect(down, &QPushButton::clicked, this, [this] {
        const int row = pipelineList_->currentRow();
        activePreset_.clear();
        if (row >= 0 && row + 1 < graph_.nodes().size() && graph_.move(row, row + 1)) refreshPipeline(row + 1);
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        const int row = pipelineList_->currentRow();
        activePreset_.clear();
        if (graph_.remove(row)) refreshPipeline(std::min(row, static_cast<int>(graph_.nodes().size()) - 1));
    });

    auto *split=new QSplitter(Qt::Vertical,sidebar);split->setObjectName("rendererLeftColumn");
    split->addWidget(filters);split->addWidget(buildTimeGroups());split->setSizes({400,400});layout->addWidget(split,1);
    return sidebar;
}

QWidget *MainWindow::buildParameterPanel()
{
    auto *parameters = new QWidget(this);
    parameters->setObjectName(QStringLiteral("rendererParameterPanel"));
    parameters->setMinimumWidth(260);
    auto *parameterLayout = new QVBoxLayout(parameters);
    parameterLayout->setContentsMargins(0, 0, 0, 0);
    parameterLayout->setSpacing(0);
    auto *header = new QLabel(QStringLiteral("高级参数"), parameters);
    header->setFixedHeight(32);
    header->setStyleSheet(QStringLiteral("font-weight:600;padding:0 8px;"));
    parameterLayout->addWidget(header);
    parameterEditor_ = new ParameterEditor(parameters);
    auto *parameterScroll = new QScrollArea(parameters);
    parameterScroll->setObjectName(QStringLiteral("rendererParameters"));
    parameterScroll->setWidgetResizable(true);
    parameterScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    parameterScroll->setStyleSheet(QStringLiteral("QScrollArea#rendererParameters{border:0;}"));
    parameterScroll->setWidget(parameterEditor_);
    parameterLayout->addWidget(parameterScroll, 1);
    connect(parameterEditor_, &ParameterEditor::parameterChanged, this,
            [this](const QString &id, const QVariant &value) {
        activePreset_.clear();
        if (id == "mode" && value.toString() != QStringLiteral("自定义 GLSL")) graph_.setParameter(pipelineList_->currentRow(), "shader", "");
        if (id == "shader" && !value.toString().isEmpty()) graph_.setParameter(pipelineList_->currentRow(), "mode", QStringLiteral("自定义 GLSL"));
        if (graph_.setParameter(pipelineList_->currentRow(), id, value))
            setStatus(QStringLiteral("参数已更新，VPY 待验证。"));
        checkpointProject();
    });

    auto *column=new QSplitter(Qt::Vertical,this);column->setObjectName("rendererRightColumn");
    column->addWidget(parameters);column->addWidget(pipelinePanel_);column->setSizes({400,400});
    return column;
}

QWidget *MainWindow::buildWorkspace()
{
    auto *workspace = new QWidget(this);
    auto *layout = new QVBoxLayout(workspace);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *compareBar = new QWidget(workspace);
    compareBar->setFixedHeight(36);
    auto *compareLayout = new QHBoxLayout(compareBar);
    compareLayout->setContentsMargins(8, 2, 8, 2);
    compareLayout->setSpacing(12);
    compareLayout->addWidget(new QLabel(QStringLiteral("2-4路对比 · 左侧播放时钟 / 右侧 VS 同帧"), compareBar));
    runtimeStatus_ = new QLabel(QStringLiteral("就绪"), compareBar);
    runtimeStatus_->setObjectName(QStringLiteral("rendererWarmupState"));
    runtimeStatus_->setStyleSheet(QStringLiteral("border:0;"));
    compareLayout->addWidget(runtimeStatus_);
    compareLayout->addStretch();
    syncView_ = new QCheckBox(QStringLiteral("同步视图"), compareBar);
    syncView_->setChecked(true);
    vrrPresent_ = new QCheckBox(QStringLiteral("VRR 低延迟 (实验)"), compareBar);
    vrrPacing_ = new QCheckBox(QStringLiteral("VRR Pacing (实验)"), compareBar);
    vrrPresent_->setProperty("vrrToggle", true); vrrPacing_->setProperty("vrrToggle", true);
    vrrPresent_->setToolTip(QStringLiteral("调用 FFF3FP_SetPresentConfig；不支持时保持 VSync。"));
    vrrPacing_->setToolTip(QStringLiteral("调用 FFF3FP_SetPacingConfig；建议与 VRR 低延迟配合。"));
    compareLayout->addWidget(syncView_);
    compareLayout->addWidget(vrrPresent_);
    compareLayout->addWidget(vrrPacing_);

    compareView_ = new CompareView(workspace);
    sourcePane_ = compareView_->sourcePane();
    processedPane_ = compareView_->processedPane();
    connect(compareView_, &CompareView::assignmentsChanged, this, [this] {
        updateDisplayedRoutes();
        if (routeChoice_) updateRouteChoices();
    });
    sourcePane_->setActive(true);
    connectPreviewContextMenu(sourcePane_);
    connectPreviewContextMenu(processedPane_);

    layout->addWidget(compareBar);
    layout->addWidget(compareView_, 1);
    auto *monitorRow=new QWidget(workspace);monitorRow->setStyleSheet("background:#17191c;color:#c6d3e1;font-family:Consolas;padding:5px;");
    auto *monitors=new QHBoxLayout(monitorRow);monitors->setContentsMargins(4,0,4,0);
    sourceMonitor_=new QLabel(QStringLiteral("源视频 · CPU --  GPU --  内存 --  丢帧 --"),monitorRow);
    processedMonitor_=new QLabel(QStringLiteral("处理后 · CPU --  GPU --  内存 --  丢帧 --"),monitorRow);
    sourceMonitor_->setObjectName("rendererSourceMonitor");processedMonitor_->setObjectName("rendererProcessedMonitor");
    monitors->addWidget(sourceMonitor_,1);monitors->addWidget(processedMonitor_,1);layout->addWidget(monitorRow);
    auto *monitorTimer=new QTimer(this);monitorTimer->setInterval(1000);
    connect(monitorTimer,&QTimer::timeout,this,[this]{
        if(!isVisible() || !sourcePlayer_ || !processedPlayer_)return;
        const auto usage=resources_.sample();
        const auto percent=[](double value){return value<0?QString("--"):QString::number(value,'f',1)+"%";};
        const auto update=[&](QLabel *label,ThreeFpPlayer *player,const QString &name){const auto snap=player->snapshot();const auto total=snap.presentedVideoFrames+snap.droppedVideoFrames;
            label->setText(QStringLiteral("%1 · CPU %2  GPU %3  内存 %4 MiB\n丢帧 %5 / %6 (%7%)").arg(name,percent(usage.cpu),percent(usage.gpu)).arg(usage.memoryMiB).arg(snap.droppedVideoFrames).arg(total).arg(total?100.0*snap.droppedVideoFrames/total:0,0,'f',2));};
        update(sourceMonitor_,sourcePlayer_.get(),QStringLiteral("源视频"));update(processedMonitor_,processedPlayer_.get(),routes_.size()==1?QStringLiteral("处理后"):QStringLiteral("路1"));
    });monitorTimer->start();
    layout->addWidget(buildTransport());
    return workspace;
}

QWidget *MainWindow::buildTransport()
{
    auto *transport = new QWidget(this);
    transport->setObjectName(QStringLiteral("rendererTransport"));
    transport->setMinimumHeight(76);
    auto *layout = new QVBoxLayout(transport);
    layout->setContentsMargins(8, 2, 8, 2);
    layout->setSpacing(2);

    auto *timelineRow = new QHBoxLayout;
    positionLabel_ = new QLabel(QStringLiteral("00:00:00.000"), transport);
    positionLabel_->setObjectName(QStringLiteral("rendererPosition"));
    durationLabel_ = new QLabel(QStringLiteral("00:00:00.000"), transport);
    positionLabel_->setFixedWidth(92);
    durationLabel_->setFixedWidth(92);
    durationLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    timeline_ = new QSlider(Qt::Horizontal, transport);
    timeline_->setObjectName(QStringLiteral("rendererTimeline"));
    timeline_->setRange(0, 100000);
    timelineRow->addWidget(positionLabel_);
    timelineRow->addWidget(timeline_,1);
    timelineRow->addWidget(durationLabel_);

    auto *controlRow = new QHBoxLayout;
    controlRow->setContentsMargins(0, 0, 0, 0);
    auto *mode = new QComboBox(transport);
    mode->setObjectName(QStringLiteral("rendererCompareMode"));
    mode->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Preferred);
    mode->addItems({QStringLiteral("并排"), QStringLiteral("A/B 滑块")});
    connect(compareView_,&CompareView::visiblePaneCountChanged,mode,[mode](int count){mode->setItemText(1,count==4?QStringLiteral("A/B/C/D 滑块"):count==3?QStringLiteral("A/B/C 滑块"):QStringLiteral("A/B 滑块"));});
    auto *previousKey = compactButton(QStringLiteral("|◀"), transport);
    previousKey->setObjectName("rendererPreviousKeyframe");
    previousKey->setToolTip(QStringLiteral("上一个关键帧"));
    previousKey->setAccessibleName(previousKey->toolTip());
    previousKey->setFixedWidth(42);
    auto *previous = compactButton(QStringLiteral("◀ 帧"), transport);
    previous->setObjectName("rendererPreviousFrame");
    playButton_ = compactButton(QStringLiteral("播放"), transport);
    playButton_->setObjectName("rendererPlay");
    auto *next = compactButton(QStringLiteral("帧 ▶"), transport);
    next->setObjectName("rendererNextFrame");
    const int stepWidth = qMax(previous->sizeHint().width(), next->sizeHint().width());
    previous->setFixedWidth(stepWidth);
    next->setFixedWidth(stepWidth);
    decoderButton_ = compactButton(QStringLiteral("3FP-HW"), transport);
    decoderButton_->setObjectName("rendererDecoder");
    decoderButton_->setToolTip(QStringLiteral("切换 3FP 硬件 / 软件解码"));
    auto *nextKey = compactButton(QStringLiteral("▶|"), transport);
    nextKey->setObjectName("rendererNextKeyframe");
    nextKey->setToolTip(QStringLiteral("下一个关键帧"));
    nextKey->setAccessibleName(nextKey->toolTip());
    nextKey->setFixedWidth(42);
    auto *scaler = new QComboBox(transport);
    scaler->setObjectName(QStringLiteral("rendererScaling"));
    scaler->addItem(QStringLiteral("放大：Nearest"), static_cast<int>(ThreeFpScalingAlgorithm::Nearest));
    scaler->addItem(QStringLiteral("放大：Bilinear"), static_cast<int>(ThreeFpScalingAlgorithm::Bilinear));
    scaler->addItem(QStringLiteral("放大：Bicubic"), static_cast<int>(ThreeFpScalingAlgorithm::Bicubic));
    scaler->addItem(QStringLiteral("放大：Lanczos 3"), static_cast<int>(ThreeFpScalingAlgorithm::Lanczos3));
    scaler->addItem(QStringLiteral("放大：Jinc 2"), static_cast<int>(ThreeFpScalingAlgorithm::Jinc2));
    scaler->addItem(QStringLiteral("放大：Spline36"), static_cast<int>(ThreeFpScalingAlgorithm::Spline36));
    scaler->addItem(QStringLiteral("放大：Super-XBR (单阶段)"), static_cast<int>(ThreeFpScalingAlgorithm::SuperXbrSinglePass));
    scaler->addItem(QStringLiteral("放大：Lanczos 4"), static_cast<int>(ThreeFpScalingAlgorithm::Lanczos4));
    scaler->addItem(QStringLiteral("缩放：D3D11 原生直通"),7);
    scaler->setCurrentIndex(scaler->count()-1);
    scaler->addItem(QStringLiteral("放大：OpenNGU"),15);
    scaler->setItemData(scaler->count()-1,QStringLiteral("OpenNGU 仅用于 BT.709 SDR 放大；缩小默认回退 D3D11 原生直通。不兼容色彩或缺失资源时回退 Jinc。"),Qt::ToolTipRole);
    scaler->setToolTip(QStringLiteral("D3D11 使用与播放器相同的原生直通；其他算法的缩小使用 Lanczos 3。"));
    fileInput_->setFixedHeight(30);mode->setFixedHeight(30);scaler->setFixedHeight(30);
    auto *settings = new QWidget(transport);
    auto *selectors = new QHBoxLayout(settings);
    selectors->setContentsMargins(0, 0, 0, 0);
    selectors->addStretch();
    selectors->addWidget(mode);
    scaler->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    scaler->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Preferred);
    selectors->addWidget(scaler);
    auto *leftSide = new QWidget(transport);
    auto *leftControls = new QHBoxLayout(leftSide);
    leftControls->setContentsMargins(0, 0, 0, 0);
    leftControls->addWidget(fileInput_, 1);
    leftControls->addWidget(previousKey);
    leftControls->addWidget(previous);
    auto *rightSide = new QWidget(transport);
    auto *rightControls = new QHBoxLayout(rightSide);
    rightControls->setContentsMargins(0, 0, 0, 0);
    rightControls->addWidget(next);
    rightControls->addWidget(nextKey);
    rightControls->addWidget(decoderButton_);
    rightControls->addWidget(settings, 1);
    const int sideWidth = qMax(leftControls->minimumSize().width(), rightControls->minimumSize().width());
    leftSide->setMinimumWidth(sideWidth);
    rightSide->setMinimumWidth(sideWidth);
    controlRow->addWidget(leftSide, 1);
    controlRow->addWidget(playButton_);
    controlRow->addWidget(rightSide, 1);

    layout->addLayout(timelineRow);
    layout->addLayout(controlRow);

    connect(mode, &QComboBox::currentIndexChanged, this, [this](int index) {
        compareView_->setMode(index == 1 ? CompareMode::Slider : CompareMode::SideBySide);
        QTimer::singleShot(40, this, [this] {
            sourcePlayer_->redraw();
            processedPlayer_->redraw();
        });
        setStatus(index == 1 ? QStringLiteral("拖动蓝色分界线比较各路同一位置；三路/四路复用 Compare 滑块。")
                             : QStringLiteral("已切换为并排比较。"));
    });

    connect(timeline_, &QSlider::sliderPressed, this, [this] { timelinePressed_ = true; });
    connect(timeline_, &QSlider::sliderMoved, this, [this](int value) {
        const auto snap = sourcePlayer_ ? sourcePlayer_->snapshot() : ThreeFpSnapshot{};
        if (snap.duration100ns > 0)
            positionLabel_->setText(formatTime(snap.duration100ns * value / timeline_->maximum()));
        seekTimeline(value);
    });
    connect(timeline_, &QSlider::sliderReleased, this, [this] {
        timelinePressed_ = false;
        seekTimeline(timeline_->value());
    });
    connect(previousKey, &QPushButton::clicked, this, [this] { stepPreview(-1, true); });
    connect(previous, &QPushButton::clicked, this, [this] { stepPreview(-1, false); });
    connect(next, &QPushButton::clicked, this, [this] { stepPreview(1, false); });
    connect(nextKey, &QPushButton::clicked, this, [this] { stepPreview(1, true); });
    connect(scaler, &QComboBox::currentIndexChanged, this, &MainWindow::applyPreviewScaling);
    return transport;
}

void MainWindow::applyPreviewScaling()
{
    auto *scaler=findChild<QComboBox*>(QStringLiteral("rendererScaling"));
    const bool ngu=scaler->currentData().toInt()==15;
    scaler->setToolTip(ngu?scaler->currentData(Qt::ToolTipRole).toString():QStringLiteral("D3D11 使用与播放器相同的原生直通；其他算法的缩小使用 Lanczos 3。"));
    const auto shader=ngu?ShaderPackage::prepare(QDir(QCoreApplication::applicationDirPath()).filePath("shaders/OpenNGU-AA-Medium-BestMatch-2x-SDR.hlsl")):ShaderPackageResult{};
    auto upscale=static_cast<ThreeFpScalingAlgorithm>(ngu && !shader.error.isEmpty()?4:scaler->currentData().toInt());
    const auto downscale=ngu || upscale==ThreeFpScalingAlgorithm::D3D11Native?ThreeFpScalingAlgorithm::D3D11Native:ThreeFpScalingAlgorithm::Lanczos3;
    bool ok=sourcePlayer_->setUpscaleShader(shader.packagePath);
    ok=processedPlayer_->setUpscaleShader(shader.packagePath) && ok;
    for(auto &route:additionalRoutes_)ok=route->setUpscaleShader(shader.packagePath) && ok;
    for (auto &route : differenceRoutes_) ok = route.preview->setUpscaleShader(shader.packagePath) && ok;
    if(!ok && ngu)upscale=ThreeFpScalingAlgorithm::Jinc2;
    ok=sourcePlayer_->setScalingAlgorithms(upscale,downscale) && ok;
    ok=processedPlayer_->setScalingAlgorithms(upscale,downscale) && ok;
    for(auto &route:additionalRoutes_)route->setScalingAlgorithms(upscale,downscale);
    for (auto &route : differenceRoutes_) route.preview->setScalingAlgorithms(upscale, downscale);
    setStatus(!shader.error.isEmpty()?QStringLiteral("OpenNGU → Jinc: %1").arg(shader.error):ok?QStringLiteral("缩放算法：%1").arg(scaler->currentText().section(QStringLiteral("："),1)):QStringLiteral("3FP 缩放算法切换失败，OpenNGU 放大回退 Jinc。"),!ok || !shader.error.isEmpty());
}

void MainWindow::connectPlayback()
{
    connect(playButton_, &QPushButton::clicked, this, &MainWindow::togglePlayback);
    connect(sourcePane_, &PreviewPane::boxSelected, this, [this](const QRect &box) {
        const int row = pipelineList_->currentRow();
        for (int i = 0; i < row; ++i) {
            const auto *node = graph_.at(i);
            if (!node || !node->enabled) continue;
            if (QStringList{"crop", "transpose", "resize", "descale", "anime4k", "ncnn_still", "znedi3", "eedi3", "sangnom"}.contains(node->definitionId)) {
                setStatus(tr("前序节点会改变画面坐标，请在当前节点直接输入像素坐标。"), true);
                return;
            }
        }
        if (!parameterEditor_->applyPreviewSelection(box)) {
            setStatus(tr("请先在处理链中选中裁切或支持作用范围的滤镜。"), true);
            return;
        }
        if (graph_.at(row)->definitionId == "crop") selectPipelineRow(row);
        setStatus(tr("已应用框选范围。"));
    });
    decoderButton_->setText(decodeMode_ == 2 ? "3FP-HW" : "3FP-SW");
    connect(decoderButton_, &QPushButton::clicked, this, [this] {
        const auto before = sourcePlayer_->snapshot();
        const unsigned mode = decodeMode_ == 2 ? 1 : 2;
        if (!sourcePlayer_->setDecodeMode(mode)) {
            setStatus(sourcePlayer_->lastError(), true);
            return;
        }
        decodeMode_ = mode;
        vsr::rendererSettings().setValue("preview/decodeMode", mode);
        decoderButton_->setText(mode == 2 ? "3FP-HW" : "3FP-SW");
        const auto path = sourcePath_->text();
        if (path.isEmpty()) return;
        if (!sourcePlayer_->openFile(path)) {
            setStatus(sourcePlayer_->lastError(), true);
            return;
        }
        decoderReopenPosition_ = before.position100ns;
        resumeAfterDecoderSwitch_ = before.state == ThreeFpState::Playing;
        decoderButton_->setEnabled(false);
        sourcePrimePending_ = false;
        timelineSeekPending_ = false;
        pendingTimelineValue_ = -1;
    });
    connect(vrrPresent_, &QCheckBox::toggled, this, [this](bool enabled) {
        const bool left = sourcePlayer_->setVrrPresent(enabled);
        const bool right = processedPlayer_->setVrrPresent(enabled);
        setStatus(enabled && !(left && right) ? QStringLiteral("显示链不支持 tearing，已保持 VSync。")
                                             : QStringLiteral("VRR low-latency present 已更新。"));
    });
    connect(vrrPacing_, &QCheckBox::toggled, this, [this](bool enabled) {
        const bool left = sourcePlayer_->setVrrPacing(enabled);
        const bool right = processedPlayer_->setVrrPacing(enabled);
        setStatus(enabled && !(left && right) ? QStringLiteral("当前 3FP 不支持 VRR Pacing。")
                                             : QStringLiteral("VRR Pacing 已更新。"));
    });

    for (auto *pane : {sourcePane_, processedPane_}) {
        connect(pane, &PreviewPane::viewChanged, this, [this, pane](float zoom, float x, float y) {
            auto &player = pane == sourcePane_ ? sourcePlayer_ : processedPlayer_;
            player->setView(zoom, x, y);
            syncPreviewView(pane, zoom, x, y);
        });
    }
    connect(syncView_, &QCheckBox::toggled, this, [this](bool enabled) {
        if (enabled) syncPreviewView(sourcePane_, sourcePane_->zoom(), sourcePane_->pan().x(), sourcePane_->pan().y());
    });
    connect(sourcePane_, &PreviewPane::redrawRequested, sourcePlayer_.get(), &ThreeFpPlayer::redraw);
    connect(processedPane_, &PreviewPane::redrawRequested, processedPlayer_.get(), &ThreeFpPlayer::redraw);
    connect(sourcePane_, &PreviewPane::pixelHovered, this, [this](int x, int y) { updatePixel(sourcePlayer_.get(), sourcePane_, x, y); });
    connect(processedPane_, &PreviewPane::pixelHovered, this, [this](int x, int y) { updatePixel(processedPlayer_.get(), processedPane_, x, y); });
    connect(sourcePane_, &PreviewPane::activated, this, [this] { sourcePane_->setActive(true); processedPane_->setActive(false); });
    connect(processedPane_, &PreviewPane::activated, this, [this] { sourcePane_->setActive(false); processedPane_->setActive(true); });
    connect(sourcePlayer_.get(), &ThreeFpPlayer::errorOccurred, this, [this](const QString &e) { setStatus(e, true); });
    connect(processedPlayer_.get(), &ThreeFpPlayer::errorOccurred, this, [this](const QString &e) { setStatus(e, true); });
}

void MainWindow::populateCatalog()
{
    int textWidth = 0;
    for (const auto &definition : FilterCatalog::all()) {
        auto *item = new QListWidgetItem(definition.name, catalogList_);
        textWidth = std::max(textWidth, catalogList_->fontMetrics().horizontalAdvance(definition.name));
        item->setData(Qt::UserRole, definition.id);
        item->setData(Qt::UserRole + 1, definition.name + ' ' + definition.category);item->setData(Qt::UserRole+2,definition.category);
        item->setToolTip(QStringLiteral("%1 · %2\n%3\n依赖 namespace: %4").arg(definition.name, definition.category, definition.description, definition.pluginNamespace));
    }
    auto *sidebar = findChild<QWidget *>(QStringLiteral("processingSidebar"));
    sidebar->setMinimumWidth(std::max(250, textWidth + 44));
    sidebar->setMaximumWidth(std::max(360, sidebar->minimumWidth()));
    if (catalogList_->count() > 0)
        catalogList_->setCurrentRow(0);
}

void MainWindow::refreshPipeline(int selectRow)
{
    QTimer::singleShot(0,this,&MainWindow::checkpointProject);
    QSignalBlocker blocker(pipelineList_);
    pipelineList_->clear();
    for (const auto &node : graph_.nodes()) {
        const auto *definition = FilterCatalog::find(node.definitionId);
        auto *item = new QListWidgetItem(definition ? definition->name : node.definitionId, pipelineList_);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(node.enabled ? Qt::Checked : Qt::Unchecked);
    }
    pipelineList_->setCurrentRow(selectRow);
    selectPipelineRow(selectRow);
}

void MainWindow::selectPipelineRow(int row)
{
    const auto *node = graph_.at(row);
    parameterEditor_->setNode(node ? FilterCatalog::find(node->definitionId) : nullptr, node);
    updateParameterInputSize();
}

void MainWindow::updateParameterInputSize()
{
    if(!sourcePlayer_ || !parameterEditor_)return;
    const auto source=sourcePlayer_->snapshot();QSize size(source.videoWidth,source.videoHeight);
    if(size.isEmpty())return;
    for(int i=0;i<pipelineList_->currentRow();++i){
        if(size.isEmpty())return;
        const auto *node=graph_.at(i);if(!node || !node->enabled)continue;const auto &p=node->parameters;
        if(node->definitionId=="crop")size-=QSize(p.value("left").toInt()+p.value("right").toInt(),p.value("top").toInt()+p.value("bottom").toInt());
        else if(node->definitionId=="transpose")size.transpose();
        else if(node->definitionId=="resize" || node->definitionId=="descale")size=QSize(p.value("width").toInt(),p.value("height").toInt());
        else if(node->definitionId=="anime4k"){
            if(p.value("output_mode").toString()!="指定分辨率"){const auto scale=p.value("scale").toString().section(QChar(0x00d7),0,0).toDouble();size=QSize(qMax(2,int(size.width()*scale)),qMax(2,int(size.height()*scale)));}
            else if(!p.value("keep_aspect",true).toBool())size=QSize(p.value("width",1920).toInt(),p.value("height",1080).toInt());
            else if(p.value("dimension_axis","width")=="height")size=QSize(qMax(2,qRound(double(p.value("height",1080).toInt())*size.width()/size.height())),p.value("height",1080).toInt());
            else size=QSize(p.value("width",1920).toInt(),qMax(2,qRound(double(p.value("width",1920).toInt())*size.height()/size.width())));
        }
    }
    parameterEditor_->setInputSize(size);
}

void MainWindow::openSource()
{
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("打开源视频"), {},
        QStringLiteral("视频与图像 (*.mkv *.mp4 *.m2ts *.ts *.mov *.avi *.webm *.vpy *.png *.jpg *.tif);;所有文件 (*.*)"));
    if (!path.isEmpty())
        loadSource(path);
}

bool MainWindow::loadSource(const QString &path, bool allowMissing)
{
    decoderReopenPosition_ = -1;
    resumeAfterDecoderSwitch_ = false;
    decoderButton_->setEnabled(true);
    sourcePane_->clearSelection();
    sourcePane_->setVideoSize({});
    playerRangeIn_=playerRangeOut_=-1;
    ++folderScanGeneration_;
    const int folderIndex=sourceChoice_->findData(path);const QSignalBlocker sourceBlocker(sourceChoice_);sourceInputStack_->setCurrentIndex(folderIndex<0?0:1);if(folderIndex>=0)sourceChoice_->setCurrentIndex(folderIndex);
    const QFileInfo file(path);
    const bool available = file.isFile();
    if ((available || !allowMissing) && file.suffix().compare("vpy", Qt::CaseInsensitive) == 0) { loadPreset(path); return true; }
    if (!available && !allowMissing) {
        setStatus(QStringLiteral("源文件不存在：%1").arg(path), true);
        return false;
    }
    removeDifferenceRoutes();
    sourcePath_->setText(QDir::toNativeSeparators(path));
    sourcePath_->setToolTip(path);
    exportProbeSource_.clear();
    if (exportWindow_) exportWindow_->setCurrentSource(path);
    if (!api_.available()) {
        setStatus(api_.errorString(), true);
        return false;
    }
    pendingPreview_=false;frameServer_->unloadScript();processedPlayer_->stop();
    if (!available) {
        sourcePlayer_->stop();
        const QSignalBlocker blockTimeline(timeline_);
        timeline_->setValue(0);
        positionLabel_->setText(formatTime(0));
        durationLabel_->setText(formatTime(0));
    }
    const bool left = available && sourcePlayer_->openFile(path);
    sourcePane_->setSurfaceActive(left);
    processedPane_->setSurfaceActive(false);
    const auto hint = left
        ? QStringLiteral("源已打开\n点击“渲染预览”生成右侧画面")
        : path.isEmpty() ? QStringLiteral("等待视频") : QStringLiteral("源视频打开失败");
    processedPane_->setPlaceholderText(hint);
    processedPane_->setBadge(QStringLiteral("VS · 待渲染"));
    for (auto &route : routes_) route.previewScript.clear();
    timelineSeekPending_ = false;
    pendingTimelineValue_ = -1;
    vsScriptReady_ = false;
    sourceTotalFrames_ = 0;
    sourceFpsNumerator_ = 0;
    sourceFpsDenominator_ = 0;
    updateTimeGroupBounds();
    vsTotalFrames_ = 0;
    vsFpsNumerator_ = 0;
    vsFpsDenominator_ = 0;
    requestedVsFrame_ = -1;
    lastVsFrame_ = -1;
    vsFramePending_ = false;
    sourcePrimePending_ = left;
    sourcePrimeStarted_ = false;
    setStatus(left ? QStringLiteral("源已打开；正在预取首帧，点击“渲染预览”可生成右侧 VS 输出。")
                   : QStringLiteral("3FP 打开源失败。"), !left);
    for(auto &route:additionalRoutes_)route->reset(hint);
    return left;
}

void MainWindow::showScript()
{
    const auto result = currentScript();
    if (!result.errors.isEmpty()) {
        QMessageBox warning(QMessageBox::Warning, QStringLiteral("无法生成 VPY"), result.errors.join('\n'), QMessageBox::Ok, this);
        warning.setObjectName(QStringLiteral("rendererVpyWarning"));
        warning.setStyleSheet(QStringLiteral("QLabel#qt_msgbox_label{min-width:480px;}"));
        warning.exec();
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("生成的 VapourSynth 脚本"));
    dialog.resize(860, 640);
    auto *layout = new QVBoxLayout(&dialog);
    auto *editor = new QPlainTextEdit(result.script, &dialog);
    editor->setReadOnly(true);
    editor->setLineWrapMode(QPlainTextEdit::NoWrap);
    auto *close = compactButton(QStringLiteral("关闭"), &dialog);
    layout->addWidget(new QLabel(QStringLiteral("依赖 namespace：%1").arg(result.requiredNamespaces.join(", ")), &dialog));
    layout->addWidget(editor, 1);
    layout->addWidget(close, 0, Qt::AlignRight);
    connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

void MainWindow::validateScript()
{
    if (routeIndex_ > 0) renderAdditionalRoute(routeIndex_);
    else renderPrimaryRoute();
}

void MainWindow::renderPrimaryRoute()
{
    if(!compareView_->routeDisplayed(0))return;
    frameServer_->initialize();
    if (frameServer_->initializing()) {pendingPreview_=true;setStatus(QStringLiteral("正在初始化 VS / Python…"));return;}
    if (!frameServer_->available()) {setStatus(frameServer_->errorString(), true);return;}
    auto groups = routeIndex_ == 0 ? currentTimeGroups() : routes_.first().groups;
    const auto preset = routeIndex_ == 0 ? activePreset_ : routes_.first().preset;
    const auto source = sourcePath_->text();
    auto sourceFilter = static_cast<SourceFilter>(sourceFilter_->currentData().toInt());
    auto result = preset.isEmpty() ? VpyScriptBuilder::buildGroups(source, sourceFilter, groups) : PresetStore::load(preset, source);
    const auto fullScript = result.script;
    hlslPreviewPackage_.clear();hlslPreviewParameters_.clear();
    processedPlayer_->setCustomShader({});
    if(!hlslPreviewRetryGlSl_){
        hlslPreviewFallback_.clear();
        bool compatible=preset.isEmpty() && groups.size()==1 && groups.first().script.isEmpty();
        if(!preset.isEmpty()){
            QFile file(preset);FilterGraph graph;
            compatible=file.open(QIODevice::ReadOnly) && PresetStore::verifiedGraph(QString::fromUtf8(file.readAll()),&graph,&sourceFilter);
            if(compatible)groups={{QStringLiteral("全片"),0,graph}};
        }
        if(compatible){
            const auto plan=hlslPreviewPlan(groups.first().graph);hlslPreviewFallback_=plan.error;
            if(!plan.shaderPath.isEmpty()){
                if(sourcePlayer_->snapshot().isHdrSource)hlslPreviewFallback_=QStringLiteral("HDR 着色器保留 GLSL 色彩顺序。");
                else {
                    const auto package=ShaderPackage::enhance(ShaderPackage::maskRegions(ShaderPackage::prepare(plan.shaderPath),plan.regions),plan.enhancements);
                    if(package.packagePath.isEmpty())hlslPreviewFallback_=QStringLiteral("HLSL 不兼容，已回退 GLSL：%1").arg(package.error);
                    else {hlslPreviewPackage_=package.packagePath;hlslPreviewParameters_=plan.parameters;groups.first().graph=plan.graph;
                        result=VpyScriptBuilder::buildGroups(source,sourceFilter,groups);}
                }
            }
        }else hlslPreviewFallback_=QStringLiteral("自定义 VPY 或多时间组保留原处理顺序。");
    }
    hlslPreviewRetryGlSl_=false;
    if (!result.errors.isEmpty()) { setStatus(result.errors.join('\n'), true); return; }
    QString error;const QString path=writePreviewScript(&error,result.script);
    if(path.isEmpty()){setStatus(error,true);return;}
    vsScriptReady_ = false;
    vsTotalFrames_ = 0;
    vsFpsNumerator_ = 0;
    vsFpsDenominator_ = 0;
    requestedVsFrame_ = -1;
    lastVsFrame_ = -1;
    vsFramePending_ = false;
    processedPane_->setSurfaceActive(true);
    processedPane_->setBadge(QStringLiteral("VS · 加载中"));
    setStatus(QStringLiteral("正在通过 VSScript 载入处理链…"));
    if (!processedPlayer_->resetVideoOutput()) {
        processedPane_->setSurfaceActive(false);
        processedPane_->setPlaceholderText(processedPlayer_->lastError());
        setStatus(processedPlayer_->lastError(), true);
        return;
    }
    processedPlayer_->setMuted(true);
    routes_[0].previewScript=fullScript;
    frameServer_->loadScript(result.script, path);
}

void MainWindow::exportCurrentResult()
{
    if (!exportWindow_) {
        exportWindow_ = std::make_unique<ExportWindow>();
        connect(exportWindow_.get(), &ExportWindow::statusMessage, this, [this](const QString &message) {
            setStatus(message);
        });
        exportWindow_->setScriptBuilder([this](const QString &source) {
            const int index=exportWindow_->selectedRoute();
            if(index<0 || index>=routes_.size())return ScriptBuildResult{{},{},{QStringLiteral("所选路已移除，请重新选择。")}};
            const auto groups = index == routeIndex_ ? currentTimeGroups() : routes_[index].groups;
            const int group = exportWindow_->selectedTimeGroup();
            if (group >= 0 && groups.size() > 1)
                return VpyScriptBuilder::buildGroups(source, static_cast<SourceFilter>(sourceFilter_->currentData().toInt()), groups, group);
            if(index==routeIndex_)return currentScript(source);
            if(!routes_[index].preset.isEmpty()){return PresetStore::load(routes_[index].preset,source);}
            return VpyScriptBuilder::buildGroups(source,static_cast<SourceFilter>(sourceFilter_->currentData().toInt()),routes_[index].groups);
        });
    }
    QList<QStringList> groupNames;
    for (int i = 0; i < routes_.size(); ++i) {
        QStringList names;
        for (const auto &group : i == routeIndex_ ? currentTimeGroups() : routes_[i].groups) names << group.name;
        groupNames << names;
    }
    exportWindow_->setRoutes(groupNames, routeIndex_);
    exportWindow_->setCurrentSource(sourcePath_->text());
    if (sourcePlayer_->snapshot().duration100ns > 0) {
        const auto media = QJsonDocument::fromJson(sourcePlayer_->mediaInfo().toUtf8()).object();
        exportWindow_->setSourceStreams(media.value("streams").toArray());
    }
    exportWindow_->showNormal();
    exportWindow_->raise();
    exportWindow_->activateWindow();
}

void MainWindow::receiveExportCommand(const QString &command)
{
    if (!exportWindow_ || !exportWindow_->isVisible()) exportCurrentResult();
    exportWindow_->receiveExternalCommand(command);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if(!confirmProjectReplacement()){event->ignore();return;}
    const bool busy=(exportWindow_&&exportWindow_->isBusy())||(analysisPage_&&analysisPage_->exportBusy());
    if(busy){QMessageBox box(QMessageBox::Question,QStringLiteral("编码仍在继续"),QStringLiteral("独立编码进程不依赖界面。关闭界面后可以继续，重新打开导出窗口可重连。"),QMessageBox::NoButton,this);auto *background=box.addButton(QStringLiteral("后台继续并关闭界面"),QMessageBox::AcceptRole);auto *stop=box.addButton(QStringLiteral("停止编码并退出"),QMessageBox::DestructiveRole);box.addButton(QMessageBox::Cancel);box.exec();if(box.clickedButton()==stop){if(exportWindow_)exportWindow_->stopAll();if(analysisPage_)analysisPage_->stopExport();}else if(box.clickedButton()!=background){event->ignore();return;}}
    if (agentPage_) agentPage_->shutdown();
    for(auto *queue:findChildren<AgentTaskQueue*>())queue->cancelAll();
    if(!recoveryPath_.isEmpty())QFile::remove(recoveryPath_);
    if(exportWindow_)exportWindow_->close();QMainWindow::closeEvent(event);
}

void MainWindow::togglePlayback()
{
    if (pages_->currentIndex() == 1) { analysisPage_->togglePlayback(); return; }
    if (!sourcePlayer_)
        return;
    const bool wasPlaying = sourcePlayer_->snapshot().state == ThreeFpState::Playing;
    playing_ = wasPlaying ? !sourcePlayer_->pause() : sourcePlayer_->play();
    playButton_->setText(playing_ ? QStringLiteral("暂停") : QStringLiteral("播放"));
}

void MainWindow::seekTimeline(int sliderValue)
{
    pendingTimelineValue_ = sliderValue;
    if (!sourcePlayer_ || timelineSeekPending_ || timeline_->maximum() <= 0)
        return;

    const auto snap = sourcePlayer_->snapshot();
    if (snap.duration100ns <= 0 || decoderReopenPosition_ >= 0)
        return;

    const int value = std::exchange(pendingTimelineValue_, -1);
    const auto position = snap.duration100ns * value / timeline_->maximum();
    requestedVsFrame_ = -1;
    vsFramePending_ = false;
    processedPane_->setBadge(QStringLiteral("VS · 同步中"));
    timelineSeekGeneration_ = snap.timelineGeneration;
    timelineSeekPending_ = sourcePlayer_->seek(position);
}

void MainWindow::requestProcessedFrame(int frameIndex)
{
    if (!compareView_->routeDisplayed(0) || !vsScriptReady_ || vsFramePending_ || frameIndex < 0)
        return;
    requestedVsFrame_ = vsTotalFrames_ > 0 ? std::min(frameIndex, vsTotalFrames_ - 1) : frameIndex;
    vsFramePending_ = true;
    frameServer_->requestFrame(requestedVsFrame_, lastVsFrame_ < 0 ? 6 : 0);
}

QString MainWindow::writePreviewScript(QString *error,const QString &script) const
{
    const auto result = script.isEmpty()?currentScript():ScriptBuildResult{script,{},{}};
    if (!result.errors.isEmpty()) {
        if (error) *error = result.errors.join('\n');
        return {};
    }
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (!QDir().mkpath(directory)) {
        if (error) *error = QStringLiteral("无法创建脚本缓存目录：%1").arg(directory);
        return {};
    }
    const QString path = QDir(directory).filePath(QStringLiteral("preview.vpy"));
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(result.script.toUtf8()) < 0 || !file.commit()) {
        if (error) *error = QStringLiteral("无法写入预览脚本：%1").arg(file.errorString());
        return {};
    }
    return path;
}

void MainWindow::updatePlaybackState()
{
    if (!sourcePlayer_ || sourcePath_->text().isEmpty())
        return;
    const auto snap = sourcePlayer_->snapshot();
    for (auto &route : additionalRoutes_) route->sync(snap);
    for (auto &route : differenceRoutes_) route.preview->sync(snap);
    if (snap.videoWidth && snap.videoHeight) sourcePane_->setVideoSize(QSize(snap.videoWidth, snap.videoHeight));
    if (exportWindow_ && snap.duration100ns > 0 && exportProbeSource_ != sourcePath_->text()) {
        exportProbeSource_ = sourcePath_->text();
        const auto media = QJsonDocument::fromJson(sourcePlayer_->mediaInfo().toUtf8()).object();
        exportWindow_->setSourceStreams(media.value("streams").toArray());
    }
    if (decoderReopenPosition_ >= 0) {
        if (snap.state == ThreeFpState::Ready || snap.state == ThreeFpState::Paused) {
            const auto position = std::exchange(decoderReopenPosition_, -1);
            timelineSeekGeneration_ = snap.timelineGeneration;
            timelineSeekPending_ = sourcePlayer_->seek(position);
            if (!timelineSeekPending_) resumeAfterDecoderSwitch_ = false;
            decoderButton_->setEnabled(true);
        } else if (snap.state == ThreeFpState::Failed) {
            decoderReopenPosition_ = -1;
            resumeAfterDecoderSwitch_ = false;
            decoderButton_->setEnabled(true);
            setStatus(sourcePlayer_->lastError(), true);
        }
    }
    if (snap.decodedVideoFrames > 0)
        decoderButton_->setText(snap.decodeMode == 2 ? "3FP-HW" : "3FP-SW");
    if (sourceFpsNumerator_ <= 0 && snap.duration100ns > 0) {
        const auto media = QJsonDocument::fromJson(sourcePlayer_->mediaInfo().toUtf8()).object();
        for (const auto &value : media.value("streams").toArray()) {
            const auto stream = value.toObject();
            if (stream.value("type") != "video") continue;
            sourceFpsNumerator_ = stream.value("averageFrameRateNumerator").toInteger();
            sourceFpsDenominator_ = stream.value("averageFrameRateDenominator").toInteger();
            if (sourceFpsNumerator_ > 0 && sourceFpsDenominator_ > 0) {
                sourceTotalFrames_ = int(frameAtPosition100ns(snap.duration100ns, INT_MAX,
                    sourceFpsNumerator_, sourceFpsDenominator_) + 1);
                updateTimeGroupBounds();
            }
            break;
        }
    }
    if(snap.state==ThreeFpState::Ready || snap.state==ThreeFpState::Paused || snap.state==ThreeFpState::Playing)applyPlayerRange();
    if (sourcePrimePending_ && snap.state != ThreeFpState::Opening) {
        updateParameterInputSize();
        if (snap.decodedVideoFrames > 0) {
            sourcePrimePending_ = false;
        } else if (!sourcePrimeStarted_ &&
                   (snap.state == ThreeFpState::Ready || snap.state == ThreeFpState::Paused)) {
            sourcePrimeStarted_ = sourcePlayer_->seekFrame(0);
        }
    }
    if (snap.duration100ns > 0) {
        positionLabel_->setText(formatTime(snap.position100ns));
        durationLabel_->setText(formatTime(snap.duration100ns));
        if (!timelinePressed_ && !timelineSeekPending_ && pendingTimelineValue_ < 0) {
            const QSignalBlocker blocker(timeline_);
            timeline_->setValue(static_cast<int>(snap.position100ns * timeline_->maximum() / snap.duration100ns));
        }
    }
    if (timelineSeekPending_ && snap.timelineGeneration != timelineSeekGeneration_) {
        timelineSeekPending_ = false;
        if (std::exchange(resumeAfterDecoderSwitch_, false)) sourcePlayer_->play();
        if (pendingTimelineValue_ >= 0)
            seekTimeline(pendingTimelineValue_);
    }
    playing_ = snap.state == ThreeFpState::Playing;
    const bool higherFps = vsFpsNumerator_ > 0 && sourceFpsNumerator_ > 0 &&
        vsFpsNumerator_ * sourceFpsDenominator_ > sourceFpsNumerator_ * vsFpsDenominator_;
    stateTimer_->setInterval(playing_ && higherFps
        ? std::clamp<int>(int(500 * vsFpsDenominator_ / vsFpsNumerator_), 4, 33) : 33);
    playButton_->setText(playing_ ? QStringLiteral("暂停") : QStringLiteral("播放"));
    const auto sourceFrame = frameAtPosition100ns(
        snap.position100ns, sourceTotalFrames_, sourceFpsNumerator_, sourceFpsDenominator_);
    const auto vsTarget = frameAtPosition100ns(
        snap.position100ns, vsTotalFrames_, vsFpsNumerator_, vsFpsDenominator_);
    if (!timelineSeekPending_ && !vsFramePending_ && snap.frameIndex >= 0 &&
        vsTarget >= 0 && vsTarget != lastVsFrame_)
        requestProcessedFrame(static_cast<int>(vsTarget));
    frameStatus_->setText(QStringLiteral("源帧 %1  |  VS 帧 %2  |  %3×%4  |  %5-bit  |  3FP API %6")
        .arg(sourceFrame >= 0 ? QString::number(sourceFrame) : QStringLiteral("--(待 VPY 定位)"))
        .arg(lastVsFrame_ >= 0 ? QString::number(lastVsFrame_) : QStringLiteral("--"))
        .arg(snap.videoWidth).arg(snap.videoHeight).arg(snap.videoOutputBitDepth).arg(api_.apiVersion()));
}

void MainWindow::updatePixel(ThreeFpPlayer *player, PreviewPane *pane, int x, int y)
{
    ThreeFpPixelProbe sample{};
    if (!player->samplePixel(x, y, sample)) {
        pane->setPixelText({});
        return;
    }
    const auto maxCode = (1u << std::min(sample.outputBitDepth, 16u)) - 1u;
    pane->setPixelText(QStringLiteral("(%1, %2)  RGB %3 %4 %5  |  %6 %7 %8")
        .arg(x).arg(y).arg(qRound(sample.red * maxCode)).arg(qRound(sample.green * maxCode)).arg(qRound(sample.blue * maxCode))
        .arg(sample.red, 0, 'f', 4).arg(sample.green, 0, 'f', 4).arg(sample.blue, 0, 'f', 4));
}

void MainWindow::setStatus(const QString &text, bool error)
{
    if (!taskStatus_)
        return;
    if(taskStatus_->text()==text)return;
    taskStatus_->setText(text);taskStatus_->show();taskStatusTimer_->start();
    taskStatus_->setStyleSheet(error ? QStringLiteral("color:#b10e1e;") : QString());
}

}
