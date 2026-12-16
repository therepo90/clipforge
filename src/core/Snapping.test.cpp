#include "core/Snapping.h"

#include <QTest>

using clipforge::Snapping;

class SnappingTest : public QObject {
    Q_OBJECT

private slots:
    void snapsToTheClosestTargetInReach() { QCOMPARE(Snapping::snap(1'050, {1'000, 1'200}, 100), 1'000); }

    void keepsTheValueWhenNoTargetIsInReach() { QCOMPARE(Snapping::snap(1'500, {1'000, 1'200}, 100), 1'500); }

    void snapsAGroupByWhicheverEdgeIsClosest() {
        // Two clips dragged together: 100–200 and 300–400. The group's left edge (100) is 30 from 70, its right
        // edge (400) 50 from 450: the left edge wins.
        const auto result = Snapping::snapEdges({100, 200, 300, 400}, {70, 450}, 60);

        QVERIFY(result);
        QCOMPARE(result->offsetUs, -30);
        QCOMPARE(result->targetUs, 70);
    }

    void snapsAGroupByAnInnerEdgeToo() {
        const auto result = Snapping::snapEdges({100, 200, 300, 400}, {205}, 10);

        QVERIFY(result);
        QCOMPARE(result->offsetUs, 5);
    }

    void reportsNoSnapWhenNoEdgeIsInReach() { QVERIFY(!Snapping::snapEdges({100, 200}, {500}, 50)); }

    void takesTheWantedValueWhenItIsValid() {
        QCOMPARE(Snapping::reachable(0, 500, [](std::int64_t) { return true; }), 500);
    }

    void stopsRightAtTheObstacleMovingForward() {
        // A clip 100 long starting at value; a neighbour starts at 1'000: valid while value + 100 <= 1'000.
        const auto fits = [](std::int64_t start) { return start + 100 <= 1'000; };

        QCOMPARE(Snapping::reachable(0, 5'000, fits), 900);
    }

    void stopsRightAtTheObstacleMovingBack() {
        // A neighbour ends at 300.
        const auto fits = [](std::int64_t start) { return start >= 300; };

        QCOMPARE(Snapping::reachable(800, 0, fits), 300);
    }
};

QTEST_GUILESS_MAIN(SnappingTest)
#include "Snapping.test.moc"
