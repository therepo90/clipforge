#include "core/Snapping.h"

#include <QTest>

using clipforge::Snapping;

class SnappingTest : public QObject {
    Q_OBJECT

private slots:
    void snapsToTheClosestTargetInReach() { QCOMPARE(Snapping::snap(1'050, {1'000, 1'200}, 100), 1'000); }

    void keepsTheValueWhenNoTargetIsInReach() { QCOMPARE(Snapping::snap(1'500, {1'000, 1'200}, 100), 1'500); }
};

QTEST_GUILESS_MAIN(SnappingTest)
#include "Snapping.test.moc"
