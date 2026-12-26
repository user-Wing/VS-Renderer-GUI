#include "player/PlayerWindow.h"
#include "backend/ThreeFpPlayer.h"
#include "backend/LavPlayback.h"
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QJsonArray>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>

namespace vsr {
void PlayerWindow::showPlaybackFailure(const ThreeFpSnapshot &snap, QString error) {
    // A late render failure after WM_CLOSE must not keep the event loop alive.
    if(!isVisible())return;
    playbackFailureShown_=true;
    ready_=playing_=autoPlay_=pending_=seekPending_=false;
    play_->setText("▶");
    if(lav_)lav_->pause();
    profileResize_->stop();
    timelinePreview_->stop();

    const auto mode=[](unsigned value){return value==2?"3FP-HW":value==1?"3FP-SW":"—";};
    const auto requested=settings_->value("decode/mode",2).toUInt();
    const auto actual=snap.selectedVideoStream>=0 && snap.videoWidth ? snap.decodeMode : 0;
    const auto name=networkSource()?tr("网络媒体"):QFileInfo(source_).fileName();
    for(const auto &path:{mediaInput_,source_})if(!path.isEmpty()){
        error.replace(path,name);
        error.replace(QDir::toNativeSeparators(path),name);
    }
    error.replace(QRegularExpression(R"((?i)https?://\S+)"),"[URL]");
    if(error.isEmpty())error=tr("3FP 未返回具体错误。");
    auto title=tr("播放失败");
    if(error.startsWith("[open /"))title=tr("无法打开媒体");
    else if(error.startsWith("[decode /"))title=tr("视频解码失败");
    else if(error.startsWith("[seek /"))title=tr("跳转失败");
    else if(error.startsWith("[render /"))title=tr("画面呈现失败");
    else if(error.startsWith("[audio"))title=tr("音频播放失败");
    setError(title+" · "+error);

    QString codec;
    for(const auto &entry:media_.value("streams").toArray()){
        const auto stream=entry.toObject();
        if(stream.value("index").toInt()==snap.selectedVideoStream)codec=stream.value("codec").toString();
    }
    QString log;
    QTextStream out(&log);
    out<<title<<" · "<<name<<"\n"<<error<<"\n\n"
       <<"VS Player "<<VSR_VERSION<<" · "<<QDateTime::currentDateTime().toString(Qt::ISODate)<<"\n"
       <<tr("解码方式（请求 / 实际）")<<"  "<<mode(requested)<<" / "<<mode(actual)<<"\n"
       <<"3FP "<<(clock_->d3d12Enabled()?"D3D12":"D3D11")<<" · "<<codec<<" "<<snap.videoWidth<<"×"<<snap.videoHeight<<"\n"
       <<tr("播放位置 / 总时长（毫秒）")<<"  "<<snap.position100ns/10000<<" / "<<snap.duration100ns/10000<<"\n";
    if(seekUiTarget_>=0)out<<tr("跳转目标（毫秒）")<<"  "<<seekUiTarget_/10000<<"\n";
    out<<"PTS "<<snap.framePts<<" ("<<snap.frameTimeBaseNumerator<<"/"<<snap.frameTimeBaseDenominator<<")\n"
       <<"decoded="<<snap.decodedVideoFrames<<"  presented="<<snap.presentedVideoFrames<<"  dropped="<<snap.droppedVideoFrames<<"\n"
       <<"decodeErrors="<<snap.decodeErrors<<"  readErrors="<<snap.readErrors<<"  corruptPackets="<<snap.corruptPackets;
    out.flush();

    auto *dialog=new QDialog(this);
    dialog->setObjectName("playerPlaybackError");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("VS Player · "+title);
    auto *layout=new QVBoxLayout(dialog);
    auto *details=new QPlainTextEdit(dialog);
    details->setReadOnly(true);
    details->setPlainText(log);
    layout->addWidget(details);
    if(actual==2 && (error.startsWith("[decode /") || error.startsWith("[seek /") || error.startsWith("[preroll /")))
        layout->addWidget(new QLabel(tr("可点击底栏的 3FP-HW 切换到 3FP-SW 后重试。"),dialog));
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close,dialog);
    auto *save=buttons->addButton(tr("保存日志…"),QDialogButtonBox::ActionRole);
    save->setObjectName("savePlaybackLog");
    connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::reject);
    connect(save,&QPushButton::clicked,dialog,[dialog,log]{
        auto *picker=new QFileDialog(dialog,tr("保存日志…"),{},"Log (*.log)");
        picker->setAttribute(Qt::WA_DeleteOnClose);
        picker->setAcceptMode(QFileDialog::AcceptSave);
        picker->setDefaultSuffix("log");
        picker->selectFile("VS-Player-"+QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")+".log");
        connect(picker,&QFileDialog::fileSelected,dialog,[dialog,log](const QString &path){
            QSaveFile file(path);
            const auto bytes=log.toUtf8();
            if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())
                QMessageBox::warning(dialog,tr("保存日志失败"),file.errorString());
        });
        picker->open();
    });
    layout->addWidget(buttons);
    dialog->resize(610,340);
    dialog->open();
}
}
