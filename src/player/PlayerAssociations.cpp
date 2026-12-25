#include "runtime/RegistryCleanup.h"
#include "player/PlayerAssociations.h"
#include <QDir>
#include <QSettings>
#include <windows.h>
#include <shlobj.h>
namespace vsr {
QStringList playerVideoExtensions(){return {"mkv","mp4","mov","avi","webm","ts","m2ts","wmv","flv","mpg","mpeg","m4v","vob","ogv"};}
QStringList playerAudioExtensions(){return {"mp3","flac","wav","m4a","ogg","opus","aac","wma","aiff","ape","ac3","dts","eac3","mka","aif","alac","weba"};}
QStringList playerImageExtensions(){return playerRawExtensions()+QStringList{"jpg","jpeg","jpe","jfif","png","webp","avif","bmp","gif","tif","tiff","heic","heif","jxl","qoi","jp2","j2k","j2c","jpf","jpm","jls","exr","tga","pcx","psd","psb","dds","hdr","wbmp","pbm","pgm","ppm","pnm"};}
bool registerPlayerAssociations(const QStringList &extensions,const QString &executable,const QString &root) {
    const auto all=playerVideoExtensions()+playerAudioExtensions()+playerImageExtensions();for(const auto &extension:extensions)if(!all.contains(extension))return false;
    QSettings classes(root+"\\Classes",QSettings::NativeFormat),software(root,QSettings::NativeFormat);
    const QStringList ids{"VSPlayer.Media","VSPlayer.Video","VSPlayer.Image","VSPlayer.Audio"};
    for(const auto &extension:all){
        const auto prefix='.'+extension;
        const auto key=prefix+"/OpenWithProgids";
        bool removed=false;
        for(const auto &id:ids)if(classes.contains(key+'/'+id)){
            classes.remove(key+'/'+id);
            removed=true;
        }
        if(removed && !extensions.contains(extension)){
            removeEmptyKey(classes,key);
            removeEmptyKey(classes,prefix);
        }
    }
    if(extensions.isEmpty()){
        for(const auto &id:ids)classes.remove(id);
        classes.remove("Applications/vs-player.exe");
        software.remove("VSPlayer/Capabilities");
        removeEmptyKey(software,"VSPlayer");
        if(software.value("RegisteredApplications/VS Player")=="Software\\VSPlayer\\Capabilities")
            software.remove("RegisteredApplications/VS Player");
    }else{
        software.beginGroup("VSPlayer/Capabilities");
        const auto command='"'+QDir::toNativeSeparators(executable)+"\" \"%1\"";
        const auto iconPath=QDir::toNativeSeparators(executable);
        classes.setValue("VSPlayer.Media/.","VS Player media");classes.setValue("VSPlayer.Media/shell/open/command/.",command);
        classes.setValue("VSPlayer.Media/DefaultIcon/.",iconPath+",-102");
        classes.setValue("VSPlayer.Media/TypeOverlay",iconPath+",-102");
        for(const auto &type:QStringList{"Video","Image","Audio"}) {
            const auto progid="VSPlayer."+type;
            const int resource=type=="Video"?102:type=="Image"?103:101;
            classes.setValue(progid+"/.","VS Player "+type.toLower());
            classes.setValue(progid+"/shell/open/command/.",command);
            classes.setValue(progid+"/DefaultIcon/.",iconPath+QString(",-%1").arg(resource));
            if(type!="Audio")classes.setValue(progid+"/TypeOverlay",iconPath+QString(",-%1").arg(resource));
        }
        classes.setValue("Applications/vs-player.exe/DefaultIcon/.",iconPath+",-101");
        classes.setValue("Applications/vs-player.exe/shell/open/command/.",command);
        software.setValue("ApplicationName","VS Player");software.setValue("ApplicationDescription","VS Player video, audio and image playback");
        software.setValue("ApplicationIcon",iconPath+",-101");
        software.remove("FileAssociations");classes.remove("Applications/vs-player.exe/SupportedTypes");
        for(const auto &extension:all){
            const auto progid=playerImageExtensions().contains(extension)?"VSPlayer.Image":playerVideoExtensions().contains(extension)?"VSPlayer.Video":"VSPlayer.Audio";
            const auto key='.'+extension+"/OpenWithProgids/";
            if(extensions.contains(extension)){classes.setValue(key+progid,QString());software.setValue("FileAssociations/."+extension,progid);classes.setValue("Applications/vs-player.exe/SupportedTypes/."+extension,QString());}
        }
        software.endGroup();
        software.setValue("RegisteredApplications/VS Player","Software\\VSPlayer\\Capabilities");
    }
    classes.sync();software.sync();
    if(root=="HKEY_CURRENT_USER\\Software")SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
    return classes.status()==QSettings::NoError && software.status()==QSettings::NoError;
}
}
