#include "player/PlayerFfmpeg.h"
#include "runtime/OptionalRuntime.h"
#include "backend/ThreeFpApi.h"
#include "player/PlayerImageTools.h"
#include "ui/PreviewPane.h"
#include "player/PhotoCraftEditor.h"
#include "image/ImageHdr.h"
#include "player/PlayerPng.h"
#include <QComboBox>
#include <QLineEdit>
#ifndef VSR_LITE_PLAYER
#include "graph/FilterCatalog.h"
#endif
#include <QCheckBox>
#include <QSignalBlocker>
#include <QColorSpace>
#include <QCoreApplication>
#include <QDialog>
#include <QDataStream>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QRegularExpression>
#include <QGroupBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QImageWriter>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QSaveFile>
#include <QScreen>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QUuid>
#include <QToolButton>
#include <windows.h>
#include <algorithm>
#include <cmath>

namespace vsr {
namespace {
class ImageSaveFile final : public QSaveFile {
public:
    using QSaveFile::QSaveFile;
protected:
    qint64 writeData(const char *data,qint64 size) override {
        if(QThread::currentThread()->isInterruptionRequested()){setErrorString(QStringLiteral("Image output cancelled"));return -1;}
        return QSaveFile::writeData(data,size);
    }
};
QIcon toolIcon(int index) {
    QPixmap pixels(48,48);pixels.fill(Qt::transparent);pixels.setDevicePixelRatio(2);
    QPainter p(&pixels);p.setRenderHint(QPainter::Antialiasing);p.setPen(QPen(QColor(index==0?"#777777":"#eeeeee"),1.6,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if(index==0){p.drawRoundedRect(QRectF(3,3,16,17),2,2);p.drawLine(7,16,16,7);p.drawLine(14,7,17,10);p.drawEllipse(QPointF(8,7),1,1);}
    if(index==1 || index==2){p.save();if(index==2){p.translate(24,0);p.scale(-1,1);}p.drawArc(QRectF(5,4,14,14),30*16,290*16);p.drawLine(4,8,4,3);p.drawLine(4,8,9,8);p.restore();}
    if(index==3){p.drawLine(12,3,12,21);p.drawPolygon(QPolygonF{QPointF(3,18),QPointF(9,6),QPointF(9,18)});p.drawPolygon(QPolygonF{QPointF(21,18),QPointF(15,6),QPointF(15,18)});}
    if(index==4){p.drawLine(4,6,20,6);p.drawRoundedRect(QRectF(6,6,12,15),1,1);p.drawLine(9,3,15,3);p.drawLine(10,10,10,17);p.drawLine(14,10,14,17);}
    if(index==5){p.drawRoundedRect(QRectF(2,4,20,14),1,1);p.drawLine(8,21,16,21);p.drawLine(12,18,12,21);p.drawPolyline(QPolygonF{QPointF(4,15),QPointF(9,9),QPointF(13,13),QPointF(17,8),QPointF(20,13)});}
    if(index==6){p.drawRect(QRectF(3,10,11,11));p.drawLine(10,14,21,3);p.drawLine(15,3,21,3);p.drawLine(21,3,21,9);}
    if(index==7){p.drawLine(5,2,5,18);p.drawLine(2,5,18,5);p.drawLine(18,5,18,22);p.drawLine(5,18,22,18);p.drawLine(9,8,9,15);p.drawLine(14,8,14,15);p.drawLine(8,10,15,10);p.drawLine(8,14,15,14);}
    if(index==8){p.drawLine(4,7,19,7);p.drawLine(16,4,19,7);p.drawLine(16,10,19,7);p.drawLine(20,17,5,17);p.drawLine(8,14,5,17);p.drawLine(8,20,5,17);}
    if(index==9){p.drawPolygon(QPolygonF{QPointF(12,2),QPointF(21,7),QPointF(21,17),QPointF(12,22),QPointF(3,17),QPointF(3,7)});p.drawPolyline(QPolygonF{QPointF(3,7),QPointF(12,12),QPointF(21,7)});p.drawLine(12,12,12,22);}
    return QIcon(pixels);
}
QString extension(const QString &format) { return format=="jpgli"?QStringLiteral("jpg"):format; }
bool invalidOpenNgu(const QString &shader, QSize source, QSize target) {
    return QFileInfo(shader).fileName().startsWith("OpenNGU",Qt::CaseInsensitive) &&
        (target.width()<source.width() || target.height()<source.height() || target==source);
}
QRectF transformedBounds(const ImageOutput &output) { return output.transform.mapRect(QRectF(QPointF(),output.image.size())); }
bool nativeDocument(const QString &path) {
    const QStringList formats{"psd","psb","pcraft","dng","cr2","cr3","nef","nrw","arw","pef","orf","rw2","raf"};
    return QFileInfo::exists(path) && formats.contains(QFileInfo(path).suffix().toLower());
}

QString chooseOutput(QWidget *parent,const QString &source,const QString &suffix) {
    QFileDialog dialog(parent,QObject::tr("另存图片"),QFileInfo(source).absoluteDir().filePath(QFileInfo(source).completeBaseName()+"-edited."+suffix),QString("%1 (*.%2)").arg(suffix.toUpper(),suffix));
    dialog.setAcceptMode(QFileDialog::AcceptSave);dialog.setDefaultSuffix(suffix);
    return dialog.exec()==QDialog::Accepted?dialog.selectedFiles().value(0):QString();
}
QDialogButtonBox *saveButtons(QDialog *dialog) {
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel,dialog);
    buttons->button(QDialogButtonBox::Save)->setText(QObject::tr("另存为"));buttons->button(QDialogButtonBox::Cancel)->setText(QObject::tr("取消"));return buttons;
}
}

PlayerImageTools::PlayerImageTools(PreviewPane *pane,QWidget *parent) : QWidget(parent),pane_(pane) {
    setObjectName("playerImageToolbar");setFixedHeight(38);setStyleSheet("#playerImageToolbar{background:#1e1e1e;} QToolButton{background:transparent;border:0;border-radius:4px;} QToolButton:hover{background:#42464d;} QToolButton:disabled{color:#777;}");
    auto *row=new QHBoxLayout(this);row->setContentsMargins(12,3,12,3);row->setSpacing(12);
    connect(PhotoCraftEditor::instance(),&PhotoCraftEditor::errorOccurred,this,&PlayerImageTools::errorOccurred);
    const QStringList names{tr("PhotoCraft 图像编辑器"),tr("左转"),tr("右转"),tr("镜像"),tr("删除到回收站"),tr("设置为桌面背景"),tr("高精度导出和格式转换"),tr("加载cube调色")};
    const QStringList ids{"edit","rotateLeft","rotateRight","mirror","recycle","wallpaper","convert","cube"};
    for(int i=0;i<names.size();++i){auto *button=new QToolButton(this);button->setObjectName("imageTool_"+ids[i]);button->setAccessibleName(names[i]);button->setToolTip(names[i]);button->setIcon(toolIcon(i==6?8:i==7?9:i));button->setIconSize(QSize(24,24));button->setFixedSize(40,40);button->setToolButtonStyle(Qt::ToolButtonIconOnly);button->setEnabled(false);row->addWidget(button);
        button->setFixedSize(32,32);button->setIconSize(QSize(21,21));
        connect(button,&QToolButton::clicked,this,[this,i]{
            if(task_ || (!ready_ && !(i==0 && nativeDocument(source_))))return;
            if(i==0)editImage();
            else if(i<=3){const QTransform change=i==1?QTransform(0,-1,1,0,0,0):i==2?QTransform(0,1,-1,0,0,0):QTransform::fromScale(-1,1);pane_->setImageTransform(pane_->imageTransform()*change);}
            else if(i==4)recycleImage();else if(i==5)wallpaper();else if(i==6)convertImage();else emit cubeRequested();
        });
    }
    row->addStretch();hide();
}
PlayerImageTools::~PlayerImageTools() {if(task_){task_->requestInterruption();task_->wait();}}
void PlayerImageTools::setSource(const QString &path) {++cubeGeneration_;ungraded_={};cubePath_.clear();source_=path;setReady(false);setVisible(!path.isEmpty());}
void PlayerImageTools::setReady(bool ready) {ready_=ready;const bool document=nativeDocument(source_);for(auto *b:findChildren<QToolButton *>())b->setEnabled(!task_ && (ready || (b->objectName()=="imageTool_edit" && document)));}

void PlayerImageTools::applyCube(const QString &path, bool displayP3)
{
    if (task_ || !ready_ || pane_->image().isNull()) return;
    const auto original = ungraded_.isNull() ? pane_->image() : ungraded_;
    const auto transfer = original.colorSpace().transferFunction();
    if (transfer == QColorSpace::TransferFunction::St2084 || transfer == QColorSpace::TransferFunction::Hlg ||
        original.pixelFormat().typeInterpretation() == QPixelFormat::FloatingPoint) {
        emit errorOccurred(tr("此 Cube 流程需要 SDR 图片。"));
        return;
    }
    auto image = std::make_shared<QImage>();
    auto failure = std::make_shared<QString>();
    const auto generation = cubeGeneration_;
    task_ = QThread::create([original, path, displayP3, image, failure] {
        const QColorSpace space(displayP3 ? QColorSpace::DisplayP3 : QColorSpace::SRgb);
        auto rgb = original.convertToFormat(QImage::Format_RGBA64);
        if (!rgb.colorSpace().isValid()) rgb.setColorSpace(QColorSpace::SRgb);
        if (rgb.colorSpace() != space) rgb.convertToColorSpace(space);
        QTemporaryDir temp;
        const auto input = temp.filePath("source.png"), output = temp.filePath("graded.png");
        if (!temp.isValid() || rgb.isNull() || !rgb.save(input, "PNG")) {
            *failure = tr("无法准备 16 位调色图像。");
            return;
        }
        if (!QFile::copy(path, temp.filePath("grade.cube"))) {
            *failure = tr("无法读取本地 Cube 文件。");
            return;
        }
        QProcess ffmpeg;
        ffmpeg.setWorkingDirectory(temp.path());
        ffmpeg.start(playerFfmpeg(),
            {"-v","error","-nostdin","-i",input,"-vf","lut3d=file=grade.cube:interp=trilinear",
             "-frames:v","1","-pix_fmt","rgba64be","-y",output});
        if (ffmpeg.waitForStarted()) {
            while (!ffmpeg.waitForFinished(100)) {
                if (QThread::currentThread()->isInterruptionRequested()) { ffmpeg.kill(); ffmpeg.waitForFinished(); return; }
                if (ffmpeg.state() == QProcess::NotRunning) break;
            }
            if (ffmpeg.exitStatus() == QProcess::NormalExit && ffmpeg.exitCode() == 0) image->load(output, "PNG");
        }
        if (image->isNull()) {
            *failure = tr("FFmpeg 无法应用此 Cube 文件。") + QString::fromUtf8(ffmpeg.readAllStandardError()).trimmed().left(800);
            return;
        }
        image->setColorSpace(space);
        for (const auto &key : original.textKeys()) image->setText(key, original.text(key));
        image->setText("sourceBitDepth", "16");
        image->setText("sourcePixelFormat", "Cube LUT · RGB16");
    });
    connect(task_, &QThread::finished, this, [this, original, path, image, failure, generation] {
        auto *finished = task_; task_ = nullptr; finished->deleteLater(); setReady(ready_);
        if (generation != cubeGeneration_) return;
        if (!failure->isEmpty()) { emit errorOccurred(*failure); return; }
        if (image->isNull()) return;
        const auto transform = pane_->imageTransform();
        ungraded_ = original;
        cubePath_ = path;
        pane_->setImage(*image);
        if (!transform.isIdentity()) pane_->setImageTransform(transform);
        emit statusChanged(tr("已应用 Cube 调色，可通过格式转换另存图片。"));
    });
    setReady(ready_);
    task_->start();
}

void PlayerImageTools::clearCube()
{
    if (task_ || ungraded_.isNull()) return;
    const auto transform = pane_->imageTransform();
    pane_->setImage(ungraded_);
    ungraded_ = {};
    cubePath_.clear();
    if (!transform.isIdentity()) pane_->setImageTransform(transform);
}
void PlayerImageTools::editImage() {
    if(nativeDocument(source_)){PhotoCraftEditor::instance()->open(source_);return;}
    const auto suffix=QFileInfo(source_).suffix().toLower();
    const auto transform=pane_->imageTransform();const auto image=transform.isIdentity()?pane_->image():pane_->image().transformed(transform);
    const bool floating=image.format()==QImage::Format_RGBA32FPx4 || image.format()==QImage::Format_RGBA16FPx4 || image.format()==QImage::Format_RGBX32FPx4 || image.format()==QImage::Format_RGBX16FPx4 || image.format()==QImage::Format_RGBA32FPx4_Premultiplied || image.format()==QImage::Format_RGBA16FPx4_Premultiplied;
    const bool large=image.sizeInBytes()>=256*1024*1024;
    const QStringList nativeFormats{"psd","psb","pcraft","png","jpg","jpeg","tif","tiff","webp","gif","bmp","tga","ico","qoi","exr","hdr","pbm","pgm","ppm","pam","pfm","dng","cr2","cr3","nef","nrw","arw","pef","orf","rw2","raf"};
    if(!large && QFileInfo::exists(source_) && transform.isIdentity() && nativeFormats.contains(suffix) && !(floating && suffix=="png")){
        PhotoCraftEditor::instance()->open(source_);return;
    }
    if(image.isNull()){emit errorOccurred(tr("无法准备编辑图片，图像为空或内存不足。"));return;}
    const auto directory=QStandardPaths::writableLocation(QStandardPaths::CacheLocation)+"/photocraft-imports";
    if(!QDir().mkpath(directory)){emit errorOccurred(tr("无法创建高精度图像交换目录。"));return;}
    const auto path=directory+"/"+QFileInfo(source_).completeBaseName().left(96)+"-VSP-view-copy-"+QUuid::createUuid().toString(QUuid::WithoutBraces)+(large?".vspimage":floating?".tif":".png");
    auto error=std::make_shared<QString>();
    task_=QThread::create([image,path,floating,large,name=QFileInfo(source_).fileName(),error]{
        if(large)*error=writeEditorImport(image,path,name);
        else if(floating){ImageDocument document(image.size(),ImagePrecision::Float32);document.setColorSpace(image.colorSpace());document.addLayer("VSP",image);ImageHdr::exportFloatTiff(&document,path,error.get());}
        else *error=writeScreenshotPng(path,image,{});
    });
    connect(task_,&QThread::finished,this,[this,path,error]{auto *finished=task_;task_=nullptr;finished->deleteLater();setReady(ready_);if(!error->isEmpty()){emit errorOccurred(*error);return;}PhotoCraftEditor::instance()->open(path);emit statusChanged(tr("已打开高精度视图副本，请在 PhotoCraft 中另存为。"));});
    setReady(ready_);emit statusChanged(tr("正在准备高精度图像…"));task_->start();
}
QString PlayerImageTools::writeEditorImport(const QImage &image,const QString &path,const QString &name) {
    if(image.isNull())return QStringLiteral("Empty editor import");
    const bool floating=image.pixelFormat().typeInterpretation()==QPixelFormat::FloatingPoint;
    const int bits=floating?32:image.depth()>32?16:8;
    const auto format=floating?QImage::Format_RGBA32FPx4:bits==16?QImage::Format_RGBA64:QImage::Format_RGBA8888;
    ImageSaveFile pixels(path+".raw");if(!pixels.open(QIODevice::WriteOnly))return pixels.errorString();
    const int rows=std::max(1,32*1024*1024/(image.width()*(bits/8)*4));
    for(int y=0;y<image.height();y+=rows){
        const auto band=image.copy(0,y,image.width(),std::min(rows,image.height()-y)).convertToFormat(format);
        if(band.isNull())return QStringLiteral("Cannot allocate editor import band");
        const qint64 rowBytes=qint64(image.width())*(bits/8)*4;
        for(int row=0;row<band.height();++row)if(pixels.write(reinterpret_cast<const char *>(band.constScanLine(row)),rowBytes)!=rowBytes)return pixels.errorString();
    }
    if(!pixels.commit())return pixels.errorString();
    const auto icc=image.colorSpace().iccProfile();
    if(!icc.isEmpty()){ImageSaveFile profile(path+".icc");if(!profile.open(QIODevice::WriteOnly)||profile.write(icc)!=icc.size()||!profile.commit())return profile.errorString();}
    ImageSaveFile manifest(path);if(!manifest.open(QIODevice::WriteOnly))return manifest.errorString();
    const auto json=QJsonDocument(QJsonObject{{"version",1},{"width",image.width()},{"height",image.height()},{"bits",bits},{"name",name},{"icc",!icc.isEmpty()},{"temporary",true}}).toJson(QJsonDocument::Compact);
    if(manifest.write(json)!=json.size()||!manifest.commit())return manifest.errorString();
    return {};
}
ImageOutput PlayerImageTools::currentOutput() const {ImageOutput output;output.source=source_;output.image=pane_->image();output.transform=pane_->imageTransform();return output;}
QString PlayerImageTools::backendPath() {return optionalRuntimeExecutable("awj","AWJ.com");}
int PlayerImageTools::outputBitDepth(const ImageOutput &o){
    bool ok=false;const int chosen=o.bitDepth.toInt(&ok);if(ok)return chosen;
    return o.format=="png"?16:o.format=="jxl"?12:o.format=="avif"?10:8;
}
QSize PlayerImageTools::scaledSize(const QSize &source,const QString &text){
    auto value=text.trimmed().toLower();value.remove(QChar(0x00d7));value.remove('x');bool percent=value.endsWith('%');if(percent)value.chop(1);value.replace(':','/');const auto parts=value.split('/');bool ok=false;double factor=parts.value(0).toDouble(&ok);if(!ok)return {};
    if(parts.size()==2){bool denominatorOk=false;const double denominator=parts[1].toDouble(&denominatorOk);if(!denominatorOk || denominator<=0)return {};factor/=denominator;}else if(parts.size()>2)return {};
    if(percent)factor/=100.;if(!std::isfinite(factor) || factor<=0 || source.width()*factor>65535 || source.height()*factor>65535)return {};
    return QSize(qMax(1,qRound(source.width()*factor)),qMax(1,qRound(source.height()*factor)));
}
QStringList PlayerImageTools::conversionArguments(const ImageOutput &o,const QString &input,const QString &directory) {
    QStringList args{"-i",input,"-o",directory,"--format",extension(o.format),"--template","result",o.visualQuality?"--visual-quality":"--quality",QString::number(o.quality),"--alpha",o.alpha,"--image-size-limit","none","--keep-metadata","--no-summary","--no-log"};
    args<<"--bit-depth"<<QString::number(outputBitDepth(o));
    if(o.format=="avif")args<<"--avif-encoder"<<"aom"<<"--avif-color-representation"<<"yuv"<<"--chroma"<<o.chroma;
    if(o.format=="jpgli")args<<"--chroma"<<o.chroma;
    if(o.format=="avif" || o.format=="webp" || o.format=="jxl")args<<"--speed"<<QString::number(o.speed);
    return args;
}
QString PlayerImageTools::writeOutput(const ImageOutput &o) {
    if(o.image.isNull())return tr("没有可输出的图片。");
    if(QFileInfo(o.source).absoluteFilePath().compare(QFileInfo(o.destination).absoluteFilePath(),Qt::CaseInsensitive)==0)return tr("请选择另存路径，不能覆盖正在查看的原图。");
    QTemporaryDir temporary;if(!temporary.isValid())return tr("无法创建转换临时目录。");
    const bool edited=!o.transform.isIdentity() || !o.crop.isEmpty() || !o.size.isEmpty();
    QImage image=o.image;
    if(edited || o.format.isEmpty()) {
        if(!o.crop.isEmpty()){
            const auto bounds=transformedBounds(o);
            const QRect source=o.transform.inverted().mapRect(QRectF(o.crop).translated(bounds.topLeft())).toAlignedRect().intersected(image.rect());
            image=image.copy(source);
        }
        if(!o.size.isEmpty() && o.resizeAlgorithm!="anime4k" && !o.resizeAlgorithm.startsWith("glsl:")){
            const bool swap=std::abs(o.transform.m12())>.5;
            const QSize size=swap?QSize(o.size.height(),o.size.width()):o.size;
            if(o.resizeAlgorithm.startsWith("hlsl:")){
                ThreeFpApi api;if(!api.available() || !api.hasImageResampler())return tr("原生 HLSL 图片重新采样接口不可用。");
                const bool floating=image.pixelFormat().typeInterpretation()==QPixelFormat::FloatingPoint;
                image=api.resampleImage(image,size,unsigned(QStringList{"nearest","bilinear","jinc","lanczos3","lanczos4"}.indexOf(o.resizeAlgorithm.mid(5))));
                if(!floating && !image.isNull())image=image.convertToFormat(QImage::Format_RGBA64_Premultiplied);
            }else{
#ifndef VSR_LITE_PLAYER
                image=resample(image,size,o.resizeAlgorithm);
#endif
            }
        }
        image=image.transformed(o.transform);
        if(image.isNull())return tr("图像处理失败，内存不足或尺寸无效。");
    }
    if(!o.size.isEmpty() && (o.resizeAlgorithm=="anime4k" || o.resizeAlgorithm.startsWith("glsl:"))){
#ifndef VSR_LITE_PLAYER
        if(invalidOpenNgu(o.resizeAlgorithm.mid(5),image.size(),o.size))return tr("OpenNGU 仅支持放大，请改用 Jinc 或 Lanczos。");
        if(o.resizeAlgorithm=="anime4k" && (o.size.width()<image.width() || o.size.height()<image.height()))return tr("Anime4K 用于放大，请用 Jinc 或 Lanczos 进行缩小。");
        const auto input=temporary.filePath("anime-input.png"),result=temporary.filePath("anime-output.png"),script=temporary.filePath("resize-anime.py");
        ImageSaveFile staged(input);if(!staged.open(QIODevice::WriteOnly))return staged.errorString();QImageWriter writer(&staged,"png");if(!writer.write(image))return writer.errorString();if(!staged.commit())return staged.errorString();
        QFile resource(":/image-tools/resize-anime.py"),file(script);if(!resource.open(QIODevice::ReadOnly) || !file.open(QIODevice::WriteOnly))return tr("无法准备 Anime4K 脚本。");file.write(resource.readAll());file.close();
        const QDir runtime(QCoreApplication::applicationDirPath());QProcess process;process.setProcessChannelMode(QProcess::MergedChannels);process.start(runtime.filePath("tools/vapoursynth/python.exe"),{script,input,result,runtime.filePath(o.resizeAlgorithm.startsWith("glsl:")?"shaders/"+o.resizeAlgorithm.mid(5):QString("shaders/anime4k-a-fast.glsl")),runtime.filePath("ffmpeg.exe"),QString::number(o.size.width()),QString::number(o.size.height())});
        if(!process.waitForStarted())return process.errorString();QByteArray log;while(!process.waitForFinished(100)){log+=process.readAll();if(log.size()>65536)log=log.right(65536);if(QThread::currentThread()->isInterruptionRequested()){process.kill();process.waitForFinished();return tr("已取消输出。");}}log+=process.readAll();
        if(process.exitCode()!=0 || process.exitStatus()!=QProcess::NormalExit)return tr("Anime4K 调整尺寸失败：%1").arg(QString::fromUtf8(log.right(4096)));
        const auto color=image.colorSpace();image=QImage(result);image.setColorSpace(color);if(image.isNull())return tr("无法读取 GLSL 输出。");
#else
        return tr("GLSL 图片滤镜仅在 Full 可用。");
#endif
    }
    if(QThread::currentThread()->isInterruptionRequested())return tr("已取消输出。");
    ImageSaveFile destination(o.destination);
    if(o.format.isEmpty()){
        if(!destination.open(QIODevice::WriteOnly))return destination.errorString();QImageWriter writer(&destination,o.destination.endsWith(".bmp",Qt::CaseInsensitive)?"bmp":"png");
        if(!writer.write(image))return writer.errorString();return destination.commit()?QString():destination.errorString();
    }
#ifdef VSR_LITE_PLAYER
    const auto resultPath=temporary.filePath("result."+extension(o.format));
    // Lite exports SDR: convert tagged samples before discarding the QImage container.
    if(image.colorSpace().isValid())image=image.convertedToColorSpace(QColorSpace::SRgb);
    if(image.isNull())return tr("无法转换图片颜色空间。");
    const auto exe=playerFfmpeg();
    if(exe.isEmpty())return tr("未找到 ffmpeg.exe，请放在播放器同目录或加入 PATH。");
    const auto floatImage=image.convertToFormat(QImage::Format_RGBA32FPx4);
    if(floatImage.isNull())return tr("无法准备图片像素。");
    QString scale;
    if(!o.size.isEmpty() && !o.resizeAlgorithm.startsWith("hlsl:")){
        const auto flags=o.resizeAlgorithm=="nearest"?QString("neighbor"):o.resizeAlgorithm=="bilinear"?QString("bilinear"):QString("lanczos");
        scale=QString("scale=%1:%2:flags=%3:param0=%4").arg(o.size.width()).arg(o.size.height()).arg(flags).arg(o.resizeAlgorithm=="lanczos4"?4:3);
    }
    const auto run=[&](QStringList options, double *score=nullptr)->QString {
        QProcess ff;
        QStringList args{"-v","error","-f","rawvideo","-pixel_format","gbrapf32le","-video_size",QString("%1x%2").arg(image.width()).arg(image.height()),"-i","pipe:0"};
        ff.start(exe,args+options);
        if(!ff.waitForStarted())return ff.errorString();
        QByteArray row(image.width()*4,Qt::Uninitialized);
        for(int component:{1,2,0,3})for(int y=0;y<image.height() && ff.state()!=QProcess::NotRunning;++y){
            auto *line=reinterpret_cast<float*>(row.data());
            const auto *pixels=reinterpret_cast<const float*>(floatImage.constScanLine(y));
            for(int x=0;x<image.width();++x)line[x]=pixels[x*4+component];
            ff.write(row);
            while(ff.bytesToWrite()>4*1024*1024){
                if(QThread::currentThread()->isInterruptionRequested()){ff.kill();ff.waitForFinished();return tr("已取消输出。");}
                if(!ff.waitForBytesWritten(1000) && ff.state()==QProcess::NotRunning)break;
            }
        }
        ff.closeWriteChannel();while(ff.state()!=QProcess::NotRunning && !ff.waitForFinished(100)){if(QThread::currentThread()->isInterruptionRequested()){ff.kill();ff.waitForFinished();return tr("已取消输出。");}}
        if(ff.exitStatus()!=QProcess::NormalExit || ff.exitCode()!=0){
            if(quint32(ff.exitCode())==0xc0000135u)
                return tr("FFmpeg 缺少依赖库，请将完整的 FFmpeg shared 组件放在播放器旁或加入 PATH。");
            const auto detail=QString::fromUtf8(ff.readAllStandardError()).trimmed();
            return tr("FFmpeg 图片转换失败（%1）%2").arg(ff.exitCode()).arg(detail);
        }
        if(score){
            const auto match=QRegularExpression("All:([0-9.]+)").match(QString::fromUtf8(ff.readAllStandardOutput()));
            if(!match.hasMatch())return tr("无法测量 SSIM，请使用固定质量。");
            *score=match.captured(1).toDouble()*100;
        }
        return {};
    };
    const auto encode=[&](int quality){
        QStringList args{"-frames:v","1"};
        if(o.format=="avif")args<<"-c:v"<<"libaom-av1"<<"-still-picture"<<"1"<<"-crf"<<QString::number((100-quality)*63/100)<<"-cpu-used"<<QString::number(std::clamp(o.speed,0,8))<<"-pix_fmt"<<(QString("yuv%1p").arg(o.chroma=="auto"?"420":o.chroma)+(outputBitDepth(o)>8?QString::number(outputBitDepth(o))+"le":QString()));
        else if(o.format=="webp")args<<"-c:v"<<"libwebp"<<"-quality"<<QString::number(quality);
        else if(o.format=="jxl")args<<"-c:v"<<"libjxl"<<"-distance"<<QString::number((100-quality)/10.)<<"-pix_fmt"<<"rgba64le"<<"-bits_per_raw_sample"<<QString::number(outputBitDepth(o));
        else if(o.format=="jpgli")args<<"-c:v"<<"mjpeg"<<"-q:v"<<QString::number(std::clamp(2+(100-quality)*29/100,2,31));
        else args<<"-pix_fmt"<<(outputBitDepth(o)>8?"rgba64be":"rgba");
        if(!scale.isEmpty())args<<"-vf"<<scale;
        args<<"-color_primaries"<<"bt709"<<"-color_trc"<<"iec61966-2-1"<<"-y"<<resultPath;
        return run(args);
    };
    int chosen=o.quality;
    if(o.visualQuality && o.format!="png"){
        const auto size=o.size.isEmpty()?image.size():o.size;
        if(size.width()<8 || size.height()<8)return tr("SSIM 至少需要 8 × 8 像素，请使用固定质量。");
        const auto filter="[0:v]"+(scale.isEmpty()?QString():scale+",")+"format=gbrp[ref];[1:v]format=gbrp[out];[ref][out]ssim=stats_file=-";
        int low=1,high=100;
        while(low<high){
            const int mid=(low+high)/2;
            if(auto error=encode(mid);!error.isEmpty())return error;
            double score=0;
            if(auto error=run({"-i",resultPath,"-filter_complex",filter,"-frames:v","1","-f","null","-"},&score);!error.isEmpty())return error;
            if(score>=o.quality)high=mid;else low=mid+1;
        }
        chosen=low;
    }
    if(auto error=encode(chosen);!error.isEmpty())return error;
    QFile liteResult(resultPath);if(!liteResult.open(QIODevice::ReadOnly) || !destination.open(QIODevice::WriteOnly))return tr("无法读取或保存 FFmpeg 图片输出。");while(!liteResult.atEnd()){const auto bytes=liteResult.read(4*1024*1024);if(bytes.isEmpty() || destination.write(bytes)!=bytes.size())return tr("图片输出写入失败。");}return destination.commit()?QString():destination.errorString();
#endif
    QString input=o.source;
    QProcess process;process.setWorkingDirectory(temporary.path());process.setProcessChannelMode(QProcess::MergedChannels);
    auto arguments=conversionArguments(o,input,temporary.path());
    QImage raw;
    const bool hdr=image.pixelFormat().typeInterpretation()==QPixelFormat::FloatingPoint || image.colorSpace().transferFunction()==QColorSpace::TransferFunction::St2084 || image.colorSpace().transferFunction()==QColorSpace::TransferFunction::Hlg;
    if(!hdr){
        if(image.colorSpace().isValid() && image.colorSpace()!=QColorSpace(QColorSpace::SRgb))image=image.convertedToColorSpace(QColorSpace::SRgb);
        input=temporary.filePath("input.awsraw");QFile pixels(input);if(!pixels.open(QIODevice::WriteOnly))return pixels.errorString();
        const auto rgba=image.convertToFormat(QImage::Format_RGBA64);QDataStream header(&pixels);header.setByteOrder(QDataStream::LittleEndian);header.writeRawData("AWSRAW1\0",8);header<<quint32(rgba.width())<<quint32(rgba.height())<<quint32(1)<<quint32(1)<<quint32(16)<<quint32(rgba.width()*8)<<quint64(rgba.width())*rgba.height()*8;
        for(int y=0;y<rgba.height();++y)if(pixels.write(reinterpret_cast<const char*>(rgba.constScanLine(y)),rgba.width()*8)!=rgba.width()*8)return pixels.errorString();pixels.close();arguments=conversionArguments(o,input,temporary.path());

    }
    if(hdr){
        auto tagged=image;if(!tagged.colorSpace().isValid())tagged.setColorSpace(QColorSpace::SRgb);
        raw=tagged.convertedToColorSpace(QColorSpace::SRgbLinear,QImage::Format_RGBA16FPx4);
        if(raw.isNull())return tr("无法准备 RAW 中间图像。");
        arguments.removeFirst();arguments.removeFirst();arguments<<"--stdin-wgc-rgba16f"<<QString("%1x%2").arg(raw.width()).arg(raw.height());
    }
    process.start(backendPath(),arguments);if(!process.waitForStarted())return tr("无法启动 AWJimage：%1").arg(process.errorString());
    if(!raw.isNull()){
        for(int y=0;y<raw.height();++y){
            if(process.write(reinterpret_cast<const char*>(raw.constScanLine(y)),qint64(raw.width())*8)<0){process.kill();process.waitForFinished();return tr("RAW 中间图像写入失败。");}
            while(process.bytesToWrite()>4*1024*1024){if(QThread::currentThread()->isInterruptionRequested()){process.kill();process.waitForFinished();return tr("已取消输出。");}if(!process.waitForBytesWritten(1000) && process.state()==QProcess::NotRunning)return tr("AWJimage 提前退出：%1").arg(QString::fromUtf8(process.readAll()));}
        }
        process.closeWriteChannel();
    }
    QByteArray log;
    while(!process.waitForFinished(100)){
        log+=process.readAll();if(log.size()>65536)log=log.right(65536);
        if(QThread::currentThread()->isInterruptionRequested()){process.kill();process.waitForFinished();return tr("已取消输出。");}
    }
    log+=process.readAll();
    if(process.exitStatus()!=QProcess::NormalExit || process.exitCode()!=0)return tr("AWJimage 转换失败：%1").arg(QString::fromUtf8(log.right(4096)));
    QFile result(temporary.filePath("result."+extension(o.format)));if(!result.open(QIODevice::ReadOnly))return tr("AWJimage 未生成输出文件：%1").arg(result.errorString());
    if(!destination.open(QIODevice::WriteOnly))return destination.errorString();
    while(!result.atEnd()){const auto bytes=result.read(4*1024*1024);if(bytes.isEmpty())return result.errorString();if(destination.write(bytes)!=bytes.size())return tr("无法写入输出：%1").arg(destination.errorString());}
    return destination.commit()?QString():destination.errorString();
}
void PlayerImageTools::startOutput(const ImageOutput &output,bool desktop) {
    if(task_){emit errorOccurred(tr("图片输出正在进行，请等待完成。"));return;}
    emit statusChanged(desktop?tr("正在准备桌面背景…"):tr("正在输出图片…"));
    task_=QThread::create([this,output,desktop]{const auto error=writeOutput(output);QMetaObject::invokeMethod(this,[this,output,desktop,error]{
        if(!error.isEmpty())emit errorOccurred(error);
        else if(desktop){if(SystemParametersInfoW(SPI_SETDESKWALLPAPER,0,const_cast<wchar_t *>(reinterpret_cast<const wchar_t *>(output.destination.utf16())),SPIF_UPDATEINIFILE|SPIF_SENDCHANGE))emit statusChanged(tr("已设置为桌面背景"));else emit errorOccurred(tr("设置桌面背景失败(Windows 错误 %1)").arg(GetLastError()));}
        else emit statusChanged(tr("已保存：%1").arg(output.destination));
    },Qt::QueuedConnection);});
    task_->setParent(this);connect(task_,&QThread::finished,this,[this]{auto *finished=task_;task_=nullptr;finished->deleteLater();setReady(ready_);});setReady(ready_);task_->start();
}
void PlayerImageTools::convertImage() {
    auto output=currentOutput();auto *dialog=new QDialog(window());dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowTitle(tr("缩放、压缩和转换格式"));
    auto *body=new QVBoxLayout(dialog);
    body->setContentsMargins(20,18,20,16);body->setSpacing(14);
    auto *summary=new QLabel(dialog);body->addWidget(summary);
    auto *columns=new QHBoxLayout;columns->setSpacing(14);body->addLayout(columns);
    auto *encoding=new QGroupBox(tr("编码设置"),dialog);
    auto *geometry=new QGroupBox(tr("输出尺寸"),dialog);
    columns->addWidget(encoding,1);columns->addWidget(geometry,1);
    auto *form=new QFormLayout(encoding), *sizing=new QFormLayout(geometry);
    for(auto *section:{form,sizing}){
        section->setContentsMargins(16,24,16,16);
        section->setVerticalSpacing(10);section->setHorizontalSpacing(12);
        section->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        section->setLabelAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    }
    dialog->setStyleSheet("QGroupBox{border:1px solid rgba(128,128,128,110);border-radius:8px;margin-top:10px;font-weight:600;}"
                          "QGroupBox::title{subcontrol-origin:margin;left:12px;padding:0 4px;}"
                          "QLabel,QCheckBox{background:transparent;}"
                          "QLabel#imageConvertWarning{border-left:3px solid #e3a637;background:rgba(227,166,55,26);padding:6px;}");
    auto *format=new QComboBox(dialog);format->setObjectName("imageConvertFormat");for(const auto &id:QStringList{"avif","webp","jxl","jpgli","png"})format->addItem(id=="jpgli"?QStringLiteral("JPEG (JPEGli)"):id.toUpper(),id);
#ifdef VSR_LITE_PLAYER
    format->setItemText(format->findData("jpgli"),tr("JPEG (FFmpeg)"));
#endif
    auto *mode=new QComboBox(dialog);mode->addItems({tr("固定编码质量"),tr("目标视觉质量(自动搜索)")});mode->setObjectName("imageConvertMode");
    auto *quality=new QSpinBox(dialog);quality->setRange(1,100);quality->setValue(70);quality->setObjectName("imageConvertQuality");
    auto *speed=new QSpinBox(dialog);speed->setRange(0,10);speed->setValue(5);speed->setToolTip(tr("数值越大，编码越快。"));speed->setObjectName("imageConvertSpeed");
    auto *chroma=new QComboBox(dialog);chroma->setObjectName("imageConvertChroma");for(const auto &sampling:QStringList{"420","422","444"})chroma->addItem("yuv"+sampling+"p",sampling);chroma->addItem(tr("自动"),"auto");chroma->setToolTip(tr("AVIF 使用 YUV；4:2:0 为兼容优先，auto 跟随源采样。"));
    auto *depth=new QComboBox(dialog);depth->setObjectName("imageConvertDepth");depth->addItem(tr("自动(8→10，最高12bit)"),"auto");for(const auto &bits:QStringList{"8","10","12"})depth->addItem(bits,bits);auto *alpha=new QComboBox(dialog);alpha->addItem(tr("自动保留透明"),"auto");alpha->addItem(tr("强制保留"),"force");alpha->addItem(tr("移除透明"),"off");
    form->addRow(tr("输出格式"),format);form->addRow(tr("压缩模式"),mode);form->addRow(tr("质量 1–100"),quality);form->addRow(tr("编码速度"),speed);form->addRow(tr("色度采样"),chroma);form->addRow(tr("位深"),depth);form->addRow(tr("Alpha"),alpha);
    auto *resize=new QCheckBox(tr("调整尺寸"),dialog);resize->setObjectName("imageConvertResize");sizing->addRow(resize);
    const auto original=transformedBounds(output).size().toSize();
    auto *width=new QSpinBox(dialog),*height=new QSpinBox(dialog);width->setRange(1,65535);height->setRange(1,65535);width->setValue(original.width());height->setValue(original.height());width->setObjectName("imageConvertWidth");height->setObjectName("imageConvertHeight");
    auto *aspect=new QCheckBox(tr("锁定宽高比"),dialog);aspect->setChecked(true);
    auto *algorithm=new QComboBox(dialog);algorithm->setObjectName("imageConvertResample");for(const auto &name:QStringList{"jinc","lanczos3","lanczos4","bilinear","nearest"}){
#ifndef VSR_LITE_PLAYER
        algorithm->addItem(name,name);
#else
        if(name!="jinc")algorithm->addItem("FFmpeg · "+name,name);
#endif
    }
    ThreeFpApi imageApi;if(imageApi.available() && imageApi.hasImageResampler()){for(const auto &name:QStringList{"jinc","lanczos3","lanczos4","bilinear","nearest"})algorithm->addItem("HLSL · "+name,"hlsl:"+name);
#ifdef VSR_LITE_PLAYER
        algorithm->setCurrentIndex(algorithm->findData("hlsl:jinc"));
#endif
    }
#ifndef VSR_LITE_PLAYER
    auto *shader=new QComboBox(dialog);shader->setObjectName("imageConvertShader");shader->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);shader->setMinimumContentsLength(20);
    if(const auto *definition=FilterCatalog::find("anime4k"))for(const auto &parameter:definition->parameters)if(parameter.id=="mode")for(const auto &file:parameter.choices)if(file!="自定义 GLSL"){
        const auto name=QFileInfo(file).completeBaseName();
        shader->addItem(name=="OpenNGU-AA-Medium-BestMatch-2x-SDR" ? QStringLiteral("OpenNGU AA · 2× SDR") : name,file);
        shader->setItemData(shader->count()-1,file,Qt::ToolTipRole);
    }
    algorithm->addItem(tr("内置 GLSL 滤镜"),"glsl");
#endif
    auto *sizeMode=new QComboBox(dialog);sizeMode->setObjectName("imageConvertSizeMode");sizeMode->addItems({tr("分辨率"),tr("缩放比例")});auto *ratio=new QLineEdit("100%",dialog);ratio->setToolTip(tr("2x 为每边放大两倍；50% 或 1:2 为每边缩小到一半。"));ratio->setObjectName("imageConvertRatio");ratio->setPlaceholderText("2x / 50% / 1:2");sizing->addRow(tr("输入方式"),sizeMode);sizing->addRow(tr("缩放比例"),ratio);
    width->setSuffix(" px");height->setSuffix(" px");
    sizing->addRow(tr("宽度"),width);sizing->addRow(tr("高度"),height);sizing->addRow(aspect);
    sizing->addRow(tr("重采样"),algorithm);
#ifndef VSR_LITE_PLAYER
    sizing->addRow(tr("GLSL 滤镜"),shader);
#endif
    auto *warning=new QLabel(dialog);warning->setWordWrap(true);
    warning->setObjectName("imageConvertWarning");sizing->addRow(warning);
    auto *buttons=saveButtons(dialog);
    auto *save=buttons->button(QDialogButtonBox::Save);save->setObjectName("imageSave");
    save->setStyleSheet("QPushButton{background:#1766ad;color:white;border:0;border-radius:5px;padding:6px 22px;}"
                        "QPushButton:hover{background:#237bc5;}QPushButton:pressed{background:#114c81;}"
                        "QPushButton:disabled{background:rgba(128,128,128,40);color:#888;}");
    buttons->button(QDialogButtonBox::Cancel)->setMinimumWidth(80);
    const auto refresh=[=]{
        const bool enabled=resize->isChecked(),relative=sizeMode->currentIndex()==1;
        sizeMode->setEnabled(enabled);algorithm->setEnabled(enabled);
        sizing->setRowVisible(ratio,relative);ratio->setEnabled(enabled);
        for(QWidget *w:QList<QWidget*>{width,height,aspect}){
            sizing->setRowVisible(w,!relative);w->setEnabled(enabled);
        }
        const auto target=!enabled?original:relative?scaledSize(original,ratio->text()):QSize(width->value(),height->value());
        QString problem;
        if(target.isEmpty())problem=tr("请输入有效比例，例如 2x、50% 或 1:2。");
#ifndef VSR_LITE_PLAYER
        const bool useShader=enabled && algorithm->currentData()=="glsl";
        sizing->setRowVisible(shader,useShader);shader->setToolTip(shader->currentData().toString());
        if(useShader && problem.isEmpty() && invalidOpenNgu(shader->currentData().toString(),original,target))
            problem=tr("OpenNGU 仅支持放大。缩小时请选择 Jinc 或 Lanczos。");
#endif
        warning->setText(problem);warning->setVisible(!problem.isEmpty());save->setEnabled(problem.isEmpty());
        summary->setText(tr("原图 %1 × %2    →    %3   %4").arg(original.width()).arg(original.height())
            .arg(format->currentText(),target.isEmpty()?QStringLiteral("—"):QString("%1 × %2 px").arg(target.width()).arg(target.height())));
    };
    connect(resize,&QCheckBox::toggled,dialog,refresh);
    connect(sizeMode,&QComboBox::currentIndexChanged,dialog,refresh);
    connect(algorithm,&QComboBox::currentIndexChanged,dialog,refresh);
    connect(format,&QComboBox::currentIndexChanged,dialog,refresh);
    connect(ratio,&QLineEdit::textChanged,dialog,refresh);
#ifndef VSR_LITE_PLAYER
    connect(shader,&QComboBox::currentIndexChanged,dialog,refresh);
#endif
    connect(width,&QSpinBox::valueChanged,dialog,[=](int value){if(aspect->isChecked()){const QSignalBlocker block(height);height->setValue(qMax(1,qRound(value*double(original.height())/qMax(1,original.width()))));}});
    connect(height,&QSpinBox::valueChanged,dialog,[=](int value){if(aspect->isChecked()){const QSignalBlocker block(width);width->setValue(qMax(1,qRound(value*double(original.width())/qMax(1,original.height()))));}});
    connect(width,&QSpinBox::valueChanged,dialog,refresh);
    connect(height,&QSpinBox::valueChanged,dialog,refresh);
    auto *note=new QLabel(dialog);note->setWordWrap(true);body->addWidget(note);
#ifdef VSR_LITE_PLAYER
    mode->setItemText(1,tr("自动搜索（SSIM）"));
#endif
    auto update=[=,beforePng=70]() mutable {
        const auto id=format->currentData().toString();
        const bool png=id=="png",avif=id=="avif",jpeg=id=="jpgli";
        const QSignalBlocker blocker(depth);depth->clear();
        const QStringList supported=png?QStringList{"8","16"}:id=="jxl"?QStringList{"8","10","12","16"}:avif?QStringList{"8","10","12"}:QStringList{"8"};
        for(const auto &bits:supported)depth->addItem(bits,bits);
        ImageOutput defaults;defaults.format=id;depth->setCurrentIndex(depth->findData(QString::number(outputBitDepth(defaults))));
        depth->setEnabled(supported.size()>1);
        bool hasSpeed=avif || id=="webp" || id=="jxl",hasChroma=avif || jpeg,hasAlpha=!jpeg;
#ifdef VSR_LITE_PLAYER
        hasSpeed=avif;speed->setMaximum(8);hasChroma=avif;hasAlpha=false;
#endif
        form->setRowVisible(speed,hasSpeed);form->setRowVisible(chroma,hasChroma);form->setRowVisible(alpha,hasAlpha);
        if(png){mode->setCurrentIndex(0);beforePng=quality->value();quality->setValue(100);}
        else if(!mode->isEnabled())quality->setValue(beforePng);
        mode->setEnabled(!png);
#ifdef VSR_LITE_PLAYER
        quality->setEnabled(!png);
        note->setText(png?tr("FFmpeg 无损输出 PNG。"):tr("FFmpeg 自动搜索会反复编码，按 SSIM × 100 评估质量。达不到目标时使用最高质量。"));
#else
        note->setText(png?tr("PNG 质量设为 100 时无损。"):tr("固定质量只编码一次。自动搜索会反复编码，直到接近目标视觉质量。"));
#endif
    };
    connect(format,&QComboBox::currentIndexChanged,dialog,update);update();refresh();
    body->addWidget(buttons);connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::reject);
    dialog->resize(780,qMax(510,dialog->sizeHint().height()));
    connect(buttons,&QDialogButtonBox::accepted,this,[=,this]() mutable {if(resize->isChecked() && sizeMode->currentIndex()==1 && scaledSize(original,ratio->text()).isEmpty()){QMessageBox::warning(dialog,tr("缩放比例无效"),tr("请输入 2x、50% 或 1:2 这样的正比例。"));return;}if(resize->isChecked()){output.size=sizeMode->currentIndex()==1?scaledSize(original,ratio->text()):QSize(width->value(),height->value());output.resizeAlgorithm=algorithm->currentData().toString();
#ifndef VSR_LITE_PLAYER
        if(output.resizeAlgorithm=="glsl")output.resizeAlgorithm="glsl:"+shader->currentData().toString();
#endif
    }output.format=format->currentData().toString();output.destination=chooseOutput(dialog,output.source,extension(output.format));if(output.destination.isEmpty())return;output.quality=quality->value();output.speed=speed->value();output.visualQuality=mode->currentIndex()==1;output.chroma=chroma->currentData().toString();output.bitDepth=depth->currentData().toString();output.alpha=output.format=="jpgli"?QStringLiteral("off"):alpha->currentData().toString();startOutput(output);dialog->accept();});dialog->show();
}
void PlayerImageTools::recycleImage() {
    const auto path=source_;if(QMessageBox::question(this,tr("删除到回收站"),tr("将 %1 移入回收站？").arg(QFileInfo(path).fileName()))!=QMessageBox::Yes)return;
    if(!QFile::moveToTrash(path)){emit errorOccurred(tr("无法移入回收站：%1").arg(path));return;}emit imageRemoved(path);
}
void PlayerImageTools::wallpaper() {
    auto output=currentOutput();const auto directory=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)+"/wallpaper";
    if(!QDir().mkpath(directory)){emit errorOccurred(tr("无法创建桌面背景目录。"));return;}
    output.destination=directory+"/VSPlayer-wallpaper.bmp";
    const auto screen=window()->screen();output.size=transformedBounds(output).size().toSize().scaled(screen?screen->size()*screen->devicePixelRatio():QSize(3840,2160),Qt::KeepAspectRatio);startOutput(output,true);
}
}
