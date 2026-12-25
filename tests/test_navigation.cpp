/*
    SPDX-FileCopyrightText: 2026 KDE Infinite Desktop contributors
    SPDX-License-Identifier: GPL-3.0-or-later
*/
#include "navigation.h"

#include <QTest>

#include <cmath>
#include <numbers>

using namespace InfiniteDesktop;

class TestNavigation : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void neighbors()
    {
        const QRectF current(0, 0, 100, 100);
        const QList<QRectF> candidates{
            QRectF(300, 0, 100, 100), // right
            QRectF(-300, 20, 100, 100), // left
            QRectF(0, -400, 100, 100), // up
            QRectF(10, 250, 100, 100), // down
            QRectF(150, 900, 100, 100), // far down right
            current,
        };
        QCOMPARE(findNeighbor(current, candidates, Direction::Right), 0);
        QCOMPARE(findNeighbor(current, candidates, Direction::Left), 1);
        QCOMPARE(findNeighbor(current, candidates, Direction::Up), 2);
        QCOMPARE(findNeighbor(current, candidates, Direction::Down), 3);
        QCOMPARE(findNeighbor(current, {current}, Direction::Down), -1);
    }

    void neighborPrefersCone()
    {
        const QRectF current(0, 0, 100, 100);
        const QList<QRectF> candidates{
            QRectF(200, 600, 100, 100), // right but far below: outside the cone
            QRectF(700, 0, 100, 100), // further right but straight ahead
        };
        QCOMPARE(findNeighbor(current, candidates, Direction::Right), 1);
    }

    void fit()
    {
        const QRectF viewport(0, 0, 1920, 1080);
        const QRectF area(0, 0, 1920, 1040); // panel at the bottom
        const QRectF content(-2000, -1000, 6000, 3000);
        const Camera camera = fitCamera(content, viewport, area, 40, 0.05, 1.0);
        QVERIFY(camera.zoom < 1.0);
        QVERIFY(isFullyVisible(camera, content, viewport, area));
        // Small content is not magnified beyond the maximum.
        const Camera small = fitCamera(QRectF(0, 0, 100, 100), viewport, area, 40, 0.05, 1.0);
        QCOMPARE(small.zoom, 1.0);
        QVERIFY(isFullyVisible(small, QRectF(0, 0, 100, 100), viewport, area));
        // Clamped at the minimum.
        const Camera huge = fitCamera(QRectF(0, 0, 1e7, 1e7), viewport, area, 40, 0.05, 1.0);
        QCOMPARE(huge.zoom, 0.05);
    }

    void revealMinimal()
    {
        const QRectF viewport(1920, 0, 1920, 1080);
        const QRectF area = viewport;
        const Camera camera{QPointF(0, 0), 1.0};
        // Window just off the right edge.
        const QRectF window(800, -100, 400, 300);
        QVERIFY(!isFullyVisible(camera, window, viewport, area));
        const Camera revealed = revealCamera(camera, window, viewport, area, RevealMode::Minimal, 20);
        QVERIFY(isFullyVisible(revealed, window, viewport, area));
        // Only the horizontal position changes.
        QCOMPARE(revealed.center.y(), camera.center.y());
        // An already visible window does not move the camera.
        const QRectF visible(-100, -100, 200, 200);
        QCOMPARE(revealCamera(camera, visible, viewport, area, RevealMode::Minimal, 20).center, camera.center);
    }

    void revealLargeWindowShowsTopLeft()
    {
        const QRectF viewport(0, 0, 1000, 800);
        const Camera camera{QPointF(0, 0), 1.0};
        const QRectF window(5000, 5000, 3000, 2000);
        const Camera revealed = revealCamera(camera, window, viewport, viewport, RevealMode::Minimal, 0);
        QCOMPARE(revealed.canvasToScreen(window.topLeft(), viewport), viewport.topLeft());
    }

    void revealCenterFromZoomedOut()
    {
        const QRectF viewport(0, 0, 1000, 800);
        const QRectF area(0, 0, 1000, 760);
        const Camera camera{QPointF(0, 0), 0.2};
        const QRectF window(3000, 3000, 400, 300);
        const Camera revealed = revealCamera(camera, window, viewport, area, RevealMode::Center, 0, 1.0);
        QCOMPARE(revealed.zoom, 1.0);
        QCOMPARE(revealed.canvasToScreen(window.center(), viewport), area.center());
    }

    void freeTileSpot()
    {
        const QSizeF size(200, 120);
        const QList<QRectF> occupied{QRectF(-100, -60, 200, 120)};
        const QPointF spot = findFreeTileSpot(QPointF(0, 0), size, occupied, 20);
        QVERIFY(!QRectF(spot, size).intersects(occupied.first()));
        QCOMPARE(findFreeTileSpot(QPointF(1000, 1000), size, occupied, 20), QPointF(900, 940));
    }

    void freeWindowSpot()
    {
        const QSizeF size(800, 600);
        // Nothing in the way: stays where it is.
        QCOMPARE(findFreeWindowSpot(QPointF(100, 100), size, {}, 16), QPointF(100, 100));
        QCOMPARE(findFreeWindowSpot(QPointF(100, 100), size, {QRectF(1000, 0, 400, 400)}, 16), QPointF(100, 100));

        // On top of another window: right next to it, level with its middle.
        const QRectF other(100, 100, 800, 600);
        const QPointF spot = findFreeWindowSpot(QPointF(300, 200), size, {other}, 16);
        QCOMPARE(spot.x(), 100.0);
        QCOMPARE(std::abs(spot.y() - 100), 616.0);

        // A group far away does not attract the window.
        QCOMPARE(findFreeWindowSpot(QPointF(300, 200), size, {other, QRectF(9000, 9000, 800, 600)}, 16), spot);
    }

    void pushedWindowMovesTheLeast()
    {
        const QSizeF size(400, 300);
        QCOMPARE(findNearestFreeSpot(QPointF(100, 100), size, {QRectF(1000, 0, 400, 400)}, 16), QPointF(100, 100));

        // Mostly to the right of the window dropped onto it: pushed out to the right.
        const QRectF dropped(0, 0, 500, 500);
        QCOMPARE(findNearestFreeSpot(QPointF(400, 100), size, {dropped}, 16), QPointF(516, 100));
        // Sticking out below: pushed down.
        QCOMPARE(findNearestFreeSpot(QPointF(50, 450), size, {dropped}, 16), QPointF(50, 516));

        // Never onto a third window: past it, or the other way.
        const QPointF spot = findNearestFreeSpot(QPointF(400, 100), size, {dropped, QRectF(516, 0, 400, 600)}, 16);
        const QRectF rect(spot, size);
        QVERIFY(!rect.intersects(dropped.adjusted(-16, -16, 16, 16)));
        QVERIFY(!rect.intersects(QRectF(500, -16, 432, 632)));
    }

    void arrangedWindowsDoNotOverlap()
    {
        QCOMPARE(arrangeWindows({}, 16.0 / 9.0, 16), QList<QPointF>());
        // A pile of windows on top of each other, some far away.
        const QList<QRectF> windows{QRectF(0, 0, 800, 600), QRectF(20, 20, 1000, 700), QRectF(40, 40, 600, 400), QRectF(5000, 3000, 900, 500),
                                    QRectF(60, 60, 1920, 1080), QRectF(-3000, 200, 400, 900)};
        const QList<QPointF> spots = arrangeWindows(windows, 16.0 / 9.0, 16);
        QCOMPARE(spots.size(), windows.size());
        QRectF arranged;
        for (int i = 0; i < windows.size(); ++i) {
            const QRectF rect(spots[i], windows[i].size());
            for (int k = 0; k < i; ++k) {
                QVERIFY2(!rect.intersects(QRectF(spots[k], windows[k].size()).adjusted(-15, -15, 15, 15)), qPrintable(QStringLiteral("%1 and %2").arg(i).arg(k)));
            }
            arranged = arranged.isNull() ? rect : arranged.united(rect);
        }
        // Compact: much smaller than the scattered windows, roughly the screen's shape.
        QVERIFY(arranged.width() < 5000 && arranged.height() < 3000);
        QVERIFY(arranged.width() / arranged.height() > 0.8 && arranged.width() / arranged.height() < 3.5);
        // The window that was furthest left stays in the leftmost position of its row.
        const QRectF left(spots[5], windows[5].size());
        for (int i = 0; i < windows.size(); ++i) {
            if (std::abs(spots[i].y() + windows[i].height() / 2 - left.center().y()) < 1 && i != 5) {
                QVERIFY(spots[i].x() > left.x());
            }
        }
    }

    void windowsGrowAroundTheMiddle()
    {
        // Each window opens on top of the last one, like KWin does when the canvas follows.
        const QSizeF size(1000, 500);
        QList<QRectF> windows{QRectF(QPointF(-500, -250), size)};
        for (int i = 1; i < 25; ++i) {
            const QRectF rect(findFreeWindowSpot(windows.last().topLeft(), size, windows, 16), size);
            for (const QRectF &other : std::as_const(windows)) {
                QVERIFY(!other.intersects(rect));
            }
            windows.append(rect);
        }
        // All within a radius around the middle, not much larger than a disc of the same area.
        QPointF middle;
        for (const QRectF &rect : std::as_const(windows)) {
            middle += rect.center() / windows.size();
        }
        const qreal discRadius = std::sqrt(windows.size() * (size.width() + 16) * (size.height() + 16) / std::numbers::pi);
        for (const QRectF &rect : std::as_const(windows)) {
            const qreal distance = std::hypot(rect.center().x() - middle.x(), rect.center().y() - middle.y());
            QVERIFY2(distance < 1.3 * discRadius, qPrintable(QStringLiteral("%1 > %2").arg(distance).arg(discRadius)));
        }
    }

    void bounding()
    {
        QCOMPARE(boundingRect({}), QRectF());
        QCOMPARE(boundingRect({QRectF(0, 0, 10, 10), QRectF(-10, 5, 5, 20)}), QRectF(-10, 0, 20, 25));
    }
};

QTEST_GUILESS_MAIN(TestNavigation)
#include "test_navigation.moc"
