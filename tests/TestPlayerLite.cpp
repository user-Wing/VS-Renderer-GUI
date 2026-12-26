#include "runtime/PortableLayout.h"
#include <QSignalSpy>
#include "player/PlayerBluetooth.h"
#include "player/PlayerThumbnails.h"
#include "graph/VpyScriptBuilder.h"
#include "graph/FilterGraph.h"
#include "player/PlayerImage.h"
#include "player/PlayerSubtitles.h"
#include "player/PlayerAssociations.h"
#include "player/PlayerBuiltinProfiles.h"
#include "render/CustomShader.h"
#include <QFormLayout>
#include <QCryptographicHash>
#include <QCheckBox>
#include "player/PlayerWindow.h"
#include "player/PlayerShortcuts.h"
#include "player/PlayerAssociations.h"
#include "player/PlayerIdleGuide.h"
#include "player/PlayerMenu.h"
#include "render/ShaderPackage.h"
#include <QDateTime>
#include <QColorSpace>
#include "ui/PageTheme.h"
#include "player/PlayerImageTools.h"
#include <QToolButton>
#include "image/ImageJxl.h"
#include "player/PlayerAudioMetadata.h"
#include "backend/ThreeFpPlayer.h"
#include "backend/VapourSynthFrameServer.h"
#include "player/PlayerDiscMenu.h"
#include "graph/PresetStore.h"
#include <QApplication>
#include <QDropEvent>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QScopeGuard>
#include <QCursor>
#include <QScreen>
#include <QComboBox>
#include <QCompleter>
#include <QDialog>
#include <QPlainTextEdit>
#include <QFileDialog>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QElapsedTimer>
#include <QSlider>
#include <QLabel>
#include <QTreeWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QProcess>
#include <QMenu>
#include <QTableWidget>
#include <QToolTip>
#include <QEnterEvent>
#include <QListWidget>
#include "ui/PreviewPane.h"
#include <windows.h>
using namespace vsr;
class TestPlayer final : public QObject {
    Q_OBJECT
    QByteArray previous_;bool existed_=false;
    QString config() const {return vsr::playerConfigFile();}
    QString configPath() const {return config();}
private:
#include "PlayerTransportAcceptance.inc"
#include "PlayerShortcutAcceptance.inc"
private slots:
    void shortcutCatalogAndMigration(){checkShortcutCatalogAndMigration();}
    void frameClickBurst_data(){pausedTransport_data();}
    void frameClickBurst(){checkFrameClickBurst();}
    void secondClickBurst_data(){pausedTransport_data();}
    void secondClickBurst(){checkFrameClickBurst(true);}
    void pausedPictureNavigation_data(){pausedTransport_data();}
    void pausedPictureNavigation(){checkPausedPictureNavigation();}
    void keyTransport_data(){keyTransportData();}
    void keyTransport(){checkKeyTransport();}
    void exactSeekTargets_data(){exactSeekTargetsData();}
    void exactSeekTargets(){checkExactSeekTargets();}
    void pausedTransport_data(){QTest::addColumn<int>("mode");QTest::newRow("SW")<<1;QTest::newRow("HW")<<2;}
    void hiddenAv1Keyframe_data(){pausedTransport_data();}
    void hiddenAv1Keyframe(){checkHiddenAv1Keyframe();}
    void av2Playback_data(){pausedTransport_data();}
    void av2Playback(){checkAv2Playback();}
    void fatalPlaybackLog(){checkFatalPlaybackLog();}
    void pausedTransport(){checkPausedTransport();}
    void rapidPauseResume_data(){pausedTransport_data();}
    void rapidPauseResume(){checkRapidPauseResume();}
    void naturalPgsMode()
    {
        const QString path = qEnvironmentVariable("VSR_TEST_SUP_PATH");
        if (path.isEmpty()) QSKIP("Set VSR_TEST_SUP_PATH to a PGS with a cue at 1.5 seconds");
        PlayerSubtitles subtitles;
        QSignalSpy images(&subtitles, &PlayerSubtitles::imageReady);
        QSignalSpy errors(&subtitles, &PlayerSubtitles::errorOccurred);
        subtitles.load(0, path, -1, "hdmv_pgs_subtitle", {});
        subtitles.render(15'000'000, QSize(896, 544), QSize(1920, 1080), true);
        QTRY_COMPARE_WITH_TIMEOUT(images.size(), 1, 5000);
        QVERIFY(errors.isEmpty());
        const auto blended = qvariant_cast<QImage>(images.first().first());
        subtitles.render(15'000'000, blended.size(), QSize(1920, 1080), true, false);
        QTRY_COMPARE_WITH_TIMEOUT(images.size(), 2, 5000);
        const auto original = qvariant_cast<QImage>(images.last().first());
        QVERIFY(blended != original);
        QVERIFY(!blended.text("vsrSubtitleRect").isEmpty());
        QCOMPARE(qAlpha(blended.pixel(0, 0)), 0);
        const auto output = qEnvironmentVariable("VSR_SUBTITLE_TEST_OUTPUT");
        if (!output.isEmpty()) {
            QVERIFY(blended.save(QDir(output).filePath("pgs-natural.png")));
            QVERIFY(original.save(QDir(output).filePath("pgs-legacy.png")));
        }
    }
    void trackPopupKeyboardAndTransportBounds(){checkTrackPopupKeyboardAndTransportBounds();}
    void cubeMenuVisibleForImages() {
        QTemporaryDir directory;
        const auto file = directory.filePath("cube.png");
        QImage image(40, 40, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(file));
        PlayerWindow player;
        player.settings_->setValue("cube/libraryMigrated", true);
        player.show();
        QVERIFY(player.openFile(file));
        QTRY_VERIFY(player.imageMode_ && player.ready_);
        player.showContextMenu(player.mapToGlobal(QPoint(40, 40)));
        auto *menu = player.findChild<QMenu *>("playerContextMenu");
        QVERIFY(menu);
        auto *cube = menu->findChild<QMenu *>("playerCubeLuts");
        QVERIFY(cube && cube->menuAction()->isVisible());
        QVERIFY(cube->actions().first()->isEnabled());
        menu->close();
    }

    void abLoopPlayback(){runAbLoopPlayback();}
    void thumbnailRegistrationRestoresPrevious(){runThumbnailRegistrationRestoresPrevious();}
    void upstreamBluetoothPolicy(){runUpstreamBluetoothPolicy();}
    void upstreamRawImage(){runUpstreamRawImage();}
    void importedCompiledShaderSurvivesOriginalRemoval(){
        QTemporaryDir directory;
        const auto input=directory.filePath("import.vsrhlsl");
        QVERIFY(QFile::copy(":/filters/builtin-shaders/moesr-50k.hlsl.vsrhlsl",input));
        QFile::setPermissions(input,QFileDevice::ReadOwner|QFileDevice::WriteOwner);
        PlayerWindow player;player.settings_->setValue("render/shaderDirectory",directory.filePath("library"));
        QVERIFY(player.importCustomShader(input));QVERIFY(QFile::remove(input));
        QCOMPARE(player.customShaderPackage_,player.settings_->value("render/customShader").toString());
        QVERIFY(QFileInfo(player.customShaderPackage_).isFile());
        QVERIFY(player.clock_->setCustomShader(player.customShaderPackage_));
    }
    void openNguMenu(){runOpenNguMenu();}
    void openNguPlayback(){runOpenNguPlayback();}
    void startupTheme(){runStartupTheme();}
    void infoFpsTracksNativePlayback(){runInfoFpsTracksNativePlayback();}
    void measureBuiltin1080To2160(){runBuiltin1080To2160();}
    void animeSixMigration(){runAnimeSixMigration();}
    void animeSixPresets(){runAnimeSixPresets();}
    void hlslOptimizationAcceptance(){runHlslOptimizationAcceptance();}
private:
#include "PlayerLoopAcceptance.inc"
#include "HlslOptimizationAcceptance.inc"
#include "AnimeSixAcceptance.inc"
#include "Upstream20261115Acceptance.inc"
#include "OpenNguAcceptance.inc"
private slots:
    void rememberedActualTracks(){
        const auto media=qEnvironmentVariable("VSR_TEST_TRACK_MEDIA");if(media.isEmpty())QSKIP("Set tiny track correctness fixture path");
        QTemporaryDir temp;const auto old=qgetenv("VSR_PLAYER_CONFIG");qputenv("VSR_PLAYER_CONFIG",temp.filePath("player.ini").toUtf8());const auto restore=qScopeGuard([&]{qputenv("VSR_PLAYER_CONFIG",old);});
        QSettings config(temp.filePath("player.ini"),QSettings::IniFormat);config.setValue("basic/autoplay",false);config.setValue("playback/remember",true);config.setValue("player/muted",true);config.setValue("decode/mode",1);config.sync();
        int audio=-1,subtitle=-1;
        {PlayerWindow p;QVERIFY(p.openFile(media));QTRY_VERIFY_WITH_TIMEOUT(p.positionRestored_&&p.ready_,15000);for(const auto &value:p.media_["streams"].toArray()){const auto stream=value.toObject();if(stream["type"]=="audio")audio=stream["index"].toInt();if(stream["type"]=="subtitle")subtitle=stream["index"].toInt();}QVERIFY(audio>=0);QVERIFY(subtitle>=0);p.selectAudio(audio);p.selectSubtitle(0,subtitle);p.subtitleVisible_=false;QTRY_COMPARE_WITH_TIMEOUT(p.clock_->snapshot().selectedAudioStream,audio,10000);p.savePosition();p.settings_->sync();}
        {PlayerWindow p;QVERIFY(p.openFile(media));QTRY_VERIFY_WITH_TIMEOUT(p.positionRestored_&&p.ready_,15000);QTRY_COMPARE_WITH_TIMEOUT(p.clock_->snapshot().selectedAudioStream,audio,10000);QCOMPARE(p.primarySubtitle_,subtitle);QVERIFY(!p.subtitleVisible_);p.selectSubtitle(0,-1);p.savePosition();p.settings_->sync();}
        {PlayerWindow p;QVERIFY(p.openFile(media));QTRY_VERIFY_WITH_TIMEOUT(p.positionRestored_&&p.ready_,15000);QCOMPARE(p.primarySubtitle_,-1);}
    }
    void rememberedTracksWithPosition(){
        QTemporaryDir temp;const auto old=qgetenv("VSR_PLAYER_CONFIG");qputenv("VSR_PLAYER_CONFIG",temp.filePath("player.ini").toUtf8());const auto restore=qScopeGuard([&]{qputenv("VSR_PLAYER_CONFIG",old);});
        PlayerWindow p;p.timer_->stop();p.source_=temp.filePath("fixture.mkv");p.ready_=true;p.positionRestored_=true;p.resumeAt_=-1;p.settings_->setValue("playback/remember",true);p.primarySubtitle_=-1;p.secondarySubtitle_=-1;p.subtitleVisible_=false;p.savePosition();
        const auto key=QString::fromLatin1(QCryptographicHash::hash(p.source_.toUtf8(),QCryptographicHash::Sha256).toHex());QVERIFY(p.history_->contains("positions/"+key));QCOMPARE(p.history_->value("tracks/"+key+"/subtitle").toInt(),-1);QCOMPARE(p.history_->value("tracks/"+key+"/visible").toBool(),false);
        p.primarySubtitle_=5;p.secondarySubtitle_=6;p.subtitleVisible_=true;p.restoreRememberedTracks({});QCOMPARE(p.primarySubtitle_,-1);QCOMPARE(p.secondarySubtitle_,-1);QVERIFY(!p.subtitleVisible_);
        p.settings_->setValue("playback/remember",false);p.primarySubtitle_=7;p.restoreRememberedTracks({});QCOMPARE(p.primarySubtitle_,-1);
        p.settings_->setValue("playback/rememberTracks",false);p.primarySubtitle_=7;p.restoreRememberedTracks({});QCOMPARE(p.primarySubtitle_,7);
    }

    void audioOutputSettingsPersist(){
        QTemporaryDir dir;const auto previous=qgetenv("VSR_PLAYER_CONFIG");
        const auto restore=qScopeGuard([&]{if(previous.isNull())qunsetenv("VSR_PLAYER_CONFIG");else qputenv("VSR_PLAYER_CONFIG",previous);});
        const auto path=dir.filePath("player.ini");qputenv("VSR_PLAYER_CONFIG",path.toUtf8());
        PlayerWindow player;player.setProperty("settingsPage",5);bool checked=false;
        QTimer::singleShot(100,&player,[&]{
            auto *dialog=player.findChild<QDialog*>("playerSettings");if(!dialog)return;
            const auto close=qScopeGuard([&]{dialog->reject();});
            auto *video=dialog->findChild<QComboBox*>("playerVideoRenderer");
            auto *mode=dialog->findChild<QComboBox*>("playerRenderMode");
            QVERIFY(video && mode);QCOMPARE(video->currentText(),QString("VS"));
            QCOMPARE(mode->parentWidget(),video->parentWidget());
            QCOMPARE(mode->count(),4);QCOMPARE(mode->currentText(),QString("auto"));
            QCOMPARE(mode->itemText(1),QString("Vulkan"));QCOMPARE(mode->itemText(2),QString("D3D11"));
            QCOMPARE(mode->itemText(3),QString("D3D12 LinAlg (experimental)"));
            if(video->count()>1){video->setCurrentIndex(1);QVERIFY(mode->isHidden());video->setCurrentIndex(0);}
            QVERIFY(!mode->isHidden());mode->setCurrentIndex(1);
            auto *renderer=dialog->findChild<QComboBox*>("playerAudioRenderer");
            auto *endpoint=dialog->findChild<QComboBox*>("playerAudioEndpoint");
            auto *exclusive=dialog->findChild<QCheckBox*>("playerAudioExclusive");
            QVERIFY(renderer && endpoint && exclusive);QCOMPARE(renderer->currentData().toString(),QString("3FP"));
            auto *form=qobject_cast<QFormLayout*>(renderer->parentWidget()->layout());QVERIFY(form);
            int row=-1;QFormLayout::ItemRole role;form->getWidgetPosition(renderer,&row,&role);QCOMPARE(row,1);
            QVERIFY(form->itemAt(0,QFormLayout::FieldRole));
            endpoint->addItem("Saved unavailable test endpoint","test-endpoint");endpoint->setCurrentIndex(endpoint->count()-1);exclusive->setChecked(true);
            auto *apply=dialog->findChild<QPushButton*>("playerApplySettings");QVERIFY(apply);apply->click();
            QSettings saved(path,QSettings::IniFormat);QCOMPARE(saved.value("audio/renderer").toString(),QString("3FP"));
            QCOMPARE(saved.value("render/mode").toInt(),1);
            QCOMPARE(saved.value("audio/endpoint").toString(),QString("test-endpoint"));QVERIFY(saved.value("audio/exclusive").toBool());checked=true;
        });
        QTimer::singleShot(5000,&player,[&]{if(auto *dialog=player.findChild<QDialog*>("playerSettings"))dialog->reject();});
        player.showSettings();QVERIFY(checked);
    }
    void singleAssociationUsesLauncher(){
        const auto old=qgetenv("VSR_SINGLE_PLAYER_PATH");const auto restore=qScopeGuard([&]{if(old.isNull())qunsetenv("VSR_SINGLE_PLAYER_PATH");else qputenv("VSR_SINGLE_PLAYER_PATH",old);});
        QTemporaryDir dir;const auto path=dir.filePath("VS-Player.exe");qputenv("VSR_SINGLE_PLAYER_PATH",path.toUtf8());QCOMPARE(playerAssociationExecutable(),path);
    }
    void imageExportConvertsLinearColour(){
        QTemporaryDir dir;ImageOutput o;o.source=dir.filePath("source.png");o.destination=dir.filePath("output.png");o.format="png";o.bitDepth="16";
        o.image=QImage(2,2,QImage::Format_RGBA32FPx4);o.image.setColorSpace(QColorSpace::SRgbLinear);
        for(int y=0;y<2;++y){float *p=reinterpret_cast<float*>(o.image.scanLine(y));for(int x=0;x<2;++x){p[x*4]=p[x*4+1]=p[x*4+2]=.5f;p[x*4+3]=1;}}
        const auto expected=o.image.convertedToColorSpace(QColorSpace::SRgb).pixelColor(0,0).redF();
        QCOMPARE(PlayerImageTools::writeOutput(o),QString());QImage result(o.destination);QVERIFY(!result.isNull());QVERIFY(std::abs(result.pixelColor(0,0).redF()-expected)<.001);
    }
    void packagedDescriptionsSeedOnlyMissingConfig(){
        QTemporaryDir directory;const auto bundled=QDir(QCoreApplication::applicationDirPath()).filePath("preset-descriptions.json");
        QFile original(bundled);const bool existed=original.exists();QByteArray saved;if(original.open(QIODevice::ReadOnly))saved=original.readAll();original.close();
        const auto previous=qgetenv("VSR_PLAYER_CONFIG");const bool hadEnvironment=qEnvironmentVariableIsSet("VSR_PLAYER_CONFIG");
        const auto restore=qScopeGuard([&]{if(existed){QFile file(bundled);if(file.open(QIODevice::WriteOnly))file.write(saved);}else QFile::remove(bundled);if(hadEnvironment)qputenv("VSR_PLAYER_CONFIG",previous);else qunsetenv("VSR_PLAYER_CONFIG");});
        const QByteArray defaults=R"({"menu/scaling":{"description":"packaged Full description"},"playerGuide":{"center":{"text":"Lite GLSL/HLSL"}}})";
        QFile file(bundled);QVERIFY(file.open(QIODevice::WriteOnly));QCOMPARE(file.write(defaults),defaults.size());file.close();
        qputenv("VSR_PLAYER_CONFIG",directory.filePath("player.ini").toUtf8());
        {PlayerWindow player;}
        QFile external(directory.filePath("preset-descriptions.json"));QVERIFY(external.open(QIODevice::ReadOnly));QCOMPARE(external.readAll(),defaults);external.close();
        const QByteArray custom=R"({"playerGuide":{"center":{"text":"manual changes"}}})";
        QVERIFY(external.open(QIODevice::WriteOnly));external.write(custom);external.close();
        {PlayerWindow player;}
        QVERIFY(external.open(QIODevice::ReadOnly));QCOMPARE(external.readAll(),custom);
    }
    void categoryHoverDescriptionSurvivesSubmenu(){
        PlayerMenu parent(nullptr);auto *child=PlayerMenu::add(&parent,"Category");auto *leaf=child->addAction("Algorithm");auto *plain=parent.addAction("Plain");
        const auto text=QString("Configured category description");child->menuAction()->setToolTip(text);child->menuAction()->setProperty("playerDescription",text);
        parent.popup(QPoint(30,30));parent.setActiveAction(child->menuAction());child->menuAction()->hover();child->popup(QPoint(220,30));QToolTip::hideText();child->menuAction()->hover();
        QTRY_COMPARE_WITH_TIMEOUT(QToolTip::text(),text,1500);QToolTip::hideText();QTest::qWait(350);QTRY_COMPARE_WITH_TIMEOUT(QToolTip::text(),text,1500);
        QEnterEvent enter(QPointF(5,5),QPointF(5,5),QPointF(225,35));QApplication::sendEvent(child,&enter);QTRY_VERIFY(QToolTip::text().isEmpty());QTest::qWait(350);QVERIFY(QToolTip::text().isEmpty());
        child->hide();parent.setActiveAction(child->menuAction());child->menuAction()->hover();QTRY_COMPARE_WITH_TIMEOUT(QToolTip::text(),text,1500);parent.setActiveAction(plain);plain->hover();QTRY_VERIFY(QToolTip::text().isEmpty());parent.close();
        child->menuAction()->setToolTip({});child->menuAction()->setProperty("playerDescription",QString());parent.popup(QPoint(30,30));parent.setActiveAction(child->menuAction());child->menuAction()->hover();QTest::qWait(350);QVERIFY(QToolTip::text().isEmpty());parent.close();QToolTip::hideText();
    }
    void idleGuideJsonControlsAndReload(){
        QTemporaryDir directory;const auto path=directory.filePath("preset-descriptions.json");QFile initial(path);QVERIFY(initial.open(QIODevice::WriteOnly));initial.write("{\"builtin/Anime.vpy\":\"keep\"}");initial.close();
        QWidget host;host.resize(500,400);QWidget controls(&host),timeline(&host);controls.setGeometry(0,300,500,100);timeline.setGeometry(0,294,500,6);QPushButton button(&controls);button.setObjectName("testButton");button.setGeometry(100,10,40,28);
        PlayerIdleGuide guide(&host,&controls,&timeline,path);guide.setGeometry(0,0,500,290);host.show();guide.raise();QTest::qWait(80);QFile created(path);QVERIFY(created.open(QIODevice::ReadOnly));auto root=QJsonDocument::fromJson(created.readAll()).object();created.close();QCOMPARE(root.value("builtin/Anime.vpy").toString(),QString("keep"));QVERIFY(root.value("playerGuide").isObject());
        const auto store=[&](int length){root.insert("playerGuide",QJsonObject{{"center",QJsonObject{{"text",""}}},{"color","#00ff00"},{"guides",QJsonArray{QJsonObject{{"targets",QJsonArray{"testButton"}},{"text",""},{"length",length}}}}});QSaveFile file(path);if(!file.open(QIODevice::WriteOnly))return false;file.write(QJsonDocument(root).toJson());return file.commit();};
        const auto ink=[&](int x,int top,int bottom){const auto image=guide.grab().toImage();const auto dpi=image.devicePixelRatio();int count=0;for(int y=top;y<=bottom;++y){bool found=false;for(int column=qMax(0,qRound(x*dpi)-2);column<=qMin(image.width()-1,qRound(x*dpi)+2);++column){const auto c=image.pixelColor(column,qRound(y*dpi));found|=c.green()>c.red()+50 && c.green()>c.blue()+50;}count+=found;}return count;};
        QVERIFY(store(60));QTRY_VERIFY(ink(119,222,282)>10);button.move(180,10);guide.update();QTRY_VERIFY(ink(199,222,282)>10);QCOMPARE(ink(119,222,282),0);
        QVERIFY(store(120));QTRY_VERIFY(ink(199,166,214)>10);QTRY_VERIFY(store(40));QTRY_COMPARE(ink(199,166,214),0);
    }
    void fullscreenPhysicalBottomEdge(){
        POINT original{};GetCursorPos(&original);const auto restore=qScopeGuard([&]{SetCursorPos(original.x,original.y);});
        PlayerWindow player;player.resize(1400,800);player.show();player.activateWindow();player.toggleFullscreen();QTRY_VERIFY(player.isFullScreen());QTRY_VERIFY(player.isActiveWindow());QTest::qWait(200);
        MONITORINFO monitor{};monitor.cbSize=sizeof(monitor);QVERIFY(GetMonitorInfoW(MonitorFromWindow(reinterpret_cast<HWND>(player.winId()),MONITOR_DEFAULTTONEAREST),&monitor));
        const auto area=monitor.rcMonitor;const int center=(area.left+area.right)/2;
        for(int x:{int(area.left+1),center,int(area.right-1)}){SetCursorPos(center,(area.top+area.bottom)/2);QTest::qWait(120);player.controls_->hide();SetCursorPos(x,area.bottom-1);QTest::qWait(180);player.updateChrome();
            const auto pos=player.centralWidget()->mapFromGlobal(QCursor::pos());qInfo()<<"physical-edge"<<x<<area.bottom-1<<"Qt-cursor"<<QCursor::pos()<<"local"<<pos<<"central"<<player.centralWidget()->rect()<<"screen"<<player.screen()->geometry()<<"DPR"<<player.devicePixelRatioF()<<"active"<<player.isActiveWindow()<<"controls-visible"<<player.controls_->isVisible();
            QVERIFY(player.controls_->isVisible());
        }
    }
    void builtinHlslPlaybackControls_data(){
        QTest::addColumn<QString>("settingsFile");QTest::addColumn<int>("flow");QTest::newRow("defaults")<<QString()<<0;QTest::newRow("disabled-vpy-hlsl")<<QString()<<4;QTest::newRow("unsupported-color")<<QString()<<5;QTest::newRow("drop-video-autoplay")<<QString()<<6;
        const auto full=qEnvironmentVariable("VSR_FULL_SETTINGS"),single=qEnvironmentVariable("VSR_SINGLE_SETTINGS");
        for(int flow=0;flow<4;++flow){if(!full.isEmpty())QTest::newRow(qPrintable(QString("full-settings-%1").arg(flow)))<<full<<flow;if(!single.isEmpty())QTest::newRow(qPrintable(QString("single-settings-%1").arg(flow)))<<single<<flow;}
    }
    void builtinHlslPlaybackControls(){
        const auto source=qEnvironmentVariable("VSR_NUX_SOURCE");if(source.isEmpty())QSKIP("Set VSR_NUX_SOURCE");QFETCH(QString,settingsFile);QFETCH(int,flow);
        QTemporaryDir directory;
        if(!settingsFile.isEmpty()){QSettings original(settingsFile,QSettings::IniFormat),isolated(config(),QSettings::IniFormat);for(const auto &key:original.allKeys())isolated.setValue(key,original.value(key));isolated.sync();}
        {QSettings isolated(config(),QSettings::IniFormat);isolated.setValue("player/preset",QString());if(flow!=2)isolated.remove("render/customShader");if(flow==4)isolated.setValue("render/hlsl",false);isolated.setValue("render/shaderDirectory",directory.filePath("shaders"));isolated.setValue("basic/autoplay",true);isolated.setValue("playback/remember",false);isolated.sync();}
        PlayerWindow player;player.resize(1440,900);player.show();if(flow!=2)player.loadPreset(QDir(PresetStore::directory()).filePath((flow==1 || flow==6)?"builtin/Anime-8-A-CNN-Enhanced.vpy":"builtin/Anime-5-D3D11.vpy"));if(flow==6){QMimeData mime;mime.setUrls({QUrl::fromLocalFile(source)});QDragEnterEvent enter(QPoint(100,100),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&player,&enter);QVERIFY(enter.isAccepted());QDropEvent drop(QPointF(100,100),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);QApplication::sendEvent(&player,&drop);QVERIFY(drop.isAccepted());}else QVERIFY(player.openFile(source));
        QTRY_VERIFY_WITH_TIMEOUT(player.playing_ && player.snapshot().presentedVideoFrames>5,15000);
        if(flow==1 || flow==6)QVERIFY(!player.customShaderPackage_.isEmpty());
        if(flow==5)player.settings_->setValue("color/engine",1);
        if(flow==3){player.showContextMenu(QPoint(20,20));auto *menu=player.findChild<QMenu*>("playerContextMenu");QVERIFY(menu);auto *action=menu->findChild<QAction*>("playerAnimeStage8");QVERIFY(action);action->trigger();menu->close();}
        else player.loadPreset(QDir(PresetStore::directory()).filePath("builtin/Anime-8-A-CNN-Enhanced.vpy"));QTest::qWait(300);
        qInfo()<<"builtin switch"<<player.ready_<<player.playing_<<player.nativeAnime_<<player.hlslColorCompatible()<<player.settings_->value("render/hlsl",true)<<player.message_->text();
        QVERIFY2(player.ready_,qPrintable(player.message_->text()));if(flow!=5)QVERIFY(!player.customShaderPackage_.isEmpty());else {QCOMPARE(player.qualityStage_,5);QVERIFY(player.customShaderPackage_.isEmpty());}QTRY_VERIFY_WITH_TIMEOUT(player.playing_,5000);
        auto frames=player.snapshot().presentedVideoFrames;QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().presentedVideoFrames>frames+5,5000);
        player.togglePlayback();QTRY_COMPARE_WITH_TIMEOUT(player.snapshot().state,ThreeFpState::Paused,3000);QVERIFY(!player.playing_);
        player.togglePlayback();QTRY_VERIFY_WITH_TIMEOUT(player.playing_,3000);frames=player.snapshot().presentedVideoFrames;QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().presentedVideoFrames>frames+5,5000);
        player.seekTime(50000000);QTRY_VERIFY_WITH_TIMEOUT(!player.seekPending_ && player.position()>40000000,10000);
        frames=player.snapshot().presentedVideoFrames;QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().presentedVideoFrames>frames+5,5000);
    }
    void builtinMenuAlwaysUsesHlsl(){
        const auto source=qEnvironmentVariable("VSR_NUX_SOURCE");if(source.isEmpty())QSKIP("Set VSR_NUX_SOURCE");
        PlayerWindow player;player.settings_->setValue("render/hlsl",false);player.settings_->setValue("basic/autoplay",true);player.settings_->setValue("playback/remember",false);player.resize(1280,800);player.show();
        player.loadPreset(QDir(PresetStore::directory()).filePath("builtin/Anime-5-D3D11.vpy"));QVERIFY(player.openFile(source));QTRY_VERIFY_WITH_TIMEOUT(player.playing_,15000);
        for(int stage:{10,8,9,0,1,6,7}){
            player.showContextMenu(QPoint(20,20));auto *menu=player.findChild<QMenu*>("playerContextMenu");QVERIFY(menu);auto *action=menu->findChild<QAction*>(QString("playerAnimeStage%1").arg(stage));QVERIFY(action);QVERIFY(action->isEnabled());action->trigger();menu->close();
            qInfo()<<"builtin route"<<stage<<player.qualityStage_<<player.direct_<<player.nativeAnime_<<player.message_->text();
            QCOMPARE(player.qualityStage_,stage);QVERIFY(player.direct_);QVERIFY(player.nativeAnime_);if(stage>=8 || stage==6 || stage==7){QVERIFY(!player.customShaderPackage_.isEmpty());QCOMPARE(player.scalingAlgorithm(),7);}else {const int algorithms[]{10,9,7,7,4,7,7,7,7,7,7};QCOMPARE(player.scalingAlgorithm(),algorithms[stage]);}
            QTRY_VERIFY_WITH_TIMEOUT(player.playing_,5000);const auto frames=player.snapshot().presentedVideoFrames;QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().presentedVideoFrames>frames+2,5000);QVERIFY(!player.clock_->capture().isNull());
        }
    }
    void release111Presets(){
        PlayerWindow player;player.settings_->remove("player/animeStages");player.loadPreset(QDir(PresetStore::directory()).filePath("builtin/Anime.vpy"));QCOMPARE(player.initialQualityStage(),8);
        player.settings_->setValue("player/animeStages",QStringList{"10","8","0","6","4","5"});QCOMPARE(player.initialQualityStage(),10);
        player.showContextMenu(QPoint(20,20));const auto menu=player.findChild<QMenu*>("playerContextMenu");QVERIFY(menu);const auto anime=menu->findChild<QMenu*>("playerAnimeFilters");QVERIFY(anime);QCOMPARE(anime->actions().size(),6);QCOMPARE(anime->actions()[0]->objectName(),QString("playerAnimeStage8"));QCOMPARE(anime->actions()[1]->objectName(),QString("playerAnimeStage9"));const auto moesr=menu->findChild<QMenu*>("playerMoeSRFilters");QVERIFY(moesr);const auto siblings=qobject_cast<QMenu*>(anime->parentWidget());QVERIFY(siblings);QVERIFY(siblings->actions().indexOf(moesr->menuAction())<siblings->actions().indexOf(anime->menuAction()));
        const auto descriptions=QJsonDocument::fromJson([]{QFile file(":/filters/player-menu-descriptions.json");file.open(QIODevice::ReadOnly);return file.readAll();}()).object();
        QCOMPARE(moesr->actions().first()->toolTip(),descriptions.value("builtin/MoeSR-50K.vpy").toString());QVERIFY(!moesr->actions().first()->toolTip().isEmpty());
        QCOMPARE(anime->actions()[0]->toolTip(),descriptions.value("anime/8").toString());QCOMPARE(anime->actions()[1]->toolTip(),descriptions.value("anime/9").toString());menu->close();
        player.loadPreset(QDir(PresetStore::directory()).filePath("builtin/Anime-8-A-CNN-Enhanced.vpy"));QCOMPARE(player.fixedAnimeStage(),8);QVERIFY(player.nativeBuiltinCompatible());
    }
    void builtinHlslModelsHavePicture(){
        const auto source=qEnvironmentVariable("VSR_NUX_SOURCE");if(source.isEmpty())QSKIP("Set VSR_NUX_SOURCE");
        PlayerWindow player;player.settings_->setValue("basic/autoplay",false);player.settings_->setValue("playback/remember",false);player.settings_->setValue("subtitle/visible",false);player.resize(1440,900);player.show();player.setEnabled(false);
        for(int stage:{9,8,10}){
            player.loadPreset(QDir(PresetStore::directory()).filePath(stage==9?"builtin/Anime-9-A-CNN.vpy":stage==8?"builtin/Anime-8-A-CNN-Enhanced.vpy":"builtin/MoeSR-50K.vpy"));
            if(stage==9){QVERIFY(player.openFile(source));QTRY_VERIFY_WITH_TIMEOUT(player.ready_ && player.snapshot().presentedVideoFrames>0,20000);player.seekTime(600000000);}QTRY_VERIFY_WITH_TIMEOUT(!player.seekPending_ && player.position()>590000000,10000);QTest::qWait(500);QVERIFY(!player.customShaderPackage_.isEmpty());
            const auto image=player.clock_->capture();QVERIFY(!image.isNull());QVERIFY(image.save(QDir(qEnvironmentVariable("VSR_111_CAPTURE",QDir::currentPath())).filePath(QString("mode-a-%1.png").arg(stage))));
            int low=255,high=0;for(int y=image.height()/4;y<image.height()*3/4;y+=17)for(int x=image.width()/4;x<image.width()*3/4;x+=17){const auto c=image.pixelColor(x,y);const int value=qGray(c.rgb());low=std::min(low,value);high=std::max(high,value);}qInfo()<<"Mode A picture range"<<stage<<low<<high;QVERIFY2(high-low>32,"Enhanced playback must retain spatial image content, not a solid frame");
        }
    }
    void remote48FrameCadence_data(){QTest::addColumn<int>("algorithm");QTest::newRow("d3d11")<<7;QTest::newRow("jinc")<<4;QTest::newRow("hlsl")<<100;}
    void remote48FrameCadence(){
        const auto source=qEnvironmentVariable("VSR_NUX_SOURCE");if(source.isEmpty())QSKIP("Set VSR_NUX_SOURCE to a 48 fps media file");QFETCH(int,algorithm);
        const auto original=qEnvironmentVariable("VSR_NUX_SETTINGS");if(!original.isEmpty()){QSettings sourceSettings(original,QSettings::IniFormat),isolated(config(),QSettings::IniFormat);for(const auto &key:sourceSettings.allKeys())isolated.setValue(key,sourceSettings.value(key));isolated.sync();}
        PlayerWindow player;player.settings_->setValue("playback/remember",false);player.settings_->setValue("subtitle/visible",false);player.resize(1440,900);player.show();for(auto *screen:QApplication::screens())qInfo()<<"available-screen"<<screen->name()<<screen->geometry()<<screen->devicePixelRatio()<<screen->refreshRate();if(qEnvironmentVariableIsSet("VSR_NUX_SCREEN"))player.setScreen(QApplication::screens().at(qEnvironmentVariableIntValue("VSR_NUX_SCREEN")));player.loadPreset(QDir(PresetStore::directory()).filePath(algorithm==4?"builtin/Anime-4-Jinc.vpy":"builtin/Anime-5-D3D11.vpy"));player.toggleFullscreen();
        QTemporaryDir directory;player.settings_->setValue("render/shaderDirectory",directory.filePath("stored"));if(algorithm==100){QFile shader(directory.filePath("pass.hlsl"));QVERIFY(shader.open(QIODevice::WriteOnly));shader.write("Texture2D<float4> Source:register(t0);SamplerState LinearClamp:register(s0);float4 main(float2 uv:TEXCOORD0):SV_Target{return Source.SampleLevel(LinearClamp,uv,0);}");shader.close();QVERIFY2(player.importCustomShader(shader.fileName()),qPrintable(player.message_->text()));}
        QVERIFY(player.openFile(source));QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().state==ThreeFpState::Playing && player.snapshot().presentedVideoFrames>2,20000);QVERIFY(player.direct_);
        const qint64 seek=(qEnvironmentVariableIsSet("VSR_NUX_SEEK")?qEnvironmentVariableIntValue("VSR_NUX_SEEK"):60)*10000000LL;player.seekTime(seek);QTRY_VERIFY_WITH_TIMEOUT(!player.seekPending_ && player.position()>=qMax<qint64>(0,seek-10000000),15000);QTest::qWait(700);
        if(qEnvironmentVariableIntValue("VSR_NUX_TAB")){player.infoVisible_=true;player.updateInfo();player.info_->show();}
        const auto first=player.snapshot();QElapsedTimer wall;wall.start();for(int i=0;i<6;++i){QTest::qWait(1000);const auto s=player.snapshot();qInfo()<<"cadence"<<algorithm<<"wall-ms"<<wall.elapsed()<<"position"<<s.position100ns/1e7<<"decoded"<<s.decodedVideoFrames-first.decodedVideoFrames<<"presented"<<s.presentedVideoFrames-first.presentedVideoFrames<<"dropped"<<s.droppedVideoFrames-first.droppedVideoFrames<<"coalesced"<<s.coalescedVideoFrames-first.coalescedVideoFrames<<"present-wait-ms"<<s.presentWait100ns/1e4<<"upload-ms"<<s.videoUpload100ns/1e4<<"scaling"<<s.videoScalingMode;}
        const auto last=player.snapshot();const double fps=(last.presentedVideoFrames-first.presentedVideoFrames)*1000./wall.elapsed();qInfo()<<"cadence-summary"<<"fps"<<fps<<"source-fps"<<double(player.clip_.fpsNumerator)/player.clip_.fpsDenominator<<"screen-hz"<<player.screen()->refreshRate()<<"surface-physical"<<player.pane_->surface()->size()*player.pane_->devicePixelRatioF()<<"native-mode"<<last.decodeMode<<"custom-package"<<!player.customShaderPackage_.isEmpty()<<"Tab-fps"<<player.infoCurrentFps_;QVERIFY2(fps>43,"48 fps input should present at least 43 distinct frames per second in this lightweight path");
    }
    void pageThemeVisible(){QTemporaryDir directory;QImage background(16,16,QImage::Format_RGB32);background.fill(Qt::green);const auto path=directory.filePath("green.png"),ini=directory.filePath("themes.ini");QVERIFY(background.save(path));QSettings settings(ini,QSettings::IniFormat);settings.setValue("VSP-Main/image",path);settings.setValue("VSP-Main/transparency",0);settings.setValue("VSP-Main/brightness",180);settings.sync();QLabel label("Text");label.setStyleSheet("background:#101010;color:white;");label.resize(240,100);applyPageTheme(&label,ini,"VSP-Main");label.show();QTest::qWait(50);QCOMPARE(label.grab().toImage().pixelColor(4,4),QColor(Qt::green));}

    void ffmpegImageExportDepthAndResize(){
        QTemporaryDir dir;ImageOutput output;output.source=dir.filePath("source.png");output.image=QImage(32,24,QImage::Format_RGBA64);output.image.fill(QColor(80,140,210,180));QVERIFY(output.image.save(output.source));output.size=QSize(48,36);
        for(const auto &algorithm:QStringList{"hlsl:jinc","lanczos3"})for(int bits:{8,16}){output.resizeAlgorithm=algorithm;output.format="png";output.bitDepth=QString::number(bits);output.destination=dir.filePath(QString("%1-%2.png").arg(algorithm.startsWith("hlsl")?"hlsl":"ffmpeg").arg(bits));const auto error=PlayerImageTools::writeOutput(output);QVERIFY2(error.isEmpty(),qPrintable(error));QFile file(output.destination);QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(int(uchar(file.read(25)[24])),bits);QCOMPARE(QImage(output.destination).size(),output.size);}
        output.visualQuality=true;output.quality=96;output.bitDepth="auto";
        for(const auto &format:QStringList{"webp","avif","jpgli","jxl"}){
            output.format=format;
            output.destination=dir.filePath("searched."+(format=="jpgli"?QString("jpg"):format));
            QCOMPARE(PlayerImageTools::writeOutput(output),QString());
            QVERIFY(QFileInfo(output.destination).size()>0);
        }
        output.visualQuality=false;
        output.format="jxl";output.bitDepth="12";output.destination=dir.filePath("twelve.jxl");QCOMPARE(PlayerImageTools::writeOutput(output),QString());QString error;const auto decoded=readJxl(output.destination,&error);QVERIFY2(!decoded.isNull(),qPrintable(error));QCOMPARE(decoded.text("sourceBitDepth"),"12");
        PlayerWindow player;player.show();QVERIFY(player.openFile(output.source));QTRY_VERIFY(!player.pane_->image().isNull());auto *tools=player.findChild<PlayerImageTools*>();tools->findChild<QToolButton*>("imageTool_convert")->click();auto *mode=player.findChild<QComboBox*>("imageConvertMode");QVERIFY(mode);QCOMPARE(mode->count(),2);QVERIFY(mode->isEnabled());QVERIFY(!player.findChild<QComboBox*>("imageConvertShader"));mode->window()->close();
    }
    void hlslImageResampling(){
        ThreeFpApi api;QVERIFY(api.available());QImage image(17,11,QImage::Format_RGBA32FPx4);image.setColorSpace(QColorSpace::SRgbLinear);for(int y=0;y<image.height();++y){auto *p=reinterpret_cast<float*>(image.scanLine(y));for(int x=0;x<image.width();++x){p[x*4]=2.5f;p[x*4+1]=.25f;p[x*4+2]=.75f;p[x*4+3]=.5f;}}
        for(unsigned algorithm=0;algorithm<5;++algorithm){const auto result=api.resampleImage(image,QSize(31,19),algorithm);QVERIFY(!result.isNull());QCOMPARE(result.size(),QSize(31,19));const auto straight=result.convertToFormat(QImage::Format_RGBA32FPx4);const auto *pixel=reinterpret_cast<const float*>(straight.constScanLine(9))+15*4;QVERIFY(std::abs(pixel[0]-2.5f)<.002f);QVERIFY(std::abs(pixel[3]-.5f)<.002f);QCOMPARE(result.colorSpace(),image.colorSpace());}
    }
    void secondaryAndDownscalePixels(){
        QTemporaryDir directory;const auto file=directory.filePath("scalers.mkv");QProcess ff;ff.start("ffmpeg",{"-v","error","-f","lavfi","-i","testsrc2=size=320x180:rate=24","-t","2","-c:v","ffv1",file});QVERIFY(ff.waitForFinished(15000));QCOMPARE(ff.exitCode(),0);
        PlayerWindow player;player.show();QVERIFY(player.openFile(file));QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().presentedVideoFrames>2,15000);player.togglePlayback();QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);player.loadPreset("Anime-6-1X-Jinc.vpy");QTest::qWait(100);
        player.settings_->setValue("render/secondUpscale",0);player.applyScaling();player.clock_->redraw();QTest::qWait(100);const auto nearest=player.clock_->capture();
        player.settings_->setValue("render/secondUpscale",4);player.applyScaling();player.clock_->redraw();QTest::qWait(100);const auto jinc=player.clock_->capture();QVERIFY(!nearest.isNull());QVERIFY(!jinc.isNull());QVERIFY(nearest!=jinc);
        player.pane_->surface()->setFixedSize(128,72);QTest::qWait(100);player.settings_->setValue("render/downscale",0);player.applyScaling();player.clock_->redraw();QTest::qWait(100);const auto downNearest=player.clock_->capture();
        player.settings_->setValue("render/downscale",4);player.applyScaling();player.clock_->redraw();QTest::qWait(100);const auto downJinc=player.clock_->capture();QVERIFY(!downNearest.isNull());QVERIFY(!downJinc.isNull());QVERIFY(downNearest!=downJinc);
    }

    void minimalModeBottomSpacingMatchesStandard(){
        PlayerWindow player;player.show();QTest::qWait(100);player.layoutChrome();
        const auto gap=[&]{return player.controls_->height()-player.play_->mapTo(player.controls_,QPoint(0,player.play_->height())).y();};
        const auto standard=gap();player.controls_->grab().save(QCoreApplication::applicationDirPath()+"/review-standard-controls.png");
        player.setMinimalMode(true);QTest::qWait(100);player.layoutChrome();QCOMPARE(gap(),standard);
        QCOMPARE(player.controls_->height(),player.controls_->sizeHint().height());
        player.grab().save(QCoreApplication::applicationDirPath()+"/review-minimal-player.png");
    }
    void minimalModeKeepsPlaybackPosition(){
        QTemporaryDir directory;const auto file=directory.filePath("minimal-position.mkv");QProcess ff;ff.start("ffmpeg",{"-v","error","-f","lavfi","-i","testsrc2=size=160x90:rate=24","-f","lavfi","-i","sine=frequency=440:sample_rate=48000","-t","15","-c:v","ffv1","-c:a","flac",file});QVERIFY(ff.waitForFinished(15000));QCOMPARE(ff.exitCode(),0);
        PlayerWindow player;player.settings_->setValue("playback/remember",false);player.resize(1100,650);player.show();QVERIFY(player.openFile(file));QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().presentedVideoFrames>0,15000);
        player.seekTime(50000000);QTRY_VERIFY_WITH_TIMEOUT(player.position()>=49000000,5000);if(player.playing_)player.togglePlayback();QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);
        QTest::keyClick(&player,Qt::Key_Period);QVERIFY(player.minimalMode_);QTRY_VERIFY_WITH_TIMEOUT(player.position()>=49000000 && player.resumeAt_<0 && !player.seekPending_,8000);QVERIFY(!player.playing_);QVERIFY(player.snapshot().state!=ThreeFpState::Playing);
        QTest::keyClick(&player,Qt::Key_Period);QVERIFY(!player.minimalMode_);QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().presentedVideoFrames>0 && player.position()>=49000000 && !player.seekPending_,8000);QVERIFY(!player.playing_);QVERIFY(player.snapshot().state!=ThreeFpState::Playing);
        player.togglePlayback();
        QTRY_COMPARE(player.snapshot().state,ThreeFpState::Playing);
        QTest::keyClick(&player,Qt::Key_Period);QVERIFY(player.minimalMode_);
        QTRY_VERIFY2_WITH_TIMEOUT(player.snapshot().state==ThreeFpState::Playing,
            qPrintable(QString("minimal=%1 width=%2 ready=%3 playing=%4 autoplay=%5 pending=%6 target=%7 state=%8 position=%9")
                .arg(player.minimalMode_).arg(player.width()).arg(player.ready_).arg(player.playing_).arg(player.autoPlay_)
                .arg(player.seekPending_).arg(player.seekUiTarget_).arg(int(player.snapshot().state)).arg(player.position())),8000);
        const auto at=player.position();QVERIFY(at>=49000000);QTRY_VERIFY_WITH_TIMEOUT(player.position()>at,5000);
        const auto audioAt=player.position();QTest::keyClick(&player,Qt::Key_Period);QVERIFY(!player.minimalMode_);QTRY_VERIFY2_WITH_TIMEOUT(player.snapshot().presentedVideoFrames>0 && player.snapshot().state==ThreeFpState::Playing,qPrintable(QString("state=%1 playing=%2 auto=%3 seek=%4 position=%5 target=%6 pending=%7 frames=%8").arg(int(player.snapshot().state)).arg(player.playing_).arg(player.autoPlay_).arg(player.seekPending_).arg(player.position()).arg(player.seekUiTarget_).arg(player.resumeAt_).arg(player.snapshot().presentedVideoFrames)),8000);QVERIFY(player.position()>=audioAt-1000000);
    }
    void minimalModeDoesNotDecodeVideo(){
        QTemporaryDir directory;const auto path=directory.filePath("audio-mode.mkv");QProcess ff;ff.start("ffmpeg",{"-v","error","-f","lavfi","-i","testsrc2=size=160x90:rate=24","-f","lavfi","-i","sine=frequency=440:sample_rate=48000","-t","20","-c:v","ffv1","-c:a","flac",path});QVERIFY(ff.waitForFinished(15000));QCOMPARE(ff.exitCode(),0);
        PlayerWindow player;player.show();QVERIFY(player.openFile(path));QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().decodedVideoFrames>2,15000);player.setMinimalMode(true);
        QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().decodedAudioFrames>0 && player.snapshot().state==ThreeFpState::Playing,15000);const auto before=player.snapshot();QTest::qWait(400);const auto after=player.snapshot();
        QCOMPARE(after.decodedVideoFrames,before.decodedVideoFrames);QVERIFY(after.audioPosition100ns>before.audioPosition100ns);QVERIFY(player.minimalMode_);QVERIFY(!player.videoBadge_->isVisible());
        player.setMinimalMode(false);QTRY_VERIFY2_WITH_TIMEOUT(player.snapshot().decodedVideoFrames>2,qPrintable(QString("state=%1 position=%2 playing=%3 autoplay=%4 target=%5 seek=%6 generation=%7 error=%8").arg(int(player.snapshot().state)).arg(player.position()).arg(player.playing_).arg(player.autoPlay_).arg(player.seekUiTarget_).arg(player.seekPending_).arg(player.snapshot().timelineGeneration).arg(player.clock_->lastError())),15000);
    }


    void threeStageScalingMenu(){
        PlayerWindow player;player.showContextMenu(QPoint(50,50));
        auto *menu=player.findChild<QMenu*>("playerContextMenu");QVERIFY(menu);
        QVERIFY(menu->findChild<QMenu*>("playerUpsampling"));
        QVERIFY(menu->findChild<QMenu*>("playerSecondUpsampling"));
        QVERIFY(menu->findChild<QMenu*>("playerDownsampling"));
        auto *second=menu->findChild<QAction*>("playerSecondScale7");QVERIFY(second);second->trigger();
        QCOMPARE(player.settings_->value("render/secondUpscale").toInt(),7);
        auto *down=menu->findChild<QAction*>("playerDownscale3");QVERIFY(down);down->trigger();
        QCOMPARE(player.scalingAlgorithm(true),3);menu->close();
    }
    void boostedVolume(){
        PlayerWindow player;QCOMPARE(player.volume_->maximum(),200);
        player.volume_->setValue(175);QCOMPARE(player.volume_->value(),175);
        QCOMPARE(player.settings_->value("player/volume").toInt(),175);
    }

    void nativeAudioBoost(){
        QTemporaryDir directory;const auto file=directory.filePath("gain.wav");QProcess ff;ff.start("ffmpeg",{"-v","error","-f","lavfi","-i","aevalsrc=0.1*sin(2*PI*440*t):s=48000:d=8","-ac","2","-c:a","pcm_f32le",file});QVERIFY(ff.waitForFinished(10000));QCOMPARE(ff.exitCode(),0);
        QSettings settings(config(),QSettings::IniFormat);settings.setValue("basic/autoplay",true);settings.setValue("player/muted",false);settings.setValue("player/volume",100);settings.sync();PlayerWindow player;player.show();QVERIFY(player.openFile(file));
        ThreeFpAudioLevels output;QTRY_VERIFY_WITH_TIMEOUT(player.clock_->audioLevels(output,false) && output.values[0]>.02f,5000);const auto baseline=output.values[0];player.volume_->setValue(200);QTRY_VERIFY_WITH_TIMEOUT(player.clock_->audioLevels(output,false) && output.values[0]>baseline*1.8f,5000);QVERIFY(output.values[0]<baseline*2.2f);qInfo()<<"PCM gain"<<baseline<<output.values[0];
    }

    void customShaderMenu(){
        PlayerWindow player;player.showContextMenu(player.mapToGlobal(QPoint(60,60)));
        auto *menu=player.findChild<QMenu*>("playerContextMenu");QVERIFY(menu);
        QMenu *custom=nullptr;
        for(auto *action:menu->actions()){
            QVERIFY(action->text()!=QStringLiteral("缩放模式"));
            auto label=action->text();label.remove(' ');
            if(label==QStringLiteral("自定义GLSL/HLSL着色器"))custom=action->menu();
        }
        QVERIFY(custom);
        bool hasImport=false,hasBrowse=false;
        for(auto *action:custom->actions()){hasImport|=action->text().contains(QStringLiteral("导入着色器"));hasBrowse|=action->text().contains(QStringLiteral("存储路径"));}
        QVERIFY(hasImport);QVERIFY(hasBrowse);menu->close();
    }
    void customShaderPixelsAndFailureRecovery(){
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const auto media=directory.filePath("solid.mkv");QProcess ffmpeg;
        ffmpeg.start("ffmpeg",{"-v","error","-f","lavfi","-i","color=c=0xff8040:size=320x180:rate=24","-t","6","-c:v","ffv1",media});
        QVERIFY(ffmpeg.waitForFinished(15000));QCOMPARE(ffmpeg.exitCode(),0);
        const auto hlsl=directory.filePath("invert.hlsl");
        QFile file(hlsl);QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("Texture2D<float4> image:register(t0);SamplerState sampler0:register(s0);\nfloat4 main(float2 uv:TEXCOORD0):SV_Target{return float4(1.0-image.SampleLevel(sampler0,uv,0).rgb,1);}\n");file.close();
        const auto package=ShaderPackage::prepare(hlsl,directory.filePath("cache"));
        QVERIFY2(!package.packagePath.isEmpty(),qPrintable(package.error));
        const auto cacheTime=QFileInfo(package.packagePath).lastModified();
        const auto cached=ShaderPackage::prepare(hlsl,directory.filePath("cache"));
        QCOMPARE(cached.packagePath,package.packagePath);QCOMPARE(QFileInfo(cached.packagePath).lastModified(),cacheTime);
        QWidget surface;surface.resize(640,360);surface.show();ThreeFpApi api;ThreeFpPlayer player(api,&surface);
        QVERIFY(player.setDecodeMode(1));player.setMuted(true);QVERIFY(player.openFile(media));
        QTRY_COMPARE_WITH_TIMEOUT(player.snapshot().state,ThreeFpState::Ready,15000);QVERIFY(player.play());
        QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().presentedVideoFrames>2,10000);QVERIFY(player.pause());
        QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);
        const auto center=surface.size()*surface.devicePixelRatioF();
        ThreeFpPixelProbe original{};player.redraw();QVERIFY(player.samplePixel(center.width()/2,center.height()/2,original));
        QVERIFY2(player.setCustomShader(package.packagePath),qPrintable(player.lastError()));
        ThreeFpPixelProbe inverted{};player.redraw();QVERIFY(player.samplePixel(center.width()/2,center.height()/2,inverted));
        QVERIFY(qAbs(inverted.red-(1-original.red))<.04f);QVERIFY(qAbs(inverted.green-(1-original.green))<.04f);QVERIFY(qAbs(inverted.blue-(1-original.blue))<.04f);
        QVERIFY(!player.setCustomShader(directory.filePath("missing.vsrshader")));
        ThreeFpPixelProbe retained{};player.redraw();QVERIFY(player.samplePixel(center.width()/2,center.height()/2,retained));
        QVERIFY(qAbs(retained.red-inverted.red)<.01f);QVERIFY(qAbs(retained.green-inverted.green)<.01f);
        const auto invalidGlsl=directory.filePath("invalid-size.glsl");QFile invalidShader(invalidGlsl);QVERIFY(invalidShader.open(QIODevice::WriteOnly));
        invalidShader.write("//!HOOK MAIN\n//!WIDTH 0\nvec4 hook(){return vec4(1.0);}\n");invalidShader.close();
        const auto invalidPackage=ShaderPackage::prepare(invalidGlsl,directory.filePath("cache"));
        QVERIFY2(!invalidPackage.packagePath.isEmpty(),qPrintable(invalidPackage.error));
        QVERIFY(!player.setCustomShader(invalidPackage.packagePath));
        ThreeFpPixelProbe afterInvalid{};player.redraw();QVERIFY(player.samplePixel(center.width()/2,center.height()/2,afterInvalid));
        QVERIFY(qAbs(afterInvalid.red-inverted.red)<.01f);QVERIFY(qAbs(afterInvalid.green-inverted.green)<.01f);QVERIFY(qAbs(afterInvalid.blue-inverted.blue)<.01f);
        QVERIFY(player.setCustomShader({}));
        ThreeFpPixelProbe restored{};player.redraw();QVERIFY(player.samplePixel(center.width()/2,center.height()/2,restored));
        QVERIFY(qAbs(restored.red-original.red)<.01f);QVERIFY(qAbs(restored.green-original.green)<.01f);
        const auto glsl=directory.filePath("multi.glsl");QFile shader(glsl);QVERIFY(shader.open(QIODevice::WriteOnly));
        shader.write("//!DESC Invert\n//!HOOK MAIN\n//!BIND HOOKED\n//!SAVE inverse\nvec4 hook(){return vec4(1.0-HOOKED_tex(HOOKED_pos).rgb,1.0);}\n//!DESC Half\n//!HOOK MAIN\n//!BIND inverse\nvec4 hook(){return vec4(inverse_tex(inverse_pos).rgb*0.5,1.0);}\n");shader.close();
        const auto converted=ShaderPackage::prepare(glsl,directory.filePath("cache"));
        QVERIFY2(!converted.packagePath.isEmpty(),qPrintable(converted.error));QVERIFY(player.setCustomShader(converted.packagePath));
        ThreeFpPixelProbe multi{};player.redraw();QVERIFY(player.samplePixel(center.width()/2,center.height()/2,multi));
        QVERIFY(qAbs(multi.red-(1-original.red)*.5f)<.04f);QVERIFY(qAbs(multi.green-(1-original.green)*.5f)<.04f);QVERIFY(qAbs(multi.blue-(1-original.blue)*.5f)<.04f);
        QVERIFY(shader.open(QIODevice::WriteOnly|QIODevice::Truncate));shader.write("//!HOOK CHROMA\n//!BIND HOOKED\nvec4 hook(){return HOOKED_tex(HOOKED_pos);}\n");shader.close();
        const auto unsupported=ShaderPackage::prepare(glsl,directory.filePath("cache"));
        QVERIFY(unsupported.packagePath.isEmpty());QVERIFY(!unsupported.error.isEmpty());
        QVERIFY(shader.open(QIODevice::WriteOnly|QIODevice::Truncate));shader.write("//!HOOK PREKERNEL\n//!SAVE PREKERNEL\nvec4 hook(){return vec4(1.0,0.0,0.0,1.0);}\n");shader.close();
        const auto prekernel=ShaderPackage::prepare(glsl,directory.filePath("cache"));
        QVERIFY2(!prekernel.packagePath.isEmpty(),qPrintable(prekernel.error));QVERIFY(player.setCustomShader(prekernel.packagePath));
        ThreeFpPixelProbe red{};player.redraw();QVERIFY(player.samplePixel(center.width()/2,center.height()/2,red));
        QVERIFY(red.red>.98f);QVERIFY(red.green<.02f);QVERIFY(red.blue<.02f);
        QVERIFY(shader.open(QIODevice::WriteOnly|QIODevice::Truncate));
        shader.write("//!HOOK MAIN\n//!SAVE narrow\n//!COMPONENTS 1\nvec4 hook(){return vec4(0.2,0.7,0.8,0.4);}\n//!HOOK MAIN\n//!BIND narrow\nvec4 hook(){vec4 value=narrow_tex(narrow_pos);return vec4(value.r,value.g,value.a,1.0);}\n");shader.close();
        const auto components=ShaderPackage::prepare(glsl,directory.filePath("cache"));
        QVERIFY2(!components.packagePath.isEmpty(),qPrintable(components.error));QVERIFY(player.setCustomShader(components.packagePath));
        ThreeFpPixelProbe narrow{};player.redraw();QVERIFY(player.samplePixel(center.width()/2,center.height()/2,narrow));
        QVERIFY(qAbs(narrow.red-.2f)<.02f);QVERIFY(narrow.green<.02f);QVERIFY(narrow.blue>.98f);
        QVERIFY(player.setCustomShader({}));
    }
    void customShaderImportPersistenceAndHdrRecovery(){
        QTemporaryDir directory;QVERIFY(directory.isValid());
        const auto sdr=directory.filePath("sdr.mkv"),hdr=directory.filePath("hdr.mp4"),encodedHdr=directory.filePath("hdr-encoded.mkv"),shaderFolder=directory.filePath("stored-shaders");
        QProcess ffmpeg;
        ffmpeg.start("ffmpeg",{"-v","error","-f","lavfi","-i","color=c=0xff8040:size=320x180:rate=24","-t","8","-c:v","ffv1","-pix_fmt","yuv420p",sdr});
        QVERIFY(ffmpeg.waitForFinished(15000));QCOMPARE(ffmpeg.exitCode(),0);
        ffmpeg.start("ffmpeg",{"-v","error","-f","lavfi","-i","color=c=0xff8040:size=320x180:rate=24","-t","8","-c:v","libx265","-preset","ultrafast","-pix_fmt","yuv420p10le",
            "-x265-params","log-level=error:colorprim=bt2020:transfer=smpte2084:colormatrix=bt2020nc",
            "-color_primaries","bt2020","-color_trc","smpte2084","-colorspace","bt2020nc",encodedHdr});
        QVERIFY(ffmpeg.waitForFinished(15000));QCOMPARE(ffmpeg.exitCode(),0);
        // Write container colour tags from the encoded stream as well as its HEVC VUI.
        ffmpeg.start("ffmpeg",{"-v","error","-i",encodedHdr,"-c","copy","-color_primaries","bt2020",
            "-color_trc","smpte2084","-colorspace","bt2020nc","-movflags","+write_colr",hdr});
        QVERIFY(ffmpeg.waitForFinished(15000));QCOMPARE(ffmpeg.exitCode(),0);
        const auto hdrProbe=PlayerAudioMetadata::probe(hdr);const auto hdrStreams=hdrProbe.value("streams").toArray();
        QVERIFY2(hdrStreams.size()==1,"ffprobe must expose the generated HDR video stream before playback");
        const auto hdrStream=hdrStreams.first().toObject();qInfo().noquote()<<"HDR fixture ffprobe"<<QJsonDocument(hdrStream).toJson(QJsonDocument::Compact);
        QCOMPARE(hdrStream.value("color_transfer").toString(),QString("smpte2084"));
        QCOMPARE(hdrStream.value("color_primaries").toString(),QString("bt2020"));
        const auto imported=directory.filePath("invert.glsl");
        const QByteArray source="//!HOOK MAIN\n//!BIND HOOKED\nvec4 hook(){return vec4(1.0-HOOKED_tex(HOOKED_pos).rgb,1.0);}\n";
        QFile shader(imported);QVERIFY(shader.open(QIODevice::WriteOnly));QCOMPARE(shader.write(source),qint64(source.size()));shader.close();
        QSettings settings(config(),QSettings::IniFormat);settings.setValue("decode/mode",1);settings.setValue("player/muted",true);settings.setValue("render/shaderDirectory",shaderFolder);settings.sync();
        QString stored,packagePath;QDateTime cacheTime;ThreeFpPixelProbe original{},filtered{};
        {
            PlayerWindow player;player.resize(1100,600);player.show();player.loadPreset("Anime-5-D3D11.vpy");QVERIFY(player.openFile(sdr));
            QTRY_VERIFY_WITH_TIMEOUT(player.positionRestored_ && player.snapshot().state==ThreeFpState::Playing && player.outputSnapshot().presentedVideoFrames>2,15000);
            player.togglePlayback();QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);
            const auto center=player.pane_->surface()->size()*player.pane_->surface()->devicePixelRatioF();
            player.clock_->redraw();QVERIFY(player.clock_->samplePixel(center.width()/2,center.height()/2,original));
            QVERIFY2(player.importCustomShader(imported),qPrintable(player.message_->text()));
            QTRY_VERIFY_WITH_TIMEOUT((player.clock_->redraw(),player.clock_->samplePixel(center.width()/2,center.height()/2,filtered) && qAbs(filtered.red-(1-original.red))<.04f && qAbs(filtered.green-(1-original.green))<.04f && qAbs(filtered.blue-(1-original.blue))<.04f),5000);
            stored=player.settings_->value("render/customShader").toString();packagePath=player.customShaderPackage_;player.settings_->sync();
            QVERIFY(!stored.isEmpty());QVERIFY(stored!=imported);QCOMPARE(QFileInfo(stored).absolutePath(),QFileInfo(shaderFolder).absoluteFilePath());
            QFile copy(stored);QVERIFY(copy.open(QIODevice::ReadOnly));QCOMPARE(copy.readAll(),source);
            QFile cache(packagePath);QVERIFY(cache.open(QIODevice::ReadOnly));QCOMPARE(cache.read(8),QByteArray("VSRHLSL1"));
            QCOMPARE(QFileInfo(packagePath).absolutePath(),QDir(shaderFolder).filePath("cache"));cacheTime=QFileInfo(packagePath).lastModified();
        }
        QVERIFY(QFile::remove(imported));
        {
            PlayerWindow player;player.resize(1100,600);player.show();
            QCOMPARE(player.settings_->value("render/customShader").toString(),stored);QCOMPARE(player.customShaderPackage_,packagePath);QCOMPARE(QFileInfo(packagePath).lastModified(),cacheTime);
            QVERIFY(player.openFile(sdr));
            QTRY_VERIFY_WITH_TIMEOUT(player.positionRestored_ && player.snapshot().state==ThreeFpState::Playing && player.outputSnapshot().presentedVideoFrames>2,15000);
            const auto center=player.pane_->surface()->size()*player.pane_->surface()->devicePixelRatioF();ThreeFpPixelProbe restarted{};
            QTRY_VERIFY_WITH_TIMEOUT((player.clock_->redraw(),player.clock_->samplePixel(center.width()/2,center.height()/2,restarted) && qAbs(restarted.red-filtered.red)<.02f && qAbs(restarted.green-filtered.green)<.02f && qAbs(restarted.blue-filtered.blue)<.02f),5000);
            QVERIFY(player.openFile(hdr));
            QTimer hdrMetadataLog;hdrMetadataLog.setInterval(10);
            connect(&hdrMetadataLog,&QTimer::timeout,&player,[&]{
                if(!player.positionRestored_)return;
                hdrMetadataLog.stop();const auto snap=player.snapshot();
                qInfo().noquote()<<"HDR first metadata: state"<<int(snap.state)<<"isHdrSource"<<snap.isHdrSource
                    <<"selectedVideoStream"<<snap.selectedVideoStream<<"frames"<<snap.presentedVideoFrames
                    <<"position"<<snap.position100ns<<"hlslFailed"<<player.hlslFailed_
                    <<"native mediaInfo"<<player.clock_->mediaInfo()
                    <<"frontend media"<<QJsonDocument(player.media_).toJson(QJsonDocument::Compact);
            });hdrMetadataLog.start();
            QTRY_VERIFY2_WITH_TIMEOUT(player.snapshot().isHdrSource && player.snapshot().state==ThreeFpState::Playing && player.outputSnapshot().presentedVideoFrames>2,
                qPrintable(QString("state=%1 isHdrSource=%2 frames=%3 position=%4 hlslFailed=%5 hlslFallback=[%6] message=[%7] lastError=[%8] selectedAudioStream=%9 nativeMediaInfo=[%10]")
                    .arg(int(player.snapshot().state)).arg(player.snapshot().isHdrSource)
                    .arg(qulonglong(player.outputSnapshot().presentedVideoFrames)).arg(qint64(player.position()))
                    .arg(player.hlslFailed_).arg(player.hlslFallback_).arg(player.message_->text())
                    .arg(player.clock_->lastError()).arg(player.clock_->snapshot().selectedAudioStream).arg(player.clock_->mediaInfo())),20000);
            const auto hdrFrames=player.outputSnapshot().presentedVideoFrames;const auto hdrPosition=player.position();
            QTRY_VERIFY_WITH_TIMEOUT(player.snapshot().state==ThreeFpState::Playing && player.outputSnapshot().presentedVideoFrames>hdrFrames+2 && player.position()>hdrPosition,5000);
            QCOMPARE(player.settings_->value("render/customShader").toString(),stored);QVERIFY(!player.hlslFallback_.isEmpty());QVERIFY(!player.server_->available());
            QVERIFY(player.openFile(sdr));
            QTRY_VERIFY_WITH_TIMEOUT(!player.snapshot().isHdrSource && player.snapshot().state==ThreeFpState::Playing && player.outputSnapshot().presentedVideoFrames>2,15000);
            ThreeFpPixelProbe recovered{};
            QTRY_VERIFY2_WITH_TIMEOUT((player.clock_->redraw(),player.clock_->samplePixel(center.width()/2,center.height()/2,recovered) && qAbs(recovered.red-filtered.red)<.02f && qAbs(recovered.green-filtered.green)<.02f && qAbs(recovered.blue-filtered.blue)<.02f),
                qPrintable(QString("recovered=(%1,%2,%3) filtered=(%4,%5,%6) hlslFailed=%7 fallback=[%8] message=[%9] lastError=[%10] nativeMediaInfo=[%11]")
                    .arg(recovered.red).arg(recovered.green).arg(recovered.blue).arg(filtered.red).arg(filtered.green).arg(filtered.blue)
                    .arg(player.hlslFailed_).arg(player.hlslFallback_).arg(player.message_->text()).arg(player.clock_->lastError()).arg(player.clock_->mediaInfo())),5000);
            QVERIFY(!player.hlslFailed_);QCOMPARE(player.settings_->value("render/customShader").toString(),stored);
        }
    }
    void zoomOutClearsOutsideVideo_data(){QTest::addColumn<int>("stage");for(int stage:{0,1,4,5,6,7,8,9})QTest::newRow(qPrintable(QString::number(stage)))<<stage;}
    void zoomOutClearsOutsideVideo(){
        QFETCH(int,stage);QTemporaryDir directory;const auto file=directory.filePath("solid.mkv");QProcess process;
        process.start("ffmpeg",{"-v","error","-f","lavfi","-i","color=c=0xff8040:size=320x180:rate=24","-t","3","-c:v","ffv1",file});QVERIFY(process.waitForFinished(10000));QCOMPARE(process.exitCode(),0);
        QSettings settings(config(),QSettings::IniFormat);settings.setValue("decode/mode",1);settings.setValue("player/muted",true);settings.sync();
        const auto files=builtinAnimeFiles();
        PlayerWindow player;player.resize(1100,760);player.show();player.loadPreset(files[stage]);QVERIFY(player.openFile(file));QTRY_VERIFY_WITH_TIMEOUT(player.outputSnapshot().presentedVideoFrames>2,15000);
        player.togglePlayback();QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);QTest::qWait(200);
        const auto size=player.pane_->surface()->size()*player.pane_->surface()->devicePixelRatioF();
        for(float zoom:{1.f,.5f,.4f,.25f,.4f,1.f,.25f,.5f}){
            player.pane_->adoptView(zoom,0,0);player.pane_->viewChanged(zoom,0,0);player.clock_->redraw();
            ThreeFpPixelProbe center{};QVERIFY(player.clock_->samplePixel(size.width()/2,size.height()/2,center));QVERIFY(center.red>0.5f);
            ThreeFpPixelProbe outside{};QVERIFY(player.clock_->samplePixel(size.width()/10,size.height()/2,outside));
            if(zoom<.8f)QVERIFY2(std::max({outside.red,outside.green,outside.blue})<.02f,qPrintable(QString("zoom=%1: outside video retained RGB %2,%3,%4").arg(zoom).arg(outside.red).arg(outside.green).arg(outside.blue)));
            else QVERIFY(outside.red>0.5f);
        }
    }
    void realVideoFrameStepping(){
        const auto source=qEnvironmentVariable("VSR_FRAME_STEP_SOURCE");if(source.isEmpty())QSKIP("Set VSR_FRAME_STEP_SOURCE to the reported long video");
        QSettings settings(config(),QSettings::IniFormat);settings.setValue("basic/autoplay",false);settings.setValue("player/muted",true);settings.sync();
        for(uint mode:{1u,2u}){settings.setValue("decode/mode",mode);settings.sync();PlayerWindow player;player.show();player.loadPreset("Anime-5-D3D11.vpy");QVERIFY(player.openFile(source));QCOMPARE(player.source_,QFileInfo(source).absoluteFilePath());QTRY_VERIFY2_WITH_TIMEOUT(player.ready_ && player.positionRestored_,qPrintable(QString("ready=%1 restored=%2 state=%3 error=%4").arg(player.ready_).arg(player.positionRestored_).arg(int(player.snapshot().state)).arg(player.clock_->lastError())),15000);QVERIFY(player.direct_);
            for(int stage:{4,5}){player.loadPreset(stage==4?"Anime-4-Jinc.vpy":"Anime-5-D3D11.vpy");QTRY_VERIFY_WITH_TIMEOUT(player.ready_,10000);player.seekTime(6000000000LL);QTRY_VERIFY_WITH_TIMEOUT(!player.seekPending_ && player.outputSnapshot().position100ns>=6000000000LL,10000);
                for(const QString text:{QStringLiteral("›|"),QStringLiteral("|‹")}){const auto before=player.outputSnapshot();QPushButton *button=nullptr;for(auto *b:player.findChildren<QPushButton *>())if(b->text()==text)button=b;QVERIFY(button);button->click();QTRY_VERIFY_WITH_TIMEOUT(!player.seekPending_ && player.outputSnapshot().framePts!=before.framePts && player.outputSnapshot().frameIndex>=0,5000);QVERIFY(qAbs(qAbs(player.outputSnapshot().position100ns-before.position100ns)-208542)<20000);}
                const auto at=player.outputSnapshot().position100ns;player.togglePlayback();QTRY_VERIFY_WITH_TIMEOUT(player.playing_ && player.outputSnapshot().position100ns>at+5000000,5000);player.togglePlayback();QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);
            }QVERIFY(!player.server_->available());QVERIFY(!GetModuleHandleW(L"VapourSynth.dll"));
        }
    }
    void nativeDiscMenuControls(){
        const auto root=qEnvironmentVariable("VSR_FULL_BD_SOURCE");if(root.isEmpty())QSKIP("Set VSR_FULL_BD_SOURCE");
        PlayerWindow player;player.resize(1100,760);player.show();QVERIFY(player.openBluRay(root,true));
        QTRY_VERIFY_WITH_TIMEOUT(player.discMenu_ && player.discMenu_->active() && player.discMenu_->programme().value("menu").toBool() && player.discMenu_->presentedFrames()>0,30000);
        player.updateState();QVERIFY(!player.timeline_->isEnabled());QCOMPARE(player.timeline_->value(),0);
        const auto time=player.time_->text();QTest::qWait(1100);QCOMPARE(player.time_->text(),time);
        QVERIFY(player.timeline_->property("chapters").toJsonArray().isEmpty());
        const auto playEpisode=[&]{const auto surface=player.discSurface_->size(),video=QSize(960,540).scaled(surface,Qt::KeepAspectRatio);player.discMenu_->pointer(QPoint((surface.width()-video.width())/2+video.width()*575/960,(surface.height()-video.height())/2+video.height()*99/540),surface,true);};
        playEpisode();QTRY_VERIFY_WITH_TIMEOUT(!player.discMenu_->programme().value("menu").toBool() && player.discMenu_->position()>10000000,15000);
        player.updateState();QVERIFY(player.timeline_->isEnabled());QVERIFY(!player.timeline_->property("chapters").toJsonArray().isEmpty());
        QTreeWidgetItem *graphics=nullptr;for(int i=0;i<player.playlist_->topLevelItemCount();++i){auto *item=player.playlist_->topLevelItem(i);if(player.blurayGroups_.value(item->data(0,Qt::UserRole).toString())=="menu"){graphics=item;break;}}
        QVERIFY(graphics);QVERIFY(graphics->flags().testFlag(Qt::ItemIsEnabled));
        player.playlist_->itemDoubleClicked(graphics,0);
        QTRY_VERIFY_WITH_TIMEOUT(player.discMenu_->programme().value("menu").toBool(),15000);
        playEpisode();QTRY_VERIFY_WITH_TIMEOUT(!player.discMenu_->programme().value("menu").toBool() && player.discMenu_->position()>10000000,15000);
        player.showContextMenu(player.mapToGlobal(QPoint(80,80)));auto *menu=player.findChild<QMenu*>("playerContextMenu");QVERIFY(menu);
        QAction *back=nullptr;for(auto *action:menu->actions()){QVERIFY(action->text()!=QStringLiteral("BD 原生节目菜单"));if(action->text()==QStringLiteral("BD 主菜单 / 弹出菜单"))back=action;}
        QVERIFY(back);back->trigger();menu->close();
        QTRY_VERIFY_WITH_TIMEOUT(player.discMenu_->programme().value("menu").toBool(),15000);
        player.updateState();QVERIFY(!player.timeline_->isEnabled());
        QTemporaryDir directory;const auto file=directory.filePath("normal.mkv");QVERIFY(QFile::copy(":/startup/warmup.mkv",file));
        QVERIFY(player.openFile(file));QVERIFY(player.timeline_->isEnabled());QTRY_VERIFY_WITH_TIMEOUT(player.outputSnapshot().presentedVideoFrames>2,15000);
    }
    void nativeDiscReopenWhilePlaying(){
        const auto root=qEnvironmentVariable("VSR_FULL_BD_SOURCE");if(root.isEmpty())QSKIP("Set VSR_FULL_BD_SOURCE");
        PlayerWindow player;player.resize(1100,760);player.show();
        for(int cycle=0;cycle<12;++cycle){
            qInfo()<<"open menu cycle"<<cycle;QVERIFY(player.openBluRay(root,true));
            if(cycle%2)QVERIFY(player.openBluRay(root,true));
            QTRY_VERIFY_WITH_TIMEOUT(player.discMenu_ && player.discMenu_->active() && player.discMenu_->programme().value("menu").toBool(),30000);
            const auto surface=player.discSurface_->size(),video=QSize(960,540).scaled(surface,Qt::KeepAspectRatio);
            player.discMenu_->pointer(QPoint((surface.width()-video.width())/2+video.width()*575/960,(surface.height()-video.height())/2+video.height()*99/540),surface,true);
            QTRY_VERIFY_WITH_TIMEOUT(!player.discMenu_->programme().value("menu").toBool() && player.discMenu_->position()>10000000,15000);
            qInfo()<<"programme playing"<<cycle;
        }
        QString continuous;for(const auto &file:player.files_)if(player.blurayLabels_.value(file).startsWith(QStringLiteral("整卷连续播放")))continuous=file;
        QVERIFY(!continuous.isEmpty());QVERIFY(player.openFile(continuous));
        QTRY_VERIFY_WITH_TIMEOUT(player.outputSnapshot().presentedVideoFrames>3,30000);
        qInfo()<<"reopen from continuous playlist";QVERIFY(player.openBluRay(root,true));
        QTRY_VERIFY_WITH_TIMEOUT(player.discMenu_->active() && player.discMenu_->programme().value("menu").toBool(),30000);
    }
    void nativeDiscFirstPlay(){
        const auto root=qEnvironmentVariable("VSR_FULL_BD_SOURCE");if(root.isEmpty())QSKIP("Set VSR_FULL_BD_SOURCE");
        QWidget surface;surface.resize(960,540);surface.show();PlayerDiscMenu menu;
        QVERIFY2(menu.open(root,reinterpret_cast<void*>(surface.winId())),qPrintable(menu.error()));
        QTRY_VERIFY2_WITH_TIMEOUT((menu.state(),menu.presentedFrames()>0),qPrintable(menu.error()),20000);
        qInfo()<<"authored FirstPlay"<<menu.programme()<<menu.position();
        QTRY_VERIFY2_WITH_TIMEOUT((menu.state(),menu.programme().value("menu").toBool()),qPrintable(QString("state=%1 position=%2 status=%3 error=%4").arg(menu.state()).arg(menu.position()).arg(QString::fromUtf8(QJsonDocument(menu.programme()).toJson(QJsonDocument::Compact))).arg(menu.error())),10000);
        const auto chapters=menu.programme().value("chapters").toArray();QVERIFY(!chapters.isEmpty());
        const int soak=qEnvironmentVariableIntValue("VSR_BD_SOAK_SECONDS");
        for(int second=0;second<soak;++second){QTest::qWait(1000);QCOMPARE(menu.state(),3);QVERIFY2(menu.error().isEmpty(),qPrintable(menu.error()));if(second%30==0)qInfo()<<"menu soak seconds"<<second<<"presents"<<menu.presentedFrames();}
        menu.pointer(QPoint(575,99),surface.size(),true);
        QTRY_VERIFY2_WITH_TIMEOUT((menu.state(),!menu.programme().value("menu").toBool()),qPrintable(menu.error()),10000);
        QTRY_VERIFY_WITH_TIMEOUT(menu.position()>10000000,10000);
        qint64 previous=-1;for(const auto &chapter:menu.programme().value("chapters").toArray()){
            const auto start=qint64(chapter.toDouble());QVERIFY(start>=previous && start<=menu.duration());previous=start;
        }
    }
    void nativeMenuRapidResume(){
        QTemporaryDir directory;const auto file=directory.filePath("sample.mkv");QVERIFY(QFile::copy(":/startup/warmup.mkv",file));
        QWidget surface;surface.resize(640,360);surface.show();PlayerDiscMenu menu;
        QVERIFY(menu.open(file,reinterpret_cast<void*>(surface.winId())));QTRY_COMPARE_WITH_TIMEOUT(menu.state(),3,15000);
        menu.pause(true);menu.pause(false);QTest::qWait(100);QTRY_COMPARE_WITH_TIMEOUT(menu.state(),3,5000);
        const auto target=menu.duration()/2;QVERIFY(target>0);menu.seek(target);
        QTRY_VERIFY_WITH_TIMEOUT(menu.position()>=target,5000);QTRY_VERIFY(menu.presentedFrames()>0);
    }
    void nativeDiscSeekKeepsRequestedPosition(){
        const auto root=qEnvironmentVariable("VSR_FULL_BD_SOURCE");if(root.isEmpty())QSKIP("Set VSR_FULL_BD_SOURCE");
        QWidget surface;surface.resize(960,540);surface.show();PlayerDiscMenu menu;
        QVERIFY(menu.open(root,reinterpret_cast<void*>(surface.winId())));
        QTRY_VERIFY_WITH_TIMEOUT((menu.state(),menu.programme().value("menu").toBool()),20000);
        menu.pointer(QPoint(575,99),surface.size(),true);
        QTRY_VERIFY_WITH_TIMEOUT((menu.state(),!menu.programme().value("menu").toBool() && menu.position()>10000000),15000);
        QVERIFY(menu.duration()>36000000000LL);
        for(const qint64 target:{menu.duration()*3/4,menu.duration()/4}){
            const auto presents=menu.presentedFrames();menu.seek(target);QCOMPARE(menu.position(),target);
            QElapsedTimer elapsed;elapsed.start();
            while(elapsed.elapsed()<1500){QTest::qWait(10);QVERIFY2(qAbs(menu.position()-target)<30000000,"BD timeline bounced to the pre-seek clock");}
            QTRY_VERIFY_WITH_TIMEOUT(menu.presentedFrames()>presents,15000);
            QTRY_VERIFY_WITH_TIMEOUT(menu.position()>target+1000000,15000);
        }
    }
    void initTestCase(){QCoreApplication::setOrganizationName("VSRendererLiteTests");QCoreApplication::setApplicationName("VSPlayerLiteTests");QFile file(config());existed_=file.exists();if(file.open(QIODevice::ReadOnly))previous_=file.readAll();}
    void init(){QSettings settings(config(),QSettings::IniFormat);settings.clear();settings.setValue("playback/remember",false);settings.setValue("basic/autoplay",true);settings.sync();}
    void audioControlsPopup(){
        QSettings settings(config(),QSettings::IniFormat);settings.setValue("player/volume",63);settings.setValue("player/muted",true);settings.sync();PlayerWindow player;player.show();player.activateWindow();QTRY_VERIFY(player.isActiveWindow());
        auto *percent=player.findChild<QLineEdit *>("playerVolumePercent");auto *button=player.findChild<QPushButton *>("playerEqualizerButton");QVERIFY(percent && button);QCOMPARE(percent->text(),QString("63%"));const auto muted=player.mute_->icon().pixmap(24,24).toImage();QVERIFY(!muted.isNull());player.mute_->click();QVERIFY(!player.mute_->isChecked());QVERIFY(player.mute_->icon().pixmap(24,24).toImage()!=muted);
        button->click();QTRY_VERIFY(player.equalizerPopup_ && player.equalizerPopup_->isVisible());QVERIFY(!qobject_cast<QDialog *>(player.equalizerPopup_.data()));QCOMPARE(player.equalizerPopup_->windowType(),Qt::Tool);player.equalizerPopup_->findChild<QSlider *>("equalizerMaster")->setValue(27);QCOMPARE(percent->text(),QString("27%"));button->click();QVERIFY(!player.equalizerPopup_ || !player.equalizerPopup_->isVisible());
    }
    void allowedModes(){
        PlayerWindow player;player.show();QCOMPARE(player.qualityStage(),5);
        player.loadPreset("Anime-4-Jinc.vpy");QCOMPARE(player.qualityStage(),4);
        player.loadPreset("Interpolation-0-RIFE.vpy");QCOMPARE(player.qualityStage(),4);
        player.loadPreset("Anime-0-CNN-Enhanced.vpy");QCOMPARE(player.qualityStage(),0);
        player.loadPreset("Anime-5-D3D11.vpy");QCOMPARE(player.qualityStage(),5);
        QVERIFY(!player.server_->available());QVERIFY(!GetModuleHandleW(L"VapourSynth.dll"));QVERIFY(!GetModuleHandleW(L"libvlc.dll"));
    }
    void nativeAnimePresets_data(){QTest::addColumn<int>("stage");for(int stage:{0,1,4,5,6,7,8,9})QTest::newRow(qPrintable(QString::number(stage)))<<stage;}
    void nativeAnimePresets(){
        QFETCH(int,stage);QTemporaryDir directory;auto file=qEnvironmentVariable("VSR_ANIME4K_SOURCE");
        if(file.isEmpty()){file=directory.filePath("pattern.mkv");QProcess process;process.start("ffmpeg",{"-v","error","-f","lavfi","-i","testsrc2=size=320x180:rate=24","-t","20","-c:v","ffv1",file});QVERIFY(process.waitForFinished(10000));QCOMPARE(process.exitCode(),0);}
        QSettings settings(config(),QSettings::IniFormat);settings.setValue("decode/mode",1);settings.setValue("player/muted",true);settings.sync();
        PlayerWindow player;player.resize(1100,760);player.show();QVERIFY(player.openFile(file));QTRY_VERIFY_WITH_TIMEOUT(player.outputSnapshot().presentedVideoFrames>2,15000);
        player.togglePlayback();QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);QTest::qWait(200);const auto pts=player.outputSnapshot().framePts;
        const auto original=player.clock_->capture();QVERIFY(!original.isNull());
        player.showContextMenu(player.mapToGlobal(QPoint(80,80)));auto* menu=player.findChild<QMenu*>("playerContextMenu");QVERIFY(menu);
        auto* action=menu->findChild<QAction*>(QString("playerAnimeStage%1").arg(stage));if(stage==4 || stage==5)action=menu->findChild<QAction*>(QString("playerPrimaryScale%1").arg(stage==4?4:7));QVERIFY(action);QVERIFY(action->isEnabled());action->trigger();menu->close();
        QCOMPARE(player.qualityStage(),stage);const int algorithms[]{10,9,7,7,4,7,7,7,7,7,7};QCOMPARE(player.scalingAlgorithm(),algorithms[stage]);
        const auto filtered=player.clock_->capture();QVERIFY(!filtered.isNull());QCOMPARE(filtered.size(),original.size());QCOMPARE(player.outputSnapshot().framePts,pts);
        QVERIFY2(player.clock_->lastError().isEmpty(),qPrintable(player.clock_->lastError()));
        if(stage!=5)QVERIFY2(filtered!=original,"The selected filter must change rendered pixels");
        const auto files=builtinAnimeFiles();
        if(stage==0 || stage==6 || stage==8){player.loadPreset(files[stage+1]);const auto other=player.clock_->capture();QVERIFY(!other.isNull());QVERIFY2(filtered!=other,"Enhanced/1X renderer variants must produce distinct output");player.loadPreset(files[stage]);}
        const auto evidence=qEnvironmentVariable("VSR_ANIME4K_EVIDENCE");if(!evidence.isEmpty()){QDir().mkpath(evidence);QVERIFY(filtered.save(QDir(evidence).filePath(QString("stage-%1.png").arg(stage))));}
        QVERIFY(player.direct_);QVERIFY(!player.server_->available());QVERIFY(!GetModuleHandleW(L"VapourSynth.dll"));
        QTRY_VERIFY_WITH_TIMEOUT(player.ready_ && player.resumeAt_<0 && !player.seekPending_,5000);
        const auto before=player.outputSnapshot().position100ns;player.togglePlayback();
        QTRY_VERIFY2_WITH_TIMEOUT(player.playing_ && player.snapshot().state==ThreeFpState::Playing && player.outputSnapshot().position100ns>before+2000000,
            qPrintable(QString("playing=%1 state=%2 from=%3 to=%4 target=%5 seek=%6 resume=%7 auto=%8").arg(player.playing_).arg(int(player.snapshot().state)).arg(before).arg(player.position()).arg(player.seekUiTarget_).arg(player.seekPending_).arg(player.resumeAt_).arg(player.autoPlay_)),5000);
        player.togglePlayback();QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);
        player.seekTime(15000000);QTRY_VERIFY_WITH_TIMEOUT(!player.seekPending_ && player.outputSnapshot().position100ns>=15000000,5000);QVERIFY(!player.clock_->capture().isNull());
        PlayerWindow reopened;reopened.show();QVERIFY(reopened.openFile(file));QTRY_VERIFY_WITH_TIMEOUT(reopened.outputSnapshot().presentedVideoFrames>2,15000);QCOMPARE(reopened.qualityStage(),stage);QCOMPARE(reopened.scalingAlgorithm(),algorithms[stage]);
    }
    void anime4kFastMenuAndPixels_data(){QTest::addColumn<int>("decode");QTest::newRow("software")<<1;QTest::newRow("hardware")<<2;}
    void anime4kFastMenuAndPixels(){
        QFETCH(int,decode);QTemporaryDir directory;auto file=qEnvironmentVariable("VSR_ANIME4K_SOURCE");
        if(file.isEmpty()){file=directory.filePath("pattern.mkv");QProcess process;process.start("ffmpeg",{"-v","error","-f","lavfi","-i","testsrc2=size=320x180:rate=24","-t","20","-c:v","ffv1",file});QVERIFY(process.waitForFinished(10000));QCOMPARE(process.exitCode(),0);}
        QSettings settings(config(),QSettings::IniFormat);settings.setValue("decode/mode",decode);settings.setValue("player/muted",true);settings.sync();
        PlayerWindow player;player.resize(1100,760);player.show();QVERIFY(player.openFile(file));
        QTRY_VERIFY_WITH_TIMEOUT(player.outputSnapshot().presentedVideoFrames>2,15000);
        player.togglePlayback();QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);
        player.loadPreset(QDir(PresetStore::directory()).filePath("builtin/Anime-5-D3D11.vpy"));
        const auto original=player.clock_->capture();QVERIFY(!original.isNull());
        player.showContextMenu(player.mapToGlobal(QPoint(80,80)));
        auto *menu=player.findChild<QMenu*>("playerContextMenu");QVERIFY(menu);
        auto *action=menu->findChild<QAction*>("playerAnimeStage1");QVERIFY(action);QVERIFY(action->isEnabled());
        action->trigger();menu->close();QCOMPARE(player.scalingAlgorithm(),9);
        QVERIFY2(player.clock_->lastError().isEmpty(),qPrintable(player.clock_->lastError()));
        const auto anime=player.clock_->capture();QVERIFY(!anime.isNull());QCOMPARE(anime.size(),original.size());
        QVERIFY2(anime!=original,"Anime4K must change the rendered pixels");
        QVERIFY(player.direct_);QVERIFY(!player.server_->available());QVERIFY(!GetModuleHandleW(L"VapourSynth.dll"));
        player.updateAlgorithmBadges();QCOMPARE(player.algorithmBadge_->text(),QString("A4K-AFast-CNN"));
        player.infoVisible_=true;player.updateInfo();QVERIFY(player.info_->text().contains(player.qualityNames().at(1)));
        const auto before=player.outputSnapshot().position100ns;player.togglePlayback();QTRY_VERIFY_WITH_TIMEOUT(player.outputSnapshot().position100ns>before+5000000,5000);
        player.togglePlayback();QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);
        player.seekTime(15000000);QTRY_VERIFY_WITH_TIMEOUT(!player.seekPending_ && player.outputSnapshot().position100ns>=15000000,5000);
        QVERIFY(!player.clock_->capture().isNull());QCOMPARE(player.scalingAlgorithm(),9);
        const auto evidence=qEnvironmentVariable("VSR_ANIME4K_EVIDENCE");if(!evidence.isEmpty()){QDir().mkpath(evidence);QVERIFY(original.save(QDir(evidence).filePath("d3d11.png")));QVERIFY(anime.save(QDir(evidence).filePath("anime4k-fast.png")));}
        settings.sync();QCOMPARE(settings.value("player/animeStage").toInt(),1);
        player.loadPreset("Anime-4-Jinc.vpy");QCOMPARE(player.scalingAlgorithm(),4);
        player.loadPreset("Anime-5-D3D11.vpy");QCOMPARE(player.scalingAlgorithm(),7);
        settings.setValue("player/animeStage",1);settings.sync();PlayerWindow reopened;reopened.show();QVERIFY(reopened.openFile(file));
        QTRY_VERIFY_WITH_TIMEOUT(reopened.outputSnapshot().presentedVideoFrames>2,15000);QCOMPARE(reopened.scalingAlgorithm(),9);
    }
    void ffmpegSettings() {
        PlayerWindow player;
        bool checked = false;
        QTimer::singleShot(100, &player, [&] {
            auto *dialog = player.findChild<QDialog *>("playerSettings");
            QVERIFY(dialog);
            const auto close = qScopeGuard([dialog]{dialog->reject();});
            auto *categories = dialog->findChild<QListWidget *>();
            QVERIFY(categories && categories->findItems("组件下载", Qt::MatchExactly).isEmpty());
            categories->setCurrentRow(9);
            QCOMPARE(categories->currentItem()->text(), "FFmpeg 版本管理");
            auto *versions = dialog->findChild<QTreeWidget *>("ffmpegVersions");
            QVERIFY(versions && versions->isVisible() && versions->dragEnabled());
            QVERIFY(dialog->findChild<QComboBox *>("ffmpegRole_player"));
            QVERIFY(!dialog->findChild<QComboBox *>("ffmpegRole_export"));
            dialog->grab().save(QCoreApplication::applicationDirPath()+"/lite-ffmpeg-versions.png");
            checked = true;
        });
        player.showSettings();
        QVERIFY(checked);
    }
    void settingsRejectFullBackends(){
        QSettings settings(config(),QSettings::IniFormat);settings.setValue("player/renderer","madVR");settings.setValue("decode/video","LAV");settings.setValue("decode/audio","LAV");settings.setValue("color/engine",1);settings.sync();
        PlayerWindow player;player.show();QCOMPARE(player.settings_->value("decode/video").toString(),QString("3FP"));QCOMPARE(player.settings_->value("decode/audio").toString(),QString("3FP"));QCOMPARE(player.settings_->value("color/engine").toInt(),0);
        bool checked=false;QTimer::singleShot(100,&player,[&]{auto* dialog=player.findChild<QDialog*>("playerSettings");QVERIFY(dialog);auto* video=dialog->findChild<QComboBox*>("playerVideoDecoder");auto* audio=dialog->findChild<QComboBox*>("playerAudioDecoder");QVERIFY(video && audio);QCOMPARE(video->count(),1);QCOMPARE(audio->count(),1);checked=true;dialog->reject();});player.showSettings();QVERIFY(checked);
    }
    void nativeAnimeSettingsAndMigration(){
        QSettings settings(config(),QSettings::IniFormat);settings.setValue("render/anime4kFast",true);settings.setValue("player/animeStages",QStringList{"0","1","5"});settings.sync();
        {PlayerWindow player;player.show();QCOMPARE(player.qualityStage(),1);QVERIFY(!player.settings_->contains("render/anime4kFast"));
            QTimer::singleShot(100,&player,[&]{auto* dialog=player.findChild<QDialog*>("playerSettings");QVERIFY(dialog);auto* list=dialog->findChild<QListWidget*>("playerAnimeStages");QVERIFY(list);QCOMPARE(list->count(),9);QVERIFY(!list->isHidden());
                for(int i=0;i<list->count();++i){QCOMPARE(bool(list->item(i)->flags() & Qt::ItemIsUserCheckable),list->item(i)->data(Qt::UserRole).toInt()!=5);if(list->item(i)->data(Qt::UserRole).toInt()==6)list->setCurrentItem(list->item(i));}
                dialog->findChild<QPushButton*>("playerConfirmSettings")->click();});player.showSettings();QCOMPARE(player.settings_->value("player/animeStage").toInt(),6);QCOMPARE(player.settings_->value("player/animeStages").toStringList(),QStringList({"0","1","5"}));}
        PlayerWindow reopened;QCOMPARE(reopened.qualityStage(),6);
    }
    void ffprobeFromRuntimeOrPath(){
        QTemporaryDir directory;const auto file=directory.filePath("probe.mkv");QVERIFY(QFile::copy(":/startup/warmup.mkv",file));
        const auto info=PlayerAudioMetadata::probe(file);QVERIFY(!info.value("streams").toArray().isEmpty());
    }
    void softwarePlaybackWithoutVs(){
        QTemporaryDir directory;const auto file=directory.filePath("sample.mkv");QVERIFY(QFile::copy(":/startup/warmup.mkv",file));
        QSettings settings(config(),QSettings::IniFormat);settings.setValue("decode/mode",1);settings.sync();
        PlayerWindow player;player.show();QVERIFY(player.openFile(file));QTRY_VERIFY_WITH_TIMEOUT(player.outputSnapshot().presentedVideoFrames>2,15000);QVERIFY(player.direct_);QCOMPARE(player.qualityStage(),5);QVERIFY(!player.server_->available());QVERIFY(!GetModuleHandleW(L"VapourSynth.dll"));
        player.togglePlayback();QTRY_COMPARE(player.snapshot().state,ThreeFpState::Paused);QVERIFY(!player.clock_->capture().isNull());
        player.loadPreset("Anime-4-Jinc.vpy");QCOMPARE(player.qualityStage(),4);QVERIFY(player.direct_);QVERIFY(!player.server_->available());
    }
    void cleanupTestCase(){QFile file(config());if(existed_){QVERIFY(file.open(QIODevice::WriteOnly));file.write(previous_);}else file.remove();QSettings().clear();}
};
QTEST_MAIN(TestPlayer)
#include "TestPlayerLite.moc"
