#pragma once
#include <QWidget>
namespace vsr {
class PreviewPane;
class MultiCompareView;
enum class CompareMode { SideBySide, Slider };
class CompareView final : public QWidget {
    Q_OBJECT
public:
    explicit CompareView(QWidget *parent=nullptr,const QString &leftTitle=QStringLiteral("源视频"),const QString &rightTitle=QStringLiteral("处理后"));
    PreviewPane *addProcessedPane();
    PreviewPane *insertProcessedPane(int route, bool visible, const QString &label = {});
    void removeProcessedPane(int route);
    void setRouteVisible(int route,bool visible);
    bool routeDisplayed(int route) const;
    int visibleCount() const;
    PreviewPane *sourcePane() const;
    PreviewPane *processedPane(int route = 0) const;
    CompareMode mode() const { return mode_; }
    double splitRatio() const;
    void setMode(CompareMode mode);
    void setSplitRatio(double ratio);
signals:
    void visiblePaneCountChanged(int count);
    void assignmentsChanged();
private:
    void updateLayout();
    MultiCompareView *view_;
    QString processedTitle_;
    QList<bool> visible_{true,true};
    QStringList labels_{QString{}, QString{}};
    QList<int> assignments_;
    CompareMode mode_=CompareMode::SideBySide;
};
}
