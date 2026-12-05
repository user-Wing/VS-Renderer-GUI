#pragma once
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QProcess>
#include <QQueue>
#include <QUrl>
#include <QWidget>
#include <functional>

class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace vsr {
class AListDownloadPage final : public QWidget {
public:
    explicit AListDownloadPage(QWidget *parent);
    void open(const QUrl &link, const QString &error = {});

private:
    using Response = std::function<void(const QJsonObject &, const QString &)>;
    using Directory = std::function<void(const QJsonArray &, const QString &)>;
    struct Job {
        QString remote, local;
        bool directory;
    };
    void request(const QUrl &origin, const QString &route, const QJsonObject &body, Response done);
    void list(const QUrl &origin, const QString &path, Directory done, int page = 1, QJsonArray entries = {});
    void expand(QTreeWidgetItem *item);
    QString rememberDestination();
    void download();
    void nextJob();
    void jobFinished(const QString &error = {});

    QTreeWidget *tree_;
    QLabel *location_, *progress_;
    QPushButton *download_, *cancel_;
    QLineEdit *destination_;
    QNetworkAccessManager network_;
    QProcess aria_;
    QUrl origin_, transferOrigin_;
    QString root_, transferName_, lastError_;
    QQueue<Job> pending_;
    int completed_ = 0, failed_ = 0;
    unsigned generation_ = 0, transfer_ = 0;
    bool downloading_ = false;
};
}
