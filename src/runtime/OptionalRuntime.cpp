#include "runtime/PortableLayout.h"
#include "runtime/OptionalRuntime.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QRegularExpression>
#include <QProcess>
#include <QTemporaryDir>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
namespace vsr {
QString optionalRuntimeExecutable(const QString &component, const QString &program, bool extract, QString *error) {
    const QDir app(QCoreApplication::applicationDirPath());
    const auto folder="tools/"+(component=="awj"?QString("awj-s"):component)+"/";
    const auto loose=app.filePath(folder+program);
    if(QFileInfo::exists(loose))return loose;
    const auto packed=app.filePath(folder+component+".7z");
    const auto archive=QFileInfo::exists(packed)?packed:app.filePath(folder+component+".zip");
    QFile input(archive);if(!input.open(QIODevice::ReadOnly))return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);if(!hash.addData(&input))return {};
    const auto parent=vsr::configFile("cache/runtime/")+component;
    const auto cache=parent+"/"+QString::fromLatin1(hash.result().toHex());
    const auto executable=cache+"/"+program;
    if(!extract)return executable;
    const auto fail=[&](const QString &message){if(error)*error=message;return QString();};
    if(!QDir().mkpath(parent))return fail("Cannot create optional runtime cache");
    QLockFile lock(parent+"/extract.lock");if(!lock.tryLock(30000))return fail("Optional runtime extraction is busy");
    const auto prune = [&] {
        static const QRegularExpression hashName("^[a-f0-9]{64}$");
        for(const auto &entry:QDir(parent).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks)){
            if(entry.isJunction() || entry.filePath()==cache || !hashName.match(entry.fileName()).hasMatch())continue;
            QDir old(entry.filePath());
            if(old.exists(".ready") && (!old.exists(program) || old.remove(program)))old.removeRecursively();
        }
    };
    if(QFileInfo::exists(cache+"/.ready") && QFileInfo::exists(executable)){prune();return executable;}
    QTemporaryDir staging(parent+"/extract-XXXXXX");if(!staging.isValid())return fail("Cannot stage optional runtime");
    QProcess process;
#ifdef Q_OS_WIN
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args){args->flags|=CREATE_NO_WINDOW;});
#endif
    process.start(app.filePath("tools/7z/7z.exe"),{"x",archive,"-o"+staging.path(),"-y","-bb0"});
    if(!process.waitForStarted() || !process.waitForFinished(120000)){
        process.kill();process.waitForFinished();return fail("Cannot unpack optional runtime: "+process.errorString());
    }
    if(process.exitCode()!=0 || !QFileInfo::exists(staging.filePath(program)))return fail("Incomplete optional runtime: "+QString::fromUtf8(process.readAllStandardError()));
    QFile ready(staging.filePath(".ready"));if(!ready.open(QIODevice::WriteOnly))return fail(ready.errorString());ready.close();
    if(QFileInfo::exists(cache) && !QDir(cache).removeRecursively())return fail("Cannot replace incomplete optional runtime cache");
    if(!QDir().rename(staging.path(),cache))return fail("Cannot commit optional runtime cache");
    staging.setAutoRemove(false);prune();return executable;
}
}
