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
};

QTEST_MAIN(CompositorTest)
#include "Compositor.test.moc"
