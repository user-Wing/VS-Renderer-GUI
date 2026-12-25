#pragma once

#include "backend/ExportPipeline.h"
#include "graph/VpyScriptBuilder.h"
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QSize>
#include <QWidget>
#include <functional>
#include <memory>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;
class QTabWidget;
class QTemporaryDir;
class QTimer;

namespace vsr {
class PreparedFiles;

class ExportWindow final : public QWidget {
    Q_OBJECT
public:
    explicit ExportWindow();
    void setRoutes(const QList<QStringList> &groups, int selected);
    int selectedRoute() const;
    int selectedTimeGroup() const;
    void setCurrentSource(const QString &source);
    void setSourceStreams(const QJsonArray &streams);
    void receiveExternalCommand(const QString &command);
    void setScriptBuilder(std::function<ScriptBuildResult(const QString &)> builder);
    bool addJob(const QString &command, const QString &output, const QString &source,
                const QString &script, double durationSeconds, QString *error = nullptr, bool timeGroup = false);
    void setComposition(const QString &script, const QStringList &sources, double audioOffset, bool muted, const QString &description, const QSize &outputSize);
    bool isBusy() const;
    QJsonArray jobsStatus() const;
    void stopAll();
    static QString outputPath(const QString &source, const QString &directory, bool timestamp);
signals:
    void statusMessage(const QString &message);
    void idle();
private:
    void syncWorker();
    enum class State { Waiting, Running, Paused, Stopping, Stopped, Completed, Failed };
    struct Job {
        ExportPlan plan;
        QString source;
        QString output;
        QString sourceKey;
        QStringList inputKeys;
        QString outputKey;
        QString id, directory;
        QTreeWidgetItem *item = nullptr;
        double durationSeconds = 0;
        State state = State::Waiting;
        bool started = false;
    };
    void enqueue(bool batch);
    void startNext();
    void stopJob(const std::shared_ptr<Job> &job);
    void togglePause();
    void removeWaiting();
    void restartStopped();
    void rememberCommand();
    void updateCommandAdvice();
    QComboBox *history_=nullptr,*routes_=nullptr,*groups_=nullptr;
    QList<QStringList> routeGroups_;
    std::shared_ptr<Job> jobFor(QTreeWidgetItem *item) const;
    ExportPipeline pipeline_;
    QHash<quint64, std::shared_ptr<Job>> jobs_;
    std::shared_ptr<Job> active_;
    quint64 nextId_ = 0;
    QTabWidget *tabs_ = nullptr;
    QTreeWidget *table_ = nullptr;
    PreparedFiles *prepared_ = nullptr;
    QPlainTextEdit *command_ = nullptr;
    QPlainTextEdit *log_ = nullptr;
    QLineEdit *singleOutput_ = nullptr;
    QLabel *sourceLabel_ = nullptr;
    QPlainTextEdit *commandAdvice_ = nullptr;
    std::weak_ptr<Job> failedJob_;
    QTimer *adviceTimer_ = nullptr;
    QHash<QString, QString> encoderChecks_;
    QJsonArray sourceStreams_;
    QLabel *message_ = nullptr;
    QComboBox *destination_ = nullptr;
    QLineEdit *directory_ = nullptr;
    QComboBox *naming_ = nullptr;
    QPushButton *pause_ = nullptr;
    QElapsedTimer elapsed_;
    QElapsedTimer pauseTime_;
    qint64 pausedMilliseconds_ = 0;
    bool queuePaused_ = false;
    QString currentSource_;
    QStringList compositionSources_;
    double compositionAudioOffset_ = 0;
    bool compositionMuted_ = false;
    QSize compositionSize_;
    std::function<ScriptBuildResult(const QString &)> scriptBuilder_;
};

}
