#pragma once

#include "backend/ThreeFpApi.h"

#include <QObject>

class QWidget;
class TestPlayer;

namespace vsr {

struct VapourSynthFrame;

class ThreeFpPlayer final : public QObject {
    Q_OBJECT
public:
    ThreeFpPlayer(ThreeFpApi &api, QWidget *surface, QObject *parent = nullptr);
    ~ThreeFpPlayer() override;

    bool ready() const;
    QString lastError() const;
    bool resetVideoOutput();
    bool resetVideoOutput(bool d3d12) { d3d12_=d3d12; return resetVideoOutput(); }
    bool openFile(const QString &path);
    bool play();
    bool pause();
    void setLoudnessNormalization(bool enabled);
    QSize processingSize() const;
    bool setDecodeBuffer(quint64 bytes,unsigned frames);
    bool setAudioOutput(const QString &endpoint, bool exclusive);
    bool setD3D12(bool enabled);
    bool d3d12Enabled() const { return d3d12_; }
    bool setClockOnly(bool enabled);
    bool setSoftwarePreScale(int height);
    void stop();
    bool seek(std::int64_t position100ns);
    std::optional<std::uint64_t> completedSeekTimeline(std::int64_t target) const { return api_.completedSeekTimeline(handle_, target); }
    bool seekFrame(std::int64_t frame);
    bool stepFrame(int direction);
    void setMuted(bool muted);
    void setVolume(float volume);
    bool stepKeyframe(int direction);
    std::optional<bool> keyframeStepsPending() const { return api_.keyframeStepsPending(handle_); }
    bool setPlaybackRate(double rate);
    bool setDecodeMode(unsigned mode);
    void setAutomaticHdr(bool enabled);
    QString mediaInfo() const;
    bool selectAudio(int stream);
    bool selectVideo(int stream);
    bool loadExternalAudio(const QString &path);
    bool clearExternalAudio();
    bool setAudioEffects(bool enabled, const float *gains, float wave, qint64 delay);
    bool audioLevels(ThreeFpAudioLevels &levels, bool input) const;
    bool setVrrPresent(bool enabled);
    bool setVrrPacing(bool enabled);
    bool setScalingAlgorithms(ThreeFpScalingAlgorithm upscale, ThreeFpScalingAlgorithm downscale);
    void setSecondaryScaling(int algorithm);
    void setEnhancementMode(unsigned mode);
    bool setUpscaleShader(const QString &packagePath);
    bool setCustomShader(const QString &packagePath, int outputWidth = 0, int outputHeight = 0, bool linalg = false);
    bool setChromaAlgorithm(int algorithm);
    void setView(float zoom, float panX, float panY);
    void redraw();
    ThreeFpSnapshot snapshot() const;
    bool setColorSettings(const VsrColorSettings &settings);
    VsrColorStatus colorStatus() const;
    bool samplePixel(int x, int y, ThreeFpPixelProbe &sample) const;
    bool sampleSourcePixel(int x, int y, bool surfaceCoordinates, VsrSourcePixelProbe &sample) const;
    bool submitFrame(const VapourSynthFrame &frame);
    bool setOutputFormat(const QString &format);
    void setAntiRinging(bool enabled);
    bool setSubtitle(const QImage &image);
    bool enableAudioTap(bool enabled);
    QByteArray readAudioTap(AudioTapBlock &block);
    bool setVideoEnhancement(bool hdr, bool enabled);
    VideoEnhancementStatus videoEnhancementStatus(bool hdr) const;
    QImage capture() const;
    QImage captureFullFrame(QSize size = {}) const;
    QImage captureFloat() const;

signals:
    void errorOccurred(const QString &message);

private:
    friend class ::TestPlayer;
    bool createSession();
    bool check(ThreeFpResult result, const QString &operation);

    int secondaryScaling_ = -1;
    ThreeFpApi &api_;
    QWidget *surface_ = nullptr;
    void *handle_ = nullptr;
    QString lastError_;
    QString audioEndpoint_;
    bool audioExclusive_ = false;
    bool audioOutputPending_ = true;
    int chromaAlgorithm_ = 1;
    bool muted_ = false;
    bool d3d12_ = false;
    bool clockOnly_ = false;
    int softwarePreScaleHeight_ = 0;
    float volume_ = 1.0f;
    unsigned decodeMode_ = 2;
    bool automaticHdr_ = false;
    bool videoAutoHdr_ = false,videoSuperResolution_ = false;
    VsrColorSettings colorSettings_ = VsrColorDefaultSettings();
    bool customColorSettings_ = false;
    bool antiRinging_ = false;
    QString outputFormat_;
    QString customShaderPath_, upscaleShaderPath_;
    unsigned enhancementMode_ = 0;
    bool customShaderLinAlg_ = false;
    int customShaderWidth_ = 0, customShaderHeight_ = 0;
    quint64 subtitleSequence_ = 0;
    bool vrrPresent_ = false;
    bool vrrPacing_ = false;
    float zoom_ = 1.0f;
    float panX_ = 0.0f;
    float panY_ = 0.0f;
    ThreeFpScalingAlgorithm upscale_ = ThreeFpScalingAlgorithm::Nearest;
    ThreeFpScalingAlgorithm downscale_ = ThreeFpScalingAlgorithm::Lanczos3;
};

}
