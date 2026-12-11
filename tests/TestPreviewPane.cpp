#include "ui/PreviewPane.h"
#include "ui/CompareView.h"
#include "ui/MultiCompareView.h"

#include <QMouseEvent>
#include <QSignalSpy>
#include <QTest>
#include <QWheelEvent>
#include <QLineF>
#include <QLabel>
#include <QComboBox>
#include <windows.h>

#include <cmath>

using namespace vsr;

class TestPreviewPane final : public QObject {
    Q_OBJECT

private slots:
    void boxSelectionUsesZoomedSourcePixels()
    {
        PreviewPane pane("Test", {});
        pane.resize(640, 432);
        pane.setSurfaceActive(true);
        pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));
        auto *surface = pane.surface();
        pane.setVideoSize(surface->size() * 2);
        pane.adoptView(2, .5f, -.25f);
        pane.setBoxSelection(true);
        QSignalSpy selected(&pane, &PreviewPane::boxSelected);
        QTest::mousePress(surface, Qt::LeftButton, {}, QPoint(50, 50));
        QTest::mouseMove(surface, QPoint(100, 100));
        auto *border = surface->findChild<QWidget *>("previewSelectionBorder");
        QVERIFY(border && border->isVisible());
        QVERIFY(border->mask().contains(QPoint(0, 0)));
        QVERIFY(!border->mask().contains(border->rect().center()));
        QTest::mouseRelease(surface, Qt::LeftButton, {}, QPoint(100, 100));
        QCOMPARE(selected.size(), 1);
        QCOMPARE(selected.first().first().toRect(), QRect(50 + surface->width() / 4, 50 + 5 * surface->height() / 8, 50, 50));
    }

    void allLaneSelectorsSwapAndCanShowHiddenDifferences()
    {
        CompareView view;
        view.addProcessedPane();
        view.addProcessedPane();
        view.insertProcessedPane(3, false, "差异模式 1*/2");
        view.insertProcessedPane(4, false, "差异模式 1/2*");
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        QList<QComboBox *> pickers;
        for (int slot = 0; slot < 4; ++slot) {
            auto *picker = view.findChild<QComboBox *>(QString("rendererPreviewRouteSelector%1").arg(slot));
            QVERIFY(picker && picker->isVisible());
            QCOMPARE(picker->count(), 6);
            QVERIFY(picker->width() >= 120);
            const auto cell = view.findChild<MultiCompareView *>()->cellRect(slot);
            QVERIFY(picker->geometry().bottom() < cell.top() + 32);
            pickers.append(picker);
        }
        QVERIFY(!view.routeDisplayed(3) && !view.routeDisplayed(4));
        pickers[3]->setCurrentIndex(5);
        QVERIFY(view.routeDisplayed(4) && !view.routeDisplayed(2));
        QCOMPARE(view.visibleCount(), 4);
        pickers[0]->setCurrentIndex(5);
        QCOMPARE(pickers[3]->currentIndex(), 0);
        pickers[1]->setCurrentIndex(4);
        QVERIFY(view.routeDisplayed(3) && !view.routeDisplayed(0));
        pickers[2]->setCurrentIndex(0);
        QCOMPARE(pickers[3]->currentIndex(), 2);
        pickers[0]->setCurrentIndex(0);
        QCOMPARE(pickers[2]->currentIndex(), 5);
    }

    void circleSelectionUsesSourceCenterAndRadius()
    {
        PreviewPane pane("Test", {});
        pane.resize(640, 432);
        pane.setSurfaceActive(true);
        pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));
        auto *surface = pane.surface();
        pane.setVideoSize(surface->size() * 2);
        pane.adoptView(2, .5f, -.25f);
        pane.setCircleSelection(true);
        pane.setBoxSelection(true);
        QSignalSpy circles(&pane, &PreviewPane::circleSelected);
        QSignalSpy boxes(&pane, &PreviewPane::boxSelected);
        const QPoint center(25, 70);
        const QPoint end = center + QPoint(30, 40);
        QTest::mousePress(surface, Qt::LeftButton, {}, center);
        QTest::mouseMove(surface, end);
        auto *border = surface->findChild<QWidget *>("previewSelectionBorder");
        QVERIFY(border && border->isVisible());
        QCOMPARE(border->geometry().left(), 0);
        QVERIFY(!border->mask().contains(border->mapFrom(surface, center)));
        QTest::mouseRelease(surface, Qt::LeftButton, {}, end);
        QCOMPARE(circles.size(), 1);
        QCOMPARE(circles.first().at(0).toPoint(), center + QPoint(surface->width() / 4, 5 * surface->height() / 8));
        QCOMPARE(circles.first().at(1).toInt(), 50);
        QVERIFY(boxes.isEmpty());
    }

    void horizontalDragKeepsVerticalPanWhenViewportMoves()
    {
        PreviewPane pane("Test", "Fit");
        pane.resize(640, 432);
        pane.setVideoSize(QSize(640, 360));
        pane.setSurfaceActive(true);
        pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));
        auto *surface = pane.surface();
        pane.adoptView(2.0f, 0.0f, .25f);
        const QPoint start(180, 120);
        const QPoint global = surface->mapToGlobal(start);
        QMouseEvent press(QEvent::MouseButtonPress, start, global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(surface, &press);
        pane.move(pane.pos() + QPoint(0, 12));
        const QPoint end = global + QPoint(30, 0);
        QMouseEvent move(QEvent::MouseMove, surface->mapFromGlobal(end), end, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(surface, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, surface->mapFromGlobal(end), end, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(surface, &release);
        QVERIFY(pane.pan().x() > 0.0f);
        QCOMPARE(pane.pan().y(), .25);
    }

    void dragIgnoresAnAxisThatFitsInsideTheViewport()
    {
        PreviewPane pane("Test", "Fit");
        pane.resize(640, 700);
        pane.setVideoSize(QSize(640, 360));
        pane.setSurfaceActive(true);
        pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));
        auto *surface = pane.surface();
        pane.adoptView(1.25f, 0.0f, .25f);
        const QPoint start(180, 280), end = start + QPoint(25, 1);
        QMouseEvent press(QEvent::MouseButtonPress, start, surface->mapToGlobal(start),
            Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(surface, &press);
        QMouseEvent move(QEvent::MouseMove, end, surface->mapToGlobal(end),
            Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(surface, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, end, surface->mapToGlobal(end),
            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(surface, &release);
        QVERIFY(pane.pan().x() > 0.0f);
        QCOMPARE(pane.pan().y(), .25);
    }

    void comparisonDragSlowsDownOnlyAtLowZoom()
    {
        PreviewPane pane("Test", "Fit");
        pane.resize(640, 400);
        pane.setSurfaceActive(true);
        pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));
        auto *surface = pane.surface();
        const QPoint start = surface->rect().center();
        const QPoint end = start + QPoint(12, 0);
        const QPointF startGlobal = surface->mapToGlobal(QPointF(start));
        const QPointF endGlobal = startGlobal + (end - start);
        const auto drag = [&](float zoom, bool comparison) {
            pane.setComparisonPan(comparison);
            pane.adoptView(zoom, 0, 0);
            QMouseEvent press(QEvent::MouseButtonPress, start, startGlobal,
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(surface, &press);
            QMouseEvent move(QEvent::MouseMove, end, endGlobal,
                             Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(surface, &move);
            QMouseEvent release(QEvent::MouseButtonRelease, end, endGlobal,
                                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(surface, &release);
            return pane.pan().x();
        };
        const auto normal = drag(1.25, false);
        QVERIFY(normal > 0);
        QVERIFY(std::abs(drag(1.25, true) / normal - 0.7) < 0.001);
        const auto high = drag(5.0, false);
        QVERIFY(std::abs(drag(5.0, true) - high) < 0.001);
    }
    void nativeSurfaceIsBlackBeforeFirstFrame(){
        PreviewPane pane("Test","Native");pane.resize(640,400);pane.findChild<QLabel *>("previewPlaceholder")->setStyleSheet("background:white");pane.show();QVERIFY(QTest::qWaitForWindowExposed(&pane));QTest::qWait(50);pane.setSurfaceActive(true);QTest::qWait(50);
        const auto window=reinterpret_cast<HWND>(pane.surface()->winId());const auto dc=GetDC(window);QVERIFY(dc);const auto pixel=GetPixel(dc,pane.surface()->width()/2,pane.surface()->height()/2);ReleaseDC(window,dc);
        QVERIFY(pixel!=CLR_INVALID);QCOMPARE(pixel,RGB(0,0,0));
    }
    void nativePreviewZoomContinuesBeyond1600Percent() {
        PreviewPane pane("Test","Native");pane.resize(640,480);pane.setVideoSize({1920,1080});pane.show();
        auto *surface=pane.surface();const auto at=surface->rect().center();
        QWheelEvent wheel(at,surface->mapToGlobal(at),{},QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
        for(int i=0;i<40;++i){
            const auto before=pane.zoom();QApplication::sendEvent(surface,&wheel);
            QVERIFY2(pane.zoom()>before,"Native comparison zoom stopped increasing");
        }
        QVERIFY(pane.zoom()>1024);
    }
    void wheelAnchorsSourcePixelAndWorksForImages() {
        PreviewPane pane("Test","Fit");pane.resize(900,600);pane.show();pane.setVideoSize({1920,1080});
        auto *surface=pane.surface();const QPointF at(surface->width()*.7,surface->height()*.55);
        const auto coordinate=[&]{const auto fit=QSizeF(QSize(1920,1080).scaled(surface->size(),Qt::KeepAspectRatio));const auto scaled=fit*pane.zoom();const auto pan=pane.pan();const QPointF origin((surface->width()-scaled.width())/2+pan.x()*std::max(0.,scaled.width()-surface->width())/2,(surface->height()-scaled.height())/2+pan.y()*std::max(0.,scaled.height()-surface->height())/2);return QPointF((at.x()-origin.x())/scaled.width(),(at.y()-origin.y())/scaled.height());};
        pane.adoptView(2,0,0);const auto before=coordinate();QWheelEvent wheel(at,surface->mapToGlobal(at.toPoint()),{},QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(surface,&wheel);
        QVERIFY(QLineF(before,coordinate()).length()<1e-5);
        QImage image({1920,1080},QImage::Format_ARGB32);image.fill(Qt::red);pane.setImage(image);pane.adoptView(1,0,0);QApplication::sendEvent(surface,&wheel);QCOMPARE(pane.zoom(),1.25f);
        pane.setImage({});pane.adoptView(1,0,0);QApplication::sendEvent(surface,&wheel);QCOMPARE(pane.zoom(),1.25f);
    }
    void leftDragPansOnlyAfterZoom()
    {
        PreviewPane pane(QStringLiteral("Test"), QStringLiteral("Fit"));
        pane.resize(640, 400);
        pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));
        QWidget *surface = pane.surface();
        QSignalSpy changes(&pane, &PreviewPane::viewChanged);

        const QPointF center(surface->width() / 2.0, surface->height() / 2.0);
        QWheelEvent wheel(center, surface->mapToGlobal(center.toPoint()), {}, QPoint(0, 120),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(surface, &wheel);
        QCOMPARE(pane.zoom(), 1.25f);

        QMouseEvent press(QEvent::MouseButtonPress, center, surface->mapToGlobal(center.toPoint()),
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(surface, &press);
        const QPointF moved = center + QPointF(80.0, 30.0);
        QMouseEvent move(QEvent::MouseMove, moved, surface->mapToGlobal(moved.toPoint()),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(surface, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, moved, surface->mapToGlobal(moved.toPoint()),
                            Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(surface, &release);

        QVERIFY(changes.count() >= 2);
        const auto last = changes.last();
        QVERIFY(std::abs(last.at(1).toFloat()) > 0.01f);
        QVERIFY(std::abs(last.at(2).toFloat()) > 0.01f);
    }

    void letterboxedVideoUsesEqualPixelPanSensitivity()
    {
        PreviewPane pane(QStringLiteral("Wide video"),QStringLiteral("Fit"));
        pane.resize(640,700);pane.setVideoSize(QSize(3840,2160));pane.setSurfaceActive(true);pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));
        QWidget *surface=pane.surface();pane.adoptView(3,0,0);
        const QPointF start(surface->width()/2.0,surface->height()/2.0),end=start+QPointF(8,8);
        const QPointF startGlobal = surface->mapToGlobal(start), endGlobal = startGlobal + (end - start);
        QSignalSpy changes(&pane,&PreviewPane::viewChanged);
        QMouseEvent press(QEvent::MouseButtonPress,start,startGlobal,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QCoreApplication::sendEvent(surface,&press);
        QMouseEvent move(QEvent::MouseMove,end,endGlobal,Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QCoreApplication::sendEvent(surface,&move);
        QMouseEvent release(QEvent::MouseButtonRelease,end,endGlobal,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QCoreApplication::sendEvent(surface,&release);
        QVERIFY(!changes.isEmpty());
        const QSize fitted=QSize(3840,2160).scaled(surface->size(),Qt::KeepAspectRatio);
        const double x=changes.last()[1].toDouble()*(fitted.width()*3-surface->width())/2;
        const double y=changes.last()[2].toDouble()*(fitted.height()*3-surface->height())/2;
        QVERIFY(std::abs(x-8)<.01);QVERIFY(std::abs(y-8)<.01);
    }

    void dragDistanceIsIndependentOfZoom()
    {
        PreviewPane pane(QStringLiteral("Test"), QStringLiteral("Fit"));
        pane.resize(640, 400);
        pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));
        QWidget *surface = pane.surface();
        const QPointF center(surface->width() / 2.0, surface->height() / 2.0);

        const auto dragAtZoom = [&](float zoom) {
            pane.adoptView(zoom, 0.0f, 0.0f);
            QSignalSpy changes(&pane, &PreviewPane::viewChanged);
            QMouseEvent press(QEvent::MouseButtonPress, center, surface->mapToGlobal(center.toPoint()),
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(surface, &press);
            const QPointF moved = center + QPointF(5.0, 3.0);
            QMouseEvent move(QEvent::MouseMove, moved, surface->mapToGlobal(moved.toPoint()),
                             Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(surface, &move);
            QMouseEvent release(QEvent::MouseButtonRelease, moved, surface->mapToGlobal(moved.toPoint()),
                                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(surface, &release);
            if (changes.isEmpty())
                return QPointF{};
            const auto last = changes.last();
            return QPointF(last.at(1).toFloat() * (zoom - 1.0f),
                           last.at(2).toFloat() * (zoom - 1.0f));
        };

        const QPointF displacementAt2x = dragAtZoom(2.0f);
        const QPointF displacementAt8x = dragAtZoom(8.0f);
        QVERIFY(!displacementAt2x.isNull());
        QVERIFY(!displacementAt8x.isNull());
        const QString values = QStringLiteral("2x=(%1,%2), 8x=(%3,%4)")
            .arg(displacementAt2x.x()).arg(displacementAt2x.y())
            .arg(displacementAt8x.x()).arg(displacementAt8x.y());
        QVERIFY2(std::abs(displacementAt2x.x() - displacementAt8x.x()) < 0.001f, qPrintable(values));
        QVERIFY2(std::abs(displacementAt2x.y() - displacementAt8x.y()) < 0.001f, qPrintable(values));
    }

    void wheelStillWorksWhenDeliveredToPaneAfterResize()
    {
        PreviewPane pane(QStringLiteral("Test"), QStringLiteral("实时"));
        pane.resize(640, 400);
        pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));
        QSignalSpy redraws(&pane, &PreviewPane::redrawRequested);
        pane.resize(960, 540);
        QTRY_VERIFY(!redraws.isEmpty());

        const QPointF center(pane.width() / 2.0, pane.height() / 2.0);
        QWheelEvent wheel(center, pane.mapToGlobal(center.toPoint()), {}, QPoint(0, 120),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(&pane, &wheel);
        QCOMPARE(pane.zoom(), 1.25f);
    }

    void resizeBurstCoalescesNativeRedraw()
    {
        PreviewPane pane(QStringLiteral("Test"), QStringLiteral("实时"));
        pane.show();
        QVERIFY(QTest::qWaitForWindowExposed(&pane));
        QSignalSpy redraws(&pane, &PreviewPane::redrawRequested);
        for (int i = 0; i < 12; ++i)
            pane.resize(640 + i * 10, 360 + i * 5);
        QTest::qWait(100);
        QCOMPARE(redraws.size(), 1);
    }

    void multiRouteWipeUsesSharedCanvas(){
        CompareView view;view.resize(1000,600);auto *third=view.addProcessedPane();auto *fourth=view.addProcessedPane();view.show();QVERIFY(QTest::qWaitForWindowExposed(&view));view.setMode(CompareMode::Slider);
        auto *shared=view.findChild<MultiCompareView *>();QVERIFY(shared);shared->setDivision(.35,.65);QCoreApplication::processEvents();
        const QList<PreviewPane*> panes{view.sourcePane(),view.processedPane(),third,fourth};
        for(auto *pane:panes){QCOMPARE(pane->size(),QSize(1000,600));QCOMPARE(pane->parentWidget()->pos()+pane->pos(),QPoint());}
        for(int i=0;i<panes.size();++i)for(int j=i+1;j<panes.size();++j)QVERIFY(!panes[i]->parentWidget()->geometry().intersects(panes[j]->parentWidget()->geometry()));
        auto *handle=shared->findChild<QWidget *>("comparisonDivider4");QVERIFY(handle->isVisible());QTest::mousePress(handle,Qt::LeftButton);QTest::mouseMove(handle,QPoint(90,40));QTest::mouseRelease(handle,Qt::LeftButton);QVERIFY(view.splitRatio()>.35);
        view.setRouteVisible(2,false);QCOMPARE(shared->assignments(),QList<int>({0,1,2}));QCOMPARE(third->size(),QSize(1000,600));view.removeProcessedPane(2);view.setMode(CompareMode::SideBySide);QCOMPARE(shared->assignments().size(),3);
    }
    void sliderModeClipsProcessedPaneAtDivider()
    {
        CompareView view;
        view.resize(1000, 600);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        view.setMode(CompareMode::Slider);
        view.setSplitRatio(0.35);
        QCoreApplication::processEvents();

        QCOMPARE(view.sourcePane()->geometry(), QRect(0, 0, 1000, 600));
        QCOMPARE(view.processedPane()->geometry(), QRect(-350, 0, 1000, 600));
        QCOMPARE(view.sourcePane()->parentWidget()->geometry(), QRect(0, 0, 350, 600));
        QCOMPARE(view.processedPane()->parentWidget()->geometry(), QRect(350, 0, 650, 600));
        QVERIFY(view.processedPane()->mask().isEmpty());
        const auto sourceId = view.sourcePane()->surface()->winId();
        const auto processedId = view.processedPane()->surface()->winId();
        for (double ratio : {0.05, 0.9, 0.5}) {
            view.setSplitRatio(ratio);
            QCoreApplication::processEvents();
            QVERIFY(!view.sourcePane()->parentWidget()->geometry().intersects(
                view.processedPane()->parentWidget()->geometry()));
            QCOMPARE(view.sourcePane()->surface()->winId(), sourceId);
            QCOMPARE(view.processedPane()->surface()->winId(), processedId);
        }
        view.setSplitRatio(0.35);
        QCOMPARE(view.splitRatio(), 0.35);
    }
};

QTEST_MAIN(TestPreviewPane)
#include "TestPreviewPane.moc"
