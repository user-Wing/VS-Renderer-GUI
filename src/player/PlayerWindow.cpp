#include "runtime/PortableLayout.h"
#include "ui/ShortcutTable.h"
#include "player/PlayerBuiltinProfiles.h"
#include "player/PlayerWindow.h"
#include "player/TimelineThumbnail.h"
#include "player/PlayerShortcuts.h"
#include <QClipboard>
#include <QMimeData>
#include <QBuffer>
#include <QKeySequence>
#include <QImageReader>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include "player/PlayerAiSubtitles.h"
#include "bluray/BlurayCatalog.h"
#include "player/PlayerInfoPanel.h"
#include "player/PlayerChromePanel.h"
#include "player/PlayerIdleGuide.h"
#include "player/PlayerDiscMenu.h"
#include "player/PlayerTracks.h"
#include "backend/ThreeFpPlayer.h"
#include "backend/LavPlayback.h"
#include "backend/FrameTimeline.h"
#include "graph/PresetStore.h"
#include "graph/HlslPreview.h"
#include "render/ShaderPackage.h"
#include "ui/PreviewPane.h"
#include "player/PlayerSubtitles.h"
#include "player/PlayerNetworkInput.h"
#include "player/PlayerCache.h"
#include "player/PlayerLanguage.h"
#include "player/PlayerImage.h"
#include "player/PlayerAudioMetadata.h"
#include "player/PlayerImageTools.h"
#include "player/PlayerAssociations.h"
#include <QCryptographicHash>
#include <QSplitter>
#include <QWheelEvent>
#include <QRegularExpression>
#include <QScreen>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QMoveEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QToolButton>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QTimer>
#include <QUrl>
#include <QContextMenuEvent>
#include <QToolTip>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <climits>

namespace vsr {
namespace {
QString timeText(qint64 ticks) {
    const auto ms = std::max<qint64>(0, ticks / 10000);
    return QString("%1:%2:%3.%4").arg(ms / 3600000, 2, 10, QChar('0')).arg(ms / 60000 % 60, 2, 10, QChar('0')).arg(ms / 1000 % 60, 2, 10, QChar('0')).arg(ms % 1000, 3, 10, QChar('0'));
}

}
class ChapterTimeline final : public QSlider {
public:
    explicit ChapterTimeline(QWidget *parent) : QSlider(Qt::Horizontal, parent) { setRange(0, 100000); setMouseTracking(true); }

protected:
    int valueAt(const QPointF &point) const {
        QStyleOptionSlider option;initStyleOption(&option);const auto groove=style()->subControlRect(QStyle::CC_Slider,&option,QStyle::SC_SliderGroove,this);const auto handle=style()->subControlRect(QStyle::CC_Slider,&option,QStyle::SC_SliderHandle,this);
        return QStyle::sliderValueFromPosition(minimum(),maximum(),qRound(point.x())-groove.left()-handle.width()/2,qMax(1,groove.width()-handle.width()),option.upsideDown);
    }
    void mousePressEvent(QMouseEvent *event) override {
        if(event->button()!=Qt::LeftButton){QSlider::mousePressEvent(event);return;}setSliderDown(true);setValue(valueAt(event->position()));event->accept();
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if(event->button()!=Qt::LeftButton){QSlider::mouseReleaseEvent(event);return;}setValue(valueAt(event->position()));setSliderDown(false);event->accept();
    }
    void paintEvent(QPaintEvent *event) override {
        QSlider::paintEvent(event); const auto duration = property("duration").toLongLong();
        const auto chapters = property("chapters").toJsonArray(); if (duration <= 0) return;
        QStyleOptionSlider option; initStyleOption(&option);
        const auto groove = style()->subControlRect(QStyle::CC_Slider, &option, QStyle::SC_SliderGroove, this);
        QPainter painter(this); painter.setPen(QPen(QColor("#8ab7ff"), 2));
        for (const auto &value : chapters) {
            const auto chapter = value.toObject();
            const int x = groove.left() + static_cast<int>(chapter.value("start100ns").toDouble() / duration * groove.width());
            painter.setBrush(QColor("#8ab7ff"));
            painter.drawPolygon(QPolygon{QPoint(x-4,groove.center().y()-5),QPoint(x+4,groove.center().y()-5),QPoint(x,groove.center().y()+2)});
        }
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if(isSliderDown() && (event->buttons() & Qt::LeftButton)){setValue(valueAt(event->position()));event->accept();}else QSlider::mouseMoveEvent(event); const auto duration = property("duration").toLongLong();
        const auto chapters = property("chapters").toJsonArray(); if (duration <= 0) return;
        for (const auto &value : chapters) { const auto chapter = value.toObject();
            if (std::abs(event->position().x() - chapter.value("start100ns").toDouble() / duration * width()) < 8)
                QToolTip::showText(event->globalPosition().toPoint(), chapter.value("title").toString(), this);
        }
    }
};
PlayerWindow::PlayerWindow(bool standby) {
    auto darkPalette=palette();darkPalette.setColor(QPalette::Window,QColor("#202124"));
    darkPalette.setColor(QPalette::WindowText,QColor("#e8eaed"));setPalette(darkPalette);setAutoFillBackground(true);
    const QString configPath = vsr::playerConfigFile();
#ifdef VSR_LITE_PLAYER
    const bool newConfiguration = qEnvironmentVariableIntValue("VSR_PLAYER_NEW_CONFIG") == 1 || !QFileInfo::exists(configPath);
    const auto descriptions=QDir(QFileInfo(configPath).absolutePath()).filePath("preset-descriptions.json");
    if(!QFileInfo::exists(descriptions))QFile::copy(QDir(QCoreApplication::applicationDirPath()).filePath("preset-descriptions.json"),descriptions);
#endif
    settings_ = std::make_unique<QSettings>(configPath, QSettings::IniFormat);
    history_ = std::make_unique<QSettings>(QFileInfo(configPath).dir().filePath("history/playback.ini"), QSettings::IniFormat);
    if (!settings_->value("history/migrated",false).toBool()) {
        for (const auto &key : settings_->allKeys())
            if ((key.startsWith("positions/") || key.startsWith("tracks/")) && !history_->contains(key))
                history_->setValue(key, settings_->value(key));
        history_->sync();
        if (history_->status()==QSettings::NoError) settings_->setValue("history/migrated",true);
    }
    migratePlayerShortcuts(*settings_);
    language_=std::make_unique<PlayerLanguage>(settings_->value("basic/language","zh_CN").toString());
    if (!settings_->contains("player/core")) settings_->setValue("player/core","3FP");
#ifdef VSR_LITE_PLAYER
    if (!settings_->contains("player/animeStage")) settings_->setValue("player/animeStage",5);
#endif
#ifndef VSR_LITE_PLAYER
    if(settings_->value("theme/latinFont").toString()=="Segoe UI")settings_->setValue("theme/latinFont","Comic Sans MS");
#endif
    const QVariantMap defaults{{"basic/language","zh_CN"},{"basic/autoplay",true},{"theme/chineseFont","Microsoft YaHei UI"},{"theme/latinFont","Comic Sans MS"},{"theme/background","#202124"},{"theme/opacity",100},{"playback/remember",true},{"playback/multithread",true},{"playback/arrows","seconds"},{"playback/ctrlSeconds",10},{"playback/ctrlAltSeconds",60},{"cache/path",QString()},{"decode/video",settings_->value("player/core","3FP")},{"decode/audio",settings_->value("player/core","3FP")},{"player/renderer","VS"},{"player/animeStage",0},{"player/speed",1.0},{"player/volume",100},{"player/muted",false},{"performance/predecode",true},{"performance/cpu",100},{"performance/gpu",100},{"performance/ram",50},{"performance/vram",50},{"performance/frames",8},{"performance/resizeBeforeEnhance",false},{"player/wheel","volume"},{"decode/mode",2},{"decode/output",QString()},{"render/upscale",4},{"render/downscale",4},{"render/antiring",true},{"subtitle/visible",true},{"subtitle/style/font","Comic Sans MS"},{"subtitle/style/size",36},{"subtitle/style/color","#ffffff"},{"subtitle/style/outlineColor","#000000"},{"subtitle/style/shadowColor","#000000"},{"subtitle/style/outline",2},{"subtitle/style/shadow",2},{"subtitle/style/alignment",2},{"subtitle/style/margin",48},{"subtitle/style/left",40},{"subtitle/style/right",40},{"subtitle/style/scaleX",100},{"subtitle/style/scaleY",100},{"subtitle/style/spacing",0}};
    for(auto it=defaults.begin();it!=defaults.end();++it)if(!settings_->contains(it.key()))settings_->setValue(it.key(),it.value());
    if(!settings_->value("render/threeStage",false).toBool()){
        settings_->setValue("render/upscale",settings_->value("render/d3d11Upscale",7));
        settings_->setValue("render/secondUpscale",4);
        settings_->setValue("render/downscale",settings_->value("render/d3d11Downscale",settings_->value("render/downscale",4)));
        settings_->setValue("render/threeStage",true);
    }
    if(settings_->value("color/engine",0).toInt()==2)settings_->setValue("color/engine",0);
    if(settings_->value("player/animePresetLayout",0).toInt()<2){
        settings_->setValue("player/animeStage",legacyAnimeStage(settings_->value("player/animeStage",5).toInt()));
        QStringList stages;
        for(const auto &value:settings_->value("player/animeStages",defaultAnimeStages()).toStringList()){
            const auto stage=QString::number(legacyAnimeStage(value.toInt()));
            if(!stages.contains(stage))stages<<stage;
        }
        settings_->setValue("player/animeStages",stages);
        const QFileInfo oldPreset(settings_->value("player/preset").toString());
        const auto builtin=QDir(PresetStore::directory()).filePath("builtin");
        const int stage=builtinAnimeStage(oldPreset.fileName());
        if(oldPreset.absolutePath()==builtin && stage>=0)settings_->setValue("player/preset",QDir(builtin).filePath(builtinAnimeFiles()[stage]));
        if(settings_->value("render/secondUpscale",4).toInt()<0)settings_->setValue("render/secondUpscale",4);
        if(settings_->value("render/upscale",4).toInt()==11 || settings_->value("render/upscale",4).toInt()==12)settings_->setValue("render/upscale",4);
        settings_->setValue("player/animePresetLayout",2);
    }
#ifdef VSR_LITE_PLAYER
    if (newConfiguration) {
        settings_->setValue("player/core","3FP");settings_->setValue("decode/video","3FP");settings_->setValue("decode/audio","3FP");
        settings_->setValue("player/renderer","VS");settings_->setValue("player/interpolationAuto",false);settings_->setValue("color/engine",0);
    } else {
        if (settings_->value("player/core").toString() != "3FP") settings_->setValue("player/core","3FP");
        if (settings_->value("decode/video").toString() != "3FP") settings_->setValue("decode/video","3FP");
        if (settings_->value("decode/audio").toString() != "3FP") settings_->setValue("decode/audio","3FP");
        if (settings_->value("player/renderer").toString() != "VS") settings_->setValue("player/renderer","VS");
        if (settings_->value("color/engine").toInt() != 0) settings_->setValue("color/engine",0);
        if (settings_->value("player/interpolationAuto").toBool()) settings_->setValue("player/interpolationAuto",false);
        const int stage=settings_->value("player/animeStage",5).toInt();
        if (stage < 0 || stage > 10) settings_->setValue("player/animeStage",5);
    }
    if(settings_->value("render/anime4kFast",false).toBool())settings_->setValue("player/animeStage",1);
    settings_->remove("render/anime4kFast");
    const auto nativeAnimeFiles=builtinAnimeFiles();
    settings_->setValue("player/preset",QDir(PresetStore::directory()).filePath("builtin/"+(settings_->value("player/animeAuto",false).toBool()?QString("Anime.vpy"):nativeAnimeFiles[std::clamp(settings_->value("player/animeStage",5).toInt(),0,10)])));
    settings_->sync();
#endif
    preset_=settings_->value("player/preset").toString();
#ifdef VSR_LITE_PLAYER
    qualityStage_=initialQualityStage();
#else
    if (!QFileInfo::exists(preset_) && profile()!="Anime") preset_.clear();
#endif
    interpolationAuto_=interpolationStage()>=0 && settings_->value("player/interpolationAuto",false).toBool();
    subtitleVisible_=settings_->value("subtitle/visible",true).toBool();
    setWindowTitle("VS Player"); resize(1280, 760); setMinimumSize(420, 160); setAcceptDrops(true);
    setStyleSheet(QStringLiteral(
        "QMainWindow,QDialog,QWidget{background:#202124;color:#e8eaed;}"
        "QPushButton,QComboBox,QLineEdit,QDoubleSpinBox{background:#303238;border:1px solid #50535a;border-radius:3px;padding:4px;}"
        "QPushButton:hover,QComboBox QAbstractItemView::item:hover{background:#426da7;}"
        "QPushButton:checked{background:#507fbd;} QSlider::groove:horizontal{height:4px;background:#555;}"
        "QSlider::sub-page:horizontal{background:#8ab4f8;} QSlider::handle:horizontal{background:#e5e7eb;width:10px;margin:-4px 0;border-radius:5px;}"
        "QMenu{background:#292b30;border:1px solid #555;} QMenu::item{padding:6px 36px 6px 12px;} QMenu::right-arrow{width:8px;height:8px;margin-right:8px;} QMenu::item:selected{background:#426da7;}"));
    setProperty("playerBaseStyle",styleSheet());
    auto *central = new QWidget(this); auto *layout = new QVBoxLayout(central); layout->setContentsMargins(0, 0, 0, 2); layout->setSpacing(4); setCentralWidget(central);
    pane_ = new PreviewPane("VS Player", "VS", central); pane_->setChromeVisible(false); pane_->setPlaceholderText({}); videoSplit_=new QSplitter(Qt::Horizontal,central);videoSplit_->setObjectName("playerVideoSplit");videoSplit_->addWidget(pane_);layout->addWidget(videoSplit_,1);
    hidden_ = new QWidget(central); hidden_->setAttribute(Qt::WA_NativeWindow); hidden_->resize(320, 180); hidden_->hide();
    if(!settings_->contains("audio/renderer"))settings_->setValue("audio/renderer",settings_->value("decode/audio","3FP").toString()=="LAV"?"DirectShow":"3FP");
#ifdef VSR_LITE_PLAYER
    settings_->setValue("audio/renderer","3FP");
#endif
    clock_ = std::make_unique<ThreeFpPlayer>(api_, hidden_); output_ = std::make_unique<ThreeFpPlayer>(api_, pane_->surface()); output_->setMuted(true); clock_->setAutomaticHdr(true); output_->setAutomaticHdr(true);
    server_ = std::make_unique<VapourSynthFrameServer>(nullptr,false);
    network_=std::make_unique<PlayerNetworkInput>();
    connect(network_.get(),&PlayerNetworkInput::ready,this,[this](const QString &url){mediaInput_=url;openMedia();});
    connect(network_.get(),&PlayerNetworkInput::errorOccurred,this,[this](const QString &message){autoPlay_=false;setError(message);});
    subtitles_ = std::make_unique<PlayerSubtitles>();
    connect(subtitles_.get(), &PlayerSubtitles::status, this, &PlayerWindow::showStatus);
    connect(subtitles_.get(), &PlayerSubtitles::errorOccurred, this, &PlayerWindow::setError);
    connect(subtitles_.get(), &PlayerSubtitles::imageReady, this, [this](const QImage &image) {
        if(audioMode_){if(!externalSubtitle_.isEmpty() || !externalSecondarySubtitle_.isEmpty()){audioSubtitle_->setGeometry(pane_->surface()->rect());auto pixmap=QPixmap::fromImage(image);pixmap.setDevicePixelRatio(pane_->surface()->devicePixelRatioF());audioSubtitle_->setPixmap(pixmap);audioSubtitle_->show();audioSubtitle_->raise();}return;}
        if (madvrMode()) { if(lav_) lav_->setSubtitle(image); } else (direct_?clock_:output_)->setSubtitle(image);
    });
    pane_->surface()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(pane_->surface(), &QWidget::customContextMenuRequested, this, [this](const QPoint &at) { showContextMenu(pane_->surface()->mapToGlobal(at)); });
    info_ = new PlayerInfoPanel(pane_->surface());info_->hide();
    audioInfo_=new PlayerInfoPanel(pane_->surface());audioInfo_->setObjectName("playerAudioInfoPanel");audioInfo_->setRightSide(true);audioInfo_->hide();
    auto *audioMode=static_cast<PlayerInfoPanel *>(info_)->audioMode();audioMode->setCurrentIndex(settings_->value("info/audioDetailed",false).toBool()?1:0);
    connect(audioMode,&QComboBox::currentIndexChanged,this,[this](int index){settings_->setValue("info/audioDetailed",index==1);updateInfo();});
    fullscreenTitle_=new PlayerChromePanel(central);fullscreenTitle_->setObjectName("playerFullscreenTitle");
    auto *titleLayout=new QHBoxLayout(fullscreenTitle_);fullscreenTitleText_=new QLabel(fullscreenTitle_);titleLayout->addWidget(fullscreenTitleText_,1);
    auto *exitFullscreen=new QPushButton(tr("退出全屏"),fullscreenTitle_);exitFullscreen->setObjectName("playerExitFullscreen");titleLayout->addWidget(exitFullscreen);connect(exitFullscreen,&QPushButton::clicked,this,&PlayerWindow::toggleFullscreen);fullscreenTitle_->hide();
    lyricLabel_=new QLabel(pane_->surface());lyricLabel_->setObjectName("playerLyrics");lyricLabel_->setAttribute(Qt::WA_NativeWindow);lyricLabel_->setTextFormat(Qt::PlainText);lyricLabel_->setAlignment(Qt::AlignCenter);lyricLabel_->setWordWrap(true);lyricLabel_->setAttribute(Qt::WA_TransparentForMouseEvents);lyricLabel_->setStyleSheet("background:rgba(0,0,0,160);color:white;padding:8px;font-size:20px;");lyricLabel_->hide();
    audioSubtitle_=new QLabel(pane_->surface());audioSubtitle_->setObjectName("playerAudioSubtitle");audioSubtitle_->setAttribute(Qt::WA_TransparentForMouseEvents);audioSubtitle_->setStyleSheet("background:transparent;");audioSubtitle_->hide();
    dragHint_=new QLabel(pane_->surface());dragHint_->setObjectName("playerDropHint");dragHint_->setAttribute(Qt::WA_NativeWindow);dragHint_->setAttribute(Qt::WA_TransparentForMouseEvents);dragHint_->setStyleSheet("background:#1d334d;color:#ffffff;padding:16px;border:1px solid #6da8ec;border-radius:8px;");dragHint_->hide();
    resetZoom_=new QPushButton(tr("还原画面"),pane_->surface());resetZoom_->setObjectName("playerResetZoom");resetZoom_->setAttribute(Qt::WA_NativeWindow);resetZoom_->move(8,8);resetZoom_->hide();
    interpolationWarning_=new QLabel(tr("补帧性能不足，建议关闭补帧。"),pane_->surface());interpolationWarning_->setObjectName("playerInterpolationWarning");interpolationWarning_->setAttribute(Qt::WA_NativeWindow);interpolationWarning_->setAttribute(Qt::WA_TransparentForMouseEvents);interpolationWarning_->setStyleSheet("background:#3d2f15;color:#ffd780;padding:8px;border:1px solid #b98d38;");interpolationWarning_->move(12,12);interpolationWarning_->hide();
    resetZoom_->setToolTip(tr("恢复默认适配比例，并清除拖动偏移"));
    connect(resetZoom_,&QPushButton::clicked,this,[this]{pane_->adoptView(1,0,0);emit pane_->viewChanged(1,0,0);});
    timeline_ = new ChapterTimeline(this); timeline_->setObjectName("playerTimeline");
    new TimelineThumbnail(timeline_,[this]{return source_;},[this]{return timeline_->property("duration").toLongLong();},[this]{return !imageMode_&&!audioMode_&&!networkSource()&&settings_->value("playback/thumbnails",true).toBool();},this);
    controls_=new PlayerChromePanel(central);controls_->setObjectName("playerControls");auto *transport=new QVBoxLayout(controls_);transport->setContentsMargins(0,0,0,0);transport->setSpacing(4);layout->addWidget(controls_);buildTransport(transport);
    message_ = new QLabel(controls_); message_->setObjectName("playerStatus"); message_->setContentsMargins(8, 0, 8, 0); message_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed); message_->setFixedHeight(message_->fontMetrics().height()+4);message_->setProperty("minimalControl",true);transport->addWidget(message_);statusTimer_=new QTimer(this);statusTimer_->setSingleShot(true);statusTimer_->setInterval(3000);connect(statusTimer_,&QTimer::timeout,this,[this]{message_->clear();message_->setToolTip({});});
    buildPlaylist(central);
    imageTools_=new PlayerImageTools(pane_,central);layout->insertWidget(0,imageTools_);
    connect(imageTools_,&PlayerImageTools::errorOccurred,this,&PlayerWindow::setError);
    connect(imageTools_,&PlayerImageTools::statusChanged,this,&PlayerWindow::showStatus);
    connect(imageTools_,&PlayerImageTools::cubeRequested,this,&PlayerWindow::loadCube);
    connect(imageTools_,&PlayerImageTools::imageRemoved,this,[this](const QString &path){
        if(source_!=path)return;
        const int index=files_.indexOf(path);files_.removeAll(path);
        if(!files_.isEmpty()){openFile(files_[std::clamp(index,0,int(files_.size())-1)]);return;}
        imageLoader_->cancel();source_.clear();imageMode_=ready_=false;pane_->setImage({});pane_->setSurfaceActive(false);pane_->setPlaceholderText(tr("图片已移入回收站"));imageTools_->setSource({});infoVisible_=false;info_->hide();resetZoom_->hide();setWindowTitle("VS Player");showStatus(tr("图片已移入回收站"));updatePlaylist();
    });
    imageLoader_=std::make_unique<PlayerImage>();
    imageAnimation_=new QTimer(this);imageAnimation_->setInterval(100);connect(imageAnimation_,&QTimer::timeout,this,[this]{if(!imageMode_ || !playing_ || imagePages_<2 || imagePagePending_)return;imagePage_=(imagePage_+1)%imagePages_;imagePagePending_=true;imageLoader_->openPage(source_,imagePage_);});

    connect(imageLoader_.get(),&PlayerImage::loaded,this,[this](const QImage &image){
        if(!imageMode_)return;
        imagePagePending_=false;setProperty("imageAnimationPage",imagePage_);
        if(imagePages_>1 && playing_ && !imageAnimation_->isActive())imageAnimation_->start();
        clip_.width=image.width();clip_.height=image.height();ready_=true;
        pane_->setImage(image);pane_->surface()->setFocus();
        imageTools_->setReady(true);
        rendererBadge_->setText("Image");videoBadge_->setText(QFileInfo(source_).suffix().toUpper());audioBadge_->setText("—");decoderBadge_->setText(QFileInfo(source_).suffix().compare("avif",Qt::CaseInsensitive)==0?"libavif / dav1d":"Image");hdrBadge_->setText("—");
        showStatus(tr("打开文件：%1").arg(QFileInfo(source_).fileName()));
        updateInfo();
    });
    connect(imageLoader_.get(),&PlayerImage::failed,this,[this](const QString &error){if(imageMode_){imageAnimation_->stop();imagePagePending_=false;playing_=false;const auto message=tr("图片解码失败：%1").arg(error);setError(message);pane_->setPlaceholderText(message);}});
    chromeTimer_=new QTimer(this);chromeTimer_->setInterval(100);connect(chromeTimer_,&QTimer::timeout,this,&PlayerWindow::updateChrome);
    connect(clock_.get(), &ThreeFpPlayer::errorOccurred, this, &PlayerWindow::setError);
    connect(output_.get(), &ThreeFpPlayer::errorOccurred, this, &PlayerWindow::setError);
    connect(server_.get(), &VapourSynthFrameServer::initialized, this, [this](bool ok) {
        if (!ok && !imageMode_ && !madvrMode() && !networkSource() && !direct_) { setError(server_->errorString()); return; }
          if (!deferred_.isEmpty()) { const auto path = deferred_; const auto subtitle=deferredSubtitle_;const int slot=deferredSubtitleSlot_;const auto audio=deferredAudio_; deferred_.clear(); deferredSubtitle_.clear();deferredAudio_.clear(); openFile(path); if(!subtitle.isEmpty())attachSubtitle(subtitle,slot);if(!audio.isEmpty())attachAudio(audio); }
          else if(ok && !direct_ && !source_.isEmpty())refreshScript();
    });
    connect(server_.get(), &VapourSynthFrameServer::errorOccurred, this, [this](const QString &error) { if(imageMode_ || madvrMode() || direct_) return; if(advanceInterpolation())return; ready_ = pending_ = false; autoPlay_ = false; clock_->pause(); if (lav_) lav_->pause(); playing_ = false; setError(error); });
    connect(server_.get(), &VapourSynthFrameServer::scriptLoaded, this, [this](const VapourSynthClipInfo &clip, const VapourSynthClipInfo &) {
        if(imageMode_ || madvrMode() || direct_) return;
        if(!hlslParameters_.isEmpty()){
            const auto size=hlslOutputSize(hlslParameters_,QSize(clip.width,clip.height));
            if(size.isEmpty() || !hlslAspectCompatible(hlslParameters_,QSize(clip.width,clip.height),size) || !output_->setCustomShader(customShaderPackage_,size.width(),size.height())){
                hlslFailed_=true;hlslFallback_=tr("HLSL 输出不兼容，已回退原 VPY。");customShaderPackage_.clear();hlslParameters_.clear();refreshScript();return;
            }
        }
        clip_ = clip; ready_ = true; pending_ = false; requested_ = lastFrame_ = -1; pane_->setVideoSize(QSize(clip.width, clip.height)); pane_->setSurfaceActive(true); if(resumeAt_<0)requestFrame(frameAtPosition100ns(position(), clip.totalFrames, clip.fpsNumerator, clip.fpsDenominator));
    });
    connect(server_.get(), &VapourSynthFrameServer::frameReady, this, [this](const VapourSynthFrame &frame) {
        pending_ = false;
        if (!ready_ || seekPending_ || frame.frameIndex != requested_) return;
        if(imageMode_ || madvrMode() || direct_) return;
        if (playing_ && lastFrame_ >= 0 && frame.frameIndex > lastFrame_ + 1) skippedFrames_ += frame.frameIndex - lastFrame_ - 1;
        const double milliseconds=frameTimer_.isValid()?frameTimer_.elapsed():0;
        frameMilliseconds_=submittedFrames_?frameMilliseconds_*.9+milliseconds*.1:milliseconds;
        ++submittedFrames_; displayedFrame_=frame;
        if(!customShaderPackage_.isEmpty() && (frame.colorTransfer==16 || frame.colorTransfer==18 || frame.colorMatrix==9 || frame.colorMatrix==10 || (frame.colorPrimaries!=1 && frame.colorPrimaries!=2))){
            hlslFailed_=true;hlslFallback_=tr("当前色彩设置不兼容 HLSL 预览，已回退 GLSL。");customShaderPackage_.clear();hlslParameters_.clear();refreshScript();return;
        }
        if (!output_->submitFrame(frame)) {
            if(!customShaderPackage_.isEmpty()){hlslFailed_=true;hlslFallback_=tr("HLSL 执行失败，已回退 GLSL：%1").arg(output_->lastError());customShaderPackage_.clear();hlslParameters_.clear();refreshScript();return;}
            setError(output_->lastError());return;
        }
        lastFrame_ = static_cast<int>(frame.frameIndex);
        preindexDisc();
        showStatus(hlslFallback_.isEmpty()?tr("打开文件：%1").arg(QFileInfo(source_).fileName()):hlslFallback_);
        if (autoPlay_ && seekUiTarget_<0 && (lav_ || clock_->snapshot().state == ThreeFpState::Ready || clock_->snapshot().state == ThreeFpState::Paused)) { togglePlayback(); if (playing_) autoPlay_ = false; }
        const int target=frameAtPosition100ns(position(),clip_.totalFrames,clip_.fpsNumerator,clip_.fpsDenominator);
        if(playing_ && frame.frameIndex+1<clip_.totalFrames && frame.frameIndex<target)requestFrame(target);
    });
    bluetoothTimer_=new QTimer(this);bluetoothTimer_->setInterval(5000);
    connect(bluetoothTimer_,&QTimer::timeout,this,[this]{if(settings_->value("audio/bluetoothLowLatency",false).toBool() && ready_ && !imageMode_)applyAudioEffects();});
    connect(pane_, &PreviewPane::viewChanged, this, [this](float z, float x, float y) { resetZoom_->setVisible(z!=1 || x!=0 || y!=0);if(resetZoom_->isVisible())resetZoom_->raise();if(imageMode_){pane_->adoptView(z,x,y);updateInfo();return;}suspendQualityCheck();if(!madvrMode()) (direct_?clock_:output_)->setView(z, x, y); });
    connect(pane_, &PreviewPane::redrawRequested, this, [this] { if(imageMode_){pane_->surface()->update();return;}if(madvrMode()) { if(lav_) { const auto size=pane_->surface()->size()*pane_->surface()->devicePixelRatioF();lav_->resizeVideo(size.width(),size.height()); } } else (direct_?clock_:output_)->redraw();
        if(ready_)suspendQualityCheck();if((!direct_ || (nativeAnime_ && qualityStage_!=4 && qualityStage_!=5)) && !profile().isEmpty() && interpolationStage()<0 && superInterpolationStage()<0 && ready_ && !networkSource())profileResize_->start(); });
    ensureProfiles();
    const auto guidePath=
#ifdef VSR_LITE_PLAYER
        QDir(QFileInfo(settings_->fileName()).absolutePath()).filePath("preset-descriptions.json");
#else
        QDir(PresetStore::directory()).filePath("preset-descriptions.json");
#endif
    idleGuide_=new PlayerIdleGuide(pane_,controls_,timeline_,guidePath);
    nativeAnime_=nativeBuiltinCompatible();
    const auto customShader=settings_->value("render/customShader").toString();
    if(!customShader.isEmpty()){const auto package=ShaderPackage::prepare(customShader,QDir(customShaderDirectory()).filePath("cache"));customShaderPackage_=package.packagePath;if(!package.error.isEmpty())setError(package.error);else {preset_.clear();nativeAnime_=false;qualityStage_=5;}}
    profileResize_=new QTimer(this);profileResize_->setSingleShot(true);profileResize_->setInterval(350);
    connect(profileResize_,&QTimer::timeout,this,[this]{if((!direct_ || (nativeAnime_ && qualityStage_!=4 && qualityStage_!=5)) && !source_.isEmpty() && !profile().isEmpty() && !media_.isEmpty() && (nativeAnime_ || profileTarget()!=profileSize_)) {refreshScript();}});
    applySettings(false);
    if(overlayChrome_)resize(width(),height()+controls_->sizeHint().height());
    qApp->installEventFilter(this);
    timer_ = new QTimer(this); timer_->setTimerType(Qt::PreciseTimer);timer_->setInterval(interpolationStage()>=0?4:10); connect(timer_, &QTimer::timeout, this, &PlayerWindow::updateState);
    if (!standby) resumeStandby();
}
void PlayerWindow::resumeStandby() {
    settings_->sync();
    timer_->start();
    chromeTimer_->start();
    bluetoothTimer_->start();
}
PlayerWindow::~PlayerWindow() { if(bitrateProbe_){bitrateProbe_->disconnect(this);bitrateProbe_->kill();bitrateProbe_->waitForFinished(1000);delete bitrateProbe_;bitrateProbe_=nullptr;}if(aiSubtitles_)aiSubtitles_->stop();qApp->removeEventFilter(this); timer_->stop();stopDiscIndexing();timelinePreview_->stop();savePosition(); settings_->sync(); network_->cancel(); discMenu_.reset(); subtitles_.reset(); lav_.reset(); clock_->stop(); server_.reset(); network_.reset(); output_.reset(); clock_.reset(); }
void PlayerWindow::moveEvent(QMoveEvent *event){QMainWindow::moveEvent(event);if(chromeTimer_){layoutChrome();layoutInfoPanels();}}
bool PlayerWindow::openFile(const QString &input) {
    if(blurayGroups_.value(input)=="menu" && !discRoot_.isEmpty()){returnToDiscMenu();return true;}
    if(discMenu_ && discMenu_->active()){discMenu_->close(discSurface_);discSurface_=nullptr;}
    lastStatus_.clear();showStatus({});timeline_->setEnabled(true);
    decoderBadge_->setEnabled(true);decoderBadge_->setToolTip(tr("切换 3FP 硬件 / 软件解码"));
    const QUrl url(input);const bool remote=url.scheme()=="http" || url.scheme()=="https";
    const QString path=url.isLocalFile()?url.toLocalFile():remote?url.toString(QUrl::FullyEncoded):input;
    if(!remote && QFileInfo(path).isDir())return openFolder(path);
    if ((remote && (url.host().isEmpty() || !url.isValid())) || (!remote && !QFileInfo(path).isFile())) { setError(tr("文件或链接无效：%1").arg(path)); return false; }
    const auto suffix=QFileInfo(path).suffix().toLower();
    if(suffix=="m2ts"){const auto issue=BlurayCatalog::clipPlaybackIssue(path);if(!issue.isEmpty()){setError(issue);return false;}}
    if(!remote && QStringList{"iso","img","vhd","vhdx"}.contains(suffix))return openBluRay(path);
    if(!remote && suffix=="bdmv")return openBluRay(QFileInfo(path).absolutePath());
    if (QStringList{"ass","ssa","srt","sup","mks"}.contains(suffix)) { attachSubtitle(path); return true; }
    if (path.endsWith(".vpy", Qt::CaseInsensitive)) {
#ifdef VSR_LITE_PLAYER
        setError(tr("独立播放器支持内置 Anime4K / Jinc / D3D11; 自定义 VPY 请使用完整版。"));return false;
#else
        loadPreset(path);return true;
#endif
    }
    QImageReader imageProbe(remote?QString():path);
    const bool animatedGif=!remote && suffix=="gif" && imageProbe.imageCount()>1;
    const bool image=!remote && !animatedGif && PlayerImage::supports(path);
    if(clock_->snapshot().state==ThreeFpState::Opening){pendingMediaOpen_=path;return true;}
    imageAnimation_->stop();imagePages_=image && (suffix=="tif" || suffix=="tiff")?qMax(1,imageProbe.imageCount()):1;imagePage_=0;imagePagePending_=false;
    pendingMediaOpen_.clear();
    timelinePreview_->stop();timelineTarget_=timelineSeekTarget_=-1;timelineDragging_=timelineResume_=timelineWaiting_=false;
    seekUiTarget_=queuedSeek_=-1;relativeSeeks_.clear();relativeTimeBase_=-1;keyframeClockPending_=lavKeyPending_=false;
    if (suffix!="mpls" && !playerAudioExtensions().contains(suffix) && !image && !remote && !madvrMode() && !preset_.isEmpty() && !nativeBuiltinCompatible() && customShaderPackage_.isEmpty() && profile()!="Realistic" && fixedAnimeStage()<4 && server_->initializing()) { deferred_ = path; deferredSubtitle_.clear();deferredAudio_.clear(); showStatus(tr("正在初始化 VS，完成后自动打开。")); return true; }
    if(bitrateProbe_){bitrateProbe_->disconnect(this);bitrateProbe_->kill();bitrateProbe_->deleteLater();bitrateProbe_=nullptr;}decodeBurstFrom_=decodeBurstUntil_=0;decodeSustainedLoad_=false;decodePoolBytes_=decodePoolFrames_=0;bitrateTimer_.invalidate();
    stopDiscIndexing();discIndexParts_.clear();
    if(aiSubtitles_)aiSubtitles_->stop();
    videoCubePath_.clear();
    savePosition(); imageLoader_->cancel();deferred_.clear();deferredAudio_.clear();network_->cancel(); server_->unloadScript();
    imageMode_=image;audioMode_=!image && playerAudioExtensions().contains(suffix);audioMetadataLoaded_=false;audioMetadata_={};setProperty("audioOnly",audioMode_);setProperty("lyricCount",0);lyricLabel_->clear();lyricLabel_->hide();pane_->setImage({});pane_->adoptView(1,0,0);resetZoom_->hide();
    minimalMode_=audioMode_ || (!isFullScreen() && width()<500);updateMinimalControls();
    imageTools_->setSource(image?QFileInfo(path).absoluteFilePath():QString());
    layoutChrome();
    for(auto *control:QList<QWidget *>{timeline_,play_,time_,frame_,rate_})control->setEnabled(!image || control==play_ && imagePages_>1);
    loopIn_=loopOut_=-1;loopEnabled_=false;
    lav_.reset(); clock_->pause(); playing_ = false; autoPlay_ = settings_->value("basic/autoplay",true).toBool(); ready_ = pending_ = seekPending_ = rateApplied_ = false;
    if(interpolationAuto_ && interpolationStages(settings_->value("player/interpolationRenderer",0).toInt()).isEmpty())interpolationAuto_=false;
    if(interpolationAuto_){const QStringList stages{"Interpolation-0-RIFE.vpy","Interpolation-1-RIFE-Half.vpy","Interpolation-2-MVTools-HQ.vpy","Interpolation-3-MVTools.vpy"};preset_=QDir(PresetStore::directory()).filePath("builtin/"+stages[std::clamp(interpolationStages(settings_->value("player/interpolationRenderer",0).toInt()).value(0,"3").toInt(),0,3)]);if(settings_->value("player/interpolationRenderer",0).toInt()==1)preset_.replace(".vpy","-D3D11.vpy");}
    frameEditPending_=false;frameJumpTarget_=-1;profileFallback_=false;profileStartup_.invalidate();
    hlslFailed_=false;nativeAnime_=nativeBuiltinCompatible();
    manualFrame_ = -1;clip_={};positionRestored_=false;qualityStage_=initialQualityStage();resumeAt_=settingsPosition_=-1;profileSize_={};resetStatistics(); displayedFrame_={};
    reopeningDecoder_=false;
    const auto actual=remote?path:QFileInfo(path).absoluteFilePath();
    const auto mounted=actual==source_?externalSubtitle_:QString();
    externalSubtitle_.clear();externalSecondarySubtitle_.clear();externalAudio_.clear();pendingExternalAudio_.clear();pendingAudioStream_=-2;matchedTracks_=false;audioDelay_=0; primarySubtitle_=secondarySubtitle_=-1;
    subtitles_->load(0,{},-1,{},{});subtitles_->load(1,{},-1,{},{});
    externalChapters_={};externalSubtitleTracks_[0]={};externalSubtitleTracks_[1]={};externalSubtitleIndex_[0]=externalSubtitleIndex_[1]=-1;audioSubtitle_->hide();
    source_ = actual; media_ = {}; setWindowTitle("VS Player — " + (remote?url.fileName():QFileInfo(path).fileName()));
    idleGuide_->hide();
    setProperty("discSelectedAudioPid",QVariant());setProperty("discSelectedSubtitlePid",QVariant());
    blurayMetadata_=suffix=="mpls"?BlurayCatalog::metadata(path):QJsonObject();
    if(blurayLabels_.contains(source_))setWindowTitle("VS Player — "+blurayLabels_.value(source_));
    if(!mounted.isEmpty())attachSubtitle(mounted);
    if (image && (playlistDirectory_.isEmpty() || !files_.contains(source_))) {
        files_.clear();playlistDirectory_.clear();const auto directory=QFileInfo(source_).absoluteDir();
        for(const auto &entry:directory.entryInfoList(QDir::Files,QDir::Name|QDir::IgnoreCase))if(PlayerImage::supports(entry.absoluteFilePath()))files_<<entry.absoluteFilePath();
    } else if (!files_.contains(source_)) {
        files_.clear();playlistDirectory_.clear(); const QDir directory = QFileInfo(source_).absoluteDir();
        if(!remote)for (const auto &file : directory.entryList({"*.mkv", "*.mp4", "*.mov", "*.avi", "*.webm", "*.ts", "*.m2ts", "*.wmv", "*.flv"}, QDir::Files, QDir::Name)) files_ << directory.filePath(file);
        if (!files_.contains(source_)) files_ << source_;
    }
    fileIndex_ = files_.indexOf(source_);
    updatePlaylist();
    if(remote) {mediaInput_.clear();clock_->stop();network_->open(url);showStatus(tr("正在解析视频链接…"));return true;}
    mediaInput_=source_;
    if(suffix=="mpls"){
        if(QDir(QFileInfo(path).absolutePath()).dirName().compare("PLAYLIST",Qt::CaseInsensitive)!=0){setError(tr("MPLS 须位于 BDMV/PLAYLIST 中"));return false;}
        const auto root=QFileInfo(QFileInfo(path).absolutePath()).absolutePath();
        const auto playlists=QDir(QFileInfo(path).absolutePath()).entryList({"*.mpls"},QDir::Files);
        if(playlists.size()!=1)return openBluRay(root);
        QString error;mediaInput_=BlurayCatalog::playbackInput(path,&error);if(mediaInput_.isEmpty()){setError(error);return false;}
    }
    if(image){clock_->stop();output_->stop();profileResize_->stop();playing_=autoPlay_ && imagePages_>1;autoPlay_=false;play_->setText(playing_?QStringLiteral("Ⅱ"):QStringLiteral("▶"));pane_->setSurfaceActive(false);pane_->setPlaceholderText(tr("正在解码图片…"));timeline_->setValue(0);timeline_->setProperty("chapters",QJsonArray());timeline_->setProperty("duration",0);time_->setText("00:00:00.000");frame_->setText("0");duration_->setText("/ —");showStatus(tr("打开文件：%1").arg(QFileInfo(source_).fileName()));imageLoader_->open(source_);return true;}
    const bool opened=openMedia();if(opened)showStatus(tr("打开文件：%1").arg(QFileInfo(source_).fileName()));return opened;
}
bool PlayerWindow::useD3D12() const {
    // The HLSL pipeline shares D3D11 surfaces with the optional D3D12 matrix queue.
    const int stage=fixedAnimeStage();
    const bool shaderPreset=profile()=="Anime" && stage!=4 && stage!=5;
    return direct_ && !minimalMode_ && !shaderPreset && customShaderPackage_.isEmpty()
        && settings_->value("render/mode",0).toUInt()==0 && settings_->value("experimental/d3d12",false).toBool();
}
bool PlayerWindow::openMedia() {
    playbackFailureShown_=false;
    lav_.reset();
#ifdef VSR_LITE_PLAYER
    setDirectMode(true, false);
#else
    setDirectMode(minimalMode_ || mediaInput_.startsWith("bluray:") || networkSource() || (!madvrMode() &&
        videoCubePath_.isEmpty() && (preset_.isEmpty() || (!profile().isEmpty() && interpolationStage()<0) ||
        playerAudioExtensions().contains(QFileInfo(source_).suffix().toLower()))), false);
#endif
    applyScaling();
    if(!clock_->setD3D12(useD3D12())) {showPlaybackFailure(clock_->snapshot(),clock_->lastError());return false;}
    clock_->setClockOnly(minimalMode_ || audioMode_ || (!direct_ && !madvrMode()));
    const bool nativeAudio=settings_->value("audio/renderer","3FP").toString()!="DirectShow";
    if(!clock_->setAudioOutput(nativeAudio?settings_->value("audio/endpoint").toString():QString(),nativeAudio && settings_->value("audio/exclusive",false).toBool())) {showPlaybackFailure(clock_->snapshot(),clock_->lastError());return false;}
    if (!clock_->openFile(mediaInput_)) { showPlaybackFailure(clock_->snapshot(),clock_->lastError()); return false; }
    applyBlurayMetadata();
    lavVideo_ = !minimalMode_ && !audioMode_ && !networkSource() && (madvrMode() || (!direct_ && settings_->value("decode/video",settings_->value("player/core","3FP")).toString()=="LAV"));
    lavAudio_ = QFileInfo(source_).suffix().compare("mpls",Qt::CaseInsensitive)!=0 && !networkSource() && settings_->value("audio/renderer","3FP").toString()=="DirectShow" && speed_==1;
    useLav_=lavVideo_ || lavAudio_;
    if (useLav_) {
        lav_ = std::make_unique<LavPlayback>();
        if (!lav_->open(mediaInput_,madvrMode()?reinterpret_cast<void *>(pane_->surface()->winId()):nullptr,lavVideo_,lavAudio_)) { setError(lav_->error()); lav_.reset(); autoPlay_ = false; return false; }
    }
    clock_->setMuted(lavAudio_ || mute_->isChecked()); clock_->setVolume(volume_->value() / 100.0f);
    if (lav_) lav_->volume(volume_->value() / 100.0f, !lavAudio_ || mute_->isChecked());
    if(!minimalMode_ && madvrMode() && !audioMode_ && !networkSource()) {
        server_->unloadScript();ready_=true; output_->stop(); pane_->setSurfaceActive(true);
        const auto size=pane_->surface()->size()*pane_->surface()->devicePixelRatioF();lav_->resizeVideo(size.width(),size.height());
        if(speed_!=1) { lav_->setRate(speed_); lav_->volume(0,true);clock_->setMuted(mute_->isChecked()); }
        rendererBadge_->setText("madVR");showStatus(tr("madshi video renderer · LAV DirectShow 输入"));
    } else { rendererBadge_->setText(direct_?"3FP":"VS"); if(direct_) {ready_=true;pane_->setSurfaceActive(!minimalMode_);if(preset_.isEmpty())showStatus(tr("打开文件：%1").arg(QFileInfo(source_).fileName()));} else refreshScript(); } return true;
}
void PlayerWindow::refreshScript() {
    if (minimalMode_ || (discMenu_ && discMenu_->active()) || imageMode_ || audioMode_ || source_.isEmpty() || mediaInput_.isEmpty() || (madvrMode() && !networkSource())) return;
    if(profile()=="Anime" && media_.value("streams").toArray().isEmpty() && clock_->snapshot().state==ThreeFpState::Opening)return;
    stopDiscIndexing();discIndexParts_.clear();discIndexAttempted_.clear();
    resetStatistics();
    const auto mode=profile();
    bool high=false;for(const auto &entry:media_.value("streams").toArray()){const auto stream=entry.toObject();if(stream.value("type").toString()=="video")high=stream.value("width").toInt()>=3840 || stream.value("height").toInt()>=2160;}
    bool audioOnly=playerAudioExtensions().contains(QFileInfo(source_).suffix().toLower());
    if(!audioMode_ && !media_.value("streams").toArray().isEmpty()){audioOnly=true;for(const auto &entry:media_.value("streams").toArray())if(entry.toObject().value("type").toString()=="video")audioOnly=false;}
    if(!hlslFailed_)hlslFallback_.clear();
    nativeAnime_=nativeBuiltinCompatible() && !hlslFailed_;
    if(mode=="Anime" && (qualityStage_<4 || qualityStage_>=6) && (!animeSourceSupported() || (high && fixedAnimeStage()<0)))qualityStage_=4;
    if(mode=="Anime" && qualityStage_!=4 && qualityStage_!=5 && (!nativeAnime_ || !hlslColorCompatible())){
        nativeAnime_=false;qualityStage_=5;profileFallback_=true;customShaderPackage_.clear();hlslParameters_.clear();
        hlslFallback_=tr("此内置档位需要原生 SDR HLSL 路径。")+QStringLiteral(" · D3D11");
    }
    if(mode=="Anime" && (qualityStage_>=8 || ((qualityStage_==6 || qualityStage_==7) && !hlslFailed_))){
        QString error;
        if(!nativeAnime_)error=tr("此内置档位需要原生 SDR HLSL 路径。");
        else {
            const auto cache=QDir(customShaderDirectory()).filePath("cache");
            auto package=ShaderPackage::prepare(qualityStage_<8?":/filters/builtin-shaders/anime4k-1x.glsl":qualityStage_==10?":/filters/builtin-shaders/moesr-50k.hlsl":":/filters/builtin-shaders/anime4k-mode-a.glsl",cache);
            if(qualityStage_==8 || qualityStage_==6)package=ShaderPackage::enhance(package,{{{"mode","sharpen_edges"},{"strength",0.3},{"threshold",2.0}},{{"mode","enhance_detail"},{"strength",0.3}}},cache);
            if(package.packagePath.isEmpty())error=package.error;
            else customShaderPackage_=package.packagePath;
        }
        hlslParameters_.clear();
        if(!error.isEmpty()){
            customShaderPackage_.clear();
            hlslFailed_=true;hlslFallback_=error+QStringLiteral(" · D3D11");qualityStage_=5;profileFallback_=true;nativeAnime_=false;
        }
    }else if(mode=="Anime"){customShaderPackage_.clear();hlslParameters_.clear();}
    const bool native=
#ifdef VSR_LITE_PLAYER
        true ||
#endif
        mode=="Anime" || !settings_->value("render/customShader").toString().isEmpty() || nativeAnime_ || mediaInput_.startsWith("bluray:") || networkSource() || audioOnly || preset_.isEmpty() || mode=="Realistic";
    const bool cubeActive = !videoCubePath_.isEmpty() && !networkSource() && !audioOnly &&
        !mediaInput_.startsWith("bluray:") && !mediaInput_.endsWith(".ffconcat");
    const bool nextDirect=native && !cubeActive;
    if(!direct_ || !nextDirect) {
        autoPlay_=autoPlay_ || playing_;
        if(resumeAt_<0 && ready_)resumeAt_=position();
        clock_->pause();if(lav_)lav_->pause();
        playing_=ready_=pending_=false;
    }
    setDirectMode(nextDirect);
    rendererBadge_->setText(direct_?"3FP":"VS");
    applyScaling();
    profileSize_=profileTarget();
    if(direct_) {
        server_->unloadScript();ready_=true;lastFrame_=-1;applyScaling();
        QString status=hlslFallback_;
        if(status.isEmpty()){
            if(!customShaderPackage_.isEmpty() && !hlslFailed_)status="HLSL";
            else if(mode=="Anime"){status=qualityNames().value(qualityStage_);if(nativeAnime_ && qualityStage_!=4 && qualityStage_!=5)status+=" · HLSL";}
        }
        showStatus(status);return;
    }
    server_->initialize();
    if(server_->initializing()){showStatus(tr("正在初始化 VS，完成后加载滤镜。"));return;}
    output_->resetVideoOutput(); output_->setMuted(true);
    const auto vsSource=mediaInput_;
    const auto activePreset=mode=="Anime" && qualityStage_>=6?QDir(PresetStore::directory()).filePath("builtin/"+builtinAnimeFiles().value(qualityStage_)):preset_;
    auto result = activePreset.isEmpty() ? VpyScriptBuilder::build(vsSource, SourceFilter::Native, FilterGraph()) : PresetStore::load(activePreset, vsSource);
    customShaderPackage_.clear();hlslParameters_.clear();output_->setCustomShader({});
    if(settings_->value("render/hlsl",true).toBool() && !hlslFailed_ && mode.isEmpty() && !activePreset.isEmpty()){
        QFile presetFile(activePreset);FilterGraph graph;SourceFilter filter=SourceFilter::Ffms2;
        if(!presetFile.open(QIODevice::ReadOnly) || !PresetStore::verifiedGraph(QString::fromUtf8(presetFile.readAll()),&graph,&filter))hlslFallback_=tr("VPY 包含自定义 Python 或已修改正文，保留 VapourSynth 执行。");
        else if(!hlslColorCompatible())hlslFallback_=tr("当前色彩设置不兼容 HLSL 预览，已回退 GLSL。");
        else {
            const auto plan=hlslPreviewPlan(graph);hlslFallback_=plan.error;
            if(!plan.shaderPath.isEmpty()){
                const auto package=ShaderPackage::enhance(ShaderPackage::prepare(plan.shaderPath,QDir(customShaderDirectory()).filePath("cache")),plan.enhancements,QDir(customShaderDirectory()).filePath("cache"));
                if(package.packagePath.isEmpty())hlslFallback_=tr("HLSL 不兼容，已回退 GLSL：%1").arg(package.error);
                else {customShaderPackage_=package.packagePath;hlslParameters_=plan.parameters;result=VpyScriptBuilder::build(vsSource,filter,plan.graph);}
            }
        }
    }
    if(!mode.isEmpty())result.script.replace("core.placebo.Shader(","getattr(core, 'vsrplacebo', core.placebo).Shader(");
    if (!result.errors.isEmpty()) { setError(result.errors.join('\n')); autoPlay_ = false; return; }
    if (cubeActive) {
        result.script += VpyScriptBuilder::cubeHelper();
        result.script += QStringLiteral("\nimport vapoursynth as _vsr_cube_vs\n_vsr_cube_out = _vsr_cube_vs.get_output(0)\n"
            "_vsr_cube(_vsr_cube_out.clip, %1, %2).set_output(0, alpha=_vsr_cube_out.alpha)\n")
            .arg(VpyScriptBuilder::pythonString(videoCubePath_), videoCubeP3_ ? "12" : "1");
    }
    result.script.replace(QRegularExpression("(?<![A-Za-z_])(?:vs\\.)?core\\.ffms2\\.Source\\("),"_vsr_player_ffms(");
    result.script.replace(QRegularExpression("(?<![A-Za-z_])(?:vs\\.)?core\\.lsmas\\.LWLibavSource\\("),"_vsr_player_lsmas(");
    const auto ffindex=playerIndexPath(*settings_,vsSource,"ffindex"),lwi=playerIndexPath(*settings_,vsSource,"lwi");
    const auto literal=[](QString text){return "'"+text.replace('\\',"/").replace("'","\\'")+"'";};
    if(vsSource.endsWith(".ffconcat") && source_.endsWith(".mpls")){
        QFile file(source_);BlurayPlaylist playlist;QString error;
        if(!file.open(QIODevice::ReadOnly) || !BlurayCatalog::parse(file.readAll(),&playlist,&error)){setError(error);return;}
        QString parts;QHash<QString,double> starts;qint64 end=0;
        const bool lsmas=result.script.contains("_vsr_player_lsmas(");
        const auto bdmv=QFileInfo(QFileInfo(source_).absolutePath()).absolutePath();
        for(const auto &part:playlist.parts){
            const auto path=QDir(bdmv).filePath("STREAM/"+part.clip+".m2ts");
            if(!starts.contains(path)){
                const auto probe=PlayerAudioMetadata::probe(path);bool found=false;
                for(const auto &entry:probe.value("streams").toArray()){const auto stream=entry.toObject();if(stream.value("codec_type").toString()=="video"){starts.insert(path,stream.value("start_time").toString().toDouble());found=true;break;}}
                if(!found){setError(tr("无法读取 BD 片段视频时间：%1").arg(path));return;}
            }
            end+=qRound64((part.out-part.in)/45000.*10000000.);
            discIndexParts_.append({path,playerIndexPath(*settings_,path,lsmas?"lwi":"ffindex"),end,lsmas});
            parts+=QString("(%1, %2, %3, %4, %5),\n").arg(literal(path),QString::number(part.in/45000.-starts.value(path),'f',9),QString::number((part.out-part.in)/45000.,'f',9),literal(playerIndexPath(*settings_,path,"ffindex")),literal(playerIndexPath(*settings_,path,"lwi")));
        }
        result.script.replace("_vsr_player_ffms(","_vsr_bd_ffms(");result.script.replace("_vsr_player_lsmas(","_vsr_bd_lsmas(");
        result.script.replace("_props = src.get_frame(0).props","_props = _vsr_bd_reference_frame.props");
        QFile helper(":/filters/player-bd-source.py");if(!helper.open(QIODevice::ReadOnly)){setError(helper.errorString());return;}
        result.script.prepend(QString("_vsr_bd_input = %1\n_vsr_bd_parts = [%2]\n_vsr_bd_resume = %3\n_vsr_bd_threads = %4\n").arg(literal(vsSource),parts,QString::number(qMax<qint64>(0,resumeAt_>=0?resumeAt_:position())/10000000.,'f',9),settings_->value("playback/multithread",true).toBool()?"0":"1")+QString::fromUtf8(helper.readAll())+"\n");
    }
    result.script.prepend(QString("import vapoursynth as _vsr_vs\ndef _vsr_player_ffms(*args, **options):\n    options['cache'] = %1\n    options['cachefile'] = %2\n    options.setdefault('threads', %5)\n    try:\n        return _vsr_vs.core.ffms2.Source(*args, **options)\n    except _vsr_vs.Error as error:\n        if 'Source: No video track found' not in str(error): raise\n        if 'track' in options: options['stream_index'] = options.pop('track')\n        return _vsr_player_lsmas(*args, **options)\ndef _vsr_player_lsmas(*args, **options):\n    options.pop('cachedir', None)\n    options['cache'] = %3\n    options['cachefile'] = %4\n    options.setdefault('threads', %5)\n    return _vsr_vs.core.lsmas.LWLibavSource(*args, **options)\n")
        .arg(ffindex.isEmpty()?"False":"True",literal(ffindex),lwi.isEmpty()?"0":"1",literal(lwi),settings_->value("playback/multithread",true).toBool()?"0":"1"));
    if(!mode.isEmpty() && interpolationStage()<0)result.script.prepend(QString("_vsr_target_width = %1\n_vsr_target_height = %2\n_vsr_quality_stage = %3\n_vsr_resize_before_enhance = %4\n").arg(profileSize_.width()).arg(profileSize_.height()).arg(qualityStage_).arg(settings_->value("performance/resizeBeforeEnhance",false).toBool()?"True":"False"));
    requested_=lastFrame_=-1;profileStartup_.restart();
    result.script.prepend("_vsr_realtime_player = True\n");
    server_->loadScript(result.script, preset_.isEmpty() ? QDir(QCoreApplication::applicationDirPath()).filePath("vpy/player.vpy") : preset_);
    showStatus(preset_.isEmpty() ? tr("正在加载 VS 原画播放…") : tr("正在加载 VPY：%1").arg(QFileInfo(preset_).fileName()));
    if(QUrl(source_).scheme()=="http" || QUrl(source_).scheme()=="https")showStatus(tr("正在读取网络视频并建立帧索引；首次索引需要扫描视频…"));
}
bool PlayerWindow::networkSource() const {const auto scheme=QUrl(source_).scheme();return scheme=="http" || scheme=="https";}
void PlayerWindow::savePosition() {
    if(imageMode_ || source_.isEmpty() || !ready_ || !positionRestored_ || (seekPending_ && clock_->snapshot().timelineGeneration==generation_) || resumeAt_>=0)return;
    const auto key=QString::fromLatin1(QCryptographicHash::hash(source_.toUtf8(),QCryptographicHash::Sha256).toHex());
    if(settings_->value("playback/remember",true).toBool()) history_->setValue("positions/"+key,clock_->snapshot().state==ThreeFpState::Ended?0:position());
    if(!settings_->value("playback/rememberTracks",true).toBool())return;
    const auto prefix="tracks/"+key+"/";
    history_->setValue(prefix+"audio",clock_->snapshot().selectedAudioStream);history_->setValue(prefix+"externalAudio",externalAudio_);
    history_->setValue(prefix+"subtitle",primarySubtitle_);history_->setValue(prefix+"secondary",secondarySubtitle_);history_->setValue(prefix+"visible",subtitleVisible_);
    history_->setValue(prefix+"externalSubtitle",externalSubtitle_);history_->setValue(prefix+"externalSecondary",externalSecondarySubtitle_);
    history_->setValue(prefix+"externalIndex",externalSubtitleIndex_[0]);history_->setValue(prefix+"externalSecondaryIndex",externalSubtitleIndex_[1]);
}
void PlayerWindow::restoreRememberedTracks(const QJsonArray &streams){
    if(settings_->value("playback/rememberTracks",true).toBool()){
            const auto key=QString::fromLatin1(QCryptographicHash::hash(source_.toUtf8(),QCryptographicHash::Sha256).toHex());const auto prefix="tracks/"+key+"/";
            const auto available=[&](int index,const QString &type){if(index==-1)return true;for(const auto &v:streams){const auto s=v.toObject();if(s.value("type").toString()==type&&s.value("index").toInt()==index)return true;}return false;};
            if(history_->contains(prefix+"audio")){const auto ext=history_->value(prefix+"externalAudio").toString();const int index=history_->value(prefix+"audio").toInt();if(!ext.isEmpty()&&QFileInfo(ext).isFile())attachAudio(ext);else if(index>=0&&available(index,"audio"))selectAudio(index);}
            for(int slot=0;slot<2;++slot){const auto name=prefix+(slot?"secondary":"subtitle");if(!history_->contains(name))continue;const int index=history_->value(name).toInt();const auto ext=history_->value(prefix+(slot?"externalSecondary":"externalSubtitle")).toString();
                if(index==-2&&QFileInfo(ext).isFile()){attachSubtitle(ext,slot);externalSubtitleIndex_[slot]=history_->value(prefix+(slot?"externalSecondaryIndex":"externalIndex"),-1).toInt();selectSubtitle(slot,-2);}
                else if(available(index,"subtitle")){if(slot==0)externalSubtitle_.clear();else externalSecondarySubtitle_.clear();selectSubtitle(slot,index);}
            }
            subtitleVisible_=history_->value(prefix+"visible",subtitleVisible_).toBool();
        }
}
void PlayerWindow::loadPreset(const QString &requestedPath) {
    QString path=requestedPath;
    const auto builtin=QDir(PresetStore::directory()).filePath("builtin");
    const auto requested=QFileInfo(path);
    const int requestedStage=builtinAnimeStage(requested.fileName());
    if(requestedStage>=0 &&
#ifdef VSR_LITE_PLAYER
       true
#else
       requested.absolutePath()==builtin
#endif
    )path=QDir(builtin).filePath(builtinAnimeFiles()[requestedStage]);
    if(QFileInfo(path).fileName()=="Anime-4-Jinc.vpy")settings_->setValue("render/upscale",4);
    if(QFileInfo(path).fileName()=="Anime-5-D3D11.vpy")settings_->setValue("render/upscale",7);

#ifdef VSR_LITE_PLAYER
    const auto name=QFileInfo(path).fileName();
    const auto names=builtinAnimeFiles();
    const int stage=names.indexOf(name);if((stage<0 && name!="Anime.vpy") || (stage!=4 && stage!=5 && !animeSourceSupported()))return;
    if(stage>=0)settings_->setValue("player/animeStage",stage);settings_->setValue("player/animeAuto",stage<0);
#endif
    if(madvrMode()) { const auto text=tr("工作在 madVR 模式下，VS 预设不生效。");setError(text);QToolTip::showText(pane_->mapToGlobal(QPoint(20,20)),text,pane_,QRect(),4000);return; }
    const auto previous=preset_;preset_=
#ifdef VSR_LITE_PLAYER
        QDir(PresetStore::directory()).filePath("builtin/"+name);
#else
        path;
#endif
    if(profile()=="Anime" && fixedAnimeStage()!=4 && fixedAnimeStage()!=5 && !animeSourceSupported()){
        preset_=previous;showStatus(tr("源视频分辨率≥2160p，内置 Anime4K 已禁用；手动启用请使用自定义 VapourSynth 预设。"));return;
    }
    settings_->remove("render/customShader");customShaderPackage_.clear();hlslParameters_.clear();hlslFallback_.clear();hlslFailed_=false;clock_->setCustomShader({});output_->setCustomShader({});nativeAnime_=nativeBuiltinCompatible();
    interpolationAuto_=false;settings_->setValue("player/interpolationAuto",false);
    profileFallback_=false;profileStartup_.invalidate();qualityStage_=initialQualityStage();settings_->setValue("player/preset",preset_);
    if(!source_.isEmpty() && !imageMode_){
        if(clock_->d3d12Enabled()!=useD3D12())applySettings(true);
        else refreshScript();
    }
}
void PlayerWindow::togglePlayback() {
    relativeTimeBase_=-1;
    if(imageMode_ && imagePages_>1){playing_=!playing_;play_->setText(playing_?"Ⅱ":"▶");if(playing_)imageAnimation_->start();else imageAnimation_->stop();return;}
    if(discMenu_ && discMenu_->active()){playing_=!playing_;discMenu_->pause(!playing_);play_->setText(playing_?"Ⅱ":"▶");return;}
    if (imageMode_ || !ready_ || source_.isEmpty()) return;
    suspendQualityCheck();
    // An opening session or a queued seek can still return the transport to Ready.
    if (!playing_ && direct_ && (resumeAt_ >= 0 || seekPending_ || clock_->snapshot().state == ThreeFpState::Opening)) {
        autoPlay_ = !autoPlay_;
        return;
    }
    if (!playing_) manualFrame_ = -1;
    const bool ok = playing_ ? (lav_ ? lav_->pause() : clock_->pause()) : (lav_ ? lav_->play() : clock_->play());
    if(lav_) {if(playing_)clock_->pause();else clock_->play();}
    if (ok) { playing_ = !playing_; play_->setText(playing_ ? QStringLiteral("Ⅱ") : QStringLiteral("▶")); }
}
qint64 PlayerWindow::position() const { if(discMenu_ && discMenu_->active())return discMenu_->position(); if (!playing_ && manualFrame_ >= 0 && clip_.fpsNumerator > 0) return static_cast<qint64>(std::llround(manualFrame_ * 10000000.0 * clip_.fpsDenominator / clip_.fpsNumerator)); return lav_ ? lav_->position() : clock_->snapshot().position100ns; }
ThreeFpSnapshot PlayerWindow::snapshot() const { return clock_->snapshot(); }
ThreeFpSnapshot PlayerWindow::outputSnapshot() const { return direct_?clock_->snapshot():output_->snapshot(); }
void PlayerWindow::seekTime(qint64 time, bool relative) {
    if(!relative){relativeSeeks_.clear();relativeTimeBase_=-1;}
    keyframeClockPending_=false;
    if(discMenu_ && discMenu_->active()){if(!discMenu_->programme().value("menu").toBool())discMenu_->seek(time);return;}
    if(imageMode_)return;
    // A seek sent during asynchronous open is rejected by 3FP. Defer it until
    // the stream is ready so no pending UI target can block the first Play.
    if(direct_ && !lav_ && !positionRestored_){settingsPosition_=qMax<qint64>(0,time);return;}
    frameJumpTarget_=-1;
    if(!direct_ && !lav_ && playing_){togglePlayback();autoPlay_=true;}
    stopDiscIndexing();
    manualFrame_ = -1;resumeAt_=-1;suspendQualityCheck();
    lastFrame_=-1;
    const auto snap = clock_->snapshot(); time = std::clamp<qint64>(time, 0, std::max<qint64>(0, snap.duration100ns));
    if(seekPending_ && seekUiTarget_==time)return;
    seekUiTarget_=time;
    if(snap.duration100ns>0 && !timeline_->isSliderDown()){QSignalBlocker blocker(timeline_);timeline_->setValue(int(time*100000/snap.duration100ns));}
    if(seekPending_ && (!direct_ || lav_ || !clock_->completedSeekTimeline(time).has_value())){
        queuedSeek_=time;return;
    }
    seekPresented_=outputSnapshot().presentedVideoFrames;
    if (lav_) { lav_->seek(time); clock_->seek(time); requested_ = lastFrame_ = -1; }
    else {
        generation_ = snap.timelineGeneration;
        seekPending_ = clock_->seek(time);
        if(!seekPending_)seekUiTarget_=-1;
    }
}
void PlayerWindow::seekFrame(qint64 frame) {
    if (clip_.fpsNumerator <= 0 || !ready_) return;
    if (playing_) togglePlayback();
    relativeSeeks_.clear();relativeTimeBase_=-1;keyframeClockPending_=false;
    const auto bounded = std::clamp<qint64>(frame, 0, clip_.totalFrames - 1);
    if(direct_){resumeAt_=queuedSeek_=seekUiTarget_=-1;suspendQualityCheck();generation_=clock_->snapshot().timelineGeneration;seekPresented_=outputSnapshot().presentedVideoFrames;seekPending_=clock_->seekFrame(bounded);}
    else seekTime(static_cast<qint64>(std::llround(bounded * 10000000.0 * clip_.fpsDenominator / clip_.fpsNumerator)));
    manualFrame_ = static_cast<int>(bounded);
}
void PlayerWindow::stepFrame(int direction) {
    if (clip_.fpsNumerator <= 0 || !ready_) return;
    relativeSeeks_.clear();relativeTimeBase_=-1;keyframeClockPending_=false;
    if (!direct_) { seekFrame(lastFrame_ + direction); return; }
    if (imageMode_ || (discMenu_ && discMenu_->active())) return;
    if (playing_) togglePlayback();
    const auto snap=clock_->snapshot();
    if ((direction<0 && snap.position100ns<=0) || (direction>0 && snap.duration100ns>0 && snap.position100ns>=snap.duration100ns)) return;
    autoPlay_=false;manualFrame_=-1;frameJumpTarget_=-1;resumeAt_=-1;seekUiTarget_=-1;suspendQualityCheck();
    // A relative step may stop at the media boundary without starting a new timeline.
    // The direct renderer presents the result itself. Leave later transport commands free to run.
    const bool stepped=clock_->stepFrame(direction);
    if(lav_) {
        generation_=snap.timelineGeneration;seekPresented_=snap.presentedVideoFrames;
        lavKeyPending_=seekPending_=stepped;
    }
}
void PlayerWindow::stepKeyframe(int direction) {
    relativeSeeks_.append({direction,0});
    drainRelativeSeeks();
}

void PlayerWindow::seekRelative(qint64 delta) {
    if(playing_ && relativeSeeks_.isEmpty() && !seekPending_)relativeTimeBase_=-1;
    relativeSeeks_.append({0,delta});
    drainRelativeSeeks();
}

void PlayerWindow::drainRelativeSeeks() {
    while(!relativeSeeks_.isEmpty()){
        const auto next=relativeSeeks_.front();
        if(next.keyDirection){
            if(seekPending_)return;
            relativeSeeks_.removeFirst();relativeTimeBase_=-1;
            suspendQualityCheck();
            manualFrame_=frameJumpTarget_=seekUiTarget_=-1;
            if(lav_)clock_->seek(position());
            generation_=clock_->snapshot().timelineGeneration;
            const bool accepted=clock_->stepKeyframe(next.keyDirection);
            if(!direct_ || lav_){
                seekPending_=accepted;
                keyframeClockPending_=accepted && clock_->keyframeStepsPending().has_value();
            }
            if(lav_)lavKeyPending_=accepted;
        }else{
            // A time offset following a keyframe is relative to the picture it lands on.
            if(seekPending_ || (!direct_ && seekUiTarget_>=0) || keyframeClockPending_ || lavKeyPending_ || clock_->keyframeStepsPending().value_or(false))return;
            relativeSeeks_.removeFirst();
            const auto base=relativeTimeBase_>=0?relativeTimeBase_:(seekUiTarget_>=0?seekUiTarget_:position());
            seekTime(base+next.timeDelta,true);
            relativeTimeBase_=seekUiTarget_;
        }
    }
}
bool PlayerWindow::commitFrameEdit() {
    if(!frameEditPending_)return false;
    bool ok=false;const auto frame=frame_->text().toLongLong(&ok);
    if(ok && ready_ && clip_.fpsNumerator>0){frameJumpPresents_=outputSnapshot().swapChainPresents;seekFrame(frame);frameJumpTarget_=manualFrame_;frameEditPending_=false;}
    else setError(tr("帧号无效或视频尚未就绪。"));
    return true;
}
void PlayerWindow::requestFrame(int frame) {
    if (direct_ || !ready_ || pending_ || frame < 0 || frame == lastFrame_) return;
    int ahead=(playing_ || autoPlay_)?prefetchCount():timelineDragging_?std::min(2,prefetchCount()):0;
    // Consume prefetched neighbours after a short scheduling delay instead of
    // dropping ready frames; resync once the lookahead budget is exceeded.
    if(playing_ && lastFrame_>=0 && ahead>0 && frame>lastFrame_ && frame-lastFrame_<=std::max(ahead,qRound(.15*clip_.fpsNumerator/qMax(1,clip_.fpsDenominator))))frame=lastFrame_+1;
    requested_ = frame; pending_ = true; frameTimer_.restart(); server_->requestFrame(frame, ahead, autoPlay_ || lastFrame_<0);
}
double PlayerWindow::normalizedRate(double rate) { return std::round(std::clamp(rate, 0.1, 16.0) * 20) / 20; }
void PlayerWindow::setRate(double rate) {
    suspendQualityCheck();
    if(discMenu_ && discMenu_->active())discMenu_->rate(normalizedRate(rate));
    speed_ = normalizedRate(rate); { QSignalBlocker blocker(rate_); rate_->setValue(speed_); }
    if(speedPopup_) if(auto *editor=speedPopup_->findChild<QDoubleSpinBox*>()){QSignalBlocker block(editor);editor->setValue(speed_);}
    settings_->setValue("player/speed",speed_);
    if (source_.isEmpty() || imageMode_) return;
    if (madvrMode() && lav_) {
        const auto at=position(); if(!lav_->setRate(speed_)) {setError(lav_->error());return;}
        const bool nativeAudio=!lavAudio_ || speed_!=1;
        lav_->volume(volume_->value()/100.0f,nativeAudio || mute_->isChecked());
        clock_->setMuted(!nativeAudio || mute_->isChecked());clock_->seek(at);clock_->setPlaybackRate(speed_);
        if(playing_ && nativeAudio) clock_->play();else clock_->pause();return;
    }
    if (lav_ && speed_ != 1) {
        const auto at = position(); const bool resume = playing_; lav_.reset(); useLav_ = lavVideo_ = lavAudio_ = false;
        clock_->setMuted(mute_->isChecked()); clock_->seek(at); clock_->setPlaybackRate(speed_); if (resume) clock_->play();
        showStatus(tr("不变调倍速使用 3FP / atempo; LAV 配置保留。"));
    } else if (!lav_) clock_->setPlaybackRate(speed_);
}
void PlayerWindow::nextFile(int direction) {
    int next=fileIndex_+direction;
    if(imageMode_)while(next>=0 && next<files_.size() && !PlayerImage::supports(files_[next]))next+=direction;
    if(imageMode_ && direction>0 && next>=files_.size() && !files_.isEmpty()){
        next=0;while(next<files_.size() && !PlayerImage::supports(files_[next]))++next;if(next>=files_.size())return;openFile(files_[next]);
        auto *notice=findChild<QLabel *>("playerImageWrapNotice");
        if(!notice){notice=new QLabel(pane_->surface());notice->setObjectName("playerImageWrapNotice");notice->setAttribute(Qt::WA_NativeWindow);notice->setAttribute(Qt::WA_TransparentForMouseEvents);notice->setStyleSheet("background:#292b30;color:white;padding:8px;");notice->move(12,12);}
        notice->move(12,imageTools_->isVisible()?imageTools_->height()+12:12);notice->setText(tr("已回到文件夹中第一张图"));notice->adjustSize();notice->show();notice->raise();QTimer::singleShot(2500,notice,&QWidget::hide);return;
    }
    while(next>=0 && next<files_.size() && blurayGroups_.value(files_[next])=="menu")next+=direction;
    if(next>=0 && next<files_.size())openFile(files_[next]);
}
void PlayerWindow::showStatus(const QString &message) {if(!message.isEmpty() && lastStatus_==message)return;lastStatus_=message;message_->setText(message);message_->setToolTip(message);message_->show();if(message.isEmpty())statusTimer_->stop();else statusTimer_->start();}
void PlayerWindow::setError(const QString &message) {showStatus(message);}
void PlayerWindow::updateState() {
    updateDecodeBuffer();
    if(!pendingMediaOpen_.isEmpty() && clock_->snapshot().state!=ThreeFpState::Opening){const auto path=pendingMediaOpen_;pendingMediaOpen_.clear();openFile(path);return;}
    if(discMenu_ && discMenu_->active()){
        const auto programme=discMenu_->programme();if(handoffDiscProgramme(programme))return;
        const bool menu=programme.value("menu").toBool();timeline_->setEnabled(!menu);
        QJsonArray chapters;for(const auto &entry:(menu?QJsonArray():programme.value("chapters").toArray())){
            if(entry.isObject())chapters.append(entry);
            else chapters.append(QJsonObject{{"start100ns",entry},{"title",tr("章节 %1").arg(chapters.size()+1)}});
        }
        timeline_->setProperty("chapters",chapters);
        discSurface_->setGeometry(pane_->surface()->rect());const auto state=discMenu_->state();if(state==7){setError(tr("BD 播放失败：%1").arg(discMenu_->error()));playing_=false;play_->setText("▶");}
        if(menu || !timelineDragging_){QSignalBlocker blocker(timeline_);const auto length=menu?0:discMenu_->duration(),at=menu?0:discMenu_->position();timeline_->setProperty("duration",length);timeline_->setValue(length>0?int(double(at)/length*100000):0);time_->setText(timeText(at));duration_->setText("/ "+timeText(length));}
        discMenu_->volume(volume_->value(),mute_->isChecked());if(infoVisible_ && ++infoTick_>=50){infoTick_=0;updateInfo();}return;
    }
    if(imageMode_){if(infoVisible_ && ++infoTick_>=50){infoTick_=0;updateInfo();}return;}
    if(!direct_ && profile()=="Anime" && fixedAnimeStage()<0 && lastFrame_<0 && profileStartup_.isValid() && profileStartup_.elapsed()>=8000){
        profileStartup_.invalidate();profileFallback_=true;qualityStage_=4;refreshScript();showStatus(tr("VS 首帧等待超过 8 秒：已切换 Jinc 直通。"));
    }
    const bool keyCompleted=keyframeClockPending_ && !clock_->keyframeStepsPending().value_or(true);
    if(keyCompleted)keyframeClockPending_=false;
    const auto snap = clock_->snapshot();
    if(snap.state==ThreeFpState::Failed){
        if(playbackFailureShown_)return;
        const auto error=clock_->lastError();
        const bool customFailure=error.contains("Custom HLSL",Qt::CaseInsensitive) || error.contains("custom shader",Qt::CaseInsensitive);
        if(!direct_ || customShaderPackage_.isEmpty() || hlslFailed_ || !customFailure){
            showPlaybackFailure(snap,error);
            return;
        }
        const auto at=qMax<qint64>(0,snap.position100ns);const bool resume=playing_ || autoPlay_;
        hlslFailed_=true;hlslFallback_=tr("当前视频不兼容，已停用自定义 HLSL：%1").arg(error);
        if(!externalAudio_.isEmpty())pendingExternalAudio_=externalAudio_;
        pendingAudioStream_=pendingExternalAudio_.isEmpty() && snap.selectedAudioStream>=0?snap.selectedAudioStream:-2;externalAudio_.clear();
        clock_->setCustomShader({});applyScaling();
        if(!clock_->openFile(mediaInput_)){showPlaybackFailure(clock_->snapshot(),clock_->lastError());return;}
        resumeAt_=at;autoPlay_=resume;playing_=false;ready_=true;rateApplied_=false;setError(hlslFallback_);return;
    }
    if(!pendingExternalAudio_.isEmpty() && (snap.state==ThreeFpState::Ready || snap.state==ThreeFpState::Playing || snap.state==ThreeFpState::Paused)){const auto path=pendingExternalAudio_;pendingExternalAudio_.clear();attachAudio(path);}
    if(direct_ && resumeAt_>=0 && (snap.state==ThreeFpState::Ready || snap.state==ThreeFpState::Paused || snap.state==ThreeFpState::Playing)) {const auto stored=resumeAt_;resumeAt_=-1;seekTime(stored);}
    if (snap.state == ThreeFpState::Ready && !rateApplied_) { rateApplied_ = true; clock_->setPlaybackRate(speed_); }
    if (!positionRestored_ && (snap.state == ThreeFpState::Ready || snap.state == ThreeFpState::Paused || snap.state == ThreeFpState::Playing)) {
        media_ = QJsonDocument::fromJson(clock_->mediaInfo().toUtf8()).object();
        if(lastStatus_.isEmpty())showStatus(tr("打开文件：%1").arg(QFileInfo(source_).fileName()));
        applyBlurayMetadata();
        if(!networkSource())loadAudioMetadata();
        applyAudioEffects();
        timeline_->setProperty("chapters", media_.value("chapters").toArray());
        if(madvrMode() || direct_) { for(const auto &entry:media_.value("streams").toArray()) {const auto stream=entry.toObject();if(stream.value("type").toString()=="video") {clip_.width=stream.value("width").toInt();clip_.height=stream.value("height").toInt();clip_.fpsNumerator=stream.value("averageFrameRateNumerator").toInt();clip_.fpsDenominator=stream.value("averageFrameRateDenominator").toInt();clip_.totalFrames=frameAtPosition100ns(snap.duration100ns,INT_MAX,clip_.fpsNumerator,clip_.fpsDenominator)+1;pane_->setVideoSize(QSize(clip_.width,clip_.height));break;}} }
        if(!positionRestored_) {positionRestored_=true;
            if(settingsPosition_>=0){resumeAt_=settingsPosition_;settingsPosition_=-1;}
            else if(settings_->value("playback/remember",true).toBool()) {const auto key=QString::fromLatin1(QCryptographicHash::hash(source_.toUtf8(),QCryptographicHash::Sha256).toHex());const auto stored=history_->value("positions/"+key,0).toLongLong();if(stored>0 && stored<snap.duration100ns-10000000)resumeAt_=stored;}
        }
        if(direct_ && ((preset_.isEmpty() && customShaderPackage_.isEmpty()) || (profile()=="Anime" && (qualityStage_==4 || qualityStage_==5)))){
            applyScaling();
        }
        else if(!audioMode_ && !madvrMode() && (!profile().isEmpty() || !customShaderPackage_.isEmpty() || networkSource()))refreshScript();
        else if(!media_.value("streams").toArray().isEmpty()) {bool video=false;for(const auto &entry:media_.value("streams").toArray())video|=entry.toObject().value("type").toString()=="video";if(!video){setDirectMode(true);ready_=true;server_->unloadScript();}}
        if(direct_ && !autoPlay_ && resumeAt_<0 && !seekPending_ && !minimalMode_ && snap.state==ThreeFpState::Ready && snap.selectedVideoStream>=0 && !snap.presentedVideoFrames)seekTime(0);
        const bool discTrackSelection=property("discSelectedAudioPid").isValid()||property("discSelectedSubtitlePid").isValid();
        const auto streams=media_.value("streams").toArray();int audio=playerDefaultTrack(streams,"audio"),subtitle=playerDefaultTrack(streams,"subtitle");
        for(const auto &value:streams){const auto stream=value.toObject();if(property("discSelectedAudioPid").isValid() && stream.value("type").toString()=="audio" && stream.value("streamId").toInt()==property("discSelectedAudioPid").toInt())audio=stream.value("index").toInt();if(property("discSelectedSubtitlePid").isValid() && stream.value("type").toString()=="subtitle" && stream.value("streamId").toInt()==property("discSelectedSubtitlePid").toInt())subtitle=stream.value("index").toInt();}
        if(property("discSelectedSubtitlePid").isValid() && property("discSelectedSubtitlePid").toInt()<0)subtitle=-1;
        setProperty("discSelectedAudioPid",QVariant());setProperty("discSelectedSubtitlePid",QVariant());
        if (reopeningDecoder_) {
            reopeningDecoder_=false;
            if(reopenVideo_>=0 && reopenVideo_!=snap.selectedVideoStream) clock_->selectVideo(reopenVideo_);
            if(!externalAudio_.isEmpty()) attachAudio(externalAudio_);
            else if(reopenAudio_>=0) selectAudio(reopenAudio_);
            selectSubtitle(0,primarySubtitle_); selectSubtitle(1,secondarySubtitle_);
        } else {
        if(audio>=0 && (audio!=snap.selectedAudioStream || lavAudio_) && externalAudio_.isEmpty())selectAudio(audio);
        matchExternalTracks();
        if(externalSubtitle_.isEmpty())selectSubtitle(0,subtitle);
        if(!discTrackSelection)restoreRememberedTracks(streams);
        }
    }
    if(pendingAudioStream_>=0 && (snap.state==ThreeFpState::Ready || snap.state==ThreeFpState::Playing || snap.state==ThreeFpState::Paused)){const int stream=pendingAudioStream_;pendingAudioStream_=-2;selectAudio(stream);}
    if(resumeAt_>=0 && ready_ && !direct_ && !seekPending_ && (snap.state==ThreeFpState::Ready || snap.state==ThreeFpState::Paused || snap.state==ThreeFpState::Playing)){const auto stored=resumeAt_;resumeAt_=-1;seekTime(stored);}
    if (autoPlay_ && resumeAt_<0 && !seekPending_ && seekUiTarget_<0 && (madvrMode() || direct_ || lastFrame_ >= 0) && (lav_ || snap.state == ThreeFpState::Ready || snap.state == ThreeFpState::Paused || (direct_ && snap.state == ThreeFpState::Playing))) { if(!playing_)togglePlayback(); if (playing_) autoPlay_ = false; }
    const auto completed = seekPending_ && direct_ && !lav_ && seekUiTarget_>=0
        ? clock_->completedSeekTimeline(seekUiTarget_) : std::nullopt;
    const bool seekCompleted = completed ? *completed!=0 && *completed==snap.timelineGeneration : snap.timelineGeneration!=generation_;
    const bool presented=!direct_ || autoPlay_ || minimalMode_ || audioMode_ || snap.selectedVideoStream<0 || (snap.presentedVideoFrames>seekPresented_ && snap.frameIndex>=0);
    if (seekPending_ && (keyCompleted || (!keyframeClockPending_ && seekCompleted && presented))) { seekPending_ = false; requested_ = lastFrame_ = -1;
        if(queuedSeek_>=0){const auto next=queuedSeek_;queuedSeek_=-1;seekTime(next,true);return;}
        if(direct_){
            seekUiTarget_=-1;
            if(frameJumpTarget_>=0 && manualFrame_>=0 && snap.frameIndex>=0 && snap.frameIndex!=manualFrame_){
                frameJumpTarget_=manualFrame_=int(snap.frameIndex);
                if(!frameEditPending_)frame_->setText(QString::number(manualFrame_));
            }
        }
        if (lavKeyPending_ && lav_) { lavKeyPending_ = false; lav_->seek(snap.position100ns); } }
    if(!direct_ && !seekPending_ && seekUiTarget_>=0){const auto rendered=outputSnapshot();if(rendered.presentedVideoFrames>seekPresented_ && rendered.frameIndex==frameAtPosition100ns(seekUiTarget_,clip_.totalFrames,clip_.fpsNumerator,clip_.fpsDenominator))seekUiTarget_=-1;}
    drainRelativeSeeks();
    const auto at = position(); const auto duration = snap.duration100ns;
    if(updateLoop(at,snap.state==ThreeFpState::Ended))return;
    timeline_->setProperty("duration", duration);
    if (!time_->hasFocus()) time_->setText(timeText(seekUiTarget_>=0?seekUiTarget_:at).section('.',0,minimalMode_?0:-1)); duration_->setText("/ " + timeText(duration));
    frame_->setEnabled(!audioMode_);if (!frame_->hasFocus() && !frameEditPending_) frame_->setText(audioMode_?QStringLiteral("—"):QString::number(frameAtPosition100ns(at, clip_.totalFrames, clip_.fpsNumerator, clip_.fpsDenominator)));
    if (!timeline_->isSliderDown() && seekUiTarget_<0 && !seekPending_ && duration > 0) { QSignalBlocker blocker(timeline_); timeline_->setValue(static_cast<int>(at * 100000 / duration)); }
    if (!madvrMode() && !seekPending_ && ready_) {
        const int target=frameAtPosition100ns(at, clip_.totalFrames, clip_.fpsNumerator, clip_.fpsDenominator);
        requestFrame(target);
    }
    if(frameJumpTarget_>=0){const auto rendered=outputSnapshot();if(rendered.swapChainPresents>frameJumpPresents_ && rendered.frameIndex==frameJumpTarget_)frameJumpTarget_=-1;}
    if (playing_ && (snap.state == ThreeFpState::Ended || (lav_ && duration > 0 && at >= duration - 10000))) { playing_ = false; if (lav_) lav_->pause(); clock_->pause(); play_->setText(QStringLiteral("▶")); }
    if ((madvrMode() || direct_) && ready_) lastFrame_=frameAtPosition100ns(at,clip_.totalFrames,clip_.fpsNumerator,clip_.fpsDenominator);
    if(++subtitleTick_>=3 && !source_.isEmpty()) {subtitleTick_=0;if(audioMode_)updateAudioLyrics(at);if(!audioMode_ || !externalSubtitle_.isEmpty() || !externalSecondarySubtitle_.isEmpty())subtitles_->render(at,pane_->surface()->size()*pane_->surface()->devicePixelRatioF(),QSize(clip_.width,clip_.height),subtitleVisible_,settings_->value("subtitle/naturalPgs",true).toBool());else audioSubtitle_->hide();}
    updateProfile();
    if (++infoTick_ >= 50) { infoTick_ = 0; updateInfo(); }
    if(!positionTimer_.isValid() || positionTimer_.elapsed()>=5000){positionTimer_.restart();savePosition();}
}
bool PlayerWindow::eventFilter(QObject *object, QEvent *event) {
    if (event->type()==QEvent::Resize && object==this && controls_ && time_ && !isFullScreen()) {
        updateTransportWidth();
        if (!imageMode_ && ((!minimalMode_ && width()<500) || (minimalMode_ && width()>=540)))
            QTimer::singleShot(0,this,[this]{
                if (!isFullScreen() && !imageMode_) {
                    if (width()<500) setMinimalMode(true);
                    else if (width()>=540) setMinimalMode(false);
                }
            });
    }
    if(event->type()==QEvent::LayoutRequest && object==controls_ && time_)fitTransportControls();
    if(event->type()==QEvent::KeyPress && trackPopup_ && qApp->activePopupWidget()==trackPopup_) {
        auto *key=static_cast<QKeyEvent*>(event);
        if(key->key()<Qt::Key_0 || key->key()>Qt::Key_9)
            if(handleShortcut(key,true))return true;
        return false;
    }
    if(event->type()==QEvent::Resize && object==pane_->surface() && aiCaption_){const auto size=pane_->surface()->size();aiCaption_->setGeometry(24,qMax(0,size.height()-180),qMax(1,size.width()-48),120);}
    if(object==discSurface_ && discMenu_ && discMenu_->active() &&
       (event->type()==QEvent::MouseMove || event->type()==QEvent::MouseButtonRelease)){
        auto *mouse=static_cast<QMouseEvent *>(event);
        if(event->type()==QEvent::MouseMove || mouse->button()==Qt::LeftButton){
            discMenu_->pointer(mouse->position().toPoint(),discSurface_->size(),event->type()==QEvent::MouseButtonRelease);
            return true;
        }
    }
    if(event->type()==QEvent::MouseButtonPress)if(auto *widget=qobject_cast<QWidget *>(object);widget && (widget==controls_ || controls_->isAncestorOf(widget)))chromeIdle_.restart();
    if(event->type()==QEvent::MouseButtonPress && frameEditPending_ && isActiveWindow() && object!=frame_)commitFrameEdit();
    if(event->type()==QEvent::Wheel)if(auto *widget=qobject_cast<QWidget *>(object);widget && (widget==pane_ || pane_->isAncestorOf(widget)) && widget!=info_ && !info_->isAncestorOf(widget) && !imageMode_ && settings_->value("player/wheel","volume").toString()=="volume") {const int delta=static_cast<QWheelEvent *>(event)->angleDelta().y();if(delta)volume_->setValue(std::clamp(volume_->value()+(delta>0?5:-5),0,100));return true;}
    if(event->type()==QEvent::ContextMenu)if(auto *widget=qobject_cast<QWidget *>(object);widget && (widget==pane_ || pane_->isAncestorOf(widget))) {showContextMenu(static_cast<QContextMenuEvent *>(event)->globalPos());return true;}
    if (event->type() == QEvent::KeyPress && (isActiveWindow() || qApp->activeWindow()==controls_ || qApp->activeWindow()==playlistPanel_ || qApp->activeWindow()==fullscreenTitle_ || qApp->activeWindow()==equalizerPopup_)) {
        auto *key = static_cast<QKeyEvent *>(event);
        if(key->key()==Qt::Key_Escape && equalizerPopup_ && equalizerPopup_->isVisible()){equalizerPopup_->close();return true;}
        if (key->key() == Qt::Key_Tab && !minimalMode_ && !source_.isEmpty()) { toggleInfo(); return true; }
        const bool editing = qApp->activePopupWidget() || isShortcutEditor(qobject_cast<QWidget *>(object)) || isShortcutEditor(qApp->focusWidget());
        if(!editing && discMenu_ && discMenu_->active() && discMenuNavigation_){int command=-1;switch(key->key()){case Qt::Key_Return:case Qt::Key_Enter:command=0;break;case Qt::Key_Up:command=1;break;case Qt::Key_Down:command=2;break;case Qt::Key_Left:command=3;break;case Qt::Key_Right:command=4;break;case Qt::Key_Menu:command=5;break;default:break;}if(command>=0){discMenu_->navigate(command);return true;}}
        if(!editing && handleShortcut(key))return true;
        if((key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter) && frameEditPending_){commitFrameEdit();return true;}
        if((key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter) && frameJumpTarget_>=0)return true;
        if ((!editing && (key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter)) || key->key()==Qt::Key_F11) {toggleFullscreen();return true;}
        if(key->key()==Qt::Key_Escape && isFullScreen()) {toggleFullscreen();return true;}
        if (key->modifiers() & Qt::ControlModifier) {
            if (key->key() == Qt::Key_O) { chooseFiles(); return true; }
#ifndef VSR_LITE_PLAYER
            if (key->key() == Qt::Key_P) { const auto file = QFileDialog::getOpenFileName(this, tr("加载 VPY"), PresetStore::directory(), "VapourSynth (*.vpy)"); if (!file.isEmpty()) loadPreset(file); return true; }
#endif
        }
    }
    if(equalizerPopup_ && equalizerPopup_->isVisible()){
        if(event->type()==QEvent::ApplicationDeactivate)equalizerPopup_->close();
        else if(event->type()==QEvent::MouseButtonPress){auto *widget=qobject_cast<QWidget *>(object);if(widget && widget!=equalizerButton_ && widget!=equalizerPopup_ && !equalizerPopup_->isAncestorOf(widget))equalizerPopup_->close();}
    }
    if (event->type()==QEvent::MouseButtonPress) {
        if (object==rate_ || (rate_ && object==rate_->findChild<QLineEdit*>())) { showSpeedPopup(); return true; }
        if (object==videoBadge_ || object==audioBadge_ || object==subtitleBadge_) {
            showTrackPopup(object==videoBadge_ ? "video" : object==audioBadge_ ? "audio" : "subtitle",object==subtitleBadge_ && static_cast<QMouseEvent*>(event)->button()==Qt::RightButton); return true;
        }
    }
    return QMainWindow::eventFilter(object, event);
}
void PlayerWindow::toggleInfo(){
    if(minimalMode_ || source_.isEmpty())return;
    infoVisible_ = !infoVisible_;infoFpsTimer_.invalidate(); updateInfo(); if(infoVisible_){info_->show();info_->raise();}else {static_cast<PlayerInfoPanel *>(info_)->hidePanel();audioInfo_->hidePanel();}
}
bool PlayerWindow::handleShortcut(QKeyEvent *event,bool tracksOnly){
    if (isPlayerFullscreenKey(event->key())) return false;
    const auto key=QKeySequence(event->keyCombination()).toString(QKeySequence::PortableText);
    const auto entries=playerShortcuts(*settings_);
    const int count = playerShortcutCount(*settings_, entries.size());
    for(int row=0;row<count;++row){
        const auto entry=entries.value(row, {{}, "play", 0});
        const auto prefix=shortcutPrefix(row);
        if(!settings_->value(prefix+"enabled",true).toBool())continue;
        const auto assigned = settings_->value(prefix+"key", entry.key).toString();
        if(assigned.isEmpty() || QKeySequence::fromString(assigned,QKeySequence::PortableText).toString(QKeySequence::PortableText)!=key)continue;
        const auto action=settings_->value(prefix+"action",entry.action).toString();const double value=settings_->value(prefix+"value",entry.value).toDouble();
        const bool trackAction=action.endsWith("Tracks");
        if(tracksOnly && !trackAction)return false;
        if(event->isAutoRepeat() && (trackAction || action=="play" || action=="mute" || action=="list" || action=="minimal"))return true;
        if(action.startsWith("menu:")) {
            if(!event->isAutoRepeat())triggerMenuShortcut(action.mid(5));
        } else if(action.startsWith("imageTool_")) {
            if(imageMode_ && !event->isAutoRepeat())
                if(auto *button=imageTools_->findChild<QToolButton*>(action))button->click();
        }
        else if(action=="info"){if(!event->isAutoRepeat())toggleInfo();}
        else if(action=="decoder"){if(!event->isAutoRepeat())decoderBadge_->click();}
        else if(action=="speedPopup"){if(!event->isAutoRepeat())showSpeedPopup();}
        else if(action=="normalRate")setRate(1);
        else if(action=="zoomIn" || action=="zoomOut" || action=="zoomFit"){
            if(!minimalMode_)pane_->updateZoom(action=="zoomFit"?1.f:pane_->zoom()*(action=="zoomIn"?1.25f:.8f),pane_->surface()->rect().center());
        }
        else if(action=="goStart" || action=="goEnd"){if(ready_)seekTime(action=="goStart"?0:snapshot().duration100ns);}
        else if(action=="editTime" || action=="editFrame"){
            auto *edit=action=="editTime"?time_:frame_;
            if(edit->isVisible() && edit->isEnabled()){edit->window()->activateWindow();edit->setFocus();edit->selectAll();}
        }
        else if(action=="play")togglePlayback();
        else if(action=="volume")volume_->setValue(std::clamp(volume_->value()+qRound(value),0,200));
        else if(action=="rate")setRate(speed_+value);
        else if(action=="mute")mute_->click();
        else if(action=="list" && !minimalMode_){if(playlistHidden_) {playlistHidden_=false;playlistDismissed_=false;}
            else if(playlistPinned_) {setPlaylistPinned(false);playlistHidden_=true;playlistPanel_->hide();}
            else setPlaylistPinned(true);
            if(playlistPinned_)for(QTreeWidgetItemIterator it(playlist_);*it;++it)if((*it)->data(0,Qt::UserRole).toString()==source_){playlist_->setCurrentItem(*it);playlist_->scrollToItem(*it);break;}}
        else if(action=="jinc" || action=="d3d11" || action=="auto"){
            if(action=="d3d11")settings_->setValue("render/upscale",7);
            loadPreset(QDir(PresetStore::directory()).filePath("builtin/"+QString(action=="auto"?"Anime.vpy":action=="jinc"?"Anime-4-Jinc.vpy":"Anime-5-D3D11.vpy")));
        }
        else if(action=="moesr" || action=="animeA" || action=="animeFast" || action=="anime1x"){
            const int stage=action=="moesr"?10:action=="animeA"?8:action=="animeFast"?0:6;
            loadPreset(QDir(PresetStore::directory()).filePath("builtin/"+builtinAnimeFiles().at(stage)));
        }
        else if(action=="openngu" || action=="lanczos"){
            loadPreset(QDir(PresetStore::directory()).filePath("builtin/Anime-5-D3D11.vpy"));
            settings_->setValue("render/upscale",action=="openngu"?15:3);applyScaling();updateAlgorithmBadges();
        }
        else if(trackAction)showTrackPopup(action.chopped(6));
        else if(action=="settings")showSettings();
        else if(action=="equalizer")showEqualizer();
        else if(action=="previous" || action=="next")nextFile(action=="previous"?-1:1);
        else if(action=="fullscreen")toggleFullscreen();
        else if(QStringList{"jxl","avif","png","jxlFolder","avifFolder","pngFolder"}.contains(action)){
            const bool choose=action.endsWith("Folder");
            const auto directory=choose?QFileDialog::getExistingDirectory(this,tr("选择截图保存文件夹"),screenshotDirectory()):screenshotDirectory();
            if(!directory.isEmpty())captureImage(false,directory,choose?action.chopped(6):action,true);
        }
        else if(action=="seek"){if(imageMode_)nextFile(value<0?-1:1);else seekRelative(qRound64(value*1e7));}
        else if(action=="frame")stepFrame(value<0?-1:1);
        else if(action=="keyframe")stepKeyframe(value<0?-1:1);
        else if(action=="chapter"){
            qint64 target=value<0?0:clock_->snapshot().duration100ns;const auto at=position();
            for(const auto &item:media_.value("chapters").toArray()){const auto start=qint64(item.toObject().value("start100ns").toDouble());if(value<0 && start<at-10000000)target=qMax(target,start);if(value>0 && start>at+1000000)target=qMin(target,start);}seekTime(target);
        }
        else if(action=="clipboard"){
            auto image=imageMode_?pane_->image():(direct_?clock_:output_)->capture();
            if(!image.isNull()){QByteArray png;QBuffer buffer(&png);buffer.open(QIODevice::WriteOnly);if(image.save(&buffer,"PNG")){auto *mime=new QMimeData;mime->setImageData(image);mime->setData("image/png",png);QApplication::clipboard()->setMimeData(mime);}}
        }
        else if(action=="minimal")setMinimalMode(!minimalMode_);
        return true;
    }
    return false;
}
void PlayerWindow::updateMinimalControls(){
    if(!controls_)return;
    for(auto *widget:controls_->findChildren<QWidget*>(QString(),Qt::FindDirectChildrenOnly))widget->setVisible(!minimalMode_ || widget->property("minimalControl").toBool());
    message_->show();
    videoSplit_->setVisible(!minimalMode_);
    if(minimalMode_){
        if(!property("minimalMode").toBool())normalWindowSize_=size();
        infoVisible_=false;static_cast<PlayerInfoPanel *>(info_)->hidePanel();audioInfo_->hidePanel();playlistPanel_->hide();lyricLabel_->hide();audioSubtitle_->hide();equalizerButton_->show();
        pane_->setImage({});pane_->setSurfaceActive(false);setMinimumSize(360,70);
    }else {setMinimumSize(420,160);equalizerButton_->show();}
    updateTransportWidth();
    setProperty("minimalMode",minimalMode_);layoutChrome();
    if(minimalMode_) controls_->setVisible(isVisible() && !isMinimized());
    if(minimalMode_ && !isFullScreen()){centralWidget()->layout()->invalidate();const auto margins=centralWidget()->layout()->contentsMargins();resize(470,controls_->sizeHint().height()+margins.top()+margins.bottom()+height()-centralWidget()->height());}
}
void PlayerWindow::setMinimalMode(bool enabled){
    if(imageMode_ || (discMenu_ && discMenu_->active()) || minimalMode_==enabled)return;
    const auto at=queuedSeek_>=0 ? queuedSeek_ : seekUiTarget_>=0 ? seekUiTarget_ : resumeAt_>=0 ? resumeAt_ : position();
    const bool resume=playing_ || autoPlay_;minimalMode_=enabled;updateMinimalControls();
    if(!enabled && !isFullScreen())resize(width()>=540 ? QSize(width(),qMax(height(),normalWindowSize_.height())) : normalWindowSize_.expandedTo(QSize(960,500)));
    if (!source_.isEmpty()) {
        server_->unloadScript();
        output_->stop();
        clock_->resetVideoOutput();
        playing_ = seekPending_ = rateApplied_ = false;
        seekUiTarget_ = queuedSeek_ = -1;relativeSeeks_.clear();relativeTimeBase_=-1;keyframeClockPending_=lavKeyPending_=false;
        resumeAt_ = at;
        autoPlay_ = resume;
        openMedia();
    }
}
void PlayerWindow::dragEnterEvent(QDragEnterEvent *event) {
    if(event->mimeData()->hasUrls()){dragStatus_=message_->text();event->acceptProposedAction();}
}
void PlayerWindow::dragMoveEvent(QDragMoveEvent *event) {
    if(!event->mimeData()->hasUrls())return;
    const auto urls=event->mimeData()->urls();if(urls.isEmpty())return;
    const auto suffix=QFileInfo(urls.first().toLocalFile()).suffix().toLower();
    const auto area=pane_->surface()->mapFrom(this,event->position().toPoint());
    if(QStringList{"ass","ssa","srt","sup","vtt"}.contains(suffix))showStatus(area.y()<pane_->surface()->height()*.4?tr("作为次字幕加载(顶部)"):tr("作为主字幕加载(底部)"));
    else if(playerAudioExtensions().contains(suffix))showStatus(!imageMode_ && clock_->snapshot().selectedVideoStream>=0 && area.y()<pane_->surface()->height()*.5?tr("作为外部音频加载"):tr("关闭当前视频，单独播放音频"));
    dragHint_->setText(message_->text());dragHint_->adjustSize();dragHint_->move(qMax(0,(pane_->surface()->width()-dragHint_->width())/2),qMax(0,(pane_->surface()->height()-dragHint_->height())/2));dragHint_->show();dragHint_->raise();
    event->acceptProposedAction();
}
void PlayerWindow::dragLeaveEvent(QDragLeaveEvent *event) {dragHint_->hide();showStatus(dragStatus_);event->accept();}
void PlayerWindow::dropEvent(QDropEvent *event) {
    dragHint_->hide();QStringList videos,audio,mounted;
    const auto area=pane_->surface()->mapFrom(this,event->position().toPoint());
    for(const auto &url:event->mimeData()->urls())if(url.isLocalFile() || url.scheme()=="http" || url.scheme()=="https") {
        const auto path=url.isLocalFile()?url.toLocalFile():url.toString(QUrl::FullyEncoded),suffix=QFileInfo(path).suffix().toLower();
        if(suffix=="vpy")loadPreset(path);else if(QStringList{"ass","ssa","srt","sup","vtt"}.contains(suffix))mounted<<path;else if(playerAudioExtensions().contains(suffix))audio<<path;else videos<<path;
    }
    showStatus(dragStatus_);
    if(!videos.isEmpty()){files_=videos;openFile(videos.first());}
    if(!audio.isEmpty()) {if(!imageMode_ && (!videos.isEmpty() || !deferred_.isEmpty() || clock_->snapshot().selectedVideoStream>=0) && area.y()<pane_->surface()->height()*.5)attachAudio(audio.first());else{files_=audio;openFile(audio.first());}}
    if(!mounted.isEmpty())attachSubtitle(mounted.first(),area.y()<pane_->surface()->height()*.4?1:0);
    event->acceptProposedAction();
}
}
