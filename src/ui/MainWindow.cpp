#include "ui/MainWindow.h"

#include "media/Exporter.h"
#include "media/FrameRenderer.h"
#include "ui/CalloutsPanel.h"
#include "ui/ClipBinPanel.h"
#include "ui/ProduceDialog.h"
#include "ui/FrameView.h"
#include "ui/PreviewPanel.h"
#include "ui/TimelinePanel.h"
#include "ui/TimelineView.h"
#include "ui/ToolPanel.h"

#include <QApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QProgressDialog>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QToolBar>

#include <algorithm>
#include <atomic>
#include <limits>

namespace clipforge {

namespace {

constexpr int kStatusMessageMs = 5000;

QWidget* notImplementedPage(const QString& tool) {
    auto* label = new QLabel(QObject::tr("%1 is not implemented yet.").arg(tool));
    label->setAlignment(Qt::AlignCenter);
    label->setEnabled(false);
    return label;
}

} // namespace

MainWindow::MainWindow(MainWindowOptions options, QWidget* parent)
    : QMainWindow(parent), m_options(options), m_clipBin(new ClipBinPanel), m_preview(new PreviewPanel),
      m_timelinePanel(new TimelinePanel(m_editor)), m_renderer(new FrameRenderer) {
    setWindowTitle(tr("Clipforge - Untitled"));
    resize(1600, 900);

    m_tools = new ToolPanel;
    m_callouts = new CalloutsPanel(m_editor);
    m_tools->addPage(tr("Clip Bin"), m_clipBin);
    m_tools->addPage(tr("Library"), notImplementedPage(tr("Library")));
    m_tools->addPage(tr("Callouts"), m_callouts);
    for (const QString& tool : {tr("Zoom-n-Pan"), tr("Audio"), tr("Transitions"), tr("Cursor Effects"),
                                tr("Visual Properties"), tr("Voice Narration")}) {
        m_tools->addPage(tool, notImplementedPage(tool));
    }
    ToolPanel* tools = m_tools;

    auto* top = new QSplitter(Qt::Horizontal);
    top->addWidget(tools);
    top->addWidget(m_preview);
    top->setStretchFactor(0, 1);
    top->setStretchFactor(1, 2);

    auto* main = new QSplitter(Qt::Vertical);
    main->addWidget(top);
    main->addWidget(m_timelinePanel);
    main->setStretchFactor(0, 3);
    main->setStretchFactor(1, 2);
    setCentralWidget(main);

    createMenus();
    createToolBar();
    createHiddenShortcuts();
    statusBar();

    m_renderer->moveToThread(&m_renderThread);
    connect(&m_renderThread, &QThread::finished, m_renderer, &QObject::deleteLater);
    connect(m_renderer, &FrameRenderer::frameReady, this, &MainWindow::showFrame);
    connect(m_renderer, &FrameRenderer::frameFailed, this, &MainWindow::showFrameError);
    m_renderThread.start();

    TimelineView* view = m_timelinePanel->view();
    connect(&m_editor, &TimelineEditor::changed, this, &MainWindow::onEditorChanged);
    connect(view, &TimelineView::userSeeked, &m_playback, &Playback::stop);
    connect(view, &TimelineView::mediaDropped, this, [this](int index, int track, std::int64_t startUs) {
        if (const MediaInfo* media = m_clipBin->media(index)) {
            m_editor.addMedia(*media, track, startUs);
        }
    });
    connect(m_clipBin, &ClipBinPanel::addToTimelineRequested, this,
            [this](const MediaInfo& media) { m_editor.addMediaAtPlayhead(media); });
    connect(m_preview, &PreviewPanel::seekRequested, this, [this](std::int64_t positionUs) {
        m_playback.stop();
        m_editor.setPlayhead(positionUs);
    });
    connect(m_preview->canvas(), &FrameView::resized, this, &MainWindow::requestPreviewFrame);
    connect(&m_playback, &Playback::positionChanged, this, [this](std::int64_t positionUs) {
        m_editor.setPlayhead(positionUs);
        m_timelinePanel->ensureVisible(positionUs);
    });
    connect(&m_playback, &Playback::playingChanged, this, [this](bool playing) {
        m_actions.playPause->setIcon(style()->standardIcon(playing ? QStyle::SP_MediaPause : QStyle::SP_MediaPlay));
        if (!playing) {
            m_audio.stop();
        }
    });
    view->setWaveforms(&m_waveforms);

    onEditorChanged();
}

MainWindow::~MainWindow() {
    m_renderThread.quit();
    m_renderThread.wait();
}

QAction* MainWindow::makeAction(const QString& text, const QList<QKeySequence>& shortcuts,
                                std::function<void()> handler) {
    auto* action = new QAction(text, this);
    action->setShortcuts(shortcuts);
    // Window-wide, like the reference editor: the keys work wherever the focus is.
    action->setShortcutContext(Qt::WindowShortcut);
    connect(action, &QAction::triggered, this, std::move(handler));
    addAction(action);
    return action;
}

QAction* MainWindow::makeDisabledAction(const QString& text, const QKeySequence& shortcut) {
    auto* action = new QAction(text, this);
    action->setShortcut(shortcut);
    action->setEnabled(false);
    action->setToolTip(tr("%1 (not implemented yet)").arg(text));
    return action;
}

void MainWindow::createMenus() {
    TimelinePanel* timeline = m_timelinePanel;

    QMenu* file = menuBar()->addMenu(tr("&File"));
    file->addAction(makeDisabledAction(tr("&New project"), QKeySequence(Qt::CTRL | Qt::Key_N)));
    file->addAction(makeDisabledAction(tr("&Open project..."), QKeySequence(Qt::CTRL | Qt::Key_O)));
    file->addSeparator();
    file->addAction(makeDisabledAction(tr("&Save project"), QKeySequence(Qt::CTRL | Qt::Key_S)));
    file->addSeparator();
    m_actions.produce = makeAction(tr("&Produce and share..."), {QKeySequence(Qt::CTRL | Qt::Key_P)}, [this] { produce(); });
    file->addAction(m_actions.produce);
    file->addSeparator();
    m_actions.importMedia = makeAction(tr("&Import media..."), {QKeySequence(Qt::CTRL | Qt::Key_I)}, [this] { importMedia(); });
    file->addAction(m_actions.importMedia);
    file->addSeparator();
    file->addAction(tr("E&xit"), this, &QWidget::close);

    QMenu* edit = menuBar()->addMenu(tr("&Edit"));
    m_actions.undo = makeAction(tr("Undo"), {QKeySequence(Qt::CTRL | Qt::Key_Z)}, [this] { m_editor.undo(); });
    m_actions.redo = makeAction(tr("Redo"), {QKeySequence(Qt::CTRL | Qt::Key_Y)}, [this] { m_editor.redo(); });
    m_actions.cut = makeAction(tr("Cut"), {QKeySequence(Qt::CTRL | Qt::Key_X)}, [this] { m_editor.cut(); });
    m_actions.copy = makeAction(tr("Copy"), {QKeySequence(Qt::CTRL | Qt::Key_C)}, [this] { m_editor.copy(); });
    m_actions.paste = makeAction(tr("Paste"), {QKeySequence(Qt::CTRL | Qt::Key_V)}, [this] { m_editor.paste(); });
    m_actions.remove = makeAction(tr("Delete"), {QKeySequence(Qt::Key_Delete)}, [this] { m_editor.deleteSelection(); });
    m_actions.split = makeAction(tr("Split"), {QKeySequence(Qt::Key_S)}, [this] { m_editor.split(); });
    m_actions.undo->setIcon(QIcon::fromTheme(QIcon::ThemeIcon::EditUndo));
    m_actions.redo->setIcon(QIcon::fromTheme(QIcon::ThemeIcon::EditRedo));
    m_actions.cut->setIcon(QIcon::fromTheme(QIcon::ThemeIcon::EditCut));
    m_actions.copy->setIcon(QIcon::fromTheme(QIcon::ThemeIcon::EditCopy));
    m_actions.paste->setIcon(QIcon::fromTheme(QIcon::ThemeIcon::EditPaste));
    edit->addActions({m_actions.undo, m_actions.redo});
    edit->addSeparator();
    edit->addActions({m_actions.cut, m_actions.copy, m_actions.paste, m_actions.remove});
    edit->addSeparator();
    edit->addAction(m_actions.split);
    edit->addAction(makeAction(tr("Split all"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S)}, [this] { m_editor.splitAll(); }));
    m_timelinePanel->setEditActions(m_actions.undo, m_actions.redo, m_actions.cut, m_actions.split, m_actions.copy,
                                    m_actions.paste);

    QMenu* view = menuBar()->addMenu(tr("&View"));
    view->addAction(makeAction(tr("Zoom in"), {QKeySequence(Qt::CTRL | Qt::Key_Plus), QKeySequence(Qt::CTRL | Qt::Key_Equal)},
                               [timeline] { timeline->zoomIn(); }));
    view->addAction(makeAction(tr("Zoom out"), {QKeySequence(Qt::CTRL | Qt::Key_Minus)}, [timeline] { timeline->zoomOut(); }));
    view->addAction(makeAction(tr("Zoom to fit"), {QKeySequence(Qt::CTRL | Qt::Key_F9)}, [timeline] { timeline->zoomToFit(); }));
    view->addAction(makeAction(tr("Zoom to max"), {QKeySequence(Qt::CTRL | Qt::Key_F11)}, [timeline] { timeline->zoomToMax(); }));
    view->addAction(makeAction(tr("Zoom to selection"), {QKeySequence(Qt::CTRL | Qt::Key_F10)}, [this, timeline] {
        TimeRange range = m_editor.range();
        if (range.isEmpty() && !m_editor.selection().isEmpty()) {
            // Without a playhead selection, zoom to the selected clips.
            range = {std::numeric_limits<std::int64_t>::max(), 0};
            for (const ClipId id : m_editor.selection()) {
                const Clip* clip = m_editor.timeline().clip(id);
                range.startUs = std::min(range.startUs, clip->startUs);
                range.endUs = std::max(range.endUs, clip->endUs());
            }
        }
        timeline->zoomToRange(range);
    }));

    QMenu* play = menuBar()->addMenu(tr("&Play"));
    m_actions.playPause = makeAction(tr("Play/Pause"), {QKeySequence(Qt::Key_Space), QKeySequence(Qt::CTRL | Qt::Key_Space)},
                                     [this] { playPause(); });
    m_actions.playPause->setIcon(style()->standardIcon(QStyle::SP_MediaPlay));
    play->addAction(m_actions.playPause);
    play->addAction(makeAction(tr("Play from beginning"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Space)},
                               [this] { playFrom(0); }));
    play->addAction(makeAction(tr("Stop"), {QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Space)}, [this] { stopAndReturn(); }));
    play->addSeparator();
    play->addAction(makeAction(tr("Jump to beginning"), {QKeySequence(Qt::CTRL | Qt::Key_Home)}, [this] {
        m_playback.stop();
        m_editor.jumpToStart(false);
    }));
    play->addAction(makeAction(tr("Jump to end"), {QKeySequence(Qt::CTRL | Qt::Key_End)}, [this] {
        m_playback.stop();
        m_editor.jumpToEnd(false);
    }));
    m_actions.previousClip = makeAction(tr("Previous clip"), {QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Left)}, [this] {
        m_playback.stop();
        m_editor.jumpToAdjacentClip(false, false);
    });
    m_actions.nextClip = makeAction(tr("Next clip"), {QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Right)}, [this] {
        m_playback.stop();
        m_editor.jumpToAdjacentClip(true, false);
    });
    m_actions.stepBackward = makeAction(tr("Step backward"), {QKeySequence(Qt::CTRL | Qt::Key_Left)}, [this] {
        m_playback.stop();
        m_editor.stepFrames(-1);
    });
    m_actions.stepForward = makeAction(tr("Step forward"), {QKeySequence(Qt::CTRL | Qt::Key_Right)}, [this] {
        m_playback.stop();
        m_editor.stepFrames(1);
    });
    m_actions.previousClip->setIcon(style()->standardIcon(QStyle::SP_MediaSkipBackward));
    m_actions.stepBackward->setIcon(style()->standardIcon(QStyle::SP_MediaSeekBackward));
    m_actions.stepForward->setIcon(style()->standardIcon(QStyle::SP_MediaSeekForward));
    m_actions.nextClip->setIcon(style()->standardIcon(QStyle::SP_MediaSkipForward));
    play->addActions({m_actions.previousClip, m_actions.nextClip, m_actions.stepBackward, m_actions.stepForward});
    m_preview->setTransportActions(m_actions.previousClip, m_actions.stepBackward, m_actions.playPause,
                                   m_actions.stepForward, m_actions.nextClip);

    QMenu* tools = menuBar()->addMenu(tr("&Tools"));
    tools->addAction(makeDisabledAction(tr("Record the screen"), QKeySequence(Qt::CTRL | Qt::Key_R)));

    QMenu* help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("About Clipforge"), this, [this] {
        QMessageBox::about(this, tr("About Clipforge"), tr("Clipforge %1\nScreen recording and video editing.")
                                                             .arg(QApplication::applicationVersion()));
    });
}

void MainWindow::createToolBar() {
    QToolBar* bar = addToolBar(tr("Main"));
    bar->setMovable(false);
    bar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    bar->addAction(makeDisabledAction(tr("Record the screen"), {}));
    bar->addAction(m_actions.importMedia);
    bar->addAction(m_actions.produce);
    for (QWidget* widget : bar->findChildren<QWidget*>()) {
        widget->setFocusPolicy(Qt::NoFocus);
    }
}

void MainWindow::createHiddenShortcuts() {
    // Keys of the reference editor that have no menu item (docs/camtasia8-behaviour.md).
    const auto step = [this](int frames) {
        m_playback.stop();
        m_editor.stepFrames(frames);
    };
    makeAction(tr("Step backward"), {QKeySequence(Qt::Key_Left)}, [step] { step(-1); });
    makeAction(tr("Step forward"), {QKeySequence(Qt::Key_Right)}, [step] { step(1); });
    makeAction(tr("Extend selection left"),
               {QKeySequence(Qt::SHIFT | Qt::Key_Left), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Left)},
               [this] { m_editor.extendRange(-1); });
    makeAction(tr("Extend selection right"),
               {QKeySequence(Qt::SHIFT | Qt::Key_Right), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Right)},
               [this] { m_editor.extendRange(1); });
    makeAction(tr("Select to beginning"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Home)}, [this] { m_editor.jumpToStart(true); });
    makeAction(tr("Select to end"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_End)}, [this] { m_editor.jumpToEnd(true); });
    makeAction(tr("Select previous clip"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::ALT | Qt::Key_Left)},
               [this] { m_editor.selectAdjacentClip(false); });
    makeAction(tr("Select next clip"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::ALT | Qt::Key_Right)},
               [this] { m_editor.selectAdjacentClip(true); });
    makeAction(tr("Select all"), {QKeySequence(Qt::CTRL | Qt::Key_A)}, [this] { m_editor.selectAll(); });
    makeAction(tr("Add callout"), {QKeySequence(Qt::Key_C)}, [this] {
        m_tools->showPage(m_callouts);
        m_callouts->addCallout();
    });
}

void MainWindow::produce() {
    m_playback.stop();
    if (m_editor.timeline().durationUs() <= 0) {
        QMessageBox::information(this, tr("Produce and share"), tr("Add media to the timeline first."));
        return;
    }
    ProduceDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const QSize canvas = m_editor.timeline().canvasSize().isEmpty() ? QSize(1280, 720) : m_editor.timeline().canvasSize();
    ExportSettings settings;
    settings.path = dialog.outputPath();
    settings.size = Exporter::outputSize(canvas, dialog.maxShorterSide());
    settings.framesPerSecond = TimelineEditor::kFramesPerSecond;

    // The worker renders a copy of the timeline; the dialog polls its progress.
    constexpr int kSteps = 1000;
    QProgressDialog progress(tr("Rendering project..."), tr("Cancel"), 0, kSteps, this);
    progress.setWindowTitle(tr("Produce and share"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.setValue(0);
    std::atomic<int> done{0};
    std::atomic<bool> cancelled{false};
    const Timeline snapshot = m_editor.timeline();
    QFutureWatcher<ExportResult> watcher;
    QEventLoop loop;
    QTimer poll;
    connect(&watcher, &QFutureWatcherBase::finished, &loop, &QEventLoop::quit);
    connect(&poll, &QTimer::timeout, &progress, [&] { progress.setValue(done.load()); });
    connect(&progress, &QProgressDialog::canceled, this, [&] { cancelled = true; });
    watcher.setFuture(QtConcurrent::run([&] {
        return Exporter::run(snapshot, settings, [&](double fraction) {
            done = static_cast<int>(fraction * kSteps);
            return !cancelled.load();
        });
    }));
    poll.start(50);
    loop.exec();
    poll.stop();
    progress.close();

    const ExportResult result = watcher.result();
    if (result.cancelled) {
        statusBar()->showMessage(tr("Production cancelled"), kStatusMessageMs);
    } else if (!result.ok()) {
        QMessageBox::warning(this, tr("Produce and share"), result.error);
    } else {
        statusBar()->showMessage(tr("Produced %1").arg(QDir::toNativeSeparators(settings.path)));
        QMessageBox::information(this, tr("Production complete"),
                                 tr("Your video is ready:\n%1\n\n%2×%3, H.264 (%4) + AAC")
                                     .arg(QDir::toNativeSeparators(settings.path))
                                     .arg(settings.size.width())
                                     .arg(settings.size.height())
                                     .arg(result.videoEncoder));
    }
}

void MainWindow::importMedia() {
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, tr("Import media"), {},
        tr("Media (*.mp4 *.mov *.mkv *.avi *.webm *.wmv *.mp3 *.wav *.m4a *.aac *.flac *.png *.jpg *.jpeg *.bmp "
           "*.gif);;All files (*)"));
    importFiles(paths);
}

void MainWindow::importFiles(const QStringList& paths) {
    QStringList errors;
    for (const QString& path : paths) {
        const ProbeResult result = m_probe.probe(path);
        if (result.ok()) {
            m_clipBin->addMedia(*result.info);
        } else {
            errors << result.error;
        }
    }
    if (!errors.isEmpty()) {
        QMessageBox::warning(this, tr("Import media"), errors.join(QLatin1Char('\n')));
    }
}

void MainWindow::playPause() {
    if (m_playback.isPlaying()) {
        m_playback.stop();
        return;
    }
    const std::int64_t end = m_editor.timeline().durationUs();
    playFrom(m_editor.playheadUs() >= end ? 0 : m_editor.playheadUs());
}

void MainWindow::playFrom(std::int64_t positionUs) {
    const std::int64_t end = m_editor.timeline().durationUs();
    if (end <= 0) {
        return;
    }
    m_editor.setPlayhead(positionUs);
    // The sound card sets the pace when there is one, so the picture stays with the sound.
    if (m_options.audioOutput && m_audio.start(m_editor.timeline(), positionUs)) {
        m_playback.play(positionUs, end, [this] { return m_audio.playedUs(); });
    } else {
        if (m_options.audioOutput) {
            statusBar()->showMessage(tr("No audio output device: playing without sound"), kStatusMessageMs);
        }
        m_playback.play(positionUs, end);
    }
}

void MainWindow::stopAndReturn() {
    const bool wasPlaying = m_playback.isPlaying();
    m_playback.stop();
    if (wasPlaying) {
        m_editor.setPlayhead(m_playback.startedAtUs());
    }
}

void MainWindow::onEditorChanged() {
    m_preview->setDuration(m_editor.timeline().durationUs());
    m_preview->setPosition(m_editor.playheadUs());

    const bool hasRange = !m_editor.range().isEmpty();
    const bool hasSelection = hasRange || !m_editor.selection().isEmpty();
    m_actions.undo->setEnabled(m_editor.canUndo());
    m_actions.redo->setEnabled(m_editor.canRedo());
    m_actions.cut->setEnabled(hasSelection);
    m_actions.copy->setEnabled(hasSelection);
    m_actions.remove->setEnabled(hasSelection);
    m_actions.paste->setEnabled(m_editor.hasClipboard());

    for (const ClipId id : m_editor.timeline().clipIds()) {
        const Clip* clip = m_editor.timeline().clip(id);
        if (clip->hasAudio) {
            m_waveforms.request(clip->mediaPath);
        }
    }
    m_preview->canvas()->setCanvas(m_editor.timeline().canvasSize(), m_editor.timeline().calloutsAt(m_editor.playheadUs()));
    requestPreviewFrame();
}

void MainWindow::requestPreviewFrame() {
    // At the very end of the timeline show the last frame rather than black.
    const std::int64_t duration = m_editor.timeline().durationUs();
    const std::int64_t position = duration > 0 ? std::min(m_editor.playheadUs(), duration - 1) : m_editor.playheadUs();
    const auto shown = m_editor.timeline().videoClipAt(position);
    if (!shown) {
        if (!m_lastRequest.path.isEmpty()) {
            m_lastRequest = {};
            m_shownRequestId = ++m_requestId;
            m_preview->canvas()->clear();
        }
        return;
    }
    const QSize size = m_preview->canvas()->pixelSize();
    if (shown->clip.mediaPath == m_lastRequest.path && shown->sourceUs == m_lastRequest.sourceUs &&
        size == m_lastRequest.maxSize) {
        return;
    }
    m_lastRequest = FrameRequest{shown->clip.mediaPath, shown->sourceUs, size, ++m_requestId};
    m_renderer->request(m_lastRequest);
}

void MainWindow::showFrame(quint64 requestId, const QImage& image) {
    if (requestId < m_shownRequestId) {
        return;
    }
    m_shownRequestId = requestId;
    m_preview->canvas()->setFrame(image);
}

void MainWindow::showFrameError(quint64 requestId, const QString& error) {
    if (requestId < m_shownRequestId) {
        return;
    }
    m_shownRequestId = requestId;
    m_preview->canvas()->clear();
    statusBar()->showMessage(error, kStatusMessageMs);
}

} // namespace clipforge
