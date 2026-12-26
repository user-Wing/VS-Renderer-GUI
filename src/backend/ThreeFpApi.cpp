#include <QColorSpace>
#include "backend/ThreeFpApi.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <vector>
#include <algorithm>

namespace vsr {

ThreeFpApi::ThreeFpApi()
{
    QString path = qEnvironmentVariable("VSR_3FP_DLL");
    if (path.isEmpty())
        path = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("FFF.Native.dll"));

    library_.setFileName(path);
    library_.setLoadHints(QLibrary::ResolveAllSymbolsHint | QLibrary::PreventUnloadHint);
}

void ThreeFpApi::initialize()
{
    if (initialized_) return;
    initialized_ = true;
    if (!library_.load()) {
        error_ = QStringLiteral("无法加载 3FP：%1").arg(library_.errorString());
        return;
    }

    bool ok = true;
    ok &= resolve(getApiVersion_, "FFF3FP_GetApiVersion");
    ok &= resolve(create_, "FFF3FP_Create");
    ok &= resolve(open_, "FFF3FP_Open");
    ok &= resolve(play_, "FFF3FP_Play");
    ok &= resolve(pause_, "FFF3FP_Pause");
    ok &= resolve(stop_, "FFF3FP_Stop");
    ok &= resolve(seek_, "FFF3FP_Seek");
    keyframeStepsPending_ = reinterpret_cast<PendingStepsFn>(library_.resolve("VSR3FP_KeyframeStepsPending"));
    completedSeekTimeline_ = reinterpret_cast<SeekTimelineFn>(library_.resolve("VSR3FP_CompletedSeekTimeline"));
    ok &= resolve(seekFrame_, "FFF3FP_SeekFrame");
    ok &= resolve(stepFrame_, "FFF3FP_StepFrame");
    ok &= resolve(setVolume_, "FFF3FP_SetVolume");
    ok &= resolve(setPresentConfig_, "FFF3FP_SetPresentConfig");
    setPacingConfig_ = reinterpret_cast<ToggleFn>(library_.resolve("FFF3FP_SetPacingConfig"));
    ok &= resolve(setViewTransform_, "FFF3FP_SetViewTransform");
    ok &= resolve(setScalingAlgorithms_, "FFF3FP_SetScalingAlgorithms");
    ok &= resolve(snapshot_, "FFF3FP_GetSnapshot");
    ok &= resolve(readPixel_, "FFF3FP_ReadVideoPixel");
    ok &= resolve(submitExternalVideoFrame_, "FFF3FP_SubmitExternalVideoFrame");
    ok &= resolve(redraw_, "FFF3FP_Redraw");
    ok &= resolve(destroy_, "FFF3FP_Destroy");
    selectAudio_ = reinterpret_cast<StepFn>(library_.resolve("FFF3FP_SelectAudioStream"));
    selectVideo_ = reinterpret_cast<StepFn>(library_.resolve("FFF3FP_SelectVideoStream"));
    setClockOnly_ = reinterpret_cast<StepFn>(library_.resolve("FFF3FP_SetClockOnly"));
    setRenderBackend_ = reinterpret_cast<StepFn>(library_.resolve("FFF3FP_SetVideoRenderBackend"));
    setSoftwarePreScale_ = reinterpret_cast<StepFn>(library_.resolve("FFF3FP_SetSoftwarePreScale"));
    loadExternalAudio_ = reinterpret_cast<ExternalAudioFn>(library_.resolve("FFF3FP_LoadExternalAudio"));
    clearExternalAudio_ = reinterpret_cast<HandleFn>(library_.resolve("FFF3FP_ClearExternalAudio"));
    setAudioEffects_ = reinterpret_cast<EffectsFn>(library_.resolve("FFF3FP_SetAudioEffects"));
    inputLevels_ = reinterpret_cast<LevelsFn>(library_.resolve("FFF3FP_GetAudioInputPeakLevels"));
    outputLevels_ = reinterpret_cast<LevelsFn>(library_.resolve("FFF3FP_GetAudioPeakLevels"));
    stepKeyframe_ = reinterpret_cast<StepFn>(library_.resolve("FFF3FP_StepKeyframe"));
    setPlaybackRate_ = reinterpret_cast<RateFn>(library_.resolve("FFF3FP_SetPlaybackRate"));
    mediaInfo_ = reinterpret_cast<InfoFn>(library_.resolve("FFF3FP_GetMediaInfo"));
    sessionError_ = reinterpret_cast<InfoFn>(library_.resolve("FFF3FP_GetLastError"));
    setExternalOutputFormat_ = reinterpret_cast<OpenFn>(library_.resolve("FFF3FP_SetExternalOutputFormat"));
    setSubtitleLayer_ = reinterpret_cast<LayerFn>(library_.resolve("FFF3FP_SetTimedTextLayer"));
    readRegion_ = reinterpret_cast<RegionFn>(library_.resolve("FFF3FP_ReadVideoPixelRegion"));
    setColorSettings_ = reinterpret_cast<ColorSetFn>(library_.resolve("FFF3FP_SetColorSettings"));
    colorStatus_ = reinterpret_cast<ColorStatusFn>(library_.resolve("FFF3FP_GetColorStatus"));
    if (!ok)
        library_.unload();
}

template<typename T>
bool ThreeFpApi::resolve(T &target, const char *name)
{
    target = reinterpret_cast<T>(library_.resolve(name));
    if (target)
        return true;
    error_ = QStringLiteral("3FP 缺少 ABI：%1").arg(QString::fromLatin1(name));
    return false;
}
ThreeFpResult ThreeFpApi::enableAudioTap(void *handle,bool enabled) const {
    if(enabled){using Fn=ThreeFpResult(*)(void*,const AudioTapConfig*);const auto call=reinterpret_cast<Fn>(library_.resolve("FFF3FP_EnableAudioTap"));AudioTapConfig config;return call?call(handle,&config):ThreeFpResult::NotSupported;}
    const auto call=reinterpret_cast<HandleFn>(library_.resolve("FFF3FP_DisableAudioTap"));return call?call(handle):ThreeFpResult::NotSupported;
}
ThreeFpResult ThreeFpApi::readAudioTap(void *handle,void *pcm,std::uint32_t capacity,AudioTapBlock *block) const {
    using Fn=ThreeFpResult(*)(void*,void*,std::uint32_t,AudioTapBlock*);const auto call=reinterpret_cast<Fn>(library_.resolve("FFF3FP_ReadAudioTap"));return call?call(handle,pcm,capacity,block):ThreeFpResult::NotSupported;
}
ThreeFpResult ThreeFpApi::setVideoEnhancement(void *handle,bool hdr,bool enabled) const {
    const auto call=reinterpret_cast<StepFn>(library_.resolve(hdr?"FFF3FP_SetVideoAutoHdr":"FFF3FP_SetVideoSuperResolution"));return call?call(handle,enabled?1:0):ThreeFpResult::NotSupported;
}
VideoEnhancementStatus ThreeFpApi::videoEnhancementStatus(void *handle,bool hdr) const {
    VideoEnhancementStatus status;using Fn=ThreeFpResult(*)(void*,VideoEnhancementStatus*);
    const auto call=reinterpret_cast<Fn>(library_.resolve(hdr?"FFF3FP_GetVideoAutoHdrStatus":"FFF3FP_GetVideoSuperResolutionStatus"));
    if(!call || call(handle,&status)!=ThreeFpResult::Success)status.reason=0xffffffff;
    return status;
}

bool ThreeFpApi::hasAudioOutputControls() const {
    return available() && library_.resolve("FFF3FP_SetAudioEndpoint") && library_.resolve("FFF3FP_SetAudioExclusiveMode");
}
ThreeFpResult ThreeFpApi::setAudioEndpoint(void *handle,const char *endpoint) const {
    const auto call=reinterpret_cast<OpenFn>(library_.resolve("FFF3FP_SetAudioEndpoint"));
    return call?call(handle,endpoint):ThreeFpResult::NotSupported;
}
ThreeFpResult ThreeFpApi::setAudioExclusiveMode(void *handle,bool exclusive) const {
    const auto call=reinterpret_cast<ToggleFn>(library_.resolve("FFF3FP_SetAudioExclusiveMode"));
    return call?call(handle,exclusive?1u:0u):ThreeFpResult::NotSupported;
}
bool ThreeFpApi::available() const { const_cast<ThreeFpApi *>(this)->initialize();return library_.isLoaded() && error_.isEmpty(); }
QString ThreeFpApi::libraryPath() const { return QFileInfo(library_.fileName()).absoluteFilePath(); }
QString ThreeFpApi::errorString() const { return error_; }
std::uint32_t ThreeFpApi::apiVersion() const { return available() ? getApiVersion_() : 0; }

ThreeFpResult ThreeFpApi::create(const ThreeFpConfiguration *c, void **h) const { return available() ? create_(c, h) : ThreeFpResult::NativeFailure; }
ThreeFpResult ThreeFpApi::open(void *h, const char *p) const { return available() ? open_(h, p) : ThreeFpResult::NativeFailure; }
ThreeFpResult ThreeFpApi::play(void *h) const { return available() ? play_(h) : ThreeFpResult::NativeFailure; }
ThreeFpResult ThreeFpApi::pause(void *h) const { return available() ? pause_(h) : ThreeFpResult::NativeFailure; }
ThreeFpResult ThreeFpApi::setClockOnly(void *h,bool enabled) const { return setClockOnly_?setClockOnly_(h,enabled?1:0):ThreeFpResult::NotSupported; }
ThreeFpResult ThreeFpApi::setRenderBackend(void *h,bool enabled) const { return setRenderBackend_?setRenderBackend_(h,enabled?1:0):ThreeFpResult::NotSupported; }
ThreeFpResult ThreeFpApi::setSoftwarePreScale(void *h,int height) const { return setSoftwarePreScale_?setSoftwarePreScale_(h,height):ThreeFpResult::NotSupported; }
ThreeFpResult ThreeFpApi::stop(void *h) const { return available() ? stop_(h) : ThreeFpResult::NativeFailure; }
std::optional<std::uint64_t> ThreeFpApi::completedSeekTimeline(void *handle, std::int64_t target) const {
    if (!completedSeekTimeline_) return std::nullopt;
    return completedSeekTimeline_(handle, target);
}

ThreeFpResult ThreeFpApi::seek(void *h, std::int64_t p) const { return available() ? seek_(h, p) : ThreeFpResult::NativeFailure; }
QString ThreeFpApi::sessionError(void *h) const {if(!h || !sessionError_)return {};char text[4096]{};std::uint32_t size=0;return sessionError_(h,text,sizeof(text),&size)==ThreeFpResult::Success?QString::fromUtf8(text):QString();}
ThreeFpResult ThreeFpApi::seekFrame(void *h, std::int64_t f) const { return available() ? seekFrame_(h, f) : ThreeFpResult::NativeFailure; }
ThreeFpResult ThreeFpApi::stepFrame(void *h, std::int32_t d) const { return available() ? stepFrame_(h, d) : ThreeFpResult::NativeFailure; }
ThreeFpResult ThreeFpApi::setVolume(void *h, float v, std::uint32_t m) const { return available() ? setVolume_(h, v, m) : ThreeFpResult::NativeFailure; }
ThreeFpResult ThreeFpApi::setPresentConfig(void *h, bool e) const { return available() ? setPresentConfig_(h, e ? 1u : 0u) : ThreeFpResult::NativeFailure; }
ThreeFpResult ThreeFpApi::setPacingConfig(void *h, bool e) const { return available() && setPacingConfig_ ? setPacingConfig_(h, e ? 1u : 0u) : ThreeFpResult::NotSupported; }
ThreeFpResult ThreeFpApi::setViewTransform(void *h, float z, float x, float y) const { return available() ? setViewTransform_(h, z, x, y) : ThreeFpResult::NativeFailure; }
ThreeFpResult ThreeFpApi::setScalingAlgorithms(void *h, ThreeFpScalingAlgorithm u, ThreeFpScalingAlgorithm d) const { return available() ? setScalingAlgorithms_(h, u, d) : ThreeFpResult::NativeFailure; }
ThreeFpResult ThreeFpApi::setCustomShader(void *h,const char *path,int width,int height,bool linalg) const {
    if(!available())return ThreeFpResult::NativeFailure;
    using Fn=ThreeFpResult(*)(void*,const char*,std::uint32_t,std::uint32_t);
    if(linalg){
        using Ex=ThreeFpResult(*)(void*,const char*,std::uint32_t,std::uint32_t,std::uint32_t);
        if(auto set=reinterpret_cast<Ex>(library_.resolve("VSR3FP_SetCustomShaderEx")))
            return set(h,path,std::uint32_t(width),std::uint32_t(height),1);
    }
    const auto call=reinterpret_cast<Fn>(library_.resolve("VSR3FP_SetCustomShader"));
    return call?call(h,path,std::uint32_t(width),std::uint32_t(height)):ThreeFpResult::NotSupported;
}
ThreeFpResult ThreeFpApi::setEnhancementMode(void *handle, unsigned mode) const {
    using Fn=ThreeFpResult(*)(void*,unsigned);
    const auto set=reinterpret_cast<Fn>(library_.resolve("VSR3FP_SetEnhancementMode"));
    return set?set(handle,mode):ThreeFpResult::NotSupported;
}
ThreeFpResult ThreeFpApi::setUpscaleShader(void *handle, const char *path) const {
    using Fn=ThreeFpResult(*)(void *,const char *);
    if(!available())return ThreeFpResult::NativeFailure;
    const auto call=reinterpret_cast<Fn>(library_.resolve("VSR3FP_SetUpscaleShader"));
    return call?call(handle,path):ThreeFpResult::NotSupported;
}
ThreeFpResult ThreeFpApi::snapshot(void *h, ThreeFpSnapshot *s) const { if(!available())return ThreeFpResult::NativeFailure;s->version=apiVersion()>=20?(library_.resolve("FFF3FP_GetAudioPassthroughState")?23:22):8;return snapshot_(h,s); }
ThreeFpResult ThreeFpApi::setColorSettings(void *h, const VsrColorSettings *s) const { return setColorSettings_ ? setColorSettings_(h,s) : ThreeFpResult::NotSupported; }
ThreeFpResult ThreeFpApi::colorStatus(void *h, VsrColorStatus *s) const { return colorStatus_ ? colorStatus_(h,s) : ThreeFpResult::NotSupported; }
ThreeFpResult ThreeFpApi::readPixel(void *h, ThreeFpPixelProbe *p) const { if(!available())return ThreeFpResult::NativeFailure;p->version=apiVersion()>=20?20:1;return readPixel_(h,p); }
ThreeFpResult ThreeFpApi::readSourcePixel(void *h, VsrSourcePixelProbe *p) const {
    using Fn=ThreeFpResult(*)(void *,VsrSourcePixelProbe *);
    const auto call=reinterpret_cast<Fn>(library_.resolve("VSR3FP_ReadSourcePixel"));
    return call?call(h,p):ThreeFpResult::NotSupported;
}
ThreeFpResult ThreeFpApi::submitExternalVideoFrame(void *h, const ThreeFpExternalVideoFrame *f) const {
    if (!available()) return ThreeFpResult::NativeFailure;
    using VersionFn = std::uint32_t (*)();
    const auto version = reinterpret_cast<VersionFn>(library_.resolve("VSR3FP_GetExternalFrameVersion"));
    if (version && version() >= 2) return submitExternalVideoFrame_(h, f);
    if (f->colorMetadata.flags || f->colorMetadata.sideDataBytes ||
        f->colorMetadata.presentationTime100ns != -1 || f->colorMetadata.sarNumerator ||
        f->colorMetadata.sarDenominator || f->colorMetadata.fieldBased || f->colorMetadata.streamHdr10Plus ||
        f->format == ThreeFpExternalPixelFormat::GbrPF16 || f->format == ThreeFpExternalPixelFormat::GbrPF32 ||
        f->format == ThreeFpExternalPixelFormat::GrayF16 || f->format == ThreeFpExternalPixelFormat::GrayF32)
        return ThreeFpResult::NotSupported;
    auto legacy = *f; legacy.version = 1;
    legacy.size = offsetof(ThreeFpExternalVideoFrame, colorMetadata);
    return submitExternalVideoFrame_(h, &legacy);
}
ThreeFpResult ThreeFpApi::setExternalOutputFormat(void *h, const char *f) const { return setExternalOutputFormat_ ? setExternalOutputFormat_(h,f) : ThreeFpResult::NotSupported; }
ThreeFpResult ThreeFpApi::setSubtitleLayer(void *h, const TimedTextLayer *layer) const {
    if(!h || !layer || (layer->count && !layer->commands))return ThreeFpResult::InvalidArgument;
    if(!setSubtitleLayer_)return ThreeFpResult::NotSupported;
    if(apiVersion()<20)return setSubtitleLayer_(h,layer);
    auto adapted=*layer;adapted.version=20;std::vector<TimedTextCommand> commands;
    if(layer->count){commands.assign(layer->commands,layer->commands+layer->count);for(auto &command:commands)command.version=20;adapted.commands=commands.data();}
    return setSubtitleLayer_(h,&adapted);
}
QImage ThreeFpApi::captureFloat(void *h, int width, int height) const {
    if(available() && apiVersion()>=18) {
        using CopyFrame=ThreeFpResult(*)(void*,void*,uint32_t,uint32_t*,uint32_t*,uint32_t,uint32_t);
        const auto copy=reinterpret_cast<CopyFrame>(library_.resolve("FFF3FP_CopyFrame"));
        if(copy) {
            uint32_t w=0,heightPixels=0;copy(h,nullptr,0,&w,&heightPixels,1,1);
            if(!w || !heightPixels || uint64_t(w)*heightPixels>40000000)return {};
            QImage image(int(w),int(heightPixels),QImage::Format_RGBA16FPx4);
            if(copy(h,image.bits(),uint32_t(image.sizeInBytes()),&w,&heightPixels,1,1)!=ThreeFpResult::Success)return {};
            auto floating=image.convertToFormat(QImage::Format_RGBA32FPx4);
            floating.setText("readbackBitDepth","16");return floating;
        }
    }
    if (!readRegion_ || width <= 0 || height <= 0 || static_cast<qint64>(width)*height > 40000000) return {};
    QImage image(width,height,QImage::Format_RGBA32FPx4); uint32_t depth=0;
    if(image.isNull() || readRegion_(h,0,0,width,height,reinterpret_cast<float *>(image.bits()),uint32_t(width*height*4),&depth) != ThreeFpResult::Success) return {};
    image.setText("readbackBitDepth",QString::number(depth));return image;
}
QImage ThreeFpApi::capture(void *h, int width, int height) const {
    const auto floating=captureFloat(h,width,height);if(floating.isNull())return {};
    width=floating.width();height=floating.height();
    QImage image(width,height,QImage::Format_RGB32);
    for (int y=0;y<height;++y) {const auto *pixels=reinterpret_cast<const float *>(floating.constScanLine(y));auto *row=reinterpret_cast<QRgb *>(image.scanLine(y)); for(int x=0;x<width;++x) { const auto at=x*4; row[x]=qRgb(qRound(std::clamp(pixels[at],0.0f,1.0f)*255),qRound(std::clamp(pixels[at+1],0.0f,1.0f)*255),qRound(std::clamp(pixels[at+2],0.0f,1.0f)*255)); } }
    return image;
}
QImage ThreeFpApi::captureFullFrame(void *handle, QSize size) const
{
    using CopyFrame = ThreeFpResult(*)(void *, void *, uint32_t, uint32_t *, uint32_t *, uint32_t, uint32_t);
    const auto copy = reinterpret_cast<CopyFrame>(library_.resolve("FFF3FP_CopyFrame"));
    if (!handle || !copy) return {};
    uint32_t width = size.isValid() ? size.width() : 0;
    uint32_t height = size.isValid() ? size.height() : 0;
    const auto query = copy(handle, nullptr, 0, &width, &height, 2, 0);
    if (query != ThreeFpResult::BufferTooSmall || !width || !height || uint64_t(width) * height > 40000000)
        return {};
    QImage image(int(width), int(height), QImage::Format_RGB32);
    if (!size.isValid()) width = height = 0;
    if (image.isNull() ||
        copy(handle, image.bits(), uint32_t(image.sizeInBytes()), &width, &height, 2, 0) != ThreeFpResult::Success ||
        image.size() != QSize(int(width), int(height)))
        return {};
    return image;
}
ThreeFpResult ThreeFpApi::redraw(void *h) const { return available() ? redraw_(h) : ThreeFpResult::NativeFailure; }
void ThreeFpApi::destroy(void *h) const { if (available() && h) destroy_(h); }

ThreeFpResult ThreeFpApi::stepKeyframe(void *h, int d) const { return stepKeyframe_ ? stepKeyframe_(h, d) : ThreeFpResult::NotSupported; }
ThreeFpResult ThreeFpApi::setPlaybackRate(void *h, double rate) const { return setPlaybackRate_ ? setPlaybackRate_(h, rate) : ThreeFpResult::NotSupported; }
ThreeFpResult ThreeFpApi::selectAudio(void *h,int stream) const {return selectAudio_?selectAudio_(h,stream):ThreeFpResult::NotSupported;}
ThreeFpResult ThreeFpApi::selectVideo(void *h,int stream) const {return selectVideo_?selectVideo_(h,stream):ThreeFpResult::NotSupported;}
ThreeFpResult ThreeFpApi::loadExternalAudio(void *h,const char *path) const {return loadExternalAudio_?loadExternalAudio_(h,path,-1,0):ThreeFpResult::NotSupported;}
ThreeFpResult ThreeFpApi::clearExternalAudio(void *h) const {return clearExternalAudio_?clearExternalAudio_(h):ThreeFpResult::NotSupported;}
ThreeFpResult ThreeFpApi::setAudioEffects(void *h,bool enabled,const float *gains,float wave,qint64 delay) const {return setAudioEffects_?setAudioEffects_(h,enabled?1u:0u,gains,wave,delay):ThreeFpResult::NotSupported;}
ThreeFpResult ThreeFpApi::audioLevels(void *h,ThreeFpAudioLevels *levels,bool input) const {
    if(!levels || !h || !available())return ThreeFpResult::InvalidArgument;
    if(apiVersion()>=18 && outputLevels_) {
        struct NativeLevels {uint32_t size=sizeof(NativeLevels),version=2,channels=0,inputChannels=0;float values[8]{},inputs[8]{};} native;
        if(apiVersion()>=20)native.version=20;
        const auto result=outputLevels_(h,reinterpret_cast<ThreeFpAudioLevels*>(&native));
        levels->channels=input?native.inputChannels:native.channels;
        std::copy_n(input?native.inputs:native.values,8,levels->values);return result;
    }
    const auto fn=input?inputLevels_:outputLevels_;return fn?fn(h,levels):ThreeFpResult::NotSupported;
}
QString ThreeFpApi::mediaInfo(void *h) const {
    if (!mediaInfo_ || !h) return {};
    std::uint32_t length = 0; mediaInfo_(h, nullptr, 0, &length);
    if (!length || length > 16 * 1024 * 1024) return {};
    QByteArray text(length, '\0');
    return mediaInfo_(h, text.data(), length, &length) == ThreeFpResult::Success ? QString::fromUtf8(text.constData()) : QString();
}

QString ThreeFpApi::resultText(ThreeFpResult result)
{
    switch (result) {
    case ThreeFpResult::Success: return QStringLiteral("Success");
    case ThreeFpResult::InvalidArgument: return QStringLiteral("InvalidArgument");
    case ThreeFpResult::InvalidState: return QStringLiteral("InvalidState");
    case ThreeFpResult::BufferTooSmall: return QStringLiteral("BufferTooSmall");
    case ThreeFpResult::NativeFailure: return QStringLiteral("NativeFailure");
    case ThreeFpResult::FfmpegFailure: return QStringLiteral("FfmpegFailure");
    case ThreeFpResult::DeviceFailure: return QStringLiteral("DeviceFailure");
    case ThreeFpResult::NotSupported: return QStringLiteral("NotSupported");
    }
    return QStringLiteral("Unknown");
}

}

namespace vsr {
ThreeFpResult ThreeFpApi::setDecodeBuffer(void *handle,quint64 bytes,unsigned frames) const {using Fn=ThreeFpResult(*)(void*,quint64,unsigned);const auto call=reinterpret_cast<Fn>(library_.resolve("VSR3FP_SetDecodeBuffer"));return call?call(handle,bytes,frames):ThreeFpResult::NotSupported;}
}

namespace vsr {QSize ThreeFpApi::processingSize(void *handle) const {using Fn=ThreeFpResult(*)(void*,unsigned*,unsigned*);const auto call=reinterpret_cast<Fn>(library_.resolve("VSR3FP_GetProcessingSize"));unsigned w=0,h=0;if(call)call(handle,&w,&h);return QSize(int(w),int(h));}}

namespace vsr {ThreeFpResult ThreeFpApi::setLoudnessNormalization(void *handle,bool enabled) const {using Fn=ThreeFpResult(*)(void*,unsigned);const auto call=reinterpret_cast<Fn>(library_.resolve("VSR3FP_SetLoudnessNormalization"));return call?call(handle,enabled):ThreeFpResult::NotSupported;}}

namespace vsr {QImage ThreeFpApi::resampleImage(const QImage &image,const QSize &size,unsigned algorithm) const {using Fn=ThreeFpResult(*)(const float*,unsigned,unsigned,unsigned,float*,unsigned,unsigned,unsigned,unsigned);const auto call=reinterpret_cast<Fn>(library_.resolve("VSR3FP_ResampleImage"));if(!call || image.isNull() || size.isEmpty())return {};const auto input=image.convertToFormat(QImage::Format_RGBA32FPx4_Premultiplied);QImage output(size,QImage::Format_RGBA32FPx4_Premultiplied);if(output.isNull() || call(reinterpret_cast<const float*>(input.constBits()),input.width(),input.height(),input.bytesPerLine(),reinterpret_cast<float*>(output.bits()),size.width(),size.height(),output.bytesPerLine(),algorithm)!=ThreeFpResult::Success)return {};output.setColorSpace(image.colorSpace());return output;}}

namespace vsr {bool ThreeFpApi::hasImageResampler() const {return library_.resolve("VSR3FP_ResampleImage")!=nullptr;}}
