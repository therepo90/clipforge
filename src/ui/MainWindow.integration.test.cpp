#include "ui/MainWindow.h"

#include "ui/FrameView.h"
#include "ui/TimelinePanel.h"
#include "ui/TimelineView.h"

#include <QDataStream>
#include <QMimeData>
#include <QTest>

#include <cstdlib>

using namespace clipforge;

namespace {

constexpr std::int64_t kSecond = 1'000'000;

QString fixture(const char* name) { return QStringLiteral(CLIPFORGE_FIXTURES_DIR "/") + QString::fromUtf8(name); }

// Drives the real window the way a user does: drops, clicks, drags and the reference editor's keys.
// Runs on Qt's offscreen platform (set by CTest), so it needs no display.
class Editor {
public:
    Editor() {
        window.resize(1600, 900);
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        window.importFiles({fixture("testsrc-2s-320x240.mp4")});
        view = window.findChild<TimelineView*>();
        canvas = window.findChild<FrameView*>();
    }

    // What dragging the first Clip Bin item onto the timeline delivers.
    void dropMedia(QPoint at) {
        QByteArray payload;
        QDataStream stream(&payload, QIODevice::WriteOnly);
        stream << qint32{0} << qint64{2 * kSecond};
        QMimeData mime;
        mime.setData(QString::fromLatin1(TimelineView::kMediaMimeType), payload);

        QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(view, &enter);
        QDragMoveEvent move(at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(view, &move);
        QDropEvent drop(QPointF(at), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(view, &drop);
    }

    void drag(QPoint from, QPoint to, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QTest::mousePress(view, Qt::LeftButton, modifiers, from);
        QTest::mouseMove(view, from + (to - from) / 2);
        QTest::mouseMove(view, to);
        QTest::mouseRelease(view, Qt::LeftButton, modifiers, to);
    }

    void key(int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        QTest::keyClick(&window, static_cast<Qt::Key>(key), modifiers);
    }

    const Timeline& timeline() const { return window.editor().timeline(); }

    MainWindow window{MainWindowOptions{.audioOutput = false}};
    TimelineView* view = nullptr;
    FrameView* canvas = nullptr;
};

} // namespace

class MainWindowIntegrationTest : public QObject {
    Q_OBJECT

private slots:
    void dropsMediaFromTheClipBinOntoTrackOne() {
        Editor editor;

        editor.dropMedia(editor.view->trackPoint(0, 0));

        QCOMPARE(editor.timeline().track(0).clips.size(), 1);
        QCOMPARE(editor.timeline().track(0).clips.at(0).startUs, 0);
        QCOMPARE(editor.timeline().durationUs(), 2 * kSecond);
    }

    void dropsAboveTheTopTrackOntoANewTrack() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));

        editor.dropMedia(editor.view->trackPoint(0, 1));

        QCOMPARE(editor.timeline().trackCount(), 2);
        QCOMPARE(editor.timeline().track(1).clips.size(), 1);
    }

    void showsTheFrameUnderThePlayhead() {
        Editor editor;

        editor.dropMedia(editor.view->trackPoint(0, 0));

        QTRY_VERIFY_WITH_TIMEOUT(editor.canvas->hasFrame(), 5000);
    }

    void movesThePlayheadByClickingTheRuler() {
        Editor editor;

        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::NoModifier, editor.view->rulerPoint(kSecond));

        QVERIFY(std::llabs(editor.window.editor().playheadUs() - kSecond) < kSecond / 10);
    }

    void splitsAtThePlayheadWithS() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::NoModifier, editor.view->rulerPoint(kSecond));

        editor.key(Qt::Key_S);

        QCOMPARE(editor.timeline().track(0).clips.size(), 2);
    }

    void undoesWithCtrlZAndRedoesWithCtrlY() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));

        editor.key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(editor.timeline().track(0).clips.size(), 0);

        editor.key(Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(editor.timeline().track(0).clips.size(), 1);
    }

    void deletesTheSelectedClipWithDelete() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::NoModifier, editor.view->trackPoint(kSecond, 0));

        editor.key(Qt::Key_Delete);

        QCOMPARE(editor.timeline().track(0).clips.size(), 0);
    }

    void movesAClipByDraggingIt() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));

        editor.drag(editor.view->trackPoint(kSecond, 0), editor.view->trackPoint(6 * kSecond, 0));

        const std::int64_t start = editor.timeline().track(0).clips.at(0).startUs;
        QVERIFY2(std::llabs(start - 5 * kSecond) < kSecond / 5, qPrintable(QString::number(start)));
    }

    void trimsAClipByDraggingItsEnd() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        editor.key(Qt::Key_Plus, Qt::ControlModifier);
        editor.key(Qt::Key_Plus, Qt::ControlModifier);

        // Ctrl turns snapping off, so the end lands where the mouse is.
        editor.drag(editor.view->trackPoint(2 * kSecond, 0), editor.view->trackPoint(kSecond, 0), Qt::ControlModifier);

        const std::int64_t duration = editor.timeline().track(0).clips.at(0).durationUs;
        QVERIFY2(std::llabs(duration - kSecond) < kSecond / 5, qPrintable(QString::number(duration)));
    }

    void playsAndPausesWithSpace() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));

        editor.key(Qt::Key_Space);
        QVERIFY(editor.window.isPlaying());
        QTRY_VERIFY_WITH_TIMEOUT(editor.window.editor().playheadUs() > 0, 2000);
        editor.key(Qt::Key_Space);

        QVERIFY(!editor.window.isPlaying());
    }

    void stopsAndReturnsWithCtrlAltSpace() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        editor.key(Qt::Key_Space);
        QTRY_VERIFY_WITH_TIMEOUT(editor.window.editor().playheadUs() > 0, 2000);

        editor.key(Qt::Key_Space, Qt::ControlModifier | Qt::AltModifier);

        QVERIFY(!editor.window.isPlaying());
        QCOMPARE(editor.window.editor().playheadUs(), 0);
    }

    void zoomsInWithCtrlPlus() {
        Editor editor;
        const double before = editor.view->pixelsPerSecond();

        editor.key(Qt::Key_Plus, Qt::ControlModifier);

        QVERIFY(editor.view->pixelsPerSecond() > before);
    }

    void stepsOneFrameWithCtrlRight() {
        Editor editor;

        editor.key(Qt::Key_Right, Qt::ControlModifier);

        QCOMPARE(editor.window.editor().playheadUs(), 33'334);
    }
};

QTEST_MAIN(MainWindowIntegrationTest)
#include "MainWindow.integration.test.moc"
