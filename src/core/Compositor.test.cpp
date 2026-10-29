#include "core/Callouts.h"
#include "core/Compositor.h"

#include <QPainter>
#include <QTest>

using namespace clipforge;

namespace {

constexpr QSize kCanvas(200, 100);

// Black left half, white right half: blurring across the middle mixes them.
QImage halves() {
    QImage frame(kCanvas, QImage::Format_RGBA8888);
    frame.fill(Qt::black);
    QPainter painter(&frame);
    painter.fillRect(QRect(100, 0, 100, 100), Qt::white);
    return frame;
}

Clip callout(CalloutShape shape, QRectF rect) {
    Clip clip;
    clip.kind = ClipKind::Callout;
    clip.durationUs = 5'000'000;
    clip.callout = Callouts::defaults(shape);
    clip.callout.rect = rect;
    clip.callout.fadeInUs = 0;
    clip.callout.fadeOutUs = 0;
    return clip;
}

int grey(const QImage& image, int x, int y) { return qGray(image.pixel(x, y)); }

// How many pixels differ from the plain grey frame (what a callout changed).
int changedPixels(const QImage& image) {
    int changed = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            changed += qAbs(grey(image, x, y) - 128) > 8 ? 1 : 0;
        }
    }
    return changed;
}

QImage plainGrey() {
    QImage frame(kCanvas, QImage::Format_RGBA8888);
    frame.fill(QColor(128, 128, 128));
    return frame;
}

} // namespace

class CompositorTest : public QObject {
    Q_OBJECT

private slots:
    void blursThePictureUnderTheBlurOnly() {
        const QImage blurred = Compositor::render(kCanvas, halves(), {callout(CalloutShape::Blur, {0.25, 0, 0.5, 1})}, 0);

        // Right at the edge between black and white, the blur mixes them; far from it nothing changed.
        QVERIFY2(grey(blurred, 99, 50) > 20, qPrintable(QString::number(grey(blurred, 99, 50))));
        QVERIFY2(grey(blurred, 101, 50) < 235, qPrintable(QString::number(grey(blurred, 101, 50))));
        QCOMPARE(grey(blurred, 5, 50), 0);
        QCOMPARE(grey(blurred, 195, 50), 255);
    }

    void darkensAroundTheSpotlight() {
        QImage white(kCanvas, QImage::Format_RGBA8888);
        white.fill(Qt::white);

        const QImage lit = Compositor::render(kCanvas, white, {callout(CalloutShape::Spotlight, {0.25, 0.25, 0.5, 0.5})}, 0);

        QCOMPARE(grey(lit, 100, 50), 255);
        QVERIFY(grey(lit, 5, 5) < 150);
    }

    void drawsTextInItsBox() {
        QImage black(kCanvas, QImage::Format_RGBA8888);
        black.fill(Qt::black);
        Clip text = callout(CalloutShape::Text, {0, 0, 1, 1});
        text.text = QStringLiteral("HELLO");
        text.callout.fillColor = Qt::transparent;
        text.callout.fontSize = 0.4;

        const QImage drawn = Compositor::render(kCanvas, black, {text}, 0);

        int lit = 0;
        for (int y = 0; y < kCanvas.height(); ++y) {
            for (int x = 0; x < kCanvas.width(); ++x) {
                lit += grey(drawn, x, y) > 128 ? 1 : 0;
            }
        }
        // Five letters 40 px high cover a few hundred pixels.
        QVERIFY2(lit > 200, qPrintable(QString::number(lit)));
    }

    void fadesACalloutIn() {
        QImage black(kCanvas, QImage::Format_RGBA8888);
        black.fill(Qt::black);
        Clip box = callout(CalloutShape::Highlight, {0, 0, 1, 1});
        box.callout.fillColor = Qt::white;
        box.callout.fadeInUs = 1'000'000;

        const QImage half = Compositor::render(kCanvas, black, {box}, 500'000);

        QVERIFY(grey(half, 100, 50) > 100 && grey(half, 100, 50) < 160);
    }

    void drawsEveryToolOverAPlainFrame() {
        // Every tool but the effects leaves a mark on a flat grey picture (blur changes nothing on a flat one).
        for (const CalloutShape shape : Callouts::all()) {
            if (shape == CalloutShape::Blur) {
                continue;
            }
            Clip clip = callout(shape, Callouts::defaults(shape).rect);
            clip.text = Callouts::defaultText(shape);
            const QImage drawn = Compositor::render(kCanvas, plainGrey(), {clip}, 2'000'000);
            QVERIFY2(changedPixels(drawn) > 30, qPrintable(Callouts::name(shape)));
        }
    }

    void drawsNothingOfASketchBeforeItStarts() {
        const Clip sketch = callout(CalloutShape::SketchCircle, {0.2, 0.2, 0.6, 0.6});

        QCOMPARE(changedPixels(Compositor::render(kCanvas, plainGrey(), {sketch}, 0)), 0);
        const int half = changedPixels(Compositor::render(kCanvas, plainGrey(), {sketch}, Callouts::kSketchDrawUs / 2));
        const int whole = changedPixels(Compositor::render(kCanvas, plainGrey(), {sketch}, Callouts::kSketchDrawUs));
        QVERIFY2(half > 0 && half < whole, qPrintable(QStringLiteral("%1 / %2").arg(half).arg(whole)));
    }

    void pointsABubbleTailWhereItIsSet() {
        CalloutStyle style = Callouts::defaults(CalloutShape::SpeechBubble);
        style.rect = {0.1, 0.1, 0.4, 0.2};
        style.tail = {0.5, 2.0};

        // Half the bubble's width across, two of its heights down, on a 200x100 canvas.
        QCOMPARE(Compositor::tailPoint(style, QRectF(0, 0, 200, 100)), QPointF(60, 50));
    }

    void fitsAWideCanvasInATallFrameOverABlurredCopy() {
        QImage wide(QSize(160, 90), QImage::Format_RGBA8888);
        wide.fill(Qt::white);

        const QImage frame = Compositor::fillFrame(wide, QSize(90, 160));

        QCOMPARE(frame.size(), QSize(90, 160));
        // The canvas in the middle stays as it is; above it is the dimmed copy, not black and not full white.
        QCOMPARE(grey(frame, 45, 80), 255);
        QVERIFY2(grey(frame, 45, 5) > 60 && grey(frame, 45, 5) < 230, qPrintable(QString::number(grey(frame, 45, 5))));
    }

    void fillsAroundTheCanvasFromTheBackdropWithoutCallouts() {
        QImage canvasWithCallouts(QSize(160, 90), QImage::Format_RGBA8888);
        canvasWithCallouts.fill(Qt::white);
        QImage video(QSize(160, 90), QImage::Format_RGBA8888);
        video.fill(Qt::black);

        const QImage frame = Compositor::fillFrame(canvasWithCallouts, QSize(90, 160), video);

        QCOMPARE(grey(frame, 45, 5), 0);
        QCOMPARE(grey(frame, 45, 80), 255);
    }

    void leavesACanvasOfTheFrameSizeAlone() {
        const QImage canvas = halves();

        QCOMPARE(Compositor::fillFrame(canvas, canvas.size()), canvas);
    }

    void reachesTheBubbleTailWithTheBubble() {
        Clip bubble = callout(CalloutShape::SpeechBubble, {0.1, 0.1, 0.4, 0.2});
        bubble.callout.tail = {0.5, 3.0};
        bubble.callout.shadow = false;

        const QImage drawn = Compositor::render(kCanvas, plainGrey(), {bubble}, 2'000'000);

        // The tail runs straight down from the bubble's centre (60, 20) to (60, 70); far to the side nothing is drawn.
        QVERIFY2(qAbs(grey(drawn, 60, 45) - 128) > 8, qPrintable(QString::number(grey(drawn, 60, 45))));
        QCOMPARE(grey(drawn, 190, 90), 128);
    }
};

QTEST_MAIN(CompositorTest)
#include "Compositor.test.moc"
