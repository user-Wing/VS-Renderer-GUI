#include "ui/CompareView.h"
#include "ui/MultiCompareView.h"
#include "ui/PreviewPane.h"
#include <QVBoxLayout>
namespace vsr {
CompareView::CompareView(QWidget *parent,const QString &leftTitle,const QString &rightTitle):QWidget(parent),view_(new MultiCompareView(this)),processedTitle_(rightTitle) {
    setMinimumSize(640,240);auto *layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);layout->addWidget(view_);
    labels_[0] = leftTitle;
    connect(view_, &MultiCompareView::sourceSelected, this, [this](int slot, int video) {
        if (slot >= assignments_.size() || video >= visible_.size()) return;
        const auto other = assignments_.indexOf(video);
        if (other >= 0) assignments_.swapItemsAt(slot, other);
        else assignments_[slot] = video;
        updateLayout();
    });
    view_->setSourceControlsVisible(false);sourcePane()->setTitle(leftTitle);sourcePane()->setBadge(QStringLiteral("Fit"));processedPane()->setTitle(rightTitle);processedPane()->setBadge(QStringLiteral("VS · 待渲染"));updateLayout();
}
PreviewPane *CompareView::sourcePane() const { return view_->pane(0); }
PreviewPane *CompareView::processedPane(int route) const { return view_->pane(route + 1); }
PreviewPane *CompareView::addProcessedPane() { return insertProcessedPane(visible_.size() - 1, true); }
PreviewPane *CompareView::insertProcessedPane(int route, bool visible, const QString &label)
{
    const int index = route + 1;
    view_->insertSource(index, visible_.size());
    visible_.insert(index, visible && visibleCount() < 4);
    labels_.insert(index, label);
    auto *pane = view_->pane(index);
    pane->setBadge(QStringLiteral("VS · 待渲染"));
    for (auto &assignment : assignments_) if (assignment >= index) ++assignment;
    updateLayout();
    return pane;
}
void CompareView::removeProcessedPane(int route)
{
    const int index = route + 1;
    if (route < 1 || index >= visible_.size()) return;
    view_->removeSource(index);
    visible_.removeAt(index);
    labels_.removeAt(index);
    assignments_.removeOne(index);
    for (auto &assignment : assignments_) if (assignment > index) --assignment;
    updateLayout();
}
void CompareView::setRouteVisible(int route, bool visible)
{
    const int index = route + 1;
    if (route < 0 || index >= visible_.size()) return;
    visible_[index] = visible;
    if (!visible) assignments_.removeOne(index);
    updateLayout();
}
bool CompareView::routeDisplayed(int route) const { return view_->assignments().contains(route + 1); }
int CompareView::visibleCount() const { return visible_.count(true); }
double CompareView::splitRatio() const { return view_->divisionX(); }
void CompareView::setSplitRatio(double ratio){view_->setDivision(ratio,.5);}
void CompareView::setMode(CompareMode mode){if(mode_!=mode){mode_=mode;updateLayout();}}
void CompareView::updateLayout(){
    QStringList names{QStringLiteral("原视频")};
    for (int i = 1; i < visible_.size(); ++i) {
        const auto name = labels_[i].isEmpty() ? QStringLiteral("路 %1").arg(i) : QStringLiteral("路 %1 · %2").arg(i).arg(labels_[i]);
        names.append(name);
        view_->pane(i)->setTitle(visible_.size() == 2 ? processedTitle_ : name);
    }
    QList<int> enabled;
    for (int i = 0; i < visible_.size(); ++i) if (visible_[i]) enabled.append(i);
    if (enabled.size() < 3) assignments_ = enabled;
    else {
        if (assignments_.size() > enabled.size()) assignments_.resize(enabled.size());
        for (const auto index : enabled) {
            if (assignments_.size() == enabled.size()) break;
            if (!assignments_.contains(index)) assignments_.append(index);
        }
    }
    const auto count = assignments_.size();
    const auto layout=mode_==CompareMode::Slider?(count==4?MultiCompareView::FourWipe:count==3?MultiCompareView::ThreeLeft:MultiCompareView::Wipe):(count==4?MultiCompareView::Four:count==3?MultiCompareView::ThreeNormal:MultiCompareView::Pair);
    view_->setSources(names);
    view_->setRouteSelectorsVisible(count >= 3);
    view_->setSlots(assignments_,layout);
    emit visiblePaneCountChanged(count);
    emit assignmentsChanged();
}
}
