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

    void listsEveryToolOnceInTheGallery() {
        const QList<CalloutShape> tools = Callouts::all();
        QCOMPARE(tools.size(), 13);
        for (const CalloutShape shape : tools) {
            QCOMPARE(tools.count(shape), 1);
            QVERIFY(!Callouts::name(shape).isEmpty());
        }
    }

    void drawsASketchOnOverItsFirstMoments() {
        Clip sketch;
        sketch.kind = ClipKind::Callout;
        sketch.startUs = 1'000'000;
        sketch.durationUs = 3'000'000;
        sketch.callout = Callouts::defaults(CalloutShape::SketchArrow);

        QCOMPARE(Callouts::drawProgress(sketch, 1'000'000), 0.0);
        QCOMPARE(Callouts::drawProgress(sketch, 1'000'000 + Callouts::kSketchDrawUs / 2), 0.5);
        QCOMPARE(Callouts::drawProgress(sketch, 3'000'000), 1.0);
    }

    void drawsOtherToolsWholeAtOnce() {
        Clip arrow;
        arrow.kind = ClipKind::Callout;
        arrow.startUs = 1'000'000;
        arrow.durationUs = 3'000'000;
        arrow.callout = Callouts::defaults(CalloutShape::Arrow);

        QCOMPARE(Callouts::drawProgress(arrow, 1'000'000), 1.0);
    }

    void fadesEveryNewCalloutInAndOut() {
        for (const CalloutShape shape : Callouts::all()) {
            const CalloutStyle style = Callouts::defaults(shape);
            QCOMPARE(style.fadeInUs, Callouts::kDefaultFadeUs);
            QCOMPARE(style.fadeOutUs, Callouts::kDefaultFadeUs);
        }
    }

    void givesTailsOnlyToBubbles() {
        for (const CalloutShape shape : Callouts::all()) {
            const bool bubble = shape == CalloutShape::SpeechBubble || shape == CalloutShape::ThoughtBubble;
            QCOMPARE(Callouts::hasTail(shape), bubble);
        }
    }

    void keepsAHighlightSeeThroughUnderATheme() {
        CalloutStyle highlight = Callouts::defaults(CalloutShape::Highlight);
        const int alpha = highlight.fillColor.alpha();

        Callouts::applyTheme(highlight, Callouts::themes().at(1));

        QCOMPARE(highlight.fillColor.alpha(), alpha);
        QCOMPARE(highlight.fillColor.rgb(), Callouts::themes().at(1).fill.rgb());
    }
};

QTEST_GUILESS_MAIN(CalloutsTest)
#include "Callouts.test.moc"
