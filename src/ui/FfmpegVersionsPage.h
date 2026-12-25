#pragma once
#include <QWidget>

namespace vsr {
class FfmpegVersionsPage final : public QWidget {
public:
    explicit FfmpegVersionsPage(QWidget *parent, bool player = false);
    ~FfmpegVersionsPage() override;
    bool save();
protected:
    void showEvent(QShowEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
private:
    void addDirectory(const QString &path);
    void stopProbes();
    void refresh();
    void showAssignments();
    class Data;
    Data *data;
};
}
