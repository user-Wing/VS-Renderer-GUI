#include "runtime/OptionalRuntime.h"
#include <QScopeGuard>
#include <QUuid>
#include <windows.h>
#include "update/PortableUpdater.h"
#include "update/ComponentDownloads.h"
#include <QTreeWidget>
#include <QLabel>
#include <QtEndian>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QElapsedTimer>
#include <QTimer>
#include <QMessageBox>
#include <QDialog>
#include <QVBoxLayout>
#include <QScrollArea>
#include "ui/PageTheme.h"
#include "app/Style.h"
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
using namespace vsr;
namespace {
void write(const QString &path,const QByteArray &bytes){QDir().mkpath(QFileInfo(path).absolutePath());QFile file(path);if(file.open(QIODevice::WriteOnly))file.write(bytes);}
QString tool(const QString &name){return QDir(QCoreApplication::applicationDirPath()).filePath("tools/"+QString(name.startsWith("7z")?"7z/":name.startsWith("aria2")?"aria2-next/":"update/")+name);}
void payload(const QString &root){for(const auto &name:QStringList{"VSRenderer.exe","vs-player.exe","FFF.Native.dll","Qt6Core.dll","tools/vapoursynth/python.exe","tools/aria2-next/aria2-next.exe","tools/7z/7z.exe","tools/7z/7z.dll","tools/update/apply-update.ps1","config/languages/en_US.json","config/languages/zh_CN.json"})write(QDir(root).filePath(name),"new-binary");write(QDir(root).filePath("release.json"),"{\"version\":\"1.0.3\"}");}
}
class TestUpdates : public QObject {
    Q_OBJECT
private slots:
    void shaderComponentDiscovery(){
        const QString path="mpv-shaders/2026.11.13/VS-GUI-mpv-shaders-optional.7z";
        const QJsonArray files{QJsonObject{{"Path",path},{"Type","blob"},{"Size",77082446},{"Sha256",QString(64,'a')}},
            QJsonObject{{"Path",path+".sha256"},{"Type","blob"},{"Size",100},{"Sha256",QString(64,'b')}},
            QJsonObject{{"Path","mpv-shaders/VS-GUI-mpv-shaders-optional.7z"},{"Type","blob"},{"Size",100},{"Sha256",QString(64,'c')}}};
        const auto found=ComponentDownloads::releases("mpv-shaders",files);
        QCOMPARE(found.size(),1);QCOMPARE(found.first().version,QString("2026.11.13"));
        QCOMPARE(found.first().url.path(),QString("/datasets/ARXChem/Software-List/resolve/master/")+path);
        QCOMPARE(ComponentDownloads::destination("mpv-shaders"),QString("shaders"));
    }
    void shaderComponentPayload(){
        QTemporaryDir temp;const auto source=temp.filePath("wrapper/shaders");
        write(source+"/mpv-shaders.7z","archive");
        QVERIFY(ComponentDownloads::payloadDirectory("mpv-shaders",temp.path()).isEmpty());
        write(source+"/mpv-shaders/manifest.json","{\"files\":[{\"path\":\"example/test.glsl\"}]}");
        QCOMPARE(ComponentDownloads::payloadDirectory("mpv-shaders",temp.path()),source);
        write(temp.filePath("duplicate/mpv-shaders.7z"),"archive");
        write(temp.filePath("duplicate/mpv-shaders/manifest.json"),"{\"files\":[{}]}");
        QVERIFY(ComponentDownloads::payloadDirectory("mpv-shaders",temp.path()).isEmpty());
    }
    void shaderComponentInstall(){
        QTemporaryDir temp;const auto target=temp.filePath("portable with space"),cache=temp.filePath("cache"),source=cache+"/staging/shaders";
        write(target+"/vs-player.exe","player");write(target+"/player.ini","user settings");
        write(target+"/shaders/custom/user.glsl","custom");write(target+"/shaders/moesr-50k.hlsl","builtin");
        write(source+"/mpv-shaders.7z","new shader archive");
        write(source+"/mpv-shaders/manifest.json","{\"files\":[{\"path\":\"example/test.glsl\"}]}");
        const auto plan=cache+"/plan.json";write(plan,QJsonDocument(QJsonArray{QJsonObject{{"id","mpv-shaders"},{"version","2026.11.13"},{"source",source}}}).toJson());
        QProcess helper;helper.start("powershell.exe",{"-NoProfile","-ExecutionPolicy","Bypass","-File",tool("apply-components.ps1"),"-ParentPid","0","-Plan",plan,"-Target",target,"-NoLaunch"});
        QVERIFY(helper.waitForFinished(20000));QVERIFY2(helper.exitCode()==0,helper.readAllStandardError().constData());
        for(const auto &item:QList<QPair<QString,QByteArray>>{{"shaders/mpv-shaders.7z","new shader archive"},{"shaders/custom/user.glsl","custom"},{"shaders/moesr-50k.hlsl","builtin"},{"player.ini","user settings"}}){QFile file(target+"/"+item.first);QVERIFY(file.open(QIODevice::ReadOnly));QCOMPARE(file.readAll(),item.second);}
        QVERIFY(QFileInfo::exists(target+"/shaders/mpv-shaders/manifest.json"));QVERIFY(!QFileInfo::exists(target+"/shaders/shaders"));
        QFile receipt(target+"/components.json");QVERIFY(receipt.open(QIODevice::ReadOnly));QCOMPARE(QJsonDocument::fromJson(receipt.readAll()).object().value("mpv-shaders").toString(),QString("2026.11.13"));receipt.close();
        QVERIFY(QFile::remove(source+"/mpv-shaders/manifest.json"));
        helper.start("powershell.exe",{"-NoProfile","-ExecutionPolicy","Bypass","-File",tool("apply-components.ps1"),"-ParentPid","0","-Plan",plan,"-Target",target,"-NoLaunch"});
        QVERIFY(helper.waitForFinished(20000));QCOMPARE(helper.exitCode(),1);
    }
    void sameVolumeUpdateReusesPreparedFiles(){
        QTemporaryDir dir;const auto target=dir.filePath("portable"),source=dir.filePath("payload");payload(source);write(target+"/vs-player.exe","old");write(target+"/player.ini","user");
        const auto identity=[](const QString &path){auto handle=CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);BY_HANDLE_FILE_INFORMATION info{};const bool ok=handle!=INVALID_HANDLE_VALUE && GetFileInformationByHandle(handle,&info);if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);return ok?(quint64(info.nFileIndexHigh)<<32)|info.nFileIndexLow:quint64(0);};
        const auto prepared=identity(source+"/FFF.Native.dll");QVERIFY(prepared);QProcess apply;QElapsedTimer elapsed;elapsed.start();apply.start("powershell.exe",{"-NoProfile","-ExecutionPolicy","Bypass","-File",tool("apply-update.ps1"),"-ParentPid","0","-Source",source,"-Target",target,"-NoLaunch"});QVERIFY(apply.waitForFinished(30000));QVERIFY2(apply.exitCode()==0,apply.readAllStandardError().constData());qInfo()<<"prepared-directory update ms"<<elapsed.elapsed();QCOMPARE(identity(target+"/FFF.Native.dll"),prepared);QVERIFY(!QFileInfo::exists(source));QFile ini(target+"/player.ini");QVERIFY(ini.open(QIODevice::ReadOnly));QCOMPARE(ini.readAll(),QByteArray("user"));
    }
    void componentVersionsAndLayouts(){QVERIFY(ComponentDownloads::newer("102.0","99.0"));QVERIFY(!ComponentDownloads::newer("0.83","0.83.0"));QVERIFY(ComponentDownloads::newer("20261003","20260929"));QJsonArray files;for(const auto &path:QStringList{"aria2-next/v2.8.3/aria2-next-2.8.3-windows-x86_64.exe","aria2-next/v2.8.2/aria2-next-2.8.2-source.zip","aria2-next/v2.8.2/aria2-next-2.8.2-windows-x86_64.exe"})files<<QJsonObject{{"Path",path},{"Type","blob"},{"Size",100},{"Sha256",QString(64,'a')}};const auto versions=ComponentDownloads::releases("aria2-next",files);QCOMPARE(versions.size(),2);QCOMPARE(versions.first().version,QString("2.8.3"));QCOMPARE(ComponentDownloads::destination("mkvtoolnix"),QString("tools/mkvtoolnix"));QVERIFY(ComponentDownloads::destination("bad").isEmpty());
        files={QJsonObject{{"Path","MadVR/madVR09217.7z"},{"Type","blob"},{"Size",100},{"Sha256",QString(64,'a')}}};QCOMPARE(ComponentDownloads::releases("MadVR",files).first().version,QString("0.92.17"));
        QTemporaryDir tmp;QByteArray pe(128,'\0');pe.replace(0,2,"MZ");qToLittleEndian<quint32>(64,pe.data()+60);pe.replace(64,4,QByteArray("PE\0\0",4));qToLittleEndian<quint16>(0x8664,pe.data()+68);write(tmp.filePath("wrapper/deep/mkvmerge.exe"),pe);QCOMPARE(ComponentDownloads::payloadDirectory("mkvtoolnix",tmp.path()),tmp.filePath("wrapper/deep"));write(tmp.filePath("duplicate/mkvmerge.exe"),pe);QVERIFY(ComponentDownloads::payloadDirectory("mkvtoolnix",tmp.path()).isEmpty());
    }
    void componentInstallPreservesPaths(){QTemporaryDir temp;const auto target=temp.filePath("portable with space"),cache=temp.filePath("cache"),source=cache+"/staging/wrapper/actual";write(target+"/vs-player.exe","player");write(target+"/tools/7z/7z.exe","keep-7z");write(target+"/tools/mkvtoolnix/mkvtoolnix-gui.ini","user");write(source+"/mkvmerge.exe","new-tool");write(source+"/mkvtoolnix-gui.ini","default");const auto plan=cache+"/plan.json";write(plan,QJsonDocument(QJsonArray{QJsonObject{{"id","mkvtoolnix"},{"version","102.0"},{"source",source}}}).toJson());QProcess helper;helper.start("powershell.exe",{"-NoProfile","-ExecutionPolicy","Bypass","-File",tool("apply-components.ps1"),"-ParentPid","0","-Plan",plan,"-Target",target,"-NoLaunch"});QVERIFY(helper.waitForFinished(20000));QVERIFY2(helper.exitCode()==0,helper.readAllStandardError().constData());QFile installed(target+"/tools/mkvtoolnix/mkvmerge.exe");QVERIFY(installed.open(QIODevice::ReadOnly));QCOMPARE(installed.readAll(),QByteArray("new-tool"));QFile config(target+"/tools/mkvtoolnix/mkvtoolnix-gui.ini");QVERIFY(config.open(QIODevice::ReadOnly));QCOMPARE(config.readAll(),QByteArray("user"));QVERIFY(QFileInfo(target+"/tools/7z/7z.exe").exists());
        write(plan,QJsonDocument(QJsonArray{QJsonObject{{"id","VS-GUI"},{"version","0.1"},{"source",source}}}).toJson());helper.start("powershell.exe",{"-NoProfile","-ExecutionPolicy","Bypass","-File",tool("apply-components.ps1"),"-ParentPid","0","-Plan",plan,"-Target",target,"-NoLaunch"});QVERIFY(helper.waitForFinished(20000));QCOMPARE(helper.exitCode(),1);
    }
    void componentListInteraction(){
        if(qEnvironmentVariable("VSR_COMPONENT_LIVE")!="1")QSKIP("Set VSR_COMPONENT_LIVE for real component list interaction");
        const auto originalStyle=qApp->styleSheet();const auto restoreStyle=qScopeGuard([&]{qApp->setStyleSheet(originalStyle);});qApp->setStyleSheet(applicationStyleSheet(true));
        QDialog host;auto *layout=new QVBoxLayout(&host);auto *scroll=new QScrollArea(&host);scroll->setWidgetResizable(true);layout->addWidget(scroll);auto *page=new QWidget(scroll);auto *form=new QVBoxLayout(page);scroll->setWidget(page);
        auto *heading=new QLabel("Settings",page);heading->setMinimumHeight(350);form->addWidget(heading);ComponentDownloads widget(page);widget.setMinimumHeight(360);form->addWidget(&widget);host.resize(880,620);
        QTemporaryDir theme;QSettings settings(theme.filePath("themes.ini"),QSettings::IniFormat);settings.setValue("test/color","#222222");settings.sync();applyPageTheme(scroll,settings.fileName(),"test");
        QElapsedTimer heartbeat;heartbeat.start();qint64 gap=0;QTimer timer;connect(&timer,&QTimer::timeout,&host,[&]{gap=std::max(gap,heartbeat.restart());});timer.start(20);
        QTimer::singleShot(0,&host,[&]{const auto close=qScopeGuard([&]{host.reject();});
            auto *tree=widget.findChild<QTreeWidget *>("componentVersions");QVERIFY(tree);
            for(int n=0;n<tree->topLevelItemCount();++n){auto *group=tree->topLevelItem(n);if(group->data(0,Qt::UserRole).toString()!="LAV-Filters")continue;
                QTRY_VERIFY_WITH_TIMEOUT(group->childCount()>0,30000);scroll->ensureWidgetVisible(&widget);tree->scrollToItem(group);QTest::qWait(100);
                const auto rect=tree->visualItemRect(group);qInfo()<<"EXPAND_CLICK"<<rect;
                QTest::mouseDClick(tree->viewport(),Qt::LeftButton,{},rect.center());QTest::qWait(100);
                group->setExpanded(true);
                const auto child=tree->visualItemRect(group->child(0));QTest::mouseClick(tree->viewport(),Qt::LeftButton,{},child.center());QTest::qWait(500);
                gap=std::max(gap,heartbeat.elapsed());QVERIFY2(gap<1500,"Expanding/selecting a component blocked the GUI");qInfo()<<"EXPAND_HEARTBEAT"<<gap;
            }
        });host.exec();
    }
    void liveComponentDownload(){
        if(qEnvironmentVariable("VSR_COMPONENT_LIVE")!="1")QSKIP("Set VSR_COMPONENT_LIVE for real ModelScope GUI download");
        const auto id=qEnvironmentVariable("VSR_COMPONENT_ID","mkvtoolnix");
        QDialog host;auto *layout=new QVBoxLayout(&host);ComponentDownloads widget(&host);layout->addWidget(&widget);host.resize(980,650);host.show();
        QTimer dialogs;connect(&dialogs,&QTimer::timeout,&host,[]{for(auto *w:QApplication::topLevelWidgets())if(auto *box=qobject_cast<QMessageBox *>(w))box->accept();});dialogs.start(100);
        QTimer::singleShot(0,&host,[&]{const auto close=qScopeGuard([&]{host.reject();});
        auto *tree=widget.findChild<QTreeWidget *>("componentVersions");QVERIFY(tree);
        QTreeWidgetItem *group=nullptr;for(int i=0;i<tree->topLevelItemCount();++i)if(tree->topLevelItem(i)->data(0,Qt::UserRole).toString()==id)group=tree->topLevelItem(i);QVERIFY(group);
        QElapsedTimer listing;listing.start();while(group->childCount()==0 && listing.elapsed()<30000)QTest::qWait(10);
        qInfo()<<"CATALOG_STATUS"<<id<<group->childCount()<<group->toolTip(0)<<widget.findChild<QLabel *>("componentStatus")->text();
        if(id=="aria2-next"){QVERIFY(group->childCount()==0);QVERIFY(group->toolTip(0).contains(QStringLiteral("没有可用 Windows")));return;}
        QVERIFY2(group->childCount()>0,qPrintable(group->toolTip(0)));group->setExpanded(true);tree->setCurrentItem(group->child(0));
        QSignalSpy ready(&widget,&ComponentDownloads::componentPrepared);
        QElapsedTimer heartbeat;heartbeat.start();qint64 maximumGap=0;int beats=0;QTimer timer;
        connect(&timer,&QTimer::timeout,&widget,[&]{maximumGap=std::max(maximumGap,heartbeat.restart());++beats;});timer.start(20);
        qInfo()<<"DOWNLOAD_CLICK"<<id<<group->child(0)->text(0);
        widget.findChild<QPushButton *>("componentDownload")->click();
        QTRY_VERIFY_WITH_TIMEOUT(!ready.isEmpty() || widget.findChild<QLabel *>("componentStatus")->text().startsWith(QStringLiteral("组件下载失败")) || (id=="VS-GUI" && widget.findChild<QLabel *>("componentStatus")->text().startsWith(QStringLiteral("下载验证完成"))),240000);
        maximumGap=std::max(maximumGap,heartbeat.elapsed());
        qInfo()<<"DOWNLOAD_RESULT"<<id<<"beats"<<beats<<"maxGapMs"<<maximumGap<<widget.findChild<QLabel *>("componentStatus")->text();
        QVERIFY2(maximumGap<1500,"Component download blocked the GUI event loop");
        if(id=="VS-GUI")QVERIFY(widget.findChild<QLabel *>("componentStatus")->text().startsWith(QStringLiteral("下载验证完成")));
        else {QVERIFY2(!ready.isEmpty(),qPrintable(widget.findChild<QLabel *>("componentStatus")->text()));QVERIFY(QFileInfo(ready.first().at(2).toString()).isDir());}
        });host.exec();
    }
    void versionsAndDiscovery(){QVERIFY(PortableUpdater::newer("1.0.10","1.0.2"));QVERIFY(!PortableUpdater::newer("1.0.1","1.0.2"));QVERIFY(!PortableUpdater::newer("1.0.2.0","1.0.2"));QVERIFY(!PortableUpdater::newer("bad","1.0.2"));
        QJsonArray entries{QJsonObject{{"Path","VS-GUI/1.0.10.7z"},{"Type","blob"},{"Size",100},{"Revision","abc"},{"Sha256",QString(64,'a')}},QJsonObject{{"Path","else/9.9.9.7z"},{"Type","blob"}},QJsonObject{{"Path","VS-GUI/9.9.9.7z"},{"Type","tree"}},QJsonObject{{"Path","VS-GUI/a/9.9.9.7z"},{"Type","blob"}}};
        const auto found=PortableUpdater::releases(entries);QCOMPARE(found.size(),1);QCOMPARE(found.first().version,QString("1.0.10"));QVERIFY(found.first().url.path().contains("/resolve/abc/VS-GUI/"));}
    void archivePaths(){const QString root="VS-Renderer-GUI-1.0.3-windows-x64";QVERIFY(PortableUpdater::safeArchiveListing("header\n----------\nPath = "+root+"\nPath = "+root+"/vs-player.exe\n"));
        QVERIFY(PortableUpdater::safeArchiveListing("----------\nPath = VS-Renderer-GUI-windows-x64\nPath = VS-Renderer-GUI-windows-x64/vs-player.exe\n"));
        QVERIFY(PortableUpdater::safeArchiveListing("----------\nPath = Arbitrary folder/vs-player.exe\n"));
        QVERIFY(PortableUpdater::safeArchiveListing("----------\nPath = vs-player.exe\nPath = tools/vapoursynth/python.exe\n"));
        for(const auto &path:QStringList{"/abs","C:/abs",root+"/../evil",root+"/x:stream",root+"/CON.txt",root+"/bad.",root+"/bad ",root+"//x"})QVERIFY2(!PortableUpdater::safeArchiveListing("----------\nPath = "+path+"\n"),qPrintable(path));
        QVERIFY(!PortableUpdater::safeArchiveListing("----------\nPath = "+root+"/x\nSymbolic Link = ../outside\n"));QVERIFY(!PortableUpdater::safeArchiveListing("----------\nPath = "+root+"/X\nPath = "+root+"/x\n"));}
    void releasedPackageCompatibility(){
        const auto archive=qEnvironmentVariable("VSR_TEST_UPDATE_ARCHIVE");if(archive.isEmpty())QSKIP("Set VSR_TEST_UPDATE_ARCHIVE to audit a release package");
        QProcess listing;listing.start(tool("7z.exe"),{"l","-slt","-sccUTF-8",archive});QVERIFY(listing.waitForFinished(15000));QCOMPARE(listing.exitCode(),0);const auto text=QString::fromUtf8(listing.readAllStandardOutput());QVERIFY(PortableUpdater::safeArchiveListing(text));
        const auto entries=text.mid(text.indexOf("----------")).split('\n');int paths=0;
        for(const auto &entry:entries)if(entry.startsWith("Path = ")){auto path=entry.mid(7).trimmed();path.replace('\\','/');QVERIFY2(QRegularExpression("^(VS-Renderer-GUI-[0-9.]+-windows-x64|VS-GUI-Full(-[0-9.]+)?|VS-GUI-Lite)$").match(path.section('/',0,0)).hasMatch(),qPrintable(path));++paths;}
        QVERIFY(paths>10);
    }
    void payloadLayouts(){
        QTemporaryDir flat;payload(flat.path());QCOMPARE(PortableUpdater::payloadDirectory(flat.path()),flat.path());
        QTemporaryDir wrapped;const auto child=wrapped.filePath("VS-GUI-Full");payload(child);QCOMPARE(PortableUpdater::payloadDirectory(wrapped.path()),child);
        payload(wrapped.filePath("second"));QVERIFY(PortableUpdater::payloadDirectory(wrapped.path()).isEmpty());
        QTemporaryDir deep;payload(deep.filePath("one/two"));QVERIFY(PortableUpdater::payloadDirectory(deep.path()).isEmpty());
        QFile::remove(flat.filePath("Qt6Core.dll"));QVERIFY(PortableUpdater::payloadDirectory(flat.path()).isEmpty());
    }
    void downloadVerifyAndCancel_data(){QTest::addColumn<QString>("wrapper");QTest::newRow("flat")<<QString();QTest::newRow("arbitrary-wrapper")<<QString("Any portable folder");}
    void downloadVerifyAndCancel(){QFETCH(QString,wrapper);QTemporaryDir dir;const auto root=wrapper.isEmpty()?dir.path():dir.filePath(wrapper);payload(root);
        QTemporaryDir archive;QProcess zip;zip.setWorkingDirectory(dir.path());zip.start(tool("7z.exe"),{"a","-t7z",archive.filePath("test.7z"),wrapper.isEmpty()?"*":wrapper,"-mx=1"});QVERIFY(zip.waitForFinished(15000));QCOMPARE(zip.exitCode(),0);QFile file(archive.filePath("test.7z"));QVERIFY(file.open(QIODevice::ReadOnly));const auto bytes=file.readAll();
        QTcpServer server;QVERIFY(server.listen(QHostAddress::LocalHost));connect(&server,&QTcpServer::newConnection,this,[&]{while(auto *socket=server.nextPendingConnection()){connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);connect(socket,&QTcpSocket::readyRead,socket,[socket,&bytes]{const auto request=socket->readAll();QByteArray response="HTTP/1.1 200 OK\r\nContent-Length: "+QByteArray::number(bytes.size())+"\r\nConnection: close\r\n\r\n";if(!request.startsWith("HEAD "))response+=bytes;socket->write(response);socket->disconnectFromHost();});}});
        PortableRelease release{"1.0.3",QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex()),QUrl(QString("http://127.0.0.1:%1/test.7z").arg(server.serverPort())),bytes.size()};
        PortableUpdater updater;QSignalSpy ready(&updater,&PortableUpdater::prepared),fail(&updater,&PortableUpdater::failed);updater.prepare(release);QTRY_VERIFY_WITH_TIMEOUT(!ready.isEmpty() || !fail.isEmpty(),30000);QVERIFY2(fail.isEmpty(),fail.isEmpty()?"":qPrintable(fail.first().first().toString()));QCOMPARE(ready.size(),1);QVERIFY(QFileInfo(ready.first().first().toString()+"/release.json").exists());
        release.sha256=QString(64,'0');PortableUpdater invalid;QSignalSpy bad(&invalid,&PortableUpdater::failed),badReady(&invalid,&PortableUpdater::prepared);invalid.prepare(release);QTRY_COMPARE_WITH_TIMEOUT(bad.size(),1,15000);QCOMPARE(badReady.size(),0);QVERIFY(bad.first().first().toString().contains("SHA-256"));
        PortableUpdater cancelled;QSignalSpy stopped(&cancelled,&PortableUpdater::prepared);cancelled.prepare(release);cancelled.close();QTest::qWait(100);QCOMPARE(stopped.size(),0);
    }
    void portableInstallationCleansWork(){
        QTemporaryDir dir;
        const auto target=dir.filePath("portable with space");
        write(target+"/vs-player.exe","old");
        write(target+"/config/player.ini","keep");
        const auto work=target+"/config/temp/vs-gui-update-ABC123";
        const auto source=work+"/payload/wrapped";payload(source);
        write(work+"/update.7z","package");
        const auto script=work+"/apply-update.ps1";
        QVERIFY(QFile::copy(tool("apply-update.ps1"),script));
        QProcess helper;helper.setWorkingDirectory(dir.path());
        helper.start("powershell.exe",{"-NoProfile","-ExecutionPolicy","Bypass","-File",script,"-ParentPid","0","-Source",source,"-Target",target,"-NoLaunch"});
        QVERIFY(helper.waitForFinished(30000));QVERIFY2(helper.exitCode()==0,helper.readAllStandardError().constData());
        QVERIFY(!QFileInfo::exists(work));
        QFile ini(target+"/config/player.ini");QVERIFY(ini.open(QIODevice::ReadOnly));QCOMPARE(ini.readAll(),QByteArray("keep"));ini.close();
        const auto cache=target+"/config/temp/components-abc123",staged=cache+"/staging-abc123/wrapper";
        const auto plan=cache+"/install-plan.json";write(staged+"/aria2-next.exe","new");
        write(cache+"/aria.7z","cache");
        write(plan,QJsonDocument(QJsonArray{QJsonObject{{"id","aria2-next"},{"version","1"},{"source",staged}}}).toJson());
        helper.start("powershell.exe",{"-NoProfile","-ExecutionPolicy","Bypass","-File",tool("apply-components.ps1"),"-ParentPid","0","-Plan",plan,"-Target",target,"-NoLaunch"});
        QVERIFY(helper.waitForFinished(30000));QVERIFY2(helper.exitCode()==0,helper.readAllStandardError().constData());
        QVERIFY(!QFileInfo::exists(cache));
        QFile installed(target+"/tools/aria2-next/aria2-next.exe");
        QVERIFY(installed.open(QIODevice::ReadOnly));QCOMPARE(installed.readAll(),QByteArray("new"));
    }
    void fullDirectoryReplacement(){QTemporaryDir dir;const auto target=dir.filePath("portable with space"),source=dir.filePath("payload");payload(source);write(target+"/vs-player.exe","old");write(target+"/obsolete.dll","old");write(target+"/themes/custom/background.png","my background");write(target+"/shaders/custom/test.hlsl","my shader");write(target+"/player.ini","user settings");write(target+"/vpy/custom.vpy","user vpy");write(target+"/vpy/builtin/Anime.vpy","old builtin");write(target+"/cache/indexes/x.lwi","old cache");write(source+"/vpy/builtin/Anime.vpy","new builtin");
        QProcess apply;apply.start("powershell.exe",{"-NoProfile","-ExecutionPolicy","Bypass","-File",tool("apply-update.ps1"),"-ParentPid","0","-Source",source,"-Target",target,"-NoLaunch"});QVERIFY(apply.waitForFinished(20000));QVERIFY2(apply.exitCode()==0,apply.readAllStandardError().constData());
        for(const auto &entry:QList<QPair<QString,QByteArray>>{{"themes/custom/background.png","my background"},{"shaders/custom/test.hlsl","my shader"}}){QFile kept(target+"/"+entry.first);QVERIFY(kept.open(QIODevice::ReadOnly));QCOMPARE(kept.readAll(),entry.second);}
        QVERIFY(!QFile::exists(target+"/obsolete.dll"));QVERIFY(!QFile::exists(target+"/cache/indexes/x.lwi"));QFile ini(target+"/player.ini");QVERIFY(ini.open(QIODevice::ReadOnly));QCOMPARE(ini.readAll(),QByteArray("user settings"));QFile vpy(target+"/vpy/custom.vpy");QVERIFY(vpy.open(QIODevice::ReadOnly));QCOMPARE(vpy.readAll(),QByteArray("user vpy"));QFile builtin(target+"/vpy/builtin/Anime.vpy");QVERIFY(builtin.open(QIODevice::ReadOnly));QCOMPARE(builtin.readAll(),QByteArray("new builtin"));
        const auto backups=QDir(dir.path()).entryList({"portable with space.previous-*"},QDir::Dirs);QCOMPARE(backups.size(),0);
    }
    void packedMkvUpdateStaysPacked_data(){QTest::addColumn<QString>("suffix");QTest::newRow("zip")<<QString("zip");QTest::newRow("7z")<<QString("7z");}
    void packedMkvUpdateStaysPacked(){
        QFETCH(QString,suffix);
        QTemporaryDir temp;const auto target=temp.filePath("portable"),cache=temp.filePath("cache"),source=cache+"/staging/component";
        write(target+"/vs-player.exe","player");write(target+"/tools/mkvtoolnix/mkvtoolnix."+suffix,"old archive");write(target+"/tools/mkvtoolnix/user.ini","user");
        for(const auto &name:QStringList{"mkvmerge.exe","mkvextract.exe","mkvinfo.exe","mkvpropedit.exe"})write(source+"/"+name,"new-cli");
        write(source+"/mkvtoolnix-gui.exe","not shipped");write(source+"/doc/licenses/COPYING","license");write(source+"/doc/en/mkvmerge.html","guide");
        const auto plan=cache+"/plan.json";write(plan,QJsonDocument(QJsonArray{QJsonObject{{"id","mkvtoolnix"},{"version","102.0"},{"source",source}}}).toJson());
        QDir().mkpath(target+"/tools/7z");for(const auto &name:QStringList{"7z.exe","7z.dll"})QVERIFY(QFile::copy(tool(name),target+"/tools/7z/"+name));
        QProcess helper;helper.start("powershell.exe",{"-NoProfile","-ExecutionPolicy","Bypass","-File",tool("apply-components.ps1"),"-ParentPid","0","-Plan",plan,"-Target",target,"-NoLaunch"});QVERIFY(helper.waitForFinished(20000));QVERIFY2(helper.exitCode()==0,helper.readAllStandardError().constData());
        QVERIFY(QFileInfo::exists(target+"/tools/mkvtoolnix/mkvtoolnix."+suffix));QVERIFY(!QFileInfo::exists(target+"/tools/mkvtoolnix/mkvmerge.exe"));QVERIFY(QFileInfo::exists(target+"/tools/mkvtoolnix/user.ini"));
        QProcess list;list.start(tool("7z.exe"),{"l",target+"/tools/mkvtoolnix/mkvtoolnix."+suffix});QVERIFY(list.waitForFinished());const auto listing=list.readAllStandardOutput();QVERIFY(listing.contains("mkvmerge.exe"));QVERIFY(!listing.contains("mkvtoolnix-gui.exe"));
        QCOMPARE(QDir(cache).entryList({"backup-*","packed-*"},QDir::Dirs).size(),0);
    }
    void lazyOptionalRuntime_data(){QTest::addColumn<QString>("suffix");QTest::newRow("zip")<<QString("zip");QTest::newRow("7z")<<QString("7z");}
    void lazyOptionalRuntime(){
        QFETCH(QString,suffix);
        const auto component="test-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QDir directory(QDir(QCoreApplication::applicationDirPath()).filePath("tools/"+component));
        QVERIFY(QDir().mkpath(directory.path()));
        const auto archive=directory.filePath(component+"."+suffix);
        QTemporaryDir source;write(source.filePath("probe.exe"),"optional-cli");QProcess zip;zip.setWorkingDirectory(source.path());
        zip.start(tool("7z.exe"),{"a","-t"+suffix,archive,"probe.exe"});QVERIFY(zip.waitForFinished(10000));QCOMPARE(zip.exitCode(),0);
        const auto cleanup=qScopeGuard([&]{QFile::remove(archive);QDir().rmdir(directory.path());});
        const auto pending=optionalRuntimeExecutable(component,"probe.exe",false);QVERIFY(!pending.isEmpty());QVERIFY(!QFileInfo::exists(pending));
        QString error;const auto ready=optionalRuntimeExecutable(component,"probe.exe",true,&error);QVERIFY2(!ready.isEmpty(),qPrintable(error));QCOMPARE(ready,pending);
        QFile extracted(ready);QVERIFY(extracted.open(QIODevice::ReadOnly));QCOMPARE(extracted.readAll(),QByteArray("optional-cli"));extracted.close();
        const auto modified=QFileInfo(ready).lastModified();QCOMPARE(optionalRuntimeExecutable(component,"probe.exe"),ready);QCOMPARE(QFileInfo(ready).lastModified(),modified);
        QDir(QFileInfo(ready).absolutePath()).removeRecursively();
    }
    void stopsLocalTrayCleansAndRestartsVisible(){
        QTemporaryDir directory;const auto target=directory.filePath("portable with space"),outside=directory.filePath("other installation");
        QTemporaryDir work(QDir::tempPath()+"/vs-gui-update-XXXXXX");work.setAutoRemove(false);const auto source=work.filePath("payload");payload(source);
        const auto probe=QDir(QCoreApplication::applicationDirPath()).filePath("vsr_update_probe.exe");
        write(target+"/vs-player.exe","old");QFile::remove(source+"/vs-player.exe");QVERIFY(QFile::copy(probe,source+"/vs-player.exe"));
        QDir().mkpath(outside);QVERIFY(QFile::copy(probe,target+"/vs-cap.exe"));QVERIFY(QFile::copy(probe,outside+"/vs-cap.exe"));
        write(target+"/player.ini","user");write(target+"/color/custom.icc","profile");
        write(target+".previous-"+QString(32,'a')+"/old.dll","backup");
        const auto download=directory.filePath("download.7z");write(download,"verified-archive");const auto sha=QString::fromLatin1(QCryptographicHash::hash("verified-archive",QCryptographicHash::Sha256).toHex());
        QProcess tray,other;tray.start(target+"/vs-cap.exe",{"--background"});other.start(outside+"/vs-cap.exe",{"--background"});QVERIFY(tray.waitForStarted());QVERIFY(other.waitForStarted());
        HWND restarted=nullptr;const auto cleanup=qScopeGuard([&]{tray.kill();tray.waitForFinished();other.kill();other.waitForFinished();if(restarted){DWORD pid=0;GetWindowThreadProcessId(restarted,&pid);auto process=OpenProcess(SYNCHRONIZE,FALSE,pid);PostMessageW(restarted,WM_CLOSE,0,0);if(process){WaitForSingleObject(process,5000);CloseHandle(process);}}QDir(work.path()).removeRecursively();});
        const auto script=work.filePath("apply-update.ps1");QVERIFY(QFile::copy(tool("apply-update.ps1"),script));
        QProcess apply;apply.start("powershell.exe",{"-NoProfile","-ExecutionPolicy","Bypass","-File",script,"-ParentPid","0","-Source",source,"-Target",target,"-DownloadedArchive",download,"-ArchiveSha256",sha});
        QVERIFY(apply.waitForFinished(30000));QVERIFY2(apply.exitCode()==0,apply.readAllStandardError().constData());QVERIFY(tray.waitForFinished(5000));QCOMPARE(other.state(),QProcess::Running);
        QVERIFY(!QFileInfo::exists(work.path()));QVERIFY(!QFileInfo::exists(download));QCOMPARE(QDir(directory.path()).entryList({"*.previous-*"},QDir::Dirs).size(),0);QVERIFY(QFileInfo::exists(target+"/color/custom.icc"));
        struct Search {QString file;HWND result=nullptr;} search{QDir::toNativeSeparators(target+"/vs-player.exe")};
        const auto find=[&]{EnumWindows([](HWND window,LPARAM data)->BOOL{auto &search=*reinterpret_cast<Search*>(data);DWORD pid=0;GetWindowThreadProcessId(window,&pid);auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(process){wchar_t path[32768];DWORD size=32768;wchar_t type[64]{};GetClassNameW(window,type,64);if(QueryFullProcessImageNameW(process,0,path,&size) && QString::fromWCharArray(path).compare(search.file,Qt::CaseInsensitive)==0 && QString::fromWCharArray(type)=="VSRendererUpdateProbe")search.result=window;CloseHandle(process);}return TRUE;},reinterpret_cast<LPARAM>(&search));restarted=search.result;return restarted!=nullptr && IsWindowVisible(restarted);};
        QTRY_VERIFY_WITH_TIMEOUT(find(),5000);
    }
    void blockedInstallKeepsOldDirectory(){QTemporaryDir dir;const auto target=dir.filePath("portable"),source=dir.filePath("payload");payload(source);write(target+"/vs-player.exe","old");QProcess apply;apply.start("powershell.exe",{"-NoProfile","-ExecutionPolicy","Bypass","-File",tool("apply-update.ps1"),"-ParentPid",QString::number(QCoreApplication::applicationPid()),"-Source",source,"-Target",target,"-WaitSeconds","0","-NoLaunch"});QVERIFY(apply.waitForFinished(10000));QCOMPARE(apply.exitCode(),1);QFile old(target+"/vs-player.exe");QVERIFY(old.open(QIODevice::ReadOnly));QCOMPARE(old.readAll(),QByteArray("old"));QCOMPARE(QDir(dir.path()).entryList({"*.previous-*"},QDir::Dirs).size(),0);}
};
QTEST_MAIN(TestUpdates)
#include "TestUpdates.moc"
