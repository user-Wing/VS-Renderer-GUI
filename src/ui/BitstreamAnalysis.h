#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QTemporaryDir>
#include <QTimer>
#include <QWidget>
#include <functional>
#include <limits>
#include <memory>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QScrollBar;
class QStackedWidget;
class QTabBar;
class QTreeWidget;
class QTreeWidgetItem;

namespace vsr {
class PreviewPane;
class ScopePlot;
class ThreeFpApi;
class ThreeFpPlayer;

struct ScopeFrame {
    int number = -1;
    int poc = -1;
    int type = -1;
    qint64 bytes = 0;
    int unit = -1;
    int display = -1;
    QList<int> references;
    qint64 time = std::numeric_limits<qint64>::min();
    qint64 offset = -1;
    bool key = false;
};

class BitstreamAnalysis final : public QWidget {
    Q_OBJECT
public:
    explicit BitstreamAnalysis(ThreeFpApi &api, QWidget *parent = nullptr);
    ~BitstreamAnalysis() override;
    void openFile(const QString &source);
    void pausePreview();

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    using Result = std::function<void(int, const QByteArray &, const QByteArray &)>;
    void buildUi();
    void runProcess(const QString &program, const QStringList &arguments, Result done, const QString &directory = {},
                    const QString &errorFile = {}, int timeoutMs = 30000);
    void cancelProcess();
    void reset();
    void clearAnalysis();
    void showError(const QString &message);
    void analyzeTrack();
    void indexTrack();
    void readFrameDetails(int frame);
    QStringList detailInput() const;
    void readNal(int index, bool summarize);
    void analyzeOtherCodec();
    void readImage(const QJsonObject &stream);
    void installResult(QJsonObject result);
    void presentResult();
    void showUnit(QTreeWidgetItem *item);
    void showSyntax(const QJsonObject &node);
    void filterUnits();
    void filterSyntax();
    void filterWarnings();
    void updateInspector();
    void showFrame(int frame, bool fromPreview = false);
    void stepFrame(int delta);
    void preparePreview();
    void seekPreview();
    void updatePreview();
    void exportReport();
    void compareFile();
    void configurePlugins();
    void runPlugins(int unit, const QByteArray &data);
    QString suggestedMediaFile(const QString &title);

    QLabel *fileName_, *codecBadge_, *status_, *stats_, *unitCount_, *detailTitle_, *syntaxTitle_, *warningCount_, *hexInfo_, *previewInfo_;
    QWidget *dropZone_, *panels_;
    QPushButton *resetButton_, *exportButton_, *playButton_, *previewOrder_;
    QComboBox *track_, *unitFilter_, *warningFilter_;
    QTreeWidget *unitsView_, *syntax_, *media_, *hdr_, *warnings_;
    QLineEdit *search_;
    QPlainTextEdit *hex_;
    QTabBar *tabs_;
    QStackedWidget *details_;
    QScrollBar *timelineScroll_;
    ScopePlot *timeline_, *bitrate_;
    PreviewPane *preview_;
    ThreeFpApi &api_;
    std::unique_ptr<ThreeFpPlayer> player_;
    QTemporaryDir temporary_;
    QTimer unitTimer_, previewTimer_;
    QPointer<QProcess> process_, pluginProcess_;
    QString source_, bitstream_, codec_, parser_;
    QJsonObject mediaInfo_, result_;
    QJsonArray units_;
    QList<ScopeFrame> frames_;
    QList<int> displayOrder_;
    QStringList trace_;
    QStringList plugins_;
    QSet<QString> disabledPlugins_;
    QByteArray selectedBytes_;
    QList<QTreeWidgetItem *> unitRows_;
    int selectedFrame_ = -1, selectedUnit_ = -1, previewFrame_ = -1, previewTrack_ = -1;
    int detailStart_ = 0, detailFirst_ = 0, detailLast_ = -1, loadedFirst_ = 0, loadedLast_ = -1;
    qint64 originTime_ = 0;
    bool indexed_ = false, timed_ = false, readingDetail_ = false;
    bool selectingFrame_ = false, displayPreviewOrder_ = false, previewOpening_ = false;

signals:
    void analysisReady();
    void analysisFailed(const QString &message);
};
}
