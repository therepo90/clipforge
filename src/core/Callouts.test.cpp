#include "core/Callouts.h"

#include <QTest>

using namespace clipforge;

class CalloutsTest : public QObject {
    Q_OBJECT

private slots:
    void namesEveryToolBothWays() {
        for (const CalloutShape shape : Callouts::all()) {
            QCOMPARE(Callouts::fromName(Callouts::name(shape)), std::optional<CalloutShape>(shape));
        }
        QCOMPARE(Callouts::fromName(QStringLiteral("blur")), std::optional<CalloutShape>(CalloutShape::Blur));
        QVERIFY(!Callouts::fromName(QStringLiteral("sparkles")).has_value());
    }

    void fadesInAndOutAtTheEnds() {
        Clip callout;
        callout.kind = ClipKind::Callout;
        callout.startUs = 1'000'000;
        callout.durationUs = 2'000'000;
        callout.callout.fadeInUs = 500'000;
        callout.callout.fadeOutUs = 500'000;

        QCOMPARE(Callouts::opacityAt(callout, 1'250'000), 0.5);
        QCOMPARE(Callouts::opacityAt(callout, 2'000'000), 1.0);
        QCOMPARE(Callouts::opacityAt(callout, 2'750'000), 0.5);
    }

    void keepsTextOnlyForTextTools() {
        QVERIFY(Callouts::hasText(CalloutShape::Text));
        QVERIFY(Callouts::hasText(CalloutShape::Ellipse));
        QVERIFY(!Callouts::hasText(CalloutShape::Blur));
        QVERIFY(!Callouts::hasText(CalloutShape::Spotlight));
    }
};

QTEST_GUILESS_MAIN(CalloutsTest)
#include "Callouts.test.moc"
