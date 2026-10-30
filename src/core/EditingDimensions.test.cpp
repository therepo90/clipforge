#include "core/EditingDimensions.h"

#include <QTest>

using namespace clipforge;

class EditingDimensionsTest : public QObject {
    Q_OBJECT

private slots:
    void startsWithRecordingDimensions() {
        const DimensionsPreset first = EditingDimensions::presets().first();

        QVERIFY(first.isRecordingDimensions());
        QCOMPARE(first.id, QString::fromLatin1(EditingDimensions::kRecordingDimensionsId));
    }

    void findsPresetsByIdAndSize() {
        QCOMPARE(EditingDimensions::fromId(QStringLiteral("1080p"))->size, QSize(1920, 1080));
        QCOMPARE(EditingDimensions::forSize({1080, 1920})->id, QStringLiteral("vertical"));
        QVERIFY(!EditingDimensions::forSize({1000, 999}).has_value());
        QVERIFY(!EditingDimensions::fromId(QStringLiteral("8k")).has_value());
    }

    void makesSidesEvenAndKeepsThemInRange() {
        QCOMPARE(EditingDimensions::valid({1281, 721}), QSize(1282, 722));
        QCOMPARE(EditingDimensions::valid({2, 100000}), QSize(EditingDimensions::kMinSide, EditingDimensions::kMaxSide));
    }

    void keepsTheAspectRatio() {
        QCOMPARE(EditingDimensions::heightFor(1280, {1920, 1080}), 720);
        QCOMPARE(EditingDimensions::widthFor(1920, {1080, 1920}), 1080);
    }
};

QTEST_GUILESS_MAIN(EditingDimensionsTest)
#include "EditingDimensions.test.moc"
