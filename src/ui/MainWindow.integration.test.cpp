#include "ui/MainWindow.h"

#include "automation/PipeConnection.h"
#include "core/AudioEnvelope.h"
#include "core/EditingDimensions.h"
#include "ui/AudioPanel.h"
#include "ui/AutomationController.h"
#include "ui/CalloutsPanel.h"
#include "ui/ClaudeSetupDialog.h"
#include "ui/EditingDimensionsDialog.h"
#include "ui/ClipBinPanel.h"
#include "ui/FrameView.h"
#include "ui/LibraryPanel.h"
#include "ui/PreviewPanel.h"
#include "ui/ProduceDialog.h"
#include "ui/TimelinePanel.h"
#include "ui/TimelineView.h"

#include "media/MediaProbe.h"

#include <QComboBox>
#include <QDataStream>
#include <QFileInfo>
#include <QJsonArray>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QUuid>
#include <QtConcurrent/QtConcurrentRun>
#include <QMimeData>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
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
        stream << fixture("testsrc-2s-320x240.mp4") << qint64{2 * kSecond};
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

    // A playhead selection from the playhead to ten frames right of it (Shift+Right moves the red handle).
    void selectTenFrames() {
        for (int frame = 0; frame < 10; ++frame) {
            key(Qt::Key_Right, Qt::ShiftModifier);
        }
        QVERIFY(!window.editor().range().isEmpty());
    }

    const Timeline& timeline() const { return window.editor().timeline(); }

    // What dropping Clip Bin tiles (dragged from a tile list) on a widget delivers.
    static void dropTiles(QWidget* target, const QStringList& paths) {
        QByteArray payload;
        QDataStream stream(&payload, QIODevice::WriteOnly);
        stream << paths.first() << qint64{2 * kSecond} << paths;
        QMimeData mime;
        mime.setData(QString::fromLatin1(TimelineView::kMediaMimeType), payload);
        const QPoint at = target->rect().center();
        QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(target, &enter);
        QDragMoveEvent move(at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(target, &move);
        QDropEvent drop(QPointF(at), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(target, &drop);
        // The bin applies drops once the drag is over.
        QCoreApplication::processEvents();
    }

    // A Clip Bin group header (or the Ungrouped one for "") or the New group zone.
    QToolButton* binButton(const QString& objectName, const QString& group = {}) {
        for (QToolButton* button : window.findChild<ClipBinPanel*>()->findChildren<QToolButton*>(objectName)) {
            if (objectName != QStringLiteral("groupHeader") || button->property("clipBinGroup").toString() == group) {
                return button;
            }
        }
        return nullptr;
    }

    // Clicks a tab under the tool panel (Clip Bin, Library, Callouts, Audio...).
    void showTab(const QString& name) {
        for (QToolButton* tab : window.findChildren<QToolButton*>(QStringLiteral("toolTab"))) {
            if (tab->text() == name) {
                tab->click();
                return;
            }
        }
        QFAIL(qPrintable(QStringLiteral("no tab %1").arg(name)));
    }

    // Clicks a button of the Audio tab by its text.
    void clickAudioButton(const QString& text) {
        for (QToolButton* button : window.findChild<AudioPanel*>()->findChildren<QToolButton*>()) {
            if (button->text() == text) {
                button->click();
                return;
            }
        }
        QFAIL(qPrintable(QStringLiteral("no audio button %1").arg(text)));
    }

    // Preferences and recent projects go to a throwaway file, never to the user's settings.
    QTemporaryDir settingsDir;
    // No autosave timer: tests that autosave call autosave() with a throwaway folder.
    MainWindow window{MainWindowOptions{.audioOutput = false,
                                        .settingsFile = settingsDir.filePath(QStringLiteral("settings.ini")),
                                        .autosaveIntervalMs = 0,
                                        .autosaveFolder = settingsDir.filePath(QStringLiteral("Autosave"))}};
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

    void dropsClipBinTilesOnAFoldedGroupsHeader() {
        Editor editor;
        auto* bin = editor.window.findChild<ClipBinPanel*>();
        const QString clip = fixture("testsrc-2s-320x240.mp4");
        bin->createGroup(QStringLiteral("Shots"));
        editor.binButton(QStringLiteral("groupHeader"), QStringLiteral("Shots"))->click();  // fold it

        Editor::dropTiles(editor.binButton(QStringLiteral("groupHeader"), QStringLiteral("Shots")), {clip});

        QCOMPARE(bin->groupOf(clip), QStringLiteral("Shots"));
    }

    void makesANewGroupFromTilesDroppedOnTheNewGroupZone() {
        Editor editor;
        auto* bin = editor.window.findChild<ClipBinPanel*>();
        const QString clip = fixture("testsrc-2s-320x240.mp4");

        Editor::dropTiles(editor.binButton(QStringLiteral("newGroupZone")), {clip});

        QCOMPARE(bin->groups().size(), 1);
        QCOMPARE(bin->groupOf(clip), bin->groups().first().name);
    }

    void takesTilesOutOfAGroupOnTheUngroupedHeader() {
        Editor editor;
        auto* bin = editor.window.findChild<ClipBinPanel*>();
        const QString clip = fixture("testsrc-2s-320x240.mp4");
        bin->createGroup(QStringLiteral("Shots"), {clip});

        // Every file is grouped, yet Ungrouped stays as a place to drop on.
        Editor::dropTiles(editor.binButton(QStringLiteral("groupHeader"), QString()), {clip});

        QCOMPARE(bin->groupOf(clip), QString());
    }

    void turnsTheTimelineToAudioEditingWithTheAudioTab() {
        Editor editor;

        editor.showTab(QStringLiteral("Audio"));
        QVERIFY(editor.view->audioMode());
        editor.showTab(QStringLiteral("Clip Bin"));

        QVERIFY(!editor.view->audioMode());
    }

    void addsAnAudioPointByDoubleClickingTheVolumeLine() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        const ClipId id = editor.timeline().track(0).clips.at(0).id;
        editor.showTab(QStringLiteral("Audio"));

        const QPoint onLine = editor.view->volumeLinePoint(id, kSecond);
        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::NoModifier, onLine);
        QTest::mouseDClick(editor.view, Qt::LeftButton, Qt::NoModifier, onLine);

        const QVector<AudioPoint>& points = editor.timeline().clip(id)->audio.points;
        QCOMPARE(points.size(), 1);
        QVERIFY(std::llabs(points.first().sourceUs - kSecond) < kSecond / 10);
        QCOMPARE(points.first().volume, 1.0);
    }

    void lowersTheVolumeByDraggingAnAudioPointDown() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        const ClipId id = editor.timeline().track(0).clips.at(0).id;
        editor.showTab(QStringLiteral("Audio"));
        const QPoint onLine = editor.view->volumeLinePoint(id, kSecond);
        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::NoModifier, onLine);
        QTest::mouseDClick(editor.view, Qt::LeftButton, Qt::NoModifier, onLine);

        const QPoint point = editor.view->audioPointPosition(id, 0);
        // A fifth of the track: the volume scale grows with the track's height.
        editor.drag(point, point + QPoint(0, editor.view->trackHeight() / 5));

        const QVector<AudioPoint>& points = editor.timeline().clip(id)->audio.points;
        QCOMPARE(points.size(), 1);
        QVERIFY2(points.first().volume < 0.8, qPrintable(QString::number(points.first().volume)));
        // One drag is one undo step.
        editor.key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(editor.timeline().clip(id)->audio.points.first().volume, 1.0);
    }

    void raisesTheSelectedClipsVolumeFromTheAudioTab() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        const ClipId id = editor.timeline().track(0).clips.at(0).id;
        editor.showTab(QStringLiteral("Audio"));
        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::NoModifier, editor.view->trackPoint(kSecond, 0) - QPoint(0, 26));
        QVERIFY(editor.window.editor().selection().contains(id));

        editor.clickAudioButton(QStringLiteral("Volume up"));

        QCOMPARE(AudioEnvelope::volumeAt(editor.timeline().clip(id)->audio.points, kSecond), AudioEnvelope::kVolumeUpFactor);
    }

    void stillMovesClipsInAudioEditing() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        editor.showTab(QStringLiteral("Audio"));

        // The clip's title bar is away from the volume line.
        const QPoint title = editor.view->trackPoint(kSecond, 0) - QPoint(0, 26);
        editor.drag(title, title + (editor.view->trackPoint(3 * kSecond, 0) - editor.view->trackPoint(kSecond, 0)));

        QVERIFY(std::llabs(editor.timeline().track(0).clips.at(0).startUs - 2 * kSecond) < kSecond / 5);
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

    void snapsAGroupOfClipsByTheEdgeOfAClipNotUnderTheMouse() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));           // A: 0–2 s
        editor.dropMedia(editor.view->trackPoint(4 * kSecond, 0)); // B: 4–6 s
        editor.window.findChild<QToolButton*>(QStringLiteral("addTrackButton"))->click();
        editor.dropMedia(editor.view->trackPoint(9 * kSecond, 1)); // C on Track 2: 9–11 s
        QCOMPARE(editor.timeline().trackCount(), 2);
        const ClipId a = editor.timeline().track(0).clips.at(0).id;
        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::NoModifier, editor.view->trackPoint(kSecond, 0));
        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::ShiftModifier, editor.view->trackPoint(5 * kSecond, 0));
        QCOMPARE(editor.window.editor().selection().size(), 2);

        // Grab B and move the pair so that A's start comes 5 px short of C's start.
        const QPoint from = editor.view->trackPoint(5 * kSecond, 0);
        editor.drag(from, editor.view->trackPoint(14 * kSecond, 0) - QPoint(5, 0));

        QCOMPARE(editor.timeline().clip(a)->startUs, 9 * kSecond);
    }

    void stopsAMovedClipRightAtTheNeighbourInItsWay() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));           // A: 0–2 s
        editor.dropMedia(editor.view->trackPoint(5 * kSecond, 0)); // B: 5–7 s
        const ClipId a = editor.timeline().track(0).clips.at(0).id;

        // Dragged far into B: A stops touching it, with no gap.
        editor.drag(editor.view->trackPoint(kSecond, 0), editor.view->trackPoint(6500 * kSecond / 1000, 0));

        QCOMPARE(editor.timeline().clip(a)->endUs(), 5 * kSecond);
    }

    void snapsTheEndOfADroppedClip() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(5 * kSecond, 0)); // 5–7 s
        editor.window.findChild<QToolButton*>(QStringLiteral("addTrackButton"))->click();

        // A 2 s clip dropped on a new track at 2.8 s: its end (4.8 s) snaps to 5 s.
        editor.dropMedia(editor.view->trackPoint(2800 * kSecond / 1000, 1));

        QCOMPARE(editor.timeline().track(1).clips.at(0).startUs, 3 * kSecond);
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

    void importsFilesDroppedOnTheWindow() {
        Editor editor;
        QMimeData mime;
        mime.setUrls({QUrl::fromLocalFile(fixture("testsrc-2s-320x240.mp4"))});
        const QPoint centre = editor.window.rect().center();

        QDragEnterEvent enter(centre, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&editor.window, &enter);
        QDropEvent drop(QPointF(centre), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&editor.window, &drop);

        // The file was already imported by the fixture setup; a second drop does not duplicate it.
        QCOMPARE(editor.window.findChild<QListWidget*>(QStringLiteral("clipBin"))->count(), 1);
    }

    void addsFilesDroppedOnTheTimeline() {
        Editor editor;
        QMimeData mime;
        mime.setUrls({QUrl::fromLocalFile(fixture("testsrc-2s-320x240.mp4"))});
        const QPoint at = editor.view->trackPoint(kSecond, 0);

        QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(editor.view, &enter);
        QDragMoveEvent move(at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(editor.view, &move);
        QDropEvent drop(QPointF(at), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(editor.view, &drop);

        QCOMPARE(editor.timeline().track(0).clips.size(), 1);
    }

    void previewsAClipBinClipAndPlaysIt() {
        Editor editor;

        editor.window.previewMedia(*MediaProbe().probe(fixture("testsrc-2s-320x240.mp4")).info);
        QVERIFY(editor.window.isPreviewingMedia());
        QTRY_VERIFY_WITH_TIMEOUT(editor.canvas->hasFrame(), 5000);
        editor.key(Qt::Key_Space);

        QTRY_VERIFY_WITH_TIMEOUT(editor.window.shownPositionUs() > 0, 2000);
        // The timeline's own playhead stays where it was.
        QCOMPARE(editor.window.editor().playheadUs(), 0);
        editor.key(Qt::Key_Space);
    }

    void previewsAClipDoubleClickedInTheClipBin() {
        Editor editor;
        auto* bin = editor.window.findChild<QListWidget*>(QStringLiteral("clipBin"));
        const QPoint item = bin->visualItemRect(bin->item(0)).center();

        // A real double-click: the first click, then the second one that the system reports as a double-click.
        QTest::mouseClick(bin->viewport(), Qt::LeftButton, Qt::NoModifier, item);
        QTest::mouseDClick(bin->viewport(), Qt::LeftButton, Qt::NoModifier, item);

        QVERIFY(editor.window.isPreviewingMedia());
        QTRY_VERIFY_WITH_TIMEOUT(editor.canvas->hasFrame(), 5000);
    }

    void returnsToTheTimelineWhenTheTimelineIsUsed() {
        Editor editor;
        editor.window.previewMedia(*MediaProbe().probe(fixture("testsrc-2s-320x240.mp4")).info);

        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::NoModifier, editor.view->rulerPoint(kSecond));

        QVERIFY(!editor.window.isPreviewingMedia());
    }

    void savesAndReopensAProject() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        QTemporaryDir directory;
        const QString path = directory.filePath(QStringLiteral("demo.cfproj"));
        QVERIFY(editor.window.hasUnsavedChanges());

        QCOMPARE(editor.window.saveProject(path), QString());
        QVERIFY(!editor.window.hasUnsavedChanges());
        editor.window.newProject();
        QCOMPARE(editor.timeline().track(0).clips.size(), 0);
        QCOMPARE(editor.window.openProject(path), QString());

        QCOMPARE(editor.timeline().track(0).clips.size(), 1);
        QCOMPARE(editor.window.findChild<QListWidget*>(QStringLiteral("clipBin"))->count(), 1);
        QVERIFY(editor.window.windowTitle().startsWith(QStringLiteral("demo")));
        QCOMPARE(editor.window.recentProjects().value(0), path);
    }

    void namesTheShortcutInEveryTooltip() {
        Editor editor;

        const QList<QAction*> actions = editor.window.actions();

        const auto split = std::find_if(actions.begin(), actions.end(), [](QAction* a) { return a->text() == QStringLiteral("Split"); });
        QVERIFY(split != actions.end());
        QVERIFY((*split)->toolTip().contains(QStringLiteral("S")));
        const QList<ShortcutGroup> groups = editor.window.shortcutGroups();
        QVERIFY(std::any_of(groups.begin(), groups.end(), [](const ShortcutGroup& g) {
            return std::any_of(g.rows.begin(), g.rows.end(), [](const auto& row) { return row.first == QStringLiteral("Split all"); });
        }));
    }

    void disablesATrackWithItsEye() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        // The eye sits in the track header, left of the padlock.
        const QPoint eye(130 - 56 + 9, editor.view->trackPoint(0, 0).y());

        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::NoModifier, eye);

        QVERIFY(!editor.timeline().track(0).enabled);
        QVERIFY(!editor.timeline().videoClipAt(kSecond).has_value());
    }

    void jumpsWhereTheScrubberIsClicked() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        auto* scrubber = editor.window.findChild<QSlider*>(QStringLiteral("scrubber"));

        QTest::mouseClick(scrubber, Qt::LeftButton, Qt::NoModifier, QPoint(scrubber->width() * 3 / 4, scrubber->height() / 2));

        // A quarter of the way from the end of the 2 s clip, give or take the handle's width.
        const std::int64_t position = editor.window.editor().playheadUs();
        QVERIFY2(position > 1'200'000 && position < 1'800'000, qPrintable(QString::number(position)));
    }

    void addsABlurFromTheCalloutsGallery() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        const auto buttons = editor.window.findChildren<QToolButton*>(QStringLiteral("galleryButton"));
        const auto blur = std::find_if(buttons.begin(), buttons.end(), [](QToolButton* b) { return b->text() == QStringLiteral("Blur"); });
        QVERIFY(blur != buttons.end());

        (*blur)->click();

        const QVector<Clip> callouts = editor.timeline().calloutsAt(kSecond / 2);
        QCOMPARE(callouts.size(), 1);
        QCOMPARE(callouts.at(0).callout.shape, CalloutShape::Blur);
    }

    void movesACalloutByDraggingItOnThePreview() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        editor.key(Qt::Key_C);
        const ClipId id = editor.timeline().calloutsAt(0).at(0).id;
        const QRectF before = editor.timeline().clip(id)->callout.rect;

        const QPoint from = editor.canvas->canvasPoint(before.center());
        const QPoint to = editor.canvas->canvasPoint(before.center() - QPointF(0.1, 0.2));
        QTest::mousePress(editor.canvas, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(editor.canvas, (from + to) / 2);
        QTest::mouseMove(editor.canvas, to);
        QTest::mouseRelease(editor.canvas, Qt::LeftButton, Qt::NoModifier, to);

        const QRectF after = editor.timeline().clip(id)->callout.rect;
        QVERIFY2(std::abs(after.x() - (before.x() - 0.1)) < 0.02, qPrintable(QString::number(after.x())));
        QVERIFY2(std::abs(after.y() - (before.y() - 0.2)) < 0.02, qPrintable(QString::number(after.y())));
        QCOMPARE(after.size(), before.size());
    }

    void resizesACalloutByItsHandle() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        editor.key(Qt::Key_C);
        const ClipId id = editor.timeline().calloutsAt(0).at(0).id;
        const QRectF before = editor.timeline().clip(id)->callout.rect;

        // The bottom-right corner handle, dragged further out.
        const QPoint from = editor.canvas->canvasPoint(before.bottomRight());
        const QPoint to = editor.canvas->canvasPoint(before.bottomRight() + QPointF(0.05, 0.1));
        QTest::mousePress(editor.canvas, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(editor.canvas, to);
        QTest::mouseRelease(editor.canvas, Qt::LeftButton, Qt::NoModifier, to);

        const QRectF after = editor.timeline().clip(id)->callout.rect;
        QCOMPARE(after.topLeft(), before.topLeft());
        QVERIFY2(after.height() > before.height() + 0.07, qPrintable(QString::number(after.height())));
    }

    void groupsClipBinFilesAndKeepsTheGroupsInTheProject() {
        Editor editor;
        auto* bin = editor.window.findChild<ClipBinPanel*>();
        const QString clip = fixture("testsrc-2s-320x240.mp4");

        QVERIFY(bin->createGroup(QStringLiteral("B-roll"), {clip}));
        QCOMPARE(bin->groupOf(clip), QStringLiteral("B-roll"));
        QVERIFY(!bin->createGroup(QStringLiteral("B-roll")));
        QVERIFY(bin->renameGroup(QStringLiteral("B-roll"), QStringLiteral("Shots")));

        QTemporaryDir directory;
        const QString path = directory.filePath(QStringLiteral("groups.cfproj"));
        QCOMPARE(editor.window.saveProject(path), QString());
        editor.window.newProject();
        QCOMPARE(editor.window.openProject(path), QString());

        QCOMPARE(bin->groupOf(clip), QStringLiteral("Shots"));
        bin->deleteGroup(QStringLiteral("Shots"));
        QCOMPARE(bin->groupOf(clip), QString());
        QCOMPARE(bin->paths().size(), 1);
    }

    void addsLibraryMediaToTheTimelineAndClipBin() {
        QTemporaryDir settings;
        // The fixtures folder stands in for the Library: one video, one still, one file that is not media.
        MainWindow window{MainWindowOptions{.audioOutput = false,
                                            .settingsFile = settings.filePath(QStringLiteral("settings.ini")),
                                            .libraryFolder = QStringLiteral(CLIPFORGE_FIXTURES_DIR),
                                            .autosaveIntervalMs = 0}};
        auto* library = window.findChild<LibraryPanel*>();
        QCOMPARE(library->paths().size(), 2);
        // Sorted into sections by type.
        QCOMPARE(library->paths(MediaType::Video), QStringList{fixture("testsrc-2s-320x240.mp4")});
        QCOMPARE(library->paths(MediaType::Image), QStringList{fixture("still-320x180.jpg")});
        QVERIFY(library->paths(MediaType::Audio).isEmpty());
        const QString video = fixture("testsrc-2s-320x240.mp4");
        QVERIFY(library->paths().contains(video));
        auto* view = window.findChild<TimelineView*>();
        window.resize(1600, 900);
        window.show();

        QByteArray payload;
        QDataStream stream(&payload, QIODevice::WriteOnly);
        stream << video << qint64{2 * kSecond};
        QMimeData mime;
        mime.setData(QString::fromLatin1(TimelineView::kMediaMimeType), payload);
        const QPoint at = view->trackPoint(0, 0);
        QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(view, &enter);
        QDragMoveEvent move(at, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(view, &move);
        QDropEvent drop(QPointF(at), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(view, &drop);

        QCOMPARE(window.editor().timeline().track(0).clips.size(), 1);
        QCOMPARE(window.findChild<ClipBinPanel*>()->paths().size(), 1);
    }

    void stepsOneFrameWithCtrlRight() {
        Editor editor;

        editor.key(Qt::Key_Right, Qt::ControlModifier);

        QCOMPARE(editor.window.editor().playheadUs(), 33'334);
    }

    void scrollsTheTimelineWhenTheRightArrowLeavesTheView() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        editor.key(Qt::Key_F11, Qt::ControlModifier); // zoom to max: 10 px per frame
        const int visibleFrames = editor.view->visibleContentWidth() / 10;

        for (int frame = 0; frame < visibleFrames + 5; ++frame) {
            editor.key(Qt::Key_Right);
        }

        QVERIFY(editor.view->scrollX() > 0);
        const int x = editor.view->trackPoint(editor.window.editor().playheadUs(), 0).x();
        QVERIFY2(x > 130 && x < editor.view->width(), qPrintable(QString::number(x)));
    }

    void playsOnlyThePlayheadSelection() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        // Red handle 10 frames right of the playhead (Shift+Right), then play.
        for (int frame = 0; frame < 10; ++frame) {
            editor.key(Qt::Key_Right, Qt::ShiftModifier);
        }
        const TimeRange range = editor.window.editor().range();
        QVERIFY(!range.isEmpty());

        // The playhead sits on the red handle: Space plays from the green one.
        QCOMPARE(editor.window.editor().playheadUs(), range.endUs);

        editor.key(Qt::Key_Space);

        QVERIFY(editor.window.isPlaying());
        QVERIFY(editor.window.editor().playheadUs() < range.endUs);
        QTRY_VERIFY_WITH_TIMEOUT(!editor.window.isPlaying(), 3000);
        QCOMPARE(editor.window.editor().playheadUs(), range.endUs);
        // The selection is still there, so Space plays it again.
        QCOMPARE(editor.window.editor().range().startUs, range.startUs);
        QCOMPARE(editor.window.editor().range().endUs, range.endUs);
        editor.key(Qt::Key_Space);
        QVERIFY(editor.window.isPlaying());
        QTRY_VERIFY_WITH_TIMEOUT(!editor.window.isPlaying(), 3000);
        QCOMPARE(editor.window.editor().range().endUs, range.endUs);
    }

    void keepsThePlayheadSelectionWhenTheRulerIsClicked() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        editor.selectTenFrames();
        const TimeRange range = editor.window.editor().range();

        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::NoModifier, editor.view->rulerPoint(3 * kSecond / 2));

        QVERIFY(std::llabs(editor.window.editor().playheadUs() - 3 * kSecond / 2) < kSecond / 10);
        QCOMPARE(editor.window.editor().range().startUs, range.startUs);
        QCOMPARE(editor.window.editor().range().endUs, range.endUs);
    }

    void keepsThePlayheadSelectionWhileDraggingThePlayhead() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        editor.selectTenFrames();
        const TimeRange range = editor.window.editor().range();
        // Zoomed in, so the press lands on the ruler and not on the red handle.
        for (int step = 0; step < 6; ++step) {
            editor.key(Qt::Key_Plus, Qt::ControlModifier);
        }

        editor.drag(editor.view->rulerPoint(kSecond), editor.view->rulerPoint(3 * kSecond / 2));

        QVERIFY(editor.window.editor().playheadUs() > kSecond);
        QCOMPARE(editor.window.editor().range().startUs, range.startUs);
        QCOMPARE(editor.window.editor().range().endUs, range.endUs);
    }

    void keepsThePlayheadSelectionWhenTheScrubberIsClicked() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        editor.selectTenFrames();
        const TimeRange range = editor.window.editor().range();
        auto* scrubber = editor.window.findChild<QSlider*>(QStringLiteral("scrubber"));

        QTest::mouseClick(scrubber, Qt::LeftButton, Qt::NoModifier, QPoint(scrubber->width() * 3 / 4, scrubber->height() / 2));

        QVERIFY(editor.window.editor().playheadUs() > range.endUs);
        QCOMPARE(editor.window.editor().range().startUs, range.startUs);
        QCOMPARE(editor.window.editor().range().endUs, range.endUs);
    }

    void clearsThePlayheadSelectionByClickingEmptyTrackSpace() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        editor.selectTenFrames();

        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::NoModifier, editor.view->trackPoint(3 * kSecond, 0));

        QVERIFY(editor.window.editor().range().isEmpty());
    }

    void setsUpClaudeDesktopFromTheHelpDialog() {
        QTemporaryDir folder;
        const QString config = folder.filePath(QStringLiteral("Claude/claude_desktop_config.json"));
        // Any existing file stands in for sillyclipforge-mcp.exe.
        const QString mcp = QStringLiteral(CLIPFORGE_FIXTURES_DIR "/README.md");
        ClaudeSetupDialog dialog(mcp, {config});
        QVERIFY(!dialog.isSetUp());
        QVERIFY(dialog.findChild<QLabel*>(QStringLiteral("claudeGuide"))->text().contains(QStringLiteral("sillyclipforge-mcp")));

        QCOMPARE(dialog.addToClaudeDesktop(), QString());

        QVERIFY(dialog.isSetUp());
        QVERIFY(dialog.findChild<QLabel*>(QStringLiteral("claudeStatus"))->text().contains(QStringLiteral("set up")));
    }

    void producesWithTheChosenQuality() {        ProduceDialog dialog(QStringLiteral("test"), QSize(1280, 720));
        auto* video = dialog.findChild<QComboBox*>(QStringLiteral("videoQuality"));
        auto* rate = dialog.findChild<QComboBox*>(QStringLiteral("frameRate"));
        auto* audio = dialog.findChild<QComboBox*>(QStringLiteral("audioQuality"));
        QVERIFY(video->itemText(0).contains(QStringLiteral("Automatic")));
        video->setCurrentIndex(video->findData(qlonglong{20'000'000}));
        rate->setCurrentIndex(rate->findData(60));
        audio->setCurrentIndex(audio->findData(320'000));

        ExportSettings settings;
        dialog.applyQuality(settings);

        QCOMPARE(settings.videoBitRate, 20'000'000);
        QCOMPARE(settings.framesPerSecond, 60);
        QCOMPARE(settings.audioBitRate, 320'000);
    }

    void namesTheAutomaticVideoRateOfThePreset() {
        ProduceDialog dialog(QStringLiteral("test"), QSize(1920, 1080));
        auto* video = dialog.findChild<QComboBox*>(QStringLiteral("videoQuality"));
        // The first preset is the editing dimensions: 0.12 bits per pixel per frame at 30 fps.
        QVERIFY2(video->itemText(0).contains(QStringLiteral("7.5 Mbit/s")), qPrintable(video->itemText(0)));
        ExportSettings settings;
        settings.videoBitRate = 0;

        dialog.applyQuality(settings);

        QCOMPARE(settings.videoBitRate, 0);
    }

    void makesTracksFillATallTimeline() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        editor.view->resize(editor.view->width(), 300);
        const int before = editor.view->trackHeight();

        editor.view->resize(editor.view->width(), 600);

        QVERIFY2(editor.view->trackHeight() > before, qPrintable(QString::number(editor.view->trackHeight())));
        QCOMPARE(editor.view->maxScrollY(), 0);
    }

    void snapsThePlayheadToAClipEdgeWhileDraggingIt() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));
        // Two pixels past the clip's end (2 s), within the snapping distance.
        const QPoint end = editor.view->rulerPoint(2 * kSecond);

        editor.drag(editor.view->rulerPoint(kSecond / 2), end + QPoint(2, 0));

        QCOMPARE(editor.window.editor().playheadUs(), 2 * kSecond);
    }

    void makesTracksTallerWhenZoomingIn() {
        Editor editor;
        const int before = editor.view->zoomTrackHeight();

        for (int step = 0; step < 6; ++step) {
            editor.key(Qt::Key_Plus, Qt::ControlModifier);
        }

        QVERIFY2(editor.view->zoomTrackHeight() > before, qPrintable(QString::number(editor.view->zoomTrackHeight())));
    }

    void autosavesAnUntitledProjectToItsOwnFile() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));

        const QString path = editor.window.autosave();

        QCOMPARE(path, editor.window.autosavePath());
        QVERIFY(QFileInfo::exists(path));
        QVERIFY(editor.window.projectPath().isEmpty());
        QVERIFY(editor.window.recentProjects().contains(path));
        // Nothing new since: nothing written.
        QVERIFY(editor.window.autosave().isEmpty());
    }

    void autosavesAProjectIntoItsFile() {
        Editor editor;
        const QString project = editor.settingsDir.filePath(QStringLiteral("work.cfproj"));
        QVERIFY(editor.window.saveProject(project).isEmpty());
        editor.dropMedia(editor.view->trackPoint(0, 0));
        QVERIFY(editor.window.hasUnsavedChanges());

        QCOMPARE(editor.window.autosave(), project);

        QVERIFY(!editor.window.hasUnsavedChanges());
    }

    void showsThePreviewFullScreenWithAltEnterAndLeavesWithEsc() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));

        editor.key(Qt::Key_Return, Qt::AltModifier);

        QVERIFY(editor.window.isPreviewFullScreen());
        auto* preview = editor.window.findChild<PreviewPanel*>();
        QWidget* screen = preview->fullScreenWindow();
        QVERIFY(screen->isVisible());
        QCOMPARE(editor.canvas->window(), screen);
        // The window's keys work there too: Space plays.
        QTest::keyClick(screen, Qt::Key_Space);
        QVERIFY(editor.window.isPlaying());
        QTest::keyClick(screen, Qt::Key_Space);

        QTest::keyClick(screen, Qt::Key_Escape);

        QVERIFY(!editor.window.isPreviewFullScreen());
        QCOMPARE(editor.canvas->window(), &editor.window);
        QVERIFY(!screen->isVisible());
    }

    void movesThePlayheadByClickingEmptyTrackSpace() {
        Editor editor;
        editor.dropMedia(editor.view->trackPoint(0, 0));

        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::NoModifier, editor.view->trackPoint(5 * kSecond, 0));

        QVERIFY(std::abs(editor.window.editor().playheadUs() - 5 * kSecond) < kSecond / 10);
        QVERIFY(editor.window.editor().selection().isEmpty());
    }

    void selectsSeveralClipsWithASelectionBox() {
        Editor editor;
        AutomationController agent(editor.window);
        const QString clip = fixture("testsrc-2s-320x240.mp4");
        agent.execute(QStringLiteral("add_to_timeline"), {{"path", clip}, {"start_seconds", 0}});
        agent.execute(QStringLiteral("add_to_timeline"), {{"path", clip}, {"start_seconds", 3}});
        const std::int64_t playhead = editor.window.editor().playheadUs();

        editor.drag(editor.view->trackPoint(6 * kSecond, 0), editor.view->trackPoint(kSecond, 0) + QPoint(0, 10));

        QCOMPARE(editor.window.editor().selection().size(), 2);
        QCOMPARE(editor.window.editor().playheadUs(), playhead);
    }

    void keepsTheRulerInReachWhenTracksScroll() {
        Editor editor;
        AutomationController agent(editor.window);
        for (int index = 0; index < 10; ++index) {
            agent.execute(QStringLiteral("add_track"), {});
        }
        QVERIFY(editor.view->maxScrollY() > 0);

        editor.view->setScrollY(editor.view->maxScrollY());
        QTest::mouseClick(editor.view, Qt::LeftButton, Qt::NoModifier, editor.view->rulerPoint(3 * kSecond));

        QVERIFY(std::abs(editor.window.editor().playheadUs() - 3 * kSecond) < kSecond / 10);
        // Track 1 has scrolled away below; the top track sits right under the ruler.
        QVERIFY(editor.view->trackPoint(0, 0).y() > editor.view->height());
        QVERIFY(editor.view->trackPoint(0, editor.timeline().trackCount() - 1).y() > editor.view->rulerPoint(0).y());
    }

    void removesAndInsertsTracksFromTheTrackMenu() {
        Editor editor;
        AutomationController agent(editor.window);
        agent.execute(QStringLiteral("add_track"), {});
        const int tracks = editor.timeline().trackCount();
        const auto trigger = [&](int track, const QString& text) {
            std::unique_ptr<QMenu> menu(editor.view->trackMenu(track));
            for (QAction* action : menu->actions()) {
                if (action->text() == text) {
                    action->trigger();
                    return true;
                }
            }
            return false;
        };

        QVERIFY(trigger(1, QStringLiteral("Remove track")));
        QCOMPARE(editor.timeline().trackCount(), tracks - 1);
        QVERIFY(trigger(0, QStringLiteral("Insert track above")));
        QCOMPARE(editor.timeline().trackCount(), tracks);
    }

    // Automation: what an agent does through sillyclipforge-mcp lands in the same editor as the user's edits.

    void agentEditsTheTimelineWithTools() {
        Editor editor;
        AutomationController agent(editor.window);
        const QString clip = fixture("testsrc-2s-320x240.mp4");

        const AutomationResult added = agent.execute(QStringLiteral("add_to_timeline"), {{"path", clip}, {"start_seconds", 0}});
        const AutomationResult callout = agent.execute(
            QStringLiteral("add_callout"),
            {{"shape", "Blur"}, {"x", 0.1}, {"y", 0.1}, {"width", 0.3}, {"height", 0.2}, {"start_seconds", 0.5}, {"duration_seconds", 1}});
        const AutomationResult split = agent.execute(QStringLiteral("split"), {{"seconds", 1.0}, {"clip_ids", QJsonArray{added.value["id"]}}});

        QVERIFY2(added.ok(), qPrintable(added.error));
        QVERIFY2(callout.ok(), qPrintable(callout.error));
        QVERIFY2(split.ok(), qPrintable(split.error));
        QCOMPARE(editor.timeline().track(0).clips.size(), 2);
        const Clip* blur = editor.timeline().clip(static_cast<ClipId>(callout.value["id"].toInteger()));
        QCOMPARE(blur->callout.shape, CalloutShape::Blur);
        QCOMPARE(blur->startUs, kSecond / 2);
        QCOMPARE(blur->durationUs, kSecond);
        QCOMPARE(blur->callout.rect, QRectF(0.1, 0.1, 0.3, 0.2));

        const QJsonObject state = agent.execute(QStringLiteral("get_state"), {}).value;
        QCOMPARE(state["tracks"].toArray()[0].toObject()["clips"].toArray().size(), 2);
        QCOMPARE(state["clip_bin"].toArray().size(), 1);
        QCOMPARE(state["canvas"].toObject()["width"].toInt(), 320);

        QVERIFY(agent.execute(QStringLiteral("undo"), {}).ok());
        QCOMPARE(editor.timeline().track(0).clips.size(), 1);
    }

    void showsStrengthOnlyForTheEffectsThatHaveIt() {
        Editor editor;
        AutomationController agent(editor.window);
        auto* panel = editor.window.findChild<CalloutsPanel*>();
        auto* strength = panel->findChild<QSlider*>(QStringLiteral("strength"));

        agent.execute(QStringLiteral("add_callout"), {{"shape", "Text"}});
        const bool shownForText = strength->isVisibleTo(panel);
        agent.execute(QStringLiteral("add_callout"), {{"shape", "Blur"}});

        QVERIFY(!shownForText);
        QVERIFY(strength->isVisibleTo(panel));
    }

    void agentChangesACallout() {
        Editor editor;
        AutomationController agent(editor.window);
        const ClipId id = static_cast<ClipId>(
            agent.execute(QStringLiteral("add_callout"), {{"shape", "Text"}, {"text", "Hello"}}).value["id"].toInteger());

        const AutomationResult updated = agent.execute(
            QStringLiteral("update_callout"),
            {{"clip_id", static_cast<qint64>(id)}, {"text", "Bye"}, {"text_color", "#ff0000"}, {"start_seconds", 2}, {"duration_seconds", 3}});

        QVERIFY2(updated.ok(), qPrintable(updated.error));
        const Clip* clip = editor.timeline().clip(id);
        QCOMPARE(clip->text, QStringLiteral("Bye"));
        QCOMPARE(clip->callout.textColor, QColor(Qt::red));
        QCOMPARE(clip->startUs, 2 * kSecond);
        QCOMPARE(clip->durationUs, 3 * kSecond);
    }

    void agentSnapshotsTheComposedFrame() {
        Editor editor;
        AutomationController agent(editor.window);
        agent.execute(QStringLiteral("add_to_timeline"), {{"path", fixture("testsrc-2s-320x240.mp4")}});

        const AutomationResult snapshot = agent.execute(QStringLiteral("snapshot"), {{"seconds", 0.5}});

        QVERIFY2(snapshot.ok(), qPrintable(snapshot.error));
        const QImage image = QImage::fromData(QByteArray::fromBase64(snapshot.value[AutomationKeys::kImage].toString().toLatin1()), "PNG");
        QCOMPARE(image.size(), QSize(320, 240));
    }

    void agentTurnsTracksOffAndDeletesRanges() {
        Editor editor;
        AutomationController agent(editor.window);
        agent.execute(QStringLiteral("add_to_timeline"), {{"path", fixture("testsrc-2s-320x240.mp4")}});

        QVERIFY(agent.execute(QStringLiteral("set_track"), {{"track", 0}, {"enabled", false}}).ok());
        QVERIFY(!editor.timeline().videoClipAt(kSecond / 2).has_value());
        QVERIFY(agent.execute(QStringLiteral("delete_range"), {{"start_seconds", 0.5}, {"end_seconds", 1.5}}).ok());

        QCOMPARE(editor.timeline().durationUs(), kSecond);
    }

    void agentGroupsSavesAndProducesWithoutDialogs() {
        Editor editor;
        AutomationController agent(editor.window);
        QTemporaryDir out;
        const QString clip = fixture("testsrc-2s-320x240.mp4");
        agent.execute(QStringLiteral("add_to_timeline"), {{"path", clip}});

        const AutomationResult group = agent.execute(QStringLiteral("create_group"), {{"name", "Shots"}, {"paths", QJsonArray{clip}}});
        const AutomationResult saved = agent.execute(QStringLiteral("save_project"), {{"path", out.filePath(QStringLiteral("a.cfproj"))}});
        const AutomationResult produced =
            agent.execute(QStringLiteral("produce"), {{"path", out.filePath(QStringLiteral("a.mp4"))}, {"max_shorter_side", 240}});

        QVERIFY2(group.ok(), qPrintable(group.error));
        QCOMPARE(editor.window.findChild<ClipBinPanel*>()->groupOf(clip), QStringLiteral("Shots"));
        QVERIFY2(saved.ok(), qPrintable(saved.error));
        QVERIFY(!editor.window.hasUnsavedChanges());
        QVERIFY2(produced.ok(), qPrintable(produced.error));
        QVERIFY(QFileInfo(out.filePath(QStringLiteral("a.mp4"))).size() > 0);
    }

    void picksEditingDimensionsFromPresetsKeepingTheShape() {
        EditingDimensionsDialog dialog(QSize(1280, 720), Qt::black, QSize(320, 240));
        auto* presets = dialog.findChild<QComboBox*>();
        const QList<QSpinBox*> sides = dialog.findChildren<QSpinBox*>();

        presets->setCurrentIndex(presets->findData(QStringLiteral("vertical")));
        QCOMPARE(dialog.dimensions(), QSize(1080, 1920));
        sides.at(0)->setValue(540);  // width, with Keep aspect ratio

        QCOMPARE(dialog.dimensions(), QSize(540, 960));
        QCOMPARE(presets->currentData().toString(), QStringLiteral("custom"));
        presets->setCurrentIndex(presets->findData(QString::fromLatin1(EditingDimensions::kRecordingDimensionsId)));
        QCOMPARE(dialog.dimensions(), QSize(320, 240));
    }

    void agentSetsTheEditingDimensionsAndProducesACustomSize() {
        Editor editor;
        AutomationController agent(editor.window);
        QTemporaryDir out;
        agent.execute(QStringLiteral("add_to_timeline"), {{"path", fixture("testsrc-2s-320x240.mp4")}});

        const AutomationResult vertical =
            agent.execute(QStringLiteral("set_editing_dimensions"), {{"preset", "vertical"}, {"background", "#ff0000"}});
        QVERIFY2(vertical.ok(), qPrintable(vertical.error));
        QCOMPARE(editor.timeline().canvasSize(), QSize(1080, 1920));
        QCOMPARE(editor.timeline().background(), QColor(Qt::red));
        QVERIFY(agent.execute(QStringLiteral("set_editing_dimensions"), {{"preset", "recording"}}).ok());
        QCOMPARE(editor.timeline().canvasSize(), QSize(320, 240));

        const AutomationResult produced = agent.execute(
            QStringLiteral("produce"), {{"path", out.filePath(QStringLiteral("c.mp4"))}, {"preset", "custom"}, {"width", 200}, {"height", 120}});
        QVERIFY2(produced.ok(), qPrintable(produced.error));
        QCOMPARE(produced.value["width"].toInt(), 200);
        QCOMPARE(produced.value["height"].toInt(), 120);
        QVERIFY(produced.value["render_fps"].toDouble() > 0);
    }

    void agentEditsTheSoundOfClips() {
        Editor editor;
        AutomationController agent(editor.window);
        QTemporaryDir out;
        const AutomationResult added = agent.execute(QStringLiteral("add_to_timeline"), {{"path", fixture("testsrc-2s-320x240.mp4")}});
        const qint64 id = added.value["id"].toInteger();

        const AutomationResult faded = agent.execute(QStringLiteral("edit_audio"), {{"action", "fade_in"}, {"clip_ids", QJsonArray{id}}});
        const AutomationResult pointed = agent.execute(
            QStringLiteral("set_audio_points"), {{"clip_id", id}, {"points", QJsonArray{QJsonObject{{"seconds", 1.0}, {"volume", 0.5}}}}});
        const AutomationResult enhanced = agent.execute(QStringLiteral("set_audio_enhancements"),
                                                        {{"clip_ids", QJsonArray{id}}, {"leveling", "high"}, {"noise_removal", true}});
        const AutomationResult exported = agent.execute(QStringLiteral("export_audio"), {{"path", out.filePath(QStringLiteral("a.wav"))}});

        QVERIFY2(faded.ok(), qPrintable(faded.error));
        QVERIFY2(pointed.ok(), qPrintable(pointed.error));
        QCOMPARE(pointed.value["volume_points"].toArray().size(), 1);
        QCOMPARE(pointed.value["volume_points"].toArray().first()["volume"].toDouble(), 0.5);
        QVERIFY2(enhanced.ok(), qPrintable(enhanced.error));
        const Clip* clip = editor.timeline().clip(static_cast<ClipId>(id));
        QCOMPARE(clip->audio.leveling, VolumeLeveling::High);
        QVERIFY(clip->audio.noiseRemoval);
        QVERIFY2(exported.ok(), qPrintable(exported.error));
        QCOMPARE(exported.value["audio_encoder"].toString(), QStringLiteral("pcm_s16le"));
        QVERIFY(!agent.execute(QStringLiteral("edit_audio"), {{"action", "louder"}, {"clip_ids", QJsonArray{id}}}).ok());
        QVERIFY(!agent.execute(QStringLiteral("edit_audio"), {{"action", "silence"}}).ok());
    }

    void agentProducesAYouTubeShort() {
        Editor editor;
        AutomationController agent(editor.window);
        QTemporaryDir out;
        agent.execute(QStringLiteral("add_to_timeline"), {{"path", fixture("testsrc-2s-320x240.mp4")}});

        const AutomationResult produced =
            agent.execute(QStringLiteral("produce"), {{"path", out.filePath(QStringLiteral("short.mp4"))}, {"preset", "youtube_short"}});

        QVERIFY2(produced.ok(), qPrintable(produced.error));
        QCOMPARE(produced.value["width"].toInt(), 1080);
        QCOMPARE(produced.value["height"].toInt(), 1920);
        QVERIFY(agent.execute(QStringLiteral("produce"), {{"preset", "tiktok"}}).error.contains(QStringLiteral("tiktok")));
    }

    void agentGetsErrorsItCanReadForBadCalls() {
        Editor editor;
        AutomationController agent(editor.window);

        QVERIFY(agent.execute(QStringLiteral("move_clip"), {{"clip_id", 99}, {"track", 0}, {"start_seconds", 0}}).error.contains(QStringLiteral("99")));
        QVERIFY(!agent.execute(QStringLiteral("add_callout"), {{"shape", "Sparkles"}}).ok());
        QVERIFY(!agent.execute(QStringLiteral("add_callout"), {{"shape", "Text"}, {"fill_color", "not a colour"}}).ok());
        QVERIFY(!agent.execute(QStringLiteral("produce"), {}).ok());
        QVERIFY(!agent.execute(QStringLiteral("dance"), {}).ok());
        QCOMPARE(editor.timeline().clipIds().size(), 0);
    }

    void windowAnswersOnItsAutomationPipe() {
        QTemporaryDir settings;
        const QString pipe = QStringLiteral("clipforge-test-%1").arg(QUuid::createUuid().toString(QUuid::Id128));
        MainWindow window{MainWindowOptions{.audioOutput = false,
                                            .settingsFile = settings.filePath(QStringLiteral("settings.ini")),
                                            .automationPipe = pipe,
                                            .autosaveIntervalMs = 0}};
        const int tracks = window.editor().timeline().trackCount();

        // The bridge blocks, so it runs on a worker while the window's event loop serves the pipe.
        QFuture<AutomationResult> call = QtConcurrent::run([&] {
            PipeConnection connection(pipe, {});
            return connection.call(QStringLiteral("add_track"), {});
        });
        QTRY_VERIFY_WITH_TIMEOUT(call.isFinished(), 10'000);

        QVERIFY2(call.result().ok(), qPrintable(call.result().error));
        QCOMPARE(window.editor().timeline().trackCount(), tracks + 1);
    }
};

QTEST_MAIN(MainWindowIntegrationTest)
#include "MainWindow.integration.test.moc"
