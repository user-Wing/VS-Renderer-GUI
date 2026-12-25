#pragma once

#include <QObject>
#include <QStringList>
#include <QJsonArray>

class QProcess;

namespace vsr {

struct ExportPlan {
    QString ffmpegProgram;
    QStringList ffmpegArguments;
    QString vspipeProgram;
    QStringList vspipeArguments;
    QString error;
    bool timeGroup = false;
};

class ExportPipeline final : public QObject {
    Q_OBJECT
public:
    explicit ExportPipeline(QObject *parent = nullptr);

    static ExportPlan buildPlan(const QString &command, const QString &sourcePath,
                                const QString &outputPath, const QString &scriptPath,
                                const QString &applicationDirectory, const QString &customFfmpeg = {},
                                const QJsonArray &sourceStreams = {}, const QString &script = {});
    static QString ffmpegForCommand(const QString &command, const QString &applicationDirectory, const QString &customFfmpeg);
    static QStringList commandAdvice(const QString &command, const QJsonArray &sourceStreams, bool image,
                                     QString *hardwareEncoder = nullptr);
    static bool isVideoEnhancer(const QString &command);
    static QString videoEnhancerError();
    static QString failureAdvice(const QString &stderrText);
    bool start(const ExportPlan &plan);
    bool isRunning() const;
    void cancel();
    bool setPaused(bool paused);
    bool isPaused() const;

signals:
    void durationKnown(double seconds);
    void progress(qint64 frames, qint64 outputMicroseconds);
    void logMessage(const QString &message);
    void finished(bool success, const QString &message);

private:
    void finishIfDone();
    void readProgress();
    void startSegment(const QByteArray &timing);
    QByteArray progressBuffer_;
    QByteArray producerBuffer_;
    QByteArray ffmpegErrors_;
    qint64 frames_ = 0;
    qint64 outputMicroseconds_ = 0;
    bool stopping_ = false;
    bool paused_ = false;
    bool consumerFinishedEarly_ = false;
    QString processError_;
    QProcess *ffmpeg_ = nullptr;
    QProcess *vspipe_ = nullptr;
    bool finishing_ = false;
    bool awaitingSegment_ = false;
};

}
