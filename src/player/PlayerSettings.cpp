#include "player/PlayerBluetooth.h"
#include "player/PlayerThumbnails.h"
#include "player/PlayerBuiltinProfiles.h"
#include "player/PlayerWindow.h"
#include "player/PlayerShortcuts.h"
#include "ui/ShortcutTable.h"
#include "ui/FfmpegVersionsPage.h"
#include "ui/About.h"
#include "ui/PageTheme.h"
#include "player/PortableChart.h"
#include "player/PlayerAiSubtitles.h"
#include "player/PlayerChromePanel.h"
#include "player/PlayerDiscMenu.h"
#include "player/PlayerImageTools.h"
#include <QMenu>
#include "backend/ThreeFpPlayer.h"
#include "backend/LavPlayback.h"
#include "backend/AudioEndpoints.h"
#include "ui/PreviewPane.h"
#include "player/PlayerLanguage.h"
#include "player/PlayerCache.h"
#include "player/PlayerAssociations.h"
#include "player/PlayerStandbyWin.h"
#include "player/PlayerLoginStartup.h"
#include "update/ComponentDownloads.h"
#include "update/SinglePlayerUpdater.h"
#include <QColorDialog>
#include <QFontComboBox>
#include <QFontDatabase>
#include <QApplication>
#include <QTreeWidgetItemIterator>
#include <QTreeWidget>
#include <QLineEdit>
#include <QDesktopServices>
#include <QUrl>
#include <QScrollArea>
#include <QSettings>
#include <QCoreApplication>
#include <QFileInfo>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDir>
#include <QDialog>
#include <QListWidget>
#include <QStackedWidget>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QComboBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QPushButton>
#include <QLabel>
#include <QSlider>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QProcess>
#include <QThread>
#include <QSignalBlocker>
#include <algorithm>

namespace vsr {
namespace {
void collectShortcutActions(QMenu *menu,const QString &prefix,QList<ShortcutAction> &actions) {
    // These menu entries already have named actions in the default bindings.
    static const QSet<QString> existing{"playerAnimeStage0","playerAnimeStage6","playerAnimeStage8","playerAnimeStage10",
        "playerPrimaryScale3","playerPrimaryScale4","playerPrimaryScale7","playerPrimaryScale15"};
    for(auto *item:menu->actions()) {
        if(auto *folder=item->menu())collectShortcutActions(folder,prefix+folder->title()+" / ",actions);
        else if(!item->objectName().isEmpty() && !existing.contains(item->objectName())) {
            auto label=item->text();
            if(item->objectName()=="playerLoopIn" || item->objectName()=="playerLoopOut")label=label.section(" (",0,0);
            actions.append({"menu:"+item->objectName(),prefix+label});
        }
    }
}
QList<ShortcutAction> playerShortcutActions(QMenu *menu,PlayerImageTools *images)
{
    QList<ShortcutAction> actions {{"none",PlayerWindow::tr("无")},{"play",PlayerWindow::tr("播放 / 暂停")},
        {"volume",PlayerWindow::tr("音量 (%)"),true},{"rate",PlayerWindow::tr("倍速"),true},
        {"mute",PlayerWindow::tr("静音")},{"list",PlayerWindow::tr("列表定位")},
        {"jinc",PlayerWindow::tr("Jinc 直通")},{"d3d11",PlayerWindow::tr("D3D11 直通")},
        {"auto",PlayerWindow::tr("自动切换")},{"seek",PlayerWindow::tr("跳转 (秒)"),true},
        {"frame",PlayerWindow::tr("逐帧"),true},{"keyframe",PlayerWindow::tr("关键帧"),true},
        {"chapter",PlayerWindow::tr("章节"),true},{"clipboard",PlayerWindow::tr("当前帧 PNG 到剪贴板")},
        {"minimal",PlayerWindow::tr("极简模式")},
        {"moesr",PlayerWindow::tr("MoeSR-50K")},
        {"animeA",PlayerWindow::tr("A4K-A-CNN+")},
        {"animeFast",PlayerWindow::tr("A4K-AFast-CNN+")},
        {"anime1x",PlayerWindow::tr("A4K-1X-CNN+")},
        {"openngu",PlayerWindow::tr("OpenNGU")},
        {"lanczos",PlayerWindow::tr("Lanczos3")},
        {"videoTracks",PlayerWindow::tr("选择视频轨")},
        {"audioTracks",PlayerWindow::tr("选择音轨")},
        {"subtitleTracks",PlayerWindow::tr("选择字幕轨")},
        {"settings",PlayerWindow::tr("设置")},
        {"equalizer",PlayerWindow::tr("均衡器")},
        {"previous",PlayerWindow::tr("上一个文件")},
        {"next",PlayerWindow::tr("下一个文件")},
        {"fullscreen",PlayerWindow::tr("全屏")},
        {"jxl",PlayerWindow::tr("JXL 截图并复制")},
        {"jxlFolder",PlayerWindow::tr("选择文件夹保存 JXL 截图")},
        {"avif",PlayerWindow::tr("AVIF 截图并复制")},
        {"avifFolder",PlayerWindow::tr("选择文件夹保存 AVIF 截图")},
        {"png",PlayerWindow::tr("PNG 截图并复制")},
        {"pngFolder",PlayerWindow::tr("选择文件夹保存 PNG 截图")},
        {"decoder",PlayerWindow::tr("切换硬件 / 软件解码")},{"info",PlayerWindow::tr("显示 / 隐藏播放信息")},
        {"speedPopup",PlayerWindow::tr("打开倍速面板")},{"normalRate",PlayerWindow::tr("恢复 1× 倍速")},
        {"zoomIn",PlayerWindow::tr("放大画面")},{"zoomOut",PlayerWindow::tr("缩小画面")},{"zoomFit",PlayerWindow::tr("画面适合窗口")},
        {"goStart",PlayerWindow::tr("跳到开头")},{"goEnd",PlayerWindow::tr("跳到结尾")},
        {"editTime",PlayerWindow::tr("输入跳转时间")},{"editFrame",PlayerWindow::tr("输入跳转帧号")}};
    collectShortcutActions(menu,{},actions);
    for(auto *button:images->findChildren<QToolButton*>()) {
        if(button->objectName().startsWith("imageTool_") && button->objectName()!="imageTool_cube")
            actions.append({button->objectName(),PlayerWindow::tr("图片")+" / "+button->accessibleName()});
    }
    return actions;
}
}

bool PlayerWindow::madvrMode() const { return QFileInfo(source_).suffix().compare("mpls",Qt::CaseInsensitive)!=0 && !imageMode_ && !networkSource() && settings_->value("player/renderer","VS").toString()=="madVR"; }
void PlayerWindow::resetStatistics() { skippedFrames_=submittedFrames_=0; frameMilliseconds_=0;infoFpsTimer_.invalidate();infoCurrentFps_=0;if(interpolationWarning_)showInterpolationWarning(false);suspendQualityCheck(); }
void PlayerWindow::toggleFullscreen() {
    suspendQualityCheck();
    if (isFullScreen()) { if(minimalMode_)setMinimalMode(false);controls_->show();fullscreenTitle_->hide();showNormal(); if(!normalGeometry_.isEmpty()) restoreGeometry(normalGeometry_);
        if(!playlistPinned_ && playlistExpansion_>0){resize(qMax(minimumWidth(),width()-playlistExpansion_),height());playlistExpansion_=0;}
        dockPlaylist(); }
    else { if(minimalMode_)setMinimalMode(false);normalGeometry_=saveGeometry(); controls_->show();chromeIdle_.restart();showFullScreen();dockPlaylist();pane_->setFocus(); }
}
int PlayerWindow::prefetchCount() const {
    if(imageMode_)return 0;
    if(!settings_->value("performance/predecode",true).toBool()) return 0;
    // Compute utilization is not queue pressure: stopping lookahead at 50% GPU
    // serialized RIFE inference precisely when concurrent work was needed.
    if(usage_.ram>=settings_->value("performance/ram",50).toInt() || usage_.vram>=95) return 0;
    const auto headroom=usage_.totalMemoryMiB*(settings_->value("performance/ram",50).toInt()-usage_.ram)/100.0;
    const double frameMiB=std::max(1.0,double(clip_.width)*clip_.height*8/1048576);
    return std::clamp(static_cast<int>(headroom/frameMiB),0,std::clamp(settings_->value("performance/frames",8).toInt(),1,16));
}
void PlayerWindow::applySettings(bool reopen) {
    const bool resume=playing_ || autoPlay_;
    const qint64 at=!imageMode_ && ready_?position():-1;
    usage_=resources_.sample(reopen);
    const int cpu=std::clamp(settings_->value("performance/cpu",100).toInt(),1,100);
    const auto headroom=usage_.totalMemoryMiB*(std::clamp(settings_->value("performance/ram",50).toInt(),1,100)-usage_.ram)/100.0+usage_.memoryMiB;
    server_->setResourceLimits(interpolationStage()>=0?qMax(1,QThread::idealThreadCount()):qMax(1,QThread::idealThreadCount()*cpu/100),std::clamp(static_cast<int>(headroom),64,8192));
    applyScaling();
    applyColorSettings();
    auto *visible=direct_?clock_.get():output_.get();
    visible->setOutputFormat(settings_->value("decode/output").toString());
    clock_->setDecodeMode(settings_->value("decode/mode",2).toUInt());
    clock_->setSoftwarePreScale(settings_->value("decode/softwarePreScaleHeight",0).toInt());
    const int savedVolume=std::clamp(settings_->value("player/volume",100).toInt(),0,200);const bool savedMuted=settings_->value("player/muted",false).toBool();
    volume_->setValue(savedVolume);
    mute_->setChecked(savedMuted);
    setRate(settings_->value("player/speed",1).toDouble());
    subtitleVisible_=settings_->value("subtitle/visible",true).toBool();
    applyAppearance();
    if(time_)updateTransportWidth();
    dockPlaylist();
    settings_->sync(); if(reopen && !(discMenu_ && discMenu_->active()) && !source_.isEmpty() && !imageMode_) {const auto path=source_;if(openFile(path)){autoPlay_=resume;settingsPosition_=at;}}
}
void PlayerWindow::applyAppearance() {
    language_->setLanguage(settings_->value("basic/language","zh_CN").toString());
    language_->updateWidgets(this);
    if(source_.isEmpty())pane_->setPlaceholderText({});
    const QColor color(settings_->value("theme/background","#202124").toString());
    QFontDatabase::setApplicationFallbackFontFamilies(QChar::Script_Han,{settings_->value("theme/chineseFont","Microsoft YaHei UI").toString()});
    const auto latin=settings_->value("theme/latinFont","Comic Sans MS").toString();
    const auto scale=std::clamp(settings_->value("theme/fontScale",100).toInt(),80,150);
    QFont font(latin);font.setPointSizeF(9.75*scale/100.0);qApp->setFont(font);setFont(font);
    auto style=property("playerBaseStyle").toString();if(color.isValid())style.replace("#202124",color.name());
    auto family=latin;family.replace('\\',"\\\\").replace('"',"\\\"");setStyleSheet(style+QString("QWidget{font-family:\"%1\";font-size:%2pt;}").arg(family).arg(font.pointSizeF()));
    setWindowOpacity(std::clamp(settings_->value("theme/opacity",100).toInt(),10,100)/100.0);
    const auto chromeStyle=[](const QString &name){return QString("QWidget#%1,QWidget#%1 QWidget{background:transparent;color:#e8eaed;} QWidget#%1 QPushButton,QWidget#%1 QLabel[playerBadge=\"true\"],QWidget#%1 QLineEdit,QWidget#%1 QDoubleSpinBox{background:rgba(48,50,56,90);border:1px solid #70747b;} QWidget#%1 QLabel[playerBadge=\"true\"]{padding:3px;color:#c3c8d1;} QWidget#%1 QTreeWidget::item:selected{background:rgba(66,109,167,150);} QWidget#%1 QMenu{background:#292b30;}").arg(name);};
    controls_->setStyleSheet(chromeStyle("playerControls"));
    setProperty("playerMenuOpacity",std::clamp(settings_->value("theme/menuOpacity",100).toInt(),10,100));playlistPanel_->setStyleSheet(chromeStyle("playerPlaylistPanel"));fullscreenTitle_->setStyleSheet(chromeStyle("playerFullscreenTitle"));
    static_cast<PlayerChromePanel *>(controls_)->setTransparency(settings_->value("theme/bottomTransparency",0).toInt());
    static_cast<PlayerChromePanel *>(playlistPanel_)->setTransparency(settings_->value("theme/playlistTransparency",50).toInt());
    settings_->setValue("theme/bottomTransparency",std::clamp(settings_->value("theme/bottomTransparency",0).toInt(),0,100));settings_->setValue("theme/playlistTransparency",std::clamp(settings_->value("theme/playlistTransparency",50).toInt(),0,100));
    if(auto *percent=controls_->findChild<QLineEdit *>("playerVolumePercent"))
        percent->setFixedWidth(qMax(54,percent->fontMetrics().horizontalAdvance("200%")+12));
    rate_->setFixedWidth(qMax(65,rate_->fontMetrics().horizontalAdvance("16.00×")+12));
    frame_->setFixedWidth(qMax(65,frame_->fontMetrics().horizontalAdvance("0000000")+12));
    message_->ensurePolished();message_->setFixedHeight(message_->fontMetrics().height()+4);
    resolveParetoImage(*settings_);
    const auto skin=QDir(QFileInfo(settings_->fileName()).absolutePath()).filePath("themes.ini");
    applyPageTheme(pane_->findChild<QLabel*>("previewPlaceholder"),skin,"VSP-Main");
    for(auto *dialog:findChildren<QDialog *>()){dialog->setFont(font);if(dialog->objectName()=="playerSettings")applyPageTheme(dialog,skin,"VSP-Settings");}
    for(QTreeWidgetItemIterator item(playlist_);*item;++item){auto itemFont=(*item)->font(0);itemFont.setFamilies(font.families());itemFont.setPointSizeF(font.pointSizeF());(*item)->setFont(0,itemFont);}
}
bool PlayerWindow::saveConfiguration(const QString &path) {
    settings_->sync(); if(QFileInfo(path).absoluteFilePath()==QFileInfo(settings_->fileName()).absoluteFilePath()) return settings_->status()==QSettings::NoError;
    QSettings output(path,QSettings::IniFormat);output.clear();for(const auto &key:settings_->allKeys()) output.setValue(key,settings_->value(key));output.sync();return output.status()==QSettings::NoError;
}
bool PlayerWindow::loadConfiguration(const QString &path) {
    if(!QFileInfo(path).isFile()) return false; QSettings input(path,QSettings::IniFormat);QVariantMap values;
    for(const auto &key:input.allKeys()) values.insert(key,input.value(key)); if(input.status()!=QSettings::NoError || values.isEmpty()) return false;
    settings_->clear(); for(auto it=values.begin();it!=values.end();++it) settings_->setValue(it.key(),it.value());
    migratePlayerShortcuts(*settings_);
    preset_=settings_->value("player/preset").toString(); if(!QFileInfo::exists(preset_)) preset_.clear(); interpolationAuto_=interpolationStage()>=0 && settings_->value("player/interpolationAuto",false).toBool(); applySettings(true); return true;
}
void PlayerWindow::showSettings() {
    QDialog dialog(this); dialog.setObjectName("playerSettings");dialog.setWindowTitle(tr("VS Player 设置 · %1").arg(VSR_VERSION));dialog.resize(880,620);
    auto *outer=new QVBoxLayout(&dialog);auto *body=new QHBoxLayout;outer->addLayout(body,1);auto *categories=new QListWidget(&dialog);categories->addItems({tr("基本设置"),tr("主题设置"),tr("播放设置"),tr("性能设置"),tr("解码设置"),tr("渲染设置"),tr("缓存设置"),tr("文件关联"),tr("字幕设置"),tr("组件下载"),tr("FFmpeg 版本管理")});categories->setFixedWidth(145);body->addWidget(categories);
    categories->ensurePolished();int categoryWidth=145;for(int i=0;i<categories->count();++i)categoryWidth=qMax(categoryWidth,categories->fontMetrics().horizontalAdvance(categories->item(i)->text())+32);categories->setFixedWidth(categoryWidth);
    auto *stack=new QStackedWidget(&dialog);body->addWidget(stack,1);connect(categories,&QListWidget::currentRowChanged,stack,&QStackedWidget::setCurrentIndex);
    const auto page=[&] {auto *scroll=new QScrollArea(stack);scroll->setWidgetResizable(true);auto *widget=new QWidget(scroll);scroll->setWidget(widget);stack->addWidget(scroll);auto *form=new QFormLayout(widget);form->setVerticalSpacing(14);form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);return form;};
    dialog.setStyleSheet("QScrollArea,QScrollArea > QWidget > QWidget,QLabel,QCheckBox,QGroupBox{background:transparent;}");
    auto *basic=page();auto *volume=new QSpinBox(&dialog);volume->setRange(0,200);volume->setSuffix(" %");volume->setValue(volume_->value());basic->addRow(tr("默认音量"),volume);
    auto *subtitles=new QCheckBox(tr("显示挂载字幕"),&dialog);subtitles->setChecked(subtitleVisible_);basic->addRow(subtitles);
    auto *thumbnails=new QCheckBox(tr("进度条悬停缩略图（独立单帧解码）"),&dialog);thumbnails->setObjectName("playerThumbnails");thumbnails->setChecked(settings_->value("playback/thumbnails",true).toBool());basic->addRow(thumbnails);
    auto *configInfo=new QLabel(tr("播放器设置保存在 config/player.ini，FFmpeg 版本与用途保存在 config/ffmpeg.ini。\n可将全部设置导出为一个 INI，或载入已有配置。\nEnter / F11: 无边框全屏; Esc或者划出顶栏退出全屏。"),&dialog);configInfo->setWordWrap(true);basic->addRow(configInfo);
    auto *language=new QComboBox(&dialog);language->setObjectName("playerLanguage");language->addItem(tr("中文"),"zh_CN");language->addItem("English","en_US");language->setCurrentIndex(qMax(0,language->findData(settings_->value("basic/language","zh_CN"))));basic->addRow(tr("语言"),language);
    auto *autoplay=new QCheckBox(tr("打开文件自动播放；关闭则准备首帧并暂停"),&dialog);autoplay->setObjectName("playerAutoplay");autoplay->setChecked(settings_->value("basic/autoplay",true).toBool());basic->addRow(autoplay);
#ifdef VSR_LITE_PLAYER
    auto *autoCheck = new QCheckBox(tr("启动时自动检查单文件更新"), &dialog);
    autoCheck->setChecked(settings_->value("basic/autoCheckUpdates", true).toBool());
    auto *checkNow = new QPushButton(tr("立即检查更新"), &dialog);
    basic->addRow(autoCheck,checkNow);
    connect(checkNow,&QPushButton::clicked,&dialog,[&dialog]{ (new SinglePlayerUpdater(&dialog))->check(false); });
#endif
    auto *sessionStandby = new QCheckBox(tr("打开播放器后在本次登录中保持待机"), &dialog);
    sessionStandby->setObjectName("playerSessionStandby");
    sessionStandby->setToolTip(tr("关闭播放窗口后继续待机。关闭此选项会结束当前待机，已打开的媒体继续播放。"));
    basic->addRow(sessionStandby);
    auto *standby = new QCheckBox(tr("登录 Windows 后后台待机，加快打开媒体"), &dialog);
    standby->setObjectName("playerLoginStandby");
    standby->setToolTip(tr("仅在勾选后登记 Windows 登录启动项。关闭后仍可在本次登录中使用待机。"));
    basic->addRow(standby);
    QSettings startup(playerStartupRunKey, QSettings::NativeFormat);
    const auto standbyExe = playerStartupExecutable();
    const auto standbyCommand = playerStartupCommand(standbyExe);
    sessionStandby->setEnabled(QFileInfo(standbyExe).isAbsolute() && QFileInfo(standbyExe).isFile());
    sessionStandby->setChecked(sessionStandby->isEnabled() && settings_->value("basic/standbyInSession", playerSessionDefault).toBool());
    standby->setEnabled(sessionStandby->isEnabled() && standbyCommand.size() < MAX_PATH);
    standby->setChecked(standby->isEnabled() && startup.value(playerStartupName).toString().compare(standbyCommand, Qt::CaseInsensitive) == 0);
    const auto applyStandby = [&] {
        startup.sync();
        const auto previous = startup.value(playerStartupName).toString();
        const bool loginChanged = standby->isEnabled() &&
            standby->isChecked() != (previous.compare(standbyCommand, Qt::CaseInsensitive) == 0);
        const bool sessionChanged = sessionStandby->isEnabled() &&
            sessionStandby->isChecked() != settings_->value("basic/standbyInSession", playerSessionDefault).toBool();
        if (!loginChanged && !sessionChanged) return true;
        const bool start = (sessionChanged && sessionStandby->isChecked()) || (loginChanged && standby->isChecked());
        const auto nativeExe = QDir::toNativeSeparators(standbyExe).toStdWString();
        if (loginChanged) {
            if (standby->isChecked()) startup.setValue(playerStartupName, standbyCommand);
            else startup.remove(playerStartupName);
            startup.sync();
        }
        if (!loginChanged || startup.status() == QSettings::NoError) {
            QProcess process;
            process.setProgram(standbyExe);
            process.setArguments({QStringLiteral("--standby")});
            process.setWorkingDirectory(QFileInfo(standbyExe).absolutePath());
            auto environment = QProcessEnvironment::systemEnvironment();
            environment.remove("VSR_PLAYER_CONFIG");
#ifdef VSR_LITE_PLAYER
            auto paths = environment.value("PATH").split(';');
            paths.removeAll(QDir::toNativeSeparators(QCoreApplication::applicationDirPath()));
            environment.insert("PATH", paths.join(';'));
            environment.remove("VSR_SINGLE_PLAYER_PATH");
            environment.remove("VSR_PLAYER_NEW_CONFIG");
#endif
            process.setProcessEnvironment(environment);
            if (!start || vspStandbyExists(nativeExe.c_str()) || process.startDetached()) {
                if (sessionChanged) {
                    settings_->setValue("basic/standbyInSession", sessionStandby->isChecked());
                    settings_->sync();
                }
                if (!start && !sessionStandby->isChecked()) vspStopStandby(nativeExe.c_str());
                const QString suffix = QStringLiteral("\" --standby");
                if (loginChanged && standby->isChecked() && previous.startsWith('"') && previous.endsWith(suffix)) {
                    const auto previousExe = previous.mid(1, previous.size() - suffix.size() - 1);
                    vspStopStandby(previousExe.toStdWString().c_str());
                }
                return true;
            }
            if (loginChanged) {
                if (previous.isEmpty()) startup.remove(playerStartupName);
                else startup.setValue(playerStartupName, previous);
                startup.sync();
            }
        }
        QMessageBox::warning(&dialog, tr("后台待机"), tr("无法更新后台待机设置。"));
        return false;
    };
    auto *screenshotRow=new QWidget(&dialog);auto *screenshotLayout=new QHBoxLayout(screenshotRow);screenshotLayout->setContentsMargins(0,0,0,0);auto *screenshotPath=new QLineEdit(screenshotDirectory(),screenshotRow);screenshotPath->setObjectName("playerScreenshotPath");screenshotLayout->addWidget(screenshotPath,1);auto *screenshotBrowse=new QPushButton(tr("选择文件夹…"),screenshotRow);screenshotLayout->addWidget(screenshotBrowse);basic->addRow(tr("默认截图保存路径"),screenshotRow);connect(screenshotBrowse,&QPushButton::clicked,&dialog,[&]{const auto path=QFileDialog::getExistingDirectory(&dialog,tr("选择截图保存文件夹"),screenshotPath->text());if(!path.isEmpty())screenshotPath->setText(path);});
    basic->addRow(new QLabel(tr("当前版本：%1").arg(VSR_VERSION),&dialog));
    const auto skinPath=QDir(QFileInfo(settings_->fileName()).absolutePath()).filePath("themes.ini");applyPageTheme(&dialog,skinPath,"VSP-Settings");
    auto *theme=page();auto *skinButton=new QPushButton(tr("设置各页面背景、透明度和亮度…"),&dialog);skinButton->setObjectName("playerPageThemes");theme->addRow(skinButton);connect(skinButton,&QPushButton::clicked,&dialog,[&]{if(editPageThemes(&dialog,skinPath,{"VSP-Main","VSP-Settings"})){applyAppearance();applyPageTheme(&dialog,skinPath,"VSP-Settings");}});auto *chineseFont=new QFontComboBox(&dialog);chineseFont->setObjectName("playerChineseFont");chineseFont->setCurrentFont(QFont(settings_->value("theme/chineseFont","Microsoft YaHei UI").toString()));theme->addRow(tr("中文字体"),chineseFont);
    auto *latinFont=new QFontComboBox(&dialog);latinFont->setObjectName("playerLatinFont");latinFont->setCurrentFont(QFont(settings_->value("theme/latinFont","Comic Sans MS").toString()));theme->addRow(tr("西文字体"),latinFont);
    auto *fontScale=new QSpinBox(&dialog);
    fontScale->setObjectName("playerFontScale");fontScale->setRange(80,150);fontScale->setSingleStep(5);
    fontScale->setSuffix(" %");fontScale->setValue(settings_->value("theme/fontScale",100).toInt());
    theme->addRow(tr("界面字号"),fontScale);
    auto *background=new QPushButton(settings_->value("theme/background","#202124").toString(),&dialog);background->setObjectName("playerBackground");theme->addRow(tr("背景色"),background);connect(background,&QPushButton::clicked,&dialog,[&]{const auto color=QColorDialog::getColor(QColor(background->text()),&dialog);if(color.isValid())background->setText(color.name());});
    auto *opacity=new QSpinBox(&dialog);opacity->setObjectName("playerOpacity");opacity->setRange(10,100);opacity->setSuffix(" %");opacity->setValue(settings_->value("theme/opacity",100).toInt());theme->addRow(tr("窗口不透明度"),opacity);
    const auto transparency=[&](const QString &key,const QString &name,const QString &label){auto *value=new QSpinBox(&dialog);value->setObjectName(name);value->setRange(0,100);value->setSuffix(" %");value->setValue(settings_->value(key,50).toInt());value->setToolTip(tr("0% 为不透明，100% 为透明；按钮和文字保持可读。"));theme->addRow(label,value);return value;};
    auto *bottomTransparency=transparency("theme/bottomTransparency","playerBottomTransparency",tr("底部不透明度"));
    bottomTransparency->setValue(100-settings_->value("theme/bottomTransparency",0).toInt());bottomTransparency->setToolTip(tr("100% 为完全不透明。"));
    auto *menuOpacity=new QSpinBox(&dialog);menuOpacity->setObjectName("playerMenuOpacity");menuOpacity->setRange(10,100);menuOpacity->setSuffix(" %");menuOpacity->setValue(settings_->value("theme/menuOpacity",100).toInt());theme->addRow(tr("右键及倍速菜单不透明度"),menuOpacity);
    auto *playlistTransparency=transparency("theme/playlistTransparency","playerPlaylistTransparency",tr("右侧播放列表透明度"));
    auto *playback=page();auto *remember=new QCheckBox(tr("记忆视频 / 音频播放位置"),&dialog);remember->setObjectName("playerRemember");remember->setChecked(settings_->value("playback/remember",true).toBool());playback->addRow(remember);
    auto *rememberTracks = new QCheckBox(tr("记住每个视频的音轨与字幕轨"), &dialog);
    rememberTracks->setChecked(settings_->value("playback/rememberTracks",true).toBool());
    playback->addRow(rememberTracks);
    auto *multithread=new QCheckBox(tr("后台多线程打开文件与源索引"),&dialog);multithread->setObjectName("playerMultithread");multithread->setChecked(settings_->value("playback/multithread",true).toBool());playback->addRow(multithread);
    auto *arrows=new QComboBox(&dialog);arrows->setObjectName("playerArrowMode");arrows->addItem(tr("1 秒"),"seconds");arrows->addItem(tr("1 帧"),"frame");arrows->addItem(tr("关键帧"),"keyframe");arrows->setCurrentIndex(qMax(0,arrows->findData(settings_->value("playback/arrows","seconds"))));arrows->hide();
    auto *ctrl=new QSpinBox(&dialog);ctrl->setObjectName("playerCtrlSeconds");ctrl->setRange(1,3600);ctrl->setSuffix(" s");ctrl->setValue(settings_->value("playback/ctrlSeconds",10).toInt());ctrl->hide();
    auto *ctrlAlt=new QSpinBox(&dialog);ctrlAlt->setObjectName("playerCtrlAltSeconds");ctrlAlt->setRange(1,3600);ctrlAlt->setSuffix(" s");ctrlAlt->setValue(settings_->value("playback/ctrlAltSeconds",60).toInt());ctrlAlt->hide();
    auto *openingInfo=new QLabel(tr("位置保存为媒体时间，倍帧 VPY 按输出帧率重新定位。关闭多线程选项时 VS 源使用单解码线程；3FP 的播放工作线程仍保留，界面不承担解码。"),&dialog);openingInfo->setWordWrap(true);playback->addRow(openingInfo);
    auto *performance=page();auto *preset=new QComboBox(&dialog);preset->addItems({tr("常规 · 全部 50%"),tr("极致 · 全部 100%"),tr("自定义")});performance->addRow(tr("性能预设"),preset);
    auto *predecode=new QCheckBox(tr("有资源盈余时提前处理后续帧"),&dialog);predecode->setChecked(settings_->value("performance/predecode",true).toBool());performance->addRow(predecode);
    QList<QSpinBox*> limits;const QStringList keys{"cpu","gpu","ram","vram"};const QStringList labels{tr("CPU 最大占用"),tr("GPU 最大占用"),tr("内存最大占用"),tr("进程显存预算最大占用")};
    for(int n=0;n<4;++n) {auto *limit=new QSpinBox(&dialog);limit->setRange(1,100);limit->setSuffix(" %");limit->setValue(std::clamp(settings_->value("performance/"+keys[n],50).toInt(),1,100));performance->addRow(labels[n],limit);limits<<limit;}
    bool normal=true,extreme=true;for(auto *limit:limits){normal&=limit->value()==50;extreme&=limit->value()==100;}preset->setCurrentIndex(normal?0:extreme?1:2);
    connect(preset,&QComboBox::currentIndexChanged,&dialog,[limits](int n){if(n<2)for(auto *limit:limits)limit->setValue(n?100:50);});
    for(auto *limit:limits)connect(limit,&QSpinBox::valueChanged,&dialog,[limits,preset]{bool normal=true,extreme=true;for(auto *box:limits){normal&=box->value()==50;extreme&=box->value()==100;}QSignalBlocker blocker(preset);preset->setCurrentIndex(normal?0:extreme?1:2);});
    auto *frames=new QSpinBox(&dialog);frames->setRange(1,16);frames->setValue(settings_->value("performance/frames",8).toInt());performance->addRow(tr("最多提前处理帧数"),frames);
    auto *bufferMiB=new QSpinBox(&dialog);bufferMiB->setObjectName("playerDecodeBufferMiB");bufferMiB->setRange(0,131072);bufferMiB->setSpecialValueText(tr("Auto (内置自动控制，上限为内存预算的一半)"));bufferMiB->setSuffix(" MiB");bufferMiB->setValue(settings_->value("performance/bufferMiB",0).toInt());performance->addRow(tr("4K+ 软解缓冲池上限"),bufferMiB);
    auto *bufferHelp=new QLabel(tr("Auto不超过上方内存最大占用预算的一半，并扣除其他占用及系统内存压力。无压力时使用仅8帧预算，不预占上限；前方30秒扫描发现超过2.5倍码率的尖峰后，在尖峰前15秒临时扩至最多48帧，经过尖峰后自动缩回小队列。"),&dialog);bufferHelp->setWordWrap(true);performance->addRow(bufferHelp);
    auto *resizeFirst=new QCheckBox(tr("先 Jinc 到目标分辨率，再做增强(降低过大源的处理量)"),&dialog);resizeFirst->setChecked(settings_->value("performance/resizeBeforeEnhance",false).toBool());resizeFirst->setToolTip(tr("自动识别大于显示器分辨率的视频并降低分辨率。增强滤镜的分辨率越高，性能开销越大；小于目标分辨率的源保持原尺寸，不会先拉伸再增强。"));performance->addRow(resizeFirst);
    auto *resizeExplanation=new QLabel(resizeFirst->toolTip(),&dialog);resizeExplanation->setWordWrap(true);performance->addRow(resizeExplanation);
    auto *limitInfo=new QLabel(tr("占用阈值控制后台预解码；达到阈值便停止追加。CPU 同时限制 VS 工作线程，内存限制缓存目标。当前帧不强行中断，显存/缓存由插件分配，无法保证全机占用绝不超限。"),&dialog);limitInfo->setWordWrap(true);performance->addRow(limitInfo);
    auto *decode=page();auto *core=new QComboBox(&dialog);core->setObjectName("playerVideoDecoder");core->addItem("3FPlayer (FFF.Native.dll)","3FP");
#ifndef VSR_LITE_PLAYER
    core->addItem("LAV Video Decoder (LAVVideo.ax)","LAV");
#endif
    core->setCurrentIndex(qMax(0,core->findData(settings_->value("decode/video",settings_->value("player/core","3FP")))));decode->addRow(tr("视频解码器"),core);
    auto *audioCore=new QComboBox(&dialog);audioCore->setObjectName("playerAudioDecoder");audioCore->addItem("3FPlayer (FFF.Native.dll)","3FP");
#ifndef VSR_LITE_PLAYER
    audioCore->addItem("LAV Audio Decoder (LAVAudio.ax)","LAV");
#endif
    audioCore->setCurrentIndex(qMax(0,audioCore->findData(settings_->value("decode/audio",settings_->value("player/core","3FP")))));decode->addRow(tr("音频解码器"),audioCore);
#ifndef VSR_LITE_PLAYER
    auto *lavAudioConfig=new QPushButton(tr("打开 LAV Audio 配置…"),&dialog);connect(lavAudioConfig,&QPushButton::clicked,&dialog,[this,&dialog]{if(lav_)lav_->showAudioSettings(reinterpret_cast<void *>(dialog.winId()));else{LavPlayback config;config.showAudioSettings(reinterpret_cast<void *>(dialog.winId()));}});
    auto *lavConfig=new QPushButton(tr("打开 LAV Video 配置…"),&dialog);
    connect(lavConfig,&QPushButton::clicked,&dialog,[this,&dialog]{if(lav_)lav_->showVideoSettings(reinterpret_cast<void *>(dialog.winId()));else {LavPlayback config;config.showVideoSettings(reinterpret_cast<void *>(dialog.winId()));}});
#endif
    auto *hardware=new QComboBox(&dialog);hardware->addItem(tr("3FPlayer · D3D11 硬件解码 (不可用时软件回退)"),2);hardware->addItem(tr("3FPlayer · FFmpeg CPU 软件解码"),1);hardware->setCurrentIndex(settings_->value("decode/mode",2).toInt()==2?0:1);decode->addRow(tr("3FP 解码方式"),hardware);
    auto *output=new QComboBox(&dialog);output->setObjectName("playerOutputFormat");
#ifdef VSR_LITE_PLAYER
    output->addItem(tr("原生输出(默认)"),QString());
#else
    output->addItem(tr("保持 VS 输出(默认)"),QString());
#endif
    auto *preScale=new QComboBox(&dialog);preScale->setObjectName("playerSoftwarePreScale");preScale->addItem(tr("关闭(保持完整源分辨率)"),0);preScale->addItem("2160p",2160);preScale->addItem("1080p",1080);preScale->addItem("720p",720);preScale->setCurrentIndex(qMax(0,preScale->findData(settings_->value("decode/softwarePreScaleHeight",0))));preScale->setToolTip(tr("仅作用于 CPU 软解：在上传前按比例缩小，保留位深和色度格式；降低传输/渲染开销，但牺牲空间细节。硬解与 VS 输出不受影响。"));
    const QStringList formats{"yuv420p","yuv420p10le","yuv420p16le","yuv422p","yuv422p10le","yuv422p16le","yuv444p","yuv444p10le","yuv444p16le","nv12","p010le","p016le","p210le","p216le","uyvy422","yuyv422","yvyu422","ayuv64le","y210le","y216le","xv30le","xv48le","rgb24","bgr24","rgb0","bgra","rgb565le","rgb555le","rgb48le","rgba64le"};
    for(const auto &format:formats)output->addItem(format,format);output->setCurrentIndex(qMax(0,output->findData(settings_->value("decode/output").toString())));decode->addRow(tr("3FP 输出像素格式"),output);
    auto *colorConfig=new QPushButton(tr("打开3FP 解码配置…"),&dialog);colorConfig->setObjectName("playerColorConfig");decode->addRow(colorConfig);connect(colorConfig,&QPushButton::clicked,this,&PlayerWindow::showColorSettings);
#ifndef VSR_LITE_PLAYER
    decode->addRow(lavConfig);decode->addRow(lavAudioConfig);
#endif
    auto *decodeInfo=new QLabel(tr("VS 源解码仍由 VPY 定义；LAV 视频选项用于本地文件播放时钟图。音频可独立使用 LAVAudio.ax。网络固定 3FP；内置原生视频路径使用 3FP。倍速音频使用 3FP / atempo。madVR 视频固定 LAV。"),&dialog);decodeInfo->setWordWrap(true);decode->addRow(decodeInfo);
    auto *bluetooth=new QCheckBox(tr("蓝牙音频延迟补偿"),&dialog);bluetooth->setObjectName("playerBluetoothLatency");bluetooth->setChecked(settings_->value("audio/bluetoothLowLatency",false).toBool());decode->addRow(bluetooth);
    auto *bluetoothCodec=new QComboBox(&dialog);bluetoothCodec->setObjectName("playerBluetoothCodec");bluetoothCodec->addItems({tr("自动（按协议估计）"),"SBC","AAC","aptX","aptX HD","aptX LL","LDAC","LHDC/HWA","L2HC","LC3"});bluetoothCodec->setCurrentIndex(std::clamp(settings_->value("audio/bluetoothCodec",0).toInt(),0,9));decode->addRow(tr("蓝牙编码（手动指定）"),bluetoothCodec);
    auto *bluetoothAdvance=new QSpinBox(&dialog);bluetoothAdvance->setObjectName("playerBluetoothAdvance");bluetoothAdvance->setRange(-100,100);bluetoothAdvance->setSuffix(" ms");bluetoothAdvance->setValue(settings_->value("audio/bluetoothAdvance",0).toInt());decode->addRow(tr("蓝牙额外提前量"),bluetoothAdvance);
    const auto bluetoothInfo=detectBluetoothAudio();auto *bluetoothStatus=new QLabel(bluetoothInfo.protocol?tr("蓝牙端点：%1 · %2").arg(bluetoothInfo.name,QStringList{"","A2DP","HFP","LE Audio","Bluetooth"}.value(bluetoothInfo.protocol)):tr("当前默认输出未识别为蓝牙端点"),&dialog);bluetoothStatus->setWordWrap(true);bluetoothStatus->setToolTip(tr("根据蓝牙协议、手动编码、端点 PCM 格式与屏幕刷新率估计补偿；不是实测延迟，也不会改变蓝牙 codec。"));decode->addRow(bluetoothStatus);
    auto *render=page();auto *renderer=new QComboBox(&dialog);renderer->addItems({"VS","madVR"});renderer->setCurrentText(settings_->value("player/renderer","VS").toString());render->addRow(tr("视频渲染器"),renderer);
    auto *audioRenderer=new QComboBox(&dialog);audioRenderer->setObjectName("playerAudioRenderer");
    audioRenderer->addItem("3FP (WASAPI)","3FP");
#ifndef VSR_LITE_PLAYER
    audioRenderer->addItem(tr("DirectShow 系统渲染器 (LAV Audio Renderer)"),"DirectShow");
#endif
    audioRenderer->setCurrentIndex(qMax(0,audioRenderer->findData(settings_->value("audio/renderer","3FP"))));
    render->addRow(tr("音频渲染器"),audioRenderer);
    auto *audioDevice=new QComboBox(&dialog);audioDevice->setObjectName("playerAudioEndpoint");
    audioDevice->addItem(tr("跟随 Windows 默认输出设备"),QString());
    for(const auto &device:audioEndpoints())audioDevice->addItem(device.name,device.id);
    const auto savedEndpoint=settings_->value("audio/endpoint").toString();
    if(!savedEndpoint.isEmpty() && audioDevice->findData(savedEndpoint)<0)
        audioDevice->addItem(tr("已保存的设备（当前未连接）"),savedEndpoint);
    audioDevice->setCurrentIndex(qMax(0,audioDevice->findData(savedEndpoint)));
    render->addRow(tr("音频输出设备"),audioDevice);
    auto *audioExclusive=new QCheckBox(tr("WASAPI 独占（优先源采样率）"),&dialog);
    audioExclusive->setObjectName("playerAudioExclusive");audioExclusive->setChecked(settings_->value("audio/exclusive",false).toBool());
    render->addRow(audioExclusive);
    auto *audioHelp=new QLabel(tr("3FP 输出解码后的 PCM；共享模式使用系统混音格式。独占模式优先尝试源采样率，不支持时可能回退。\nDirectShow 的设备、独占及码流能力由实际系统渲染器和 LAV 配置决定；3FP 的设备/独占选项不作用于该路径。"),&dialog);
    audioHelp->setWordWrap(true);render->addRow(audioHelp);
    const auto updateAudioControls=[&]{const bool native=audioRenderer->currentData().toString()=="3FP";audioDevice->setEnabled(native);audioExclusive->setEnabled(native && api_.hasAudioOutputControls());};
    connect(audioRenderer,&QComboBox::currentIndexChanged,&dialog,[&]{QSignalBlocker blocker(audioCore);audioCore->setCurrentIndex(qMax(0,audioCore->findData(audioRenderer->currentData().toString()=="3FP"?"3FP":"LAV")));updateAudioControls();});
    connect(audioCore,&QComboBox::currentIndexChanged,&dialog,[&]{audioRenderer->setCurrentIndex(qMax(0,audioRenderer->findData(audioCore->currentData().toString()=="LAV"?"DirectShow":"3FP")));});
    updateAudioControls();
    auto *hdrInfo=new QLabel(tr("RTX TrueHDR：按上游的 SDR→HDR 方案处理，仅在 D3D11 直通启用。源像素格式、NVIDIA 驱动和 Windows HDR 输出需满足内核条件。NV Video HDR 的中灰参数不适用于此接口。"),&dialog);hdrInfo->setObjectName("playerHdrMapping");hdrInfo->setWordWrap(true);render->addRow(tr("HDR 映射"),hdrInfo);
    auto *stableViewport=new QCheckBox(tr("划出播放列表/底部控制时不改变渲染分辨率"),&dialog);stableViewport->setObjectName("playerStableViewport");stableViewport->setChecked(settings_->value("render/stableViewport",true).toBool());stableViewport->setToolTip(tr("控制界面覆盖视频，保持视频视口和渲染分辨率，避免重新分配渲染资源及重建增强链。"));render->addRow(stableViewport);
    auto *animeStages=new QListWidget(&dialog);animeStages->setObjectName("playerAnimeStages");
    QFile animeDescriptions(":/filters/player-menu-descriptions.json");QJsonObject animeNotes;
    if(animeDescriptions.open(QIODevice::ReadOnly))animeNotes=QJsonDocument::fromJson(animeDescriptions.readAll()).object();
    const auto allowed=settings_->value("player/animeStages",defaultAnimeStages()).toStringList();
    for(int stage:builtinAnimeOrder()){auto *item=new QListWidgetItem(qualityNames().at(stage),animeStages);item->setData(Qt::UserRole,stage);item->setToolTip(animeNotes.value("anime/"+QString::number(stage)).toString());item->setCheckState(stage==5 || allowed.contains(QString::number(stage))?Qt::Checked:Qt::Unchecked);if(stage==5)item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);if(stage==settings_->value("player/animeStage",0).toInt())animeStages->setCurrentItem(item);}
    animeStages->ensurePolished();animeStages->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);animeStages->setFixedHeight(animeStages->count()*qMax(animeStages->sizeHintForRow(0),animeStages->fontMetrics().height()+12)+2*animeStages->frameWidth()+4);
    if(!settings_->contains("render/paretoImage"))settings_->setValue("render/paretoImage",QString());
    auto *pareto=new QPushButton(tr("查看超分算法Pareto图"),&dialog);pareto->setObjectName("playerParetoChart");
    connect(pareto,&QPushButton::clicked,&dialog,[this,&dialog]{
        const auto path=resolveParetoImage(*settings_);
        if(path.isEmpty()){QMessageBox::information(&dialog,tr("Pareto图"),tr("请在 %1 的 [render] 中设置 paretoImage=图片路径，支持相对路径。").arg(settings_->fileName()));return;}
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    });render->addRow(pareto);
    render->addRow(new QLabel(tr("自动切换参与档位"),&dialog));render->addRow(animeStages);
    auto *interpolationStages=new QWidget(&dialog);interpolationStages->setObjectName("playerInterpolationStages");auto *stageGrid=new QGridLayout(interpolationStages);stageGrid->setContentsMargins(0,0,0,0);
    QList<QCheckBox*> interpolationChoices;const QStringList stageLabels{tr("RIFE"),tr("RIFE 半尺寸"),"MVTools HQ","MVTools LQ"};
    for(int output=0;output<2;++output){stageGrid->addWidget(new QLabel(output?"D3D11":"Jinc",interpolationStages),output,0);const auto allowedStages=this->interpolationStages(output);for(int stage=0;stage<4;++stage){auto *choice=new QCheckBox(stageLabels[stage],interpolationStages);choice->setObjectName(QString("playerInterpolationStage%1_%2").arg(output).arg(stage));choice->setToolTip(interpolationNames().at(stage));choice->setChecked(allowedStages.contains(QString::number(stage)));stageGrid->addWidget(choice,output,stage+1);interpolationChoices<<choice;}}
    auto *interpolationHeading=new QLabel(tr("补帧自动切换档位"),&dialog);render->addRow(interpolationHeading);render->addRow(interpolationStages);
    auto *animeInfo=new QLabel(tr("单击列表选择起始档位；勾选参与自动降载，D3D11 必选。补帧按各行勾选顺序降载。\n分辨率≥2160p时，禁用内置Anime4k滤镜。手动启用请使用自定义Vapoursynth预设。"),&dialog);animeInfo->setWordWrap(true);render->addRow(animeInfo);
    auto *antiring=new QCheckBox(tr("Anti-ringing · relaxed(仅 Jinc，强度 0.5)"),&dialog);antiring->setChecked(settings_->value("render/antiring",true).toBool());render->addRow(antiring);
    auto *renderInfo=new QLabel(tr("VS模式: VPY 实时滤镜及原生 D3D11 呈现。\nVS模式默认放大/缩小采用 Jinc，同尺寸跳过缩放。\n抗振铃采用开放的局部范围约束。\nmadVR模式: 加载可选 madVR64.ax，处理设置交给 madVR; VS 预设不生效。\n1.1.2起，MadVR私有NGU Anti-Alias已使用原创OpenNGU接入，MadVR不再内置。"),&dialog);renderInfo->setWordWrap(true);auto *rendererHint=new QLabel(tr("ⓘ"),&dialog);rendererHint->setObjectName("playerRendererHint");rendererHint->setToolTip(renderInfo->text());rendererHint->setFixedWidth(24);render->removeWidget(renderer);auto *rendererRow=new QWidget(&dialog);auto *rendererLayout=new QHBoxLayout(rendererRow);rendererLayout->setContentsMargins(0,0,0,0);rendererLayout->addWidget(rendererHint);rendererLayout->addWidget(renderer,1);
    renderer->setObjectName("playerVideoRenderer");
    auto *renderModeLabel=new QLabel(tr("渲染模式"),rendererRow);
    auto *renderMode=new QComboBox(rendererRow);
    renderMode->setObjectName("playerRenderMode");
    renderMode->addItems({"auto","Vulkan","D3D11","D3D12 LinAlg (experimental)"});
    renderMode->setCurrentIndex(std::clamp(settings_->value("render/mode",0).toInt(),0,3));
    renderMode->setToolTip(tr("内置增强优先使用 Vulkan，不可用时回退到 D3D11。D3D12 LinAlg 仅加速 1080p MoeSR-50K。"));
    rendererLayout->addWidget(renderModeLabel);
    rendererLayout->addWidget(renderMode);
    render->setWidget(0,QFormLayout::FieldRole,rendererRow);renderInfo->hide();
#ifdef VSR_LITE_PLAYER
    renderer->clear();renderer->addItem("VS");
    core->setEnabled(false);audioCore->setEnabled(false);
    decodeInfo->setText(tr("3FP 原生解码与显示，支持 D3D11 硬解和 FFmpeg 软解。"));
    output->setItemText(0,tr("保持原生输出(默认)"));
    delete categories->takeItem(9);
    interpolationHeading->hide();interpolationStages->hide();animeInfo->hide();
    resizeFirst->hide();resizeExplanation->hide();frames->hide();performance->labelForField(frames)->hide();
    limitInfo->setText(tr("原生解码器使用自身的有界缓冲队列。"));
    renderInfo->setText(tr("内置 Anime4K A CNN、AFast CNN、AFast 1X，各有普通和额外增强两档；1X 由第二上采样放大。"));
#endif
    auto *cache=page();auto *cacheMode=new QComboBox(&dialog);cacheMode->setObjectName("playerCacheMode");cacheMode->addItem(tr("软件目录(默认)"),"default");cacheMode->addItem(tr("自定义目录"),"custom");cacheMode->setCurrentIndex(settings_->value("cache/path").toString().isEmpty()?0:1);cache->addRow(tr("索引缓存位置"),cacheMode);
    auto *cachePath=new QLineEdit(playerCacheDirectory(*settings_),&dialog);cachePath->setObjectName("playerCachePath");cache->addRow(tr("存储路径"),cachePath);auto *browse=new QPushButton(tr("浏览…"),&dialog);cache->addRow(browse);connect(browse,&QPushButton::clicked,&dialog,[&]{const auto directory=QFileDialog::getExistingDirectory(&dialog,tr("选择索引缓存目录"),cachePath->text());if(!directory.isEmpty()){cachePath->setText(directory);cacheMode->setCurrentIndex(1);}});
    auto *cacheSize=new QLabel(&dialog);cacheSize->setObjectName("playerCacheSize");cache->addRow(tr("当前缓存大小"),cacheSize);
    const auto updateCache=[&]{const auto directory=cacheMode->currentIndex()==0?QFileInfo(settings_->fileName()).dir().filePath("cache"):cachePath->text();cacheSize->setText(QString::number(playerCacheBytes(directory)/1048576.0,'f',2)+" MiB");cachePath->setEnabled(cacheMode->currentIndex()==1);};
    connect(cacheMode,&QComboBox::currentIndexChanged,&dialog,[&]{if(cacheMode->currentIndex()==0)cachePath->setText(QFileInfo(settings_->fileName()).dir().filePath("cache"));updateCache();});connect(cachePath,&QLineEdit::textChanged,&dialog,updateCache);updateCache();
    auto *clearCache=new QPushButton(tr("清除视频寻帧索引缓存(ffindex / lwi)"),&dialog);clearCache->setObjectName("playerClearCache");cache->addRow(clearCache);connect(clearCache,&QPushButton::clicked,&dialog,[&]{const bool ok=clearPlayerIndexes(cachePath->text());updateCache();setError(ok?tr("寻帧索引缓存已清除，视频文件保持不变。"):tr("部分索引缓存正在使用或无法删除。"));});
    auto *cacheInfo=new QLabel(tr("索引记录关键帧和寻帧位置，避免重复扫描本地媒体；不缓存视频画面。网络直通不建立 VS 索引。路径、大小、修改时间变化会使用新索引。清除只处理该目录中的 ffindex / lwi 文件。"),&dialog);cacheInfo->setWordWrap(true);cache->addRow(cacheInfo);
    auto *associations=page();auto *associationFormats=new QListWidget(&dialog);associationFormats->setObjectName("playerAssociationFormats");const auto videoFormats=playerVideoExtensions(),audioFormats=playerAudioExtensions(),imageFormats=playerImageExtensions();const auto selected=settings_->value("associations/extensions").toStringList();for(const auto &extension:videoFormats+audioFormats+imageFormats){auto *item=new QListWidgetItem('.'+extension,associationFormats);item->setData(Qt::UserRole,extension);item->setCheckState(selected.contains(extension)?Qt::Checked:Qt::Unchecked);}associations->addRow(associationFormats);
    auto *choices=new QWidget(&dialog);auto *choiceRow=new QHBoxLayout(choices);choiceRow->setContentsMargins(0,0,0,0);const QStringList selections{tr("全选视频"),tr("全选音频"),tr("全选图片"),tr("全选所有"),tr("取消所有")};for(int n=0;n<5;++n){auto *button=new QPushButton(selections[n],&dialog);if(n==2)button->setObjectName("playerSelectImages");choiceRow->addWidget(button);connect(button,&QPushButton::clicked,&dialog,[=]{for(int row=0;row<associationFormats->count();++row){auto *item=associationFormats->item(row);const auto extension=item->data(Qt::UserRole).toString();item->setCheckState(n==3 || (n==0 && videoFormats.contains(extension)) || (n==1 && audioFormats.contains(extension)) || (n==2 && imageFormats.contains(extension))?Qt::Checked:Qt::Unchecked);}});}associations->addRow(choices);
    auto *registerButton=new QPushButton(tr("注册所选格式到当前用户"),&dialog);registerButton->setObjectName("playerRegisterAssociations");associations->addRow(registerButton);connect(registerButton,&QPushButton::clicked,&dialog,[&]{QStringList extensions;for(int n=0;n<associationFormats->count();++n)if(associationFormats->item(n)->checkState()==Qt::Checked)extensions<<associationFormats->item(n)->data(Qt::UserRole).toString();if(registerPlayerAssociations(extensions,playerAssociationExecutable())){settings_->setValue("associations/extensions",extensions);setError(extensions.isEmpty()?tr("已注销 VS Player 文件关联。"):tr("格式已注册；请在 Windows 默认应用中选择 VS Player。"));}else setError(tr("文件关联注册失败。"));});
    auto *unregisterButton=new QPushButton(tr("注销 VS Player 的全部文件关联"),&dialog);
    unregisterButton->setObjectName("playerUnregisterAssociations");associations->addRow(unregisterButton);
    connect(unregisterButton,&QPushButton::clicked,&dialog,[=]{
        for(int i=0;i<associationFormats->count();++i)associationFormats->item(i)->setCheckState(Qt::Unchecked);
        registerButton->click();
    });
    auto *defaultsButton=new QPushButton(tr("打开 Windows 默认应用…"),&dialog);associations->addRow(defaultsButton);connect(defaultsButton,&QPushButton::clicked,&dialog,[]{QDesktopServices::openUrl(QUrl("ms-settings:defaultapps"));});
    auto *thumbnailsInstall=new QPushButton(tr("安装所选格式的资源管理器缩略图"),&dialog);thumbnailsInstall->setObjectName("playerInstallThumbnails");associations->addRow(thumbnailsInstall);
    connect(thumbnailsInstall,&QPushButton::clicked,&dialog,[&]{QStringList extensions;for(int n=0;n<associationFormats->count();++n){auto *item=associationFormats->item(n);const auto ext=item->data(Qt::UserRole).toString();if(item->checkState()==Qt::Checked&&thumbnailExtensions().contains(ext))extensions<<ext;}QString error;if(installPlayerThumbnails(extensions,&error))QMessageBox::information(&dialog,tr("资源管理器缩略图"),tr("已安装到当前用户。重新打开文件夹以查看缩略图；不会修改默认打开程序。"));else QMessageBox::warning(&dialog,tr("资源管理器缩略图"),error);});
    auto *thumbnailsRemove=new QPushButton(tr("移除 VS Player 缩略图并恢复原处理器"),&dialog);thumbnailsRemove->setObjectName("playerRemoveThumbnails");associations->addRow(thumbnailsRemove);
    connect(thumbnailsRemove,&QPushButton::clicked,&dialog,[&]{if(unregisterThumbnailProvider())QMessageBox::information(&dialog,tr("资源管理器缩略图"),tr("已恢复原缩略图处理器。"));else QMessageBox::warning(&dialog,tr("资源管理器缩略图"),tr("缩略图处理器注册失败。"));});
    auto *associationInfo=new QLabel(tr("注册到当前用户，无需管理员权限。Windows 最终默认程序由用户选择；取消选择会移除 VS Player 的打开方式入口，不改写其他程序的默认关联。"),&dialog);associationInfo->setWordWrap(true);associations->addRow(associationInfo);
    auto *subtitlePage=page();
    auto *naturalPgs = new QCheckBox(tr("SUP 字幕自然融合"), &dialog);
    naturalPgs->setObjectName("playerNaturalPgs");
    naturalPgs->setChecked(settings_->value("subtitle/naturalPgs", true).toBool());
    naturalPgs->setToolTip(tr("按视频显示尺寸缩放 SUP/PGS 字幕，保留半透明边缘并在画面内合成。"));
    subtitlePage->addRow(naturalPgs);
    auto *srtStyle=new QPushButton(tr("全局 SRT 字幕样式…"),&dialog);srtStyle->setObjectName("playerSrtStyle");subtitlePage->addRow(srtStyle);connect(srtStyle,&QPushButton::clicked,this,[this]{showSubtitleStyle(true);});
#ifndef VSR_LITE_PLAYER
    auto *aiPackage=new QLineEdit(settings_->value("ai/package",QDir(QCoreApplication::applicationDirPath()).filePath("tools/ai-subtitles/ai-subtitles.json")).toString(),&dialog);aiPackage->setObjectName("playerAiPackage");subtitlePage->addRow(tr("AI 字幕扩展包目录"),aiPackage);
    auto *aiBrowse=new QPushButton(tr("选择 AI 字幕扩展包…"),&dialog);subtitlePage->addRow(aiBrowse);
    connect(aiBrowse,&QPushButton::clicked,&dialog,[&]{const auto path=QFileDialog::getExistingDirectory(&dialog,tr("选择含 ai-subtitles.json 的目录"),aiPackage->text());if(!path.isEmpty())aiPackage->setText(path);});
    connect(aiPackage,&QLineEdit::editingFinished,&dialog,[&]{settings_->setValue("ai/package",aiPackage->text().trimmed());});
    auto *aiInfo=new QLabel(tr("AI 字幕模型与推理运行时需手动下载，不随软件打包；扩展包会执行外部 Python 脚本，请仅导入可信来源。扩展包需配置 worker、python、llamaServer、model、mmproj；启动后检查推理后端和实时速度。"),&dialog);aiInfo->setWordWrap(true);subtitlePage->addRow(aiInfo);
    auto *aiGuide=new QPushButton(tr("打开 AI 字幕组件准备指南"),&dialog);subtitlePage->addRow(aiGuide);
    connect(aiGuide,&QPushButton::clicked,&dialog,[]{QDesktopServices::openUrl(QUrl::fromLocalFile(QDir(QCoreApplication::applicationDirPath()).filePath("tools/ai-subtitles/README.md")));});
    auto *aiModels=new QPushButton(tr("手动下载模型与 mmproj…"),&dialog);subtitlePage->addRow(aiModels);connect(aiModels,&QPushButton::clicked,&dialog,[]{QDesktopServices::openUrl(QUrl("https://huggingface.co/ggml-org/Qwen3-ASR-0.6B-GGUF/tree/main"));});
    auto *aiRuntime=new QPushButton(tr("手动下载 llama.cpp 推理运行时…"),&dialog);subtitlePage->addRow(aiRuntime);connect(aiRuntime,&QPushButton::clicked,&dialog,[]{QDesktopServices::openUrl(QUrl("https://github.com/ggml-org/llama.cpp/releases"));});
    stack->addWidget(new ComponentDownloads(stack));
#endif
    auto *versions = new FfmpegVersionsPage(stack, true);
    auto *versionsScroll = new QScrollArea(stack);
    versionsScroll->setWidgetResizable(true);
    versionsScroll->setWidget(versions);
    stack->addWidget(versionsScroll);
    categories->addItem(tr("快捷键"));auto *shortcutForm=page();
    const auto availableShortcuts=[this] {
        std::unique_ptr<QMenu> menu(buildPlayerMenu(true));
        return playerShortcutActions(menu.get(),imageTools_);
    };
    const auto entries = playerShortcuts(*settings_);
    const int shortcutCount = playerShortcutCount(*settings_, entries.size());
    auto *shortcuts = new ShortcutTable(availableShortcuts(), &dialog);
    shortcuts->setActionProvider(availableShortcuts);
    shortcuts->setObjectName("playerShortcuts");
    shortcuts->setMinimumHeight(380);
    for (int row = 0; row < shortcutCount; ++row) {
        const auto prefix = shortcutPrefix(row);
        const auto entry = entries.value(row, {{}, "play", 0});
        const auto key = settings_->value(prefix+"enabled", true).toBool()
            ? settings_->value(prefix+"key", entry.key).toString() : QString();
        const auto sequence = QKeySequence::fromString(key, QKeySequence::PortableText);
        shortcuts->append({!sequence.isEmpty() && isPlayerFullscreenKey(sequence[0].key()) ? QString() : sequence.toString(QKeySequence::PortableText),
                           settings_->value(prefix+"action", entry.action).toString(),
                           settings_->value(prefix+"value", entry.value).toDouble()});
    }
    shortcutForm->addRow(shortcuts);
    auto *shortcutButtons = new QHBoxLayout;
    auto *addShortcut = new QPushButton(tr("添加快捷键"), &dialog);
    addShortcut->setObjectName("playerAddShortcut");
    auto *removeShortcut = new QPushButton(tr("移除所选"), &dialog);
    removeShortcut->setObjectName("playerRemoveShortcut");
    shortcutButtons->addWidget(addShortcut);
    shortcutButtons->addWidget(removeShortcut);
    shortcutButtons->addStretch();
    shortcutForm->addRow(shortcutButtons);
    const auto updateShortcutButtons = [=] {
        addShortcut->setEnabled(shortcuts->rowCount() < maximumPlayerShortcuts);
        removeShortcut->setEnabled(shortcuts->currentRow() >= entries.size());
    };
    connect(shortcuts, &QTableWidget::currentCellChanged, &dialog, updateShortcutButtons);
    connect(addShortcut, &QPushButton::clicked, &dialog, [=] {
        shortcuts->append({{}, "play"});
        shortcuts->setCurrentCell(shortcuts->rowCount() - 1, 0);
        shortcuts->editItem(shortcuts->currentItem());
    });
    connect(removeShortcut, &QPushButton::clicked, &dialog, [=] {
        if (shortcuts->currentRow() >= entries.size()) shortcuts->removeRow(shortcuts->currentRow());
        updateShortcutButtons();
    });
    updateShortcutButtons();
    categories->addItem(tr("实验性功能"));
    auto *experimental = page();
    experimental->addRow(tr("CPU 预缩放"), preScale);
    auto *oversize = new QCheckBox(tr("允许输出分辨率大于屏幕"), &dialog);
    oversize->setChecked(settings_->value("experimental/oversize", false).toBool());
    experimental->addRow(oversize);
    auto *d3d12 = new QCheckBox(tr("D3D12 硬件解码与呈现"), &dialog);
    d3d12->setChecked(settings_->value("experimental/d3d12", false).toBool());
    experimental->addRow(d3d12);
    const auto updateRenderMode=[&] {
        const bool vs=renderer->currentText()=="VS";
        renderModeLabel->setVisible(vs);
        renderMode->setVisible(vs);
        d3d12->setEnabled(vs && renderMode->currentIndex()==0);
    };
    connect(renderer,&QComboBox::currentTextChanged,&dialog,updateRenderMode);
    connect(renderMode,&QComboBox::currentIndexChanged,&dialog,updateRenderMode);
    updateRenderMode();
    categories->addItem(tr("关于"));page()->addRow(aboutLabel("VS Player",&dialog));
    const int requestedPage=property("settingsPage").isValid()?property("settingsPage").toInt():0;setProperty("settingsPage",QVariant());categories->setCurrentRow(qBound(0,requestedPage,categories->count()-1));
    auto *footer=new QHBoxLayout;auto *load=new QPushButton(tr("加载预设…"),&dialog);load->setObjectName("playerLoadSettings");auto *save=new QPushButton(tr("保存预设…"),&dialog);save->setObjectName("playerSaveSettings");footer->addWidget(load);footer->addWidget(save);footer->addStretch();
    auto *cancel=new QPushButton(tr("取消(&N)"),&dialog);cancel->setObjectName("playerCancelSettings");auto *ok=new QPushButton(tr("确定(&Y)"),&dialog);ok->setObjectName("playerConfirmSettings");ok->setDefault(true);auto *apply=new QPushButton(tr("应用(&A)"),&dialog);apply->setObjectName("playerApplySettings");footer->addWidget(cancel);footer->addWidget(ok);footer->addWidget(apply);outer->addLayout(footer);
    const auto store=[&]{
        const int previousCount = playerShortcutCount(*settings_, entries.size());
        int saved=0;
        for (int row=0;row<shortcuts->rowCount();++row) {
            const auto binding=shortcuts->binding(row);
            if(row>=shortcutCount && binding.key.isEmpty())continue;
            const auto prefix=shortcutPrefix(saved++);
            settings_->setValue(prefix+"key", binding.key);
            settings_->setValue(prefix+"action", binding.action);
            settings_->setValue(prefix+"value", binding.value);
            settings_->setValue(prefix+"enabled", !binding.key.isEmpty());
        }
        for(int row=saved;row<previousCount;++row)settings_->remove(shortcutPrefix(row).chopped(1));
        settings_->setValue("shortcuts/rowCount",saved);
        settings_->setValue("theme/fontScale",fontScale->value());
        settings_->setValue("subtitle/naturalPgs", naturalPgs->isChecked());
        settings_->setValue("render/mode",renderMode->currentIndex());
#ifdef VSR_LITE_PLAYER
        settings_->setValue("basic/autoCheckUpdates",autoCheck->isChecked());
#endif
        settings_->setValue("experimental/d3d12",d3d12->isChecked());settings_->setValue("experimental/oversize",oversize->isChecked());settings_->setValue("playback/rememberTracks",rememberTracks->isChecked());settings_->setValue("playback/thumbnails",thumbnails->isChecked());settings_->setValue("audio/renderer",audioRenderer->currentData());settings_->setValue("audio/endpoint",audioDevice->currentData());settings_->setValue("audio/exclusive",audioExclusive->isChecked());settings_->setValue("performance/bufferMiB",bufferMiB->value());settings_->setValue("decode/softwarePreScaleHeight",preScale->currentData());settings_->setValue("screenshot/path",screenshotPath->text().trimmed());settings_->setValue("basic/language",language->currentData());settings_->setValue("basic/autoplay",autoplay->isChecked());settings_->setValue("theme/chineseFont",chineseFont->currentFont().family());settings_->setValue("theme/latinFont",latinFont->currentFont().family());settings_->setValue("theme/background",background->text());settings_->setValue("theme/opacity",opacity->value());settings_->setValue("theme/bottomTransparency",100-bottomTransparency->value());settings_->setValue("theme/menuOpacity",menuOpacity->value());settings_->setValue("theme/playlistTransparency",playlistTransparency->value());settings_->setValue("playback/remember",remember->isChecked());settings_->setValue("playback/multithread",multithread->isChecked());settings_->setValue("playback/arrows",arrows->currentData());settings_->setValue("playback/ctrlSeconds",ctrl->value());settings_->setValue("playback/ctrlAltSeconds",ctrlAlt->value());settings_->setValue("cache/path",cacheMode->currentIndex()==0?QString():QFileInfo(cachePath->text()).absoluteFilePath());settings_->setValue("player/volume",volume->value());settings_->setValue("subtitle/visible",subtitles->isChecked());settings_->setValue("performance/predecode",predecode->isChecked());settings_->setValue("performance/frames",frames->value());settings_->setValue("performance/resizeBeforeEnhance",resizeFirst->isChecked());for(int n=0;n<4;++n)settings_->setValue("performance/"+keys[n],limits[n]->value());settings_->setValue("player/core",core->currentData());settings_->setValue("decode/video",core->currentData());settings_->setValue("decode/audio",audioCore->currentData());settings_->setValue("decode/mode",hardware->currentData());settings_->setValue("decode/output",output->currentData());settings_->setValue("player/renderer",
#ifdef VSR_LITE_PLAYER
        "VS"
#else
        renderer->currentText()
#endif
    );settings_->setValue("audio/bluetoothLowLatency",bluetooth->isChecked());settings_->setValue("audio/bluetoothCodec",bluetoothCodec->currentIndex());settings_->setValue("audio/bluetoothAdvance",bluetoothAdvance->value());settings_->setValue("render/antiring",antiring->isChecked());settings_->setValue("render/stableViewport",stableViewport->isChecked());if(animeStages->currentItem())settings_->setValue("player/animeStage",animeStages->currentItem()->data(Qt::UserRole));QStringList extensions;for(int n=0;n<associationFormats->count();++n)if(associationFormats->item(n)->checkState()==Qt::Checked)extensions<<associationFormats->item(n)->data(Qt::UserRole).toString();settings_->setValue("associations/extensions",extensions);};
    const auto storeStages=[&]{
        QStringList values;for(int row=0;row<animeStages->count();++row){const auto *item=animeStages->item(row);if(item->checkState()==Qt::Checked)values<<QString::number(item->data(Qt::UserRole).toInt());}settings_->setValue("player/animeStages",values);
#ifndef VSR_LITE_PLAYER
        for(int output=0;output<2;++output){QStringList stages;for(int stage=0;stage<4;++stage)if(interpolationChoices[output*4+stage]->isChecked())stages<<QString::number(stage);settings_->setValue(output?"player/interpolationStagesD3D11":"player/interpolationStagesJinc",stages);}
#endif
    };
    connect(apply,&QPushButton::clicked,&dialog,[&] {
        if (!applyStandby() || !versions->save()) return;
        storeStages();store();applySettings(true);language_->updateWidgets(&dialog);
        shortcuts->setActions(availableShortcuts());
    });
    connect(save,&QPushButton::clicked,&dialog,[&]{const auto file=QFileDialog::getSaveFileName(&dialog,tr("保存完整配置"),"vs-player.ini","INI (*.ini)");if(!file.isEmpty()){storeStages();store();if(!saveConfiguration(file))setError(tr("配置保存失败。"));}});
    connect(load,&QPushButton::clicked,&dialog,[&]{const auto file=QFileDialog::getOpenFileName(&dialog,tr("加载完整配置"),{},"INI (*.ini)");if(!file.isEmpty()){if(loadConfiguration(file))dialog.reject();else setError(tr("配置文件无效。"));}});
    connect(ok,&QPushButton::clicked,&dialog,[&]{if (applyStandby() && versions->save()) dialog.accept();});connect(cancel,&QPushButton::clicked,&dialog,&QDialog::reject);
    language_->updateWidgets(&dialog);
    if(dialog.exec()==QDialog::Accepted){
#ifndef VSR_LITE_PLAYER
        settings_->setValue("ai/package",aiPackage->text().trimmed());
#endif
        storeStages();store();applySettings(true);}
}
}
