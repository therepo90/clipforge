#include "ui/MainWindow.h"

#include "automation/AutomationServer.h"
#include "automation/ClaudeDesktopConfig.h"
#include "core/ProjectFile.h"
#include "media/Exporter.h"
#include "media/FrameRenderer.h"
#include "media/ProducePresets.h"
#include "ui/AutomationController.h"
#include "ui/AudioPanel.h"
#include "ui/CalloutsPanel.h"
#include "ui/ClaudeSetupDialog.h"
#include "ui/EditingDimensionsDialog.h"
#include "ui/ClipBinPanel.h"
#include "ui/FrameView.h"
#include "ui/LibraryPanel.h"
#include "ui/PreviewPanel.h"
#include "ui/ProduceDialog.h"
#include "ui/ShortcutsDialog.h"
#include "ui/Theme.h"
#include "ui/TimelinePanel.h"
#include "ui/TimelineView.h"
#include "ui/Workspace.h"
#include "ui/ToolPanel.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QUrl>
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <atomic>
#include <limits>

namespace clipforge {

namespace {

constexpr int kStatusMessageMs = 5000;
constexpr int kMaxRecentProjects = 8;
const QString kMediaFilter = QStringLiteral("Media (*.mp4 *.mov *.mkv *.avi *.webm *.wmv *.mp3 *.wav *.m4a *.aac *.flac "
                                            "*.png *.jpg *.jpeg *.bmp *.gif);;All files (*)");

QWidget* notImplementedPage(const QString& tool, IconKind icon) {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* glyph = new QLabel(page);
    glyph->setPixmap(Icons::icon(icon, Colors::textDim).pixmap(48, 48));
    glyph->setAlignment(Qt::AlignCenter);
    auto* label = new QLabel(QObject::tr("%1\nnot implemented yet").arg(tool), page);
    label->setObjectName(QStringLiteral("hint"));
    label->setAlignment(Qt::AlignCenter);
    layout->addStretch();
    layout->addWidget(glyph);
    layout->addWidget(label);
    layout->addStretch();
    return page;
}

QString keysText(const QList<QKeySequence>& shortcuts) {
    QStringList keys;
    for (const QKeySequence& shortcut : shortcuts) {
        keys.append(shortcut.toString(QKeySequence::NativeText));
    }
    return keys.join(QStringLiteral(" / "));
}

QString plainText(QString text) { return text.remove(QLatin1Char('&')).remove(QStringLiteral("...")); }

QStringList localFiles(const QMimeData* mime) {
    QStringList files;
    for (const QUrl& url : mime->urls()) {
        if (url.isLocalFile() && QFileInfo(url.toLocalFile()).isFile()) {
            files.append(url.toLocalFile());
        }
    }
    return files;
}

bool isProjectFile(const QString& path) {
    return QFileInfo(path).suffix().compare(QLatin1String(ProjectFile::kExtension), Qt::CaseInsensitive) == 0;
}

} // namespace

MainWindow::MainWindow(MainWindowOptions options, QWidget* parent)
    : QMainWindow(parent), m_options(options), m_clipBin(new ClipBinPanel(m_thumbnails)), m_preview(new PreviewPanel),
      m_timelinePanel(new TimelinePanel(m_editor)), m_renderer(new FrameRenderer) {
    resize(1600, 940);
    setAcceptDrops(true);

    m_tools = new ToolPanel;
    m_callouts = new CalloutsPanel(m_editor);
    m_tools->addPage(tr("Clip Bin"), Icons::icon(IconKind::ClipBin), tr("Clip Bin: the media of this project"), m_clipBin);
    m_library = new LibraryPanel(m_thumbnails, m_options.libraryFolder.isEmpty() ? LibraryPanel::defaultFolder() : m_options.libraryFolder);
    m_library->load(m_probe);
    m_tools->addPage(tr("Library"), Icons::icon(IconKind::Library), tr("Library: ready-made backgrounds, intros, music and sounds"),
                     m_library);
    m_tools->addPage(tr("Callouts"), Icons::icon(IconKind::Callouts), tr("Callouts: text over the video (C)"), m_callouts);
    // Zoom-n-Pan, Cursor Effects, Visual Properties and Voice Narration stay out until they work (owner's call).
    m_audioPanel = new AudioPanel(m_editor);
    m_tools->addPage(tr("Audio"), Icons::icon(IconKind::Audio), tr("Audio: volume, fades, audio points, leveling, noise removal"),
                     m_audioPanel);
    const std::pair<QString, IconKind> otherTools[] = {
        {tr("Transitions"), IconKind::Transitions},
    };
    for (const auto& [tool, icon] : otherTools) {
        m_tools->addPage(tool, Icons::icon(icon), tr("%1 (not implemented yet)").arg(tool), notImplementedPage(tool, icon));
    }

    auto* top = new QSplitter(Qt::Horizontal);
    top->addWidget(m_tools);
    top->addWidget(m_preview);
    top->setStretchFactor(0, 1);
    top->setStretchFactor(1, 2);

    auto* main = new QSplitter(Qt::Vertical);
    main->addWidget(top);
    main->addWidget(m_timelinePanel);
    // About three tracks show without scrolling (audio editing needs the room); the preview keeps the larger part.
    main->setStretchFactor(0, 4);
    main->setStretchFactor(1, 3);
    // Size hints would otherwise give the timeline less; the splitter scales these to the window.
    main->setSizes({540, 400});
    setCentralWidget(main);

    createMenus();
    createToolBar();
    createHiddenShortcuts();
    statusBar()->showMessage(tr("Ready. Drop media files anywhere in the window to import them."), kStatusMessageMs);

    m_renderer->moveToThread(&m_renderThread);
    connect(&m_renderThread, &QThread::finished, m_renderer, &QObject::deleteLater);
    connect(m_renderer, &FrameRenderer::frameReady, this, &MainWindow::showFrame);
    connect(m_renderer, &FrameRenderer::frameFailed, this, &MainWindow::showFrameError);
    m_renderThread.start();

    TimelineView* view = m_timelinePanel->view();
    // The Audio tab turns the timeline to audio editing (volume lines and audio points), as in the reference editor.
    connect(m_tools, &ToolPanel::pageChanged, this, [this, view](QWidget* page) { view->setAudioMode(page == m_audioPanel); });
    connect(m_audioPanel, &AudioPanel::exportAudioRequested, this, &MainWindow::exportAudio);
    view->setWaveforms(&m_waveforms);
    view->setThumbnails(&m_thumbnails);
    connect(&m_editor, &TimelineEditor::changed, this, &MainWindow::onEditorChanged);
    connect(view, &TimelineView::userSeeked, &m_playback, &Playback::stop);
    connect(view, &TimelineView::mediaDropped, this, [this](const QString& path, int track, std::int64_t startUs) {
        // Library tiles are not in the Clip Bin yet: dropping one on the timeline brings it in.
        if (m_clipBin->mediaFor(path) == nullptr) {
            importFiles({path});
        }
        if (const MediaInfo* media = m_clipBin->mediaFor(path)) {
            m_editor.addMedia(*media, track, startUs);
        }
    });
    connect(m_library, &LibraryPanel::addToClipBinRequested, m_clipBin, &ClipBinPanel::addMedia);
    connect(m_library, &LibraryPanel::addToTimelineRequested, this, [this](const MediaInfo& media) {
        leaveMediaPreview();
        m_clipBin->addMedia(media);
        m_editor.addMediaAtPlayhead(media);
    });
    connect(m_library, &LibraryPanel::previewRequested, this, &MainWindow::previewMedia);
    connect(view, &TimelineView::filesDropped, this, &MainWindow::addFilesToTimeline);
    connect(m_clipBin, &ClipBinPanel::addToTimelineRequested, this, [this](const MediaInfo& media) {
        leaveMediaPreview();
        m_editor.addMediaAtPlayhead(media);
    });
    connect(m_clipBin, &ClipBinPanel::previewRequested, this, &MainWindow::previewMedia);
    connect(m_clipBin, &ClipBinPanel::importRequested, this, &MainWindow::importMedia);
    connect(m_clipBin, &ClipBinPanel::filesDropped, this, &MainWindow::importFiles);
    connect(m_clipBin, &ClipBinPanel::removeUnusedRequested, this, &MainWindow::removeUnusedMedia);
    connect(m_clipBin, &ClipBinPanel::contentsChanged, this, [this] {
        ++m_binRevision;
        updateTitle();
    });
    connect(m_preview, &PreviewPanel::dimensionsRequested, this, &MainWindow::editDimensions);
    connect(m_preview, &PreviewPanel::seekRequested, this, [this](std::int64_t positionUs) {
        m_playback.stop();
        setShownPosition(positionUs);
    });
    connect(m_preview->canvas(), &FrameView::resized, this, &MainWindow::requestPreviewFrame);
    connect(m_preview->canvas(), &FrameView::calloutClicked, this, [this](ClipId id) {
        m_editor.selectClip(id, SelectMode::Replace);
        m_tools->showPage(m_callouts);
    });
    connect(m_preview->canvas(), &FrameView::calloutChanged, &m_editor, &TimelineEditor::setCalloutStyle);
    connect(&m_playback, &Playback::positionChanged, this, [this](std::int64_t positionUs) {
        showPlaybackPosition(positionUs);
        if (!m_source) {
            m_timelinePanel->ensureVisible(positionUs);
        }
    });
    connect(&m_playback, &Playback::playingChanged, this, [this](bool playing) {
        m_actions.playPause->setIcon(Icons::icon(playing ? IconKind::Pause : IconKind::Play));
        if (!playing) {
            m_audio.stop();
            qInfo("playback stopped at %lld us", static_cast<long long>(shownPositionUs()));
        }
    });
    connect(&m_audio, &AudioOutput::failed, this, [this](const QString& reason) {
        statusBar()->showMessage(tr("Playing without sound: %1").arg(reason), kStatusMessageMs);
    });
    connect(m_preview, &PreviewPanel::fullScreenChanged, this, [](bool on) { qInfo("preview full screen: %s", on ? "on" : "off"); });

    onEditorChanged();
    m_savedRevision = m_editor.revision();
    m_savedBinRevision = m_binRevision;
    m_autosavedRevision = m_savedRevision;
    m_autosavedBinRevision = m_savedBinRevision;
    updateTitle();

    if (m_options.autosaveIntervalMs > 0) {
        m_autosaveTimer = new QTimer(this);
        m_autosaveTimer->setInterval(m_options.autosaveIntervalMs);
        connect(m_autosaveTimer, &QTimer::timeout, this, [this] { autosave(); });
        m_autosaveTimer->start();
    }

    m_automation = std::make_unique<AutomationController>(*this);
    if (!m_options.automationPipe.isEmpty()) {
        m_automationServer = new AutomationServer(
            [this](const QString& tool, const QJsonObject& arguments) { return m_automation->execute(tool, arguments); }, this);
        // A second SillyClipforge leaves the pipe to the first one; agents drive that one.
        if (const QString error = m_automationServer->listen(m_options.automationPipe); !error.isEmpty()) {
            qWarning("Automation pipe not available: %s", qPrintable(error));
        }
    }
}

MainWindow::~MainWindow() {
    m_renderThread.quit();
    m_renderThread.wait();
}

QAction* MainWindow::makeAction(const QString& group, const QString& text, const QList<QKeySequence>& shortcuts,
                                std::function<void()> handler, std::optional<IconKind> icon) {
    auto* action = new QAction(text, this);
    action->setShortcuts(shortcuts);
    // Window-wide, like the reference editor: the keys work wherever the focus is.
    action->setShortcutContext(Qt::WindowShortcut);
    action->setToolTip(shortcuts.isEmpty() ? plainText(text)
                                           : QStringLiteral("%1  <span style='color:#a3a8b0'>%2</span>")
                                                 .arg(plainText(text).toHtmlEscaped(), keysText(shortcuts)));
    if (icon) {
        action->setIcon(Icons::icon(*icon));
    }
    connect(action, &QAction::triggered, this, std::move(handler));
    addAction(action);
    m_shortcutActions.append({group, action});
    return action;
}

QAction* MainWindow::makeDisabledAction(const QString& text, const QKeySequence& shortcut, std::optional<IconKind> icon) {
    auto* action = new QAction(text, this);
    action->setShortcut(shortcut);
    action->setEnabled(false);
    action->setToolTip(tr("%1 (not implemented yet)").arg(plainText(text)));
    if (icon) {
        action->setIcon(Icons::icon(*icon));
    }
    return action;
}

void MainWindow::createMenus() {
    TimelinePanel* timeline = m_timelinePanel;
    const QString fileGroup = tr("Project (File menu)");
    const QString editGroup = tr("Timeline functions (Edit menu)");
    const QString viewGroup = tr("Timeline view (View menu)");
    const QString playGroup = tr("Playback (Play menu)");

    QMenu* file = menuBar()->addMenu(tr("&File"));
    file->addAction(makeAction(fileGroup, tr("&New project"), {QKeySequence(Qt::CTRL | Qt::Key_N)}, [this] { newProjectCommand(); },
                               IconKind::NewProject));
    file->addAction(makeAction(fileGroup, tr("&Open project..."), {QKeySequence(Qt::CTRL | Qt::Key_O)},
                               [this] { openProjectCommand(); }, IconKind::OpenProject));
    file->addSeparator();
    file->addAction(makeAction(fileGroup, tr("&Save project"), {QKeySequence(Qt::CTRL | Qt::Key_S)}, [this] { saveProjectCommand(); },
                               IconKind::SaveProject));
    file->addAction(makeAction(fileGroup, tr("Save project &as..."), {}, [this] { saveProjectAsCommand(); }));
    file->addSeparator();
    m_recentMenu = file->addMenu(tr("&Recent projects"));
    connect(m_recentMenu, &QMenu::aboutToShow, this, &MainWindow::fillRecentMenu);
    file->addAction(Icons::icon(IconKind::Folder), tr("Open the SillyClipforge folder"), this,
                    [] { QDesktopServices::openUrl(QUrl::fromLocalFile(Workspace::folder())); });
    file->addSeparator();
    m_actions.produce = makeAction(fileGroup, tr("&Produce and share..."), {QKeySequence(Qt::CTRL | Qt::Key_P)},
                                   [this] { produce(); }, IconKind::Produce);
    file->addAction(m_actions.produce);
    file->addAction(makeAction(fileGroup, tr("Export &audio as..."), {QKeySequence(Qt::CTRL | Qt::Key_D)}, [this] { exportAudio(); }));
    file->addSeparator();
    m_actions.importMedia = makeAction(fileGroup, tr("&Import media..."), {QKeySequence(Qt::CTRL | Qt::Key_I)},
                                       [this] { importMedia(); }, IconKind::Import);
    file->addAction(m_actions.importMedia);
    file->addSeparator();
    file->addAction(tr("E&xit"), this, &QWidget::close);

    QMenu* edit = menuBar()->addMenu(tr("&Edit"));
    m_actions.undo = makeAction(editGroup, tr("Undo"), {QKeySequence(Qt::CTRL | Qt::Key_Z)}, [this] { m_editor.undo(); }, IconKind::Undo);
    m_actions.redo = makeAction(editGroup, tr("Redo"), {QKeySequence(Qt::CTRL | Qt::Key_Y)}, [this] { m_editor.redo(); }, IconKind::Redo);
    m_actions.cut = makeAction(editGroup, tr("Cut"), {QKeySequence(Qt::CTRL | Qt::Key_X)}, [this] { m_editor.cut(); }, IconKind::Cut);
    m_actions.copy = makeAction(editGroup, tr("Copy"), {QKeySequence(Qt::CTRL | Qt::Key_C)}, [this] { m_editor.copy(); }, IconKind::Copy);
    m_actions.paste = makeAction(editGroup, tr("Paste"), {QKeySequence(Qt::CTRL | Qt::Key_V)}, [this] { m_editor.paste(); }, IconKind::Paste);
    m_actions.remove = makeAction(editGroup, tr("Delete"), {QKeySequence(Qt::Key_Delete)}, [this] {
        // In the Clip Bin, Delete removes the file from the bin; on the timeline it deletes the selection.
        if (m_clipBin->hasListFocus()) {
            m_clipBin->removeSelected();
        } else {
            m_editor.deleteSelection();
        }
    });
    m_actions.split = makeAction(editGroup, tr("Split"), {QKeySequence(Qt::Key_S)}, [this] { m_editor.split(); }, IconKind::Split);
    edit->addActions({m_actions.undo, m_actions.redo});
    edit->addSeparator();
    edit->addActions({m_actions.cut, m_actions.copy, m_actions.paste, m_actions.remove});
    edit->addSeparator();
    edit->addAction(m_actions.split);
    edit->addAction(makeAction(editGroup, tr("Split all"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S)}, [this] { m_editor.splitAll(); }));
    edit->addSeparator();
    edit->addAction(makeAction(editGroup, tr("Editing &dimensions..."), {}, [this] { editDimensions(); }));
    m_timelinePanel->setEditActions(m_actions.undo, m_actions.redo, m_actions.cut, m_actions.split, m_actions.copy,
                                    m_actions.paste);
    m_timelinePanel->setClipMenuActions({m_actions.cut, m_actions.copy, m_actions.paste, m_actions.remove, nullptr, m_actions.split});

    QMenu* view = menuBar()->addMenu(tr("&View"));
    view->addAction(makeAction(viewGroup, tr("Zoom in"), {QKeySequence(Qt::CTRL | Qt::Key_Plus), QKeySequence(Qt::CTRL | Qt::Key_Equal)},
                               [timeline] { timeline->zoomIn(); }, IconKind::ZoomIn));
    view->addAction(makeAction(viewGroup, tr("Zoom out"), {QKeySequence(Qt::CTRL | Qt::Key_Minus)}, [timeline] { timeline->zoomOut(); },
                               IconKind::ZoomOut));
    view->addAction(makeAction(viewGroup, tr("Zoom to fit"), {QKeySequence(Qt::CTRL | Qt::Key_F9)}, [timeline] { timeline->zoomToFit(); }));
    view->addAction(makeAction(viewGroup, tr("Zoom to max"), {QKeySequence(Qt::CTRL | Qt::Key_F11)}, [timeline] { timeline->zoomToMax(); }));
    view->addAction(makeAction(viewGroup, tr("Zoom to selection"), {QKeySequence(Qt::CTRL | Qt::Key_F10)}, [this, timeline] {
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

    // Timeline snapping, as View › Timeline Snapping in the reference editor; remembered between sessions.
    view->addSeparator();
    QMenu* snapping = view->addMenu(Icons::icon(IconKind::Magnet), tr("Timeline snapping"));
    const auto checkable = [this](QMenu* menu, const QString& text, const QString& key, std::optional<IconKind> icon = std::nullopt) {
        auto* action = new QAction(text, this);
        action->setCheckable(true);
        action->setChecked(settings()->value(key, true).toBool());
        if (icon) {
            action->setIcon(Icons::icon(*icon));
        }
        menu->addAction(action);
        connect(action, &QAction::toggled, this, [this, key](bool on) {
            settings()->setValue(key, on);
            applySnapping();
        });
        return action;
    };
    m_actions.snapping = checkable(snapping, tr("Snapping"), QStringLiteral("timeline/snapping"), IconKind::Magnet);
    m_actions.snapping->setToolTip(tr("Snapping: clips stick to clip edges and the playhead while dragging "
                                      "<span style='color:#a3a8b0'>(hold Ctrl to invert)</span>"));
    snapping->addSeparator();
    m_actions.snapToEdges = checkable(snapping, tr("To clip edges"), QStringLiteral("timeline/snapToEdges"));
    m_actions.snapToPlayhead = checkable(snapping, tr("To the playhead"), QStringLiteral("timeline/snapToPlayhead"));
    m_timelinePanel->setSnapAction(m_actions.snapping);
    applySnapping();

    QMenu* play = menuBar()->addMenu(tr("&Play"));
    m_actions.playPause = makeAction(playGroup, tr("Play/Pause"), {QKeySequence(Qt::Key_Space), QKeySequence(Qt::CTRL | Qt::Key_Space)},
                                     [this] { playPause(); }, IconKind::Play);
    play->addAction(m_actions.playPause);
    play->addAction(makeAction(playGroup, tr("Play from beginning"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Space)},
                               [this] { playFrom(0); }));
    play->addAction(makeAction(playGroup, tr("Stop"), {QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Space)}, [this] { stopAndReturn(); }));
    play->addSeparator();
    play->addAction(makeAction(playGroup, tr("Jump to beginning"), {QKeySequence(Qt::CTRL | Qt::Key_Home)}, [this] {
        m_playback.stop();
        m_editor.jumpToStart(false);
    }));
    play->addAction(makeAction(playGroup, tr("Jump to end"), {QKeySequence(Qt::CTRL | Qt::Key_End)}, [this] {
        m_playback.stop();
        m_editor.jumpToEnd(false);
    }));
    m_actions.previousClip = makeAction(playGroup, tr("Previous clip"), {QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Left)}, [this] {
        m_playback.stop();
        m_editor.jumpToAdjacentClip(false, false);
        followPlayhead();
    }, IconKind::PreviousClip);
    m_actions.nextClip = makeAction(playGroup, tr("Next clip"), {QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Right)}, [this] {
        m_playback.stop();
        m_editor.jumpToAdjacentClip(true, false);
        followPlayhead();
    }, IconKind::NextClip);
    m_actions.stepBackward = makeAction(playGroup, tr("Step backward"), {QKeySequence(Qt::CTRL | Qt::Key_Left)}, [this] {
        m_playback.stop();
        m_editor.stepFrames(-1);
        followPlayhead();
    }, IconKind::StepBackward);
    m_actions.stepForward = makeAction(playGroup, tr("Step forward"), {QKeySequence(Qt::CTRL | Qt::Key_Right)}, [this] {
        m_playback.stop();
        m_editor.stepFrames(1);
        followPlayhead();
    }, IconKind::StepForward);
    play->addActions({m_actions.previousClip, m_actions.nextClip, m_actions.stepBackward, m_actions.stepForward});
    m_preview->setTransportActions(m_actions.previousClip, m_actions.stepBackward, m_actions.playPause,
                                   m_actions.stepForward, m_actions.nextClip);

    // Full screen preview (Alt+Enter, Esc leaves). The window's keys keep working there: the full screen window
    // gets every action of this one.
    QAction* fullScreen = makeAction(viewGroup, tr("Full screen preview"), {QKeySequence(Qt::ALT | Qt::Key_Return), QKeySequence(Qt::ALT | Qt::Key_Enter)},
                                     [this] { m_preview->setFullScreen(!m_preview->isFullScreen()); }, IconKind::FullScreen);
    view->addSeparator();
    view->addAction(fullScreen);
    m_preview->setFullScreenAction(fullScreen);

    QMenu* tools = menuBar()->addMenu(tr("&Tools"));
    tools->addAction(makeDisabledAction(tr("Record the screen"), QKeySequence(Qt::CTRL | Qt::Key_R), IconKind::Record));

    QMenu* help = menuBar()->addMenu(tr("&Help"));
    help->addAction(Icons::icon(IconKind::Callouts), tr("Edit with &Claude (MCP)..."), this, [this] {
        ClaudeSetupDialog(clipforgeMcpPath(), ClaudeDesktopConfig::configPaths(), this).exec();
    });
    help->addAction(Icons::icon(IconKind::Keyboard), tr("&Keyboard shortcuts..."), this, [this] {
        ShortcutsDialog(shortcutGroups(), this).exec();
    });
    help->addSeparator();
    help->addAction(tr("About SillyClipforge"), this, [this] {
        QMessageBox::about(this, tr("About SillyClipforge"), tr("SillyClipforge %1\nScreen recording and video editing.")
                                                             .arg(QApplication::applicationVersion()));
    });
}

void MainWindow::createToolBar() {
    QToolBar* bar = addToolBar(tr("Main"));
    bar->setObjectName(QStringLiteral("mainToolBar"));
    bar->setMovable(false);
    bar->setIconSize(QSize(20, 20));
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->addAction(makeDisabledAction(tr("Record the screen"), QKeySequence(Qt::CTRL | Qt::Key_R), IconKind::Record));
    bar->addAction(m_actions.importMedia);
    bar->addAction(m_actions.produce);
    bar->widgetForAction(m_actions.produce)->setObjectName(QStringLiteral("produceButton"));

    auto* spacer = new QWidget(bar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bar->addWidget(spacer);
    auto* shortcuts = new QAction(Icons::icon(IconKind::Keyboard), tr("Shortcuts"), this);
    shortcuts->setToolTip(tr("Keyboard shortcuts (the same as in Camtasia Studio 8)"));
    connect(shortcuts, &QAction::triggered, this, [this] { ShortcutsDialog(shortcutGroups(), this).exec(); });
    bar->addAction(shortcuts);
    for (QWidget* widget : bar->findChildren<QWidget*>()) {
        widget->setFocusPolicy(Qt::NoFocus);
    }
}

void MainWindow::createHiddenShortcuts() {
    // Keys of the reference editor that have no menu item (docs/camtasia8-behaviour.md).
    const QString group = tr("Timeline navigation");
    const auto step = [this](int frames) {
        m_playback.stop();
        m_editor.stepFrames(frames);
        followPlayhead();
    };
    makeAction(group, tr("Step backward / rewind (hold)"), {QKeySequence(Qt::Key_Left)}, [step] { step(-1); });
    makeAction(group, tr("Step forward / fast forward (hold)"), {QKeySequence(Qt::Key_Right)}, [step] { step(1); });
    makeAction(group, tr("Extend selection left (green handle)"),
               {QKeySequence(Qt::SHIFT | Qt::Key_Left), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Left)},
               [this] { m_editor.extendRange(-1); });
    makeAction(group, tr("Extend selection right (red handle)"),
               {QKeySequence(Qt::SHIFT | Qt::Key_Right), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Right)},
               [this] { m_editor.extendRange(1); });
    makeAction(group, tr("Select to beginning"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Home)}, [this] { m_editor.jumpToStart(true); });
    makeAction(group, tr("Select to end"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_End)}, [this] { m_editor.jumpToEnd(true); });
    makeAction(group, tr("Select previous clip"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::ALT | Qt::Key_Left)},
               [this] { m_editor.selectAdjacentClip(false); });
    makeAction(group, tr("Select next clip"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::ALT | Qt::Key_Right)},
               [this] { m_editor.selectAdjacentClip(true); });
    makeAction(group, tr("Select all"), {QKeySequence(Qt::CTRL | Qt::Key_A)}, [this] { m_editor.selectAll(); });
    makeAction(tr("Effects"), tr("Add callout"), {QKeySequence(Qt::Key_C)}, [this] {
        m_tools->showPage(m_callouts);
        m_callouts->addCallout();
    });
}

// Settings live in the user's settings store, or in the file the options name (tests use a throwaway file).
std::unique_ptr<QSettings> MainWindow::settings() const {
    if (!m_options.settingsFile.isEmpty()) {
        return std::make_unique<QSettings>(m_options.settingsFile, QSettings::IniFormat);
    }
    return std::make_unique<QSettings>();
}

QStringList MainWindow::recentProjects() const {
    QStringList recent = settings()->value(QStringLiteral("recentProjects")).toStringList();
    recent.erase(std::remove_if(recent.begin(), recent.end(), [](const QString& path) { return !QFileInfo::exists(path); }),
                 recent.end());
    return recent;
}

void MainWindow::rememberRecent(const QString& path) {
    QStringList recent = recentProjects();
    recent.removeAll(path);
    recent.prepend(path);
    while (recent.size() > kMaxRecentProjects) {
        recent.removeLast();
    }
    settings()->setValue(QStringLiteral("recentProjects"), recent);
}

void MainWindow::fillRecentMenu() {
    m_recentMenu->clear();
    const QStringList recent = recentProjects();
    if (recent.isEmpty()) {
        m_recentMenu->addAction(tr("No recent projects"))->setEnabled(false);
        return;
    }
    for (int index = 0; index < recent.size(); ++index) {
        const QString path = recent.at(index);
        QAction* action = m_recentMenu->addAction(QStringLiteral("&%1  %2").arg(index + 1).arg(QFileInfo(path).completeBaseName()), this,
                                                  [this, path] {
                                                      if (!maybeSave()) {
                                                          return;
                                                      }
                                                      const QString error = openProject(path);
                                                      if (!error.isEmpty()) {
                                                          QMessageBox::warning(this, tr("Open project"), error);
                                                      }
                                                  });
        action->setToolTip(QDir::toNativeSeparators(path));
        action->setStatusTip(QDir::toNativeSeparators(path));
    }
    m_recentMenu->addSeparator();
    m_recentMenu->addAction(tr("Clear the list"), this, [this] { settings()->remove(QStringLiteral("recentProjects")); });
}

void MainWindow::applySnapping() {
    m_timelinePanel->view()->setSnapping(m_actions.snapping->isChecked(), m_actions.snapToEdges->isChecked(),
                                         m_actions.snapToPlayhead->isChecked());
}

QList<ShortcutGroup> MainWindow::shortcutGroups() const {
    QList<ShortcutGroup> groups;
    for (const auto& [group, action] : m_shortcutActions) {
        if (action->shortcuts().isEmpty()) {
            continue;
        }
        auto found = std::find_if(groups.begin(), groups.end(), [&](const ShortcutGroup& g) { return g.title == group; });
        if (found == groups.end()) {
            groups.append(ShortcutGroup{group, {}});
            found = std::prev(groups.end());
        }
        found->rows.append({plainText(action->text()), keysText(action->shortcuts())});
    }
    groups.append(ShortcutGroup{tr("Mouse on the timeline"),
                                {{tr("Select a clip / add to the selection"), tr("Click / Ctrl+click, Shift+click")},
                                 {tr("Move a clip (snaps to edges and the playhead)"), tr("Drag")},
                                 {tr("Move without snapping"), tr("Ctrl+drag")},
                                 {tr("Ripple move (later clips follow)"), tr("Shift+drag")},
                                 {tr("Trim a clip"), tr("Drag its start or end")},
                                 {tr("Ripple trim"), tr("Shift+drag its start or end")},
                                 {tr("Playhead selection"), tr("Drag the green / red handle")},
                                 {tr("Zoom"), tr("Ctrl+mouse wheel")},
                                 {tr("Scroll sideways"), tr("Shift+mouse wheel")},
                                 {tr("Add media"), tr("Drag from the Clip Bin or drop files")}}});
    groups.append(ShortcutGroup{tr("Clip Bin"),
                                {{tr("Preview a clip"), tr("Double-click")},
                                 {tr("Add to timeline at playhead, remove, import"), tr("Right-click")},
                                 {tr("Remove from the Clip Bin"), tr("Delete")}}});
    return groups;
}

// Project files -------------------------------------------------------------------------------------------------

bool MainWindow::hasUnsavedChanges() const {
    return m_editor.revision() != m_savedRevision || m_binRevision != m_savedBinRevision;
}

void MainWindow::updateTitle() {
    const QString name = m_projectPath.isEmpty() ? tr("Untitled") : QFileInfo(m_projectPath).completeBaseName();
    setWindowTitle(tr("%1[*] - SillyClipforge").arg(name));
    setWindowModified(hasUnsavedChanges());
}

void MainWindow::newProject() {
    m_playback.stop();
    m_source.reset();
    m_clipBin->clear();
    m_editor.loadTimeline(Timeline());
    m_projectPath.clear();
    m_savedRevision = m_editor.revision();
    m_savedBinRevision = m_binRevision;
    updateTitle();
}

QString MainWindow::openProject(const QString& path) {
    QString error;
    const std::optional<ProjectData> project = ProjectFile::load(path, error);
    if (!project) {
        qWarning("open project %s failed: %s", qPrintable(path), qPrintable(error));
        return error;
    }
    qInfo("open project %s", qPrintable(path));
    m_playback.stop();
    m_source.reset();
    m_clipBin->clear();
    QStringList missing;
    for (const QString& media : project->clipBin) {
        const ProbeResult probed = m_probe.probe(media);
        if (probed.ok()) {
            m_clipBin->addMedia(*probed.info);
        } else {
            missing.append(QDir::toNativeSeparators(media));
        }
    }
    m_clipBin->setGroups(project->groups);
    m_editor.loadTimeline(project->timeline);
    m_projectPath = path;
    m_savedRevision = m_editor.revision();
    m_savedBinRevision = m_binRevision;
    rememberRecent(path);
    updateTitle();
    m_timelinePanel->zoomToFit();
    if (!missing.isEmpty()) {
        return tr("These media files are missing:\n%1").arg(missing.join(QLatin1Char('\n')));
    }
    statusBar()->showMessage(tr("Opened %1").arg(QDir::toNativeSeparators(path)), kStatusMessageMs);
    return {};
}

QString MainWindow::saveProject(const QString& path) {
    const QString error = ProjectFile::save(path, ProjectData{m_editor.timeline(), m_clipBin->paths(), m_clipBin->groups()});
    if (!error.isEmpty()) {
        qWarning("save project %s failed: %s", qPrintable(path), qPrintable(error));
        return error;
    }
    qInfo("saved project %s", qPrintable(path));
    m_projectPath = path;
    m_savedRevision = m_editor.revision();
    m_savedBinRevision = m_binRevision;
    rememberRecent(path);
    updateTitle();
    statusBar()->showMessage(tr("Saved %1").arg(QDir::toNativeSeparators(path)), kStatusMessageMs);
    return {};
}

bool MainWindow::maybeSave() {
    if (!hasUnsavedChanges()) {
        return true;
    }
    const QString name = m_projectPath.isEmpty() ? tr("Untitled") : QFileInfo(m_projectPath).fileName();
    const auto answer = QMessageBox::question(this, tr("SillyClipforge"), tr("Save changes to %1?").arg(name),
                                              QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Save) {
        return saveProjectCommand();
    }
    return answer == QMessageBox::Discard;
}

void MainWindow::newProjectCommand() {
    if (maybeSave()) {
        newProject();
    }
}

void MainWindow::openProjectCommand() {
    if (!maybeSave()) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, tr("Open project"), m_projectPath.isEmpty() ? Workspace::folder() : QFileInfo(m_projectPath).absolutePath(),
                                                      tr("SillyClipforge projects (*.%1)").arg(QLatin1String(ProjectFile::kExtension)));
    if (path.isEmpty()) {
        return;
    }
    const QString error = openProject(path);
    if (!error.isEmpty()) {
        QMessageBox::warning(this, tr("Open project"), error);
    }
}

bool MainWindow::saveProjectCommand() {
    if (m_projectPath.isEmpty()) {
        return saveProjectAsCommand();
    }
    const QString error = saveProject(m_projectPath);
    if (!error.isEmpty()) {
        QMessageBox::warning(this, tr("Save project"), error);
        return false;
    }
    return true;
}

bool MainWindow::saveProjectAsCommand() {
    const QString folder = m_projectPath.isEmpty()
                               ? Workspace::folder()
                               : QFileInfo(m_projectPath).absolutePath();
    QDir().mkpath(folder);
    QString path = QFileDialog::getSaveFileName(this, tr("Save project as"),
                                                QDir(folder).filePath(QFileInfo(m_projectPath).fileName().isEmpty()
                                                                          ? tr("Untitled.cfproj")
                                                                          : QFileInfo(m_projectPath).fileName()),
                                                tr("SillyClipforge projects (*.%1)").arg(QLatin1String(ProjectFile::kExtension)));
    if (path.isEmpty()) {
        return false;
    }
    if (!isProjectFile(path)) {
        path += QStringLiteral(".") + QLatin1String(ProjectFile::kExtension);
    }
    const QString error = saveProject(path);
    if (!error.isEmpty()) {
        QMessageBox::warning(this, tr("Save project"), error);
        return false;
    }
    return true;
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (maybeSave()) {
        event->accept();
    } else {
        event->ignore();
    }
}

// Media ---------------------------------------------------------------------------------------------------------

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (!localFiles(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent* event) {
    const QStringList files = localFiles(event->mimeData());
    if (!files.isEmpty()) {
        event->acceptProposedAction();
        importFiles(files);
    }
}

void MainWindow::importMedia() {
    importFiles(QFileDialog::getOpenFileNames(this, tr("Import media"), {}, kMediaFilter));
}

void MainWindow::importFiles(const QStringList& paths) {
    QStringList errors;
    int imported = 0;
    for (const QString& path : paths) {
        if (isProjectFile(path)) {
            if (maybeSave()) {
                const QString error = openProject(path);
                if (!error.isEmpty()) {
                    errors << error;
                }
            }
            continue;
        }
        const ProbeResult result = m_probe.probe(path);
        if (result.ok()) {
            m_clipBin->addMedia(*result.info);
            ++imported;
        } else {
            errors << result.error;
        }
    }
    if (imported > 0) {
        m_tools->showPage(m_clipBin);
        statusBar()->showMessage(tr("Imported %n file(s) into the Clip Bin", nullptr, imported), kStatusMessageMs);
    }
    if (!errors.isEmpty()) {
        qWarning("import: %s", qPrintable(errors.join(QStringLiteral("; "))));
        QMessageBox::warning(this, tr("Import media"), errors.join(QLatin1Char('\n')));
    }
}

void MainWindow::addFilesToTimeline(const QStringList& paths, int track, std::int64_t startUs) {
    importFiles(paths);
    std::int64_t start = startUs;
    for (const QString& path : paths) {
        if (const MediaInfo* media = m_clipBin->mediaFor(path)) {
            const ClipId id = m_editor.addMedia(*media, track, start);
            start = m_editor.timeline().clip(id)->endUs();
            track = m_editor.timeline().trackOf(id);
        }
    }
}

void MainWindow::removeUnusedMedia() {
    QStringList unused;
    for (const QString& path : m_clipBin->paths()) {
        const QVector<ClipId> ids = m_editor.timeline().clipIds();
        const bool used = std::any_of(ids.begin(), ids.end(), [&](ClipId id) { return m_editor.timeline().clip(id)->mediaPath == path; });
        if (!used) {
            unused.append(path);
        }
    }
    m_clipBin->removeMedia(unused);
}

void MainWindow::previewMedia(const MediaInfo& media) {
    m_playback.stop();
    SourcePreview source{media, Timeline(), 0};
    if (media.video) {
        source.timeline.setCanvasSize({media.video->width, media.video->height});
    }
    source.timeline.insertClip(0, TimelineEditor::clipFor(media));
    m_source = source;
    statusBar()->showMessage(tr("Previewing %1 from the Clip Bin. Space plays it; click the timeline to go back.")
                                 .arg(QFileInfo(media.path).fileName()),
                             kStatusMessageMs);
    updatePreview();
}

void MainWindow::leaveMediaPreview() {
    if (m_source) {
        m_playback.stop();
        m_source.reset();
        updatePreview();
    }
}

const Timeline& MainWindow::shownTimeline() const { return m_source ? m_source->timeline : m_editor.timeline(); }

std::int64_t MainWindow::shownPositionUs() const { return m_source ? m_source->positionUs : m_editor.playheadUs(); }

void MainWindow::setShownPosition(std::int64_t positionUs) {
    if (m_source) {
        m_source->positionUs = std::clamp<std::int64_t>(positionUs, 0, m_source->timeline.durationUs());
        updatePreview();
    } else {
        // Seeking with the scrubber keeps the playhead selection, as moving the playhead on the ruler does.
        m_editor.movePlayhead(positionUs);
    }
}

void MainWindow::showPlaybackPosition(std::int64_t positionUs) {
    // Playing never touches the playhead selection: a selection plays again and again.
    if (m_source) {
        setShownPosition(positionUs);
    } else {
        m_editor.movePlayhead(std::clamp<std::int64_t>(positionUs, 0, m_editor.timeline().durationUs()));
    }
}

// Produce -------------------------------------------------------------------------------------------------------

void MainWindow::produce() {
    m_playback.stop();
    if (m_editor.timeline().durationUs() <= 0) {
        QMessageBox::information(this, tr("Produce and share"), tr("Add media to the timeline first."));
        return;
    }
    const QSize canvas = m_editor.timeline().canvasSize().isEmpty() ? QSize(1280, 720) : m_editor.timeline().canvasSize();
    ProduceDialog dialog(m_projectPath.isEmpty() ? QString() : QFileInfo(m_projectPath).completeBaseName(), canvas, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    ExportSettings settings = productionSettings(dialog.outputPath(), dialog.preset(), dialog.customSize());
    dialog.applyQuality(settings);
    qInfo("produce: %dx%d at %d fps, video %lld bit/s (0 = automatic), audio %d bit/s", settings.size.width(), settings.size.height(),
          settings.framesPerSecond, static_cast<long long>(settings.videoBitRate), settings.audioBitRate);
    const ExportResult result = runProduction(settings, true);
    if (result.cancelled) {
        statusBar()->showMessage(tr("Production cancelled"), kStatusMessageMs);
    } else if (!result.ok()) {
        QMessageBox::warning(this, tr("Produce and share"), result.error);
    } else {
        statusBar()->showMessage(tr("Produced %1").arg(QDir::toNativeSeparators(settings.path)));
        showProductionComplete(settings.path, tr("%1×%2, H.264 (%3) + AAC. Rendered in %4 s (%5 frames per second).")
                                                  .arg(settings.size.width())
                                                  .arg(settings.size.height())
                                                  .arg(result.videoEncoder)
                                                  .arg(result.stats.totalMs / 1000.0, 0, 'f', 1)
                                                  .arg(result.stats.framesPerSecond(), 0, 'f', 0));
    }
}

QSize MainWindow::recordingDimensions() const {
    // The earliest video on the timeline, as the reference editor takes its first recording.
    const Clip* first = nullptr;
    const Timeline& timeline = m_editor.timeline();
    for (const ClipId id : timeline.clipIds()) {
        const Clip* clip = timeline.clip(id);
        if (clip->kind == ClipKind::Media && clip->hasVideo && (first == nullptr || clip->startUs < first->startUs)) {
            first = clip;
        }
    }
    if (first == nullptr) {
        return {};
    }
    const MediaInfo* media = m_clipBin->mediaFor(first->mediaPath);
    std::optional<MediaInfo> probed;
    if (media == nullptr) {
        probed = m_probe.probe(first->mediaPath).info;
        media = probed ? &*probed : nullptr;
    }
    return media != nullptr && media->video ? QSize(media->video->width, media->video->height) : QSize();
}

void MainWindow::editDimensions() {
    m_playback.stop();
    const QSize recording = recordingDimensions();
    EditingDimensionsDialog dialog(m_editor.timeline().canvasSize(), m_editor.timeline().background(), recording, this);
    if (dialog.exec() == QDialog::Accepted) {
        m_editor.setEditingDimensions(dialog.dimensions(), dialog.background(), recording);
    }
}

void MainWindow::exportAudio() {
    m_playback.stop();
    if (m_editor.timeline().durationUs() <= 0) {
        QMessageBox::information(this, tr("Export audio"), tr("Add media to the timeline first."));
        return;
    }
    const QString name = m_projectPath.isEmpty() ? tr("Untitled Project") : QFileInfo(m_projectPath).completeBaseName();
    const QString path = QFileDialog::getSaveFileName(this, tr("Export audio as"), QDir(Workspace::folder()).filePath(name + QStringLiteral(".m4a")),
                                                      tr("AAC audio (*.m4a);;WAV audio (*.wav)"));
    if (path.isEmpty()) {
        return;
    }
    const ExportResult result = runAudioExport(path, true);
    if (!result.ok() && !result.cancelled) {
        QMessageBox::warning(this, tr("Export audio"), result.error);
    } else if (result.ok()) {
        statusBar()->showMessage(tr("Exported audio to %1").arg(QDir::toNativeSeparators(path)), kStatusMessageMs);
    }
}

ExportSettings MainWindow::productionSettings(const QString& path, ProducePreset preset, QSize customSize) const {
    const QSize canvas = m_editor.timeline().canvasSize().isEmpty() ? QSize(1280, 720) : m_editor.timeline().canvasSize();
    ExportSettings settings = ProducePresets::settings(preset, canvas, path, customSize);
    settings.framesPerSecond = TimelineEditor::kFramesPerSecond;
    return settings;
}

ExportResult MainWindow::runProduction(const ExportSettings& settings, bool showProgress) {
    return runExport(tr("Produce and share"), settings.path, showProgress,
                     [settings](const Timeline& timeline, const Exporter::Progress& progress) {
                         return Exporter::run(timeline, settings, progress);
                     });
}

ExportResult MainWindow::runAudioExport(const QString& path, bool showProgress) {
    return runExport(tr("Export audio"), path, showProgress, [path](const Timeline& timeline, const Exporter::Progress& progress) {
        return Exporter::exportAudio(timeline, path, progress);
    });
}

ExportResult MainWindow::runExport(const QString& title, const QString& path, bool showProgress, const ExportJob& job) {
    m_playback.stop();
    // The worker renders a copy of the timeline; the dialog polls its progress.
    constexpr int kSteps = 1000;
    std::unique_ptr<QProgressDialog> progress;
    if (showProgress) {
        progress = std::make_unique<QProgressDialog>(tr("Rendering project..."), tr("Cancel"), 0, kSteps, this);
        progress->setWindowTitle(title);
        progress->setWindowModality(Qt::WindowModal);
        progress->setMinimumDuration(0);
        progress->setMinimumWidth(420);
        progress->setValue(0);
    } else {
        statusBar()->showMessage(tr("Rendering %1...").arg(QDir::toNativeSeparators(path)));
    }
    qInfo("%s: rendering %s", qPrintable(title), qPrintable(path));
    std::atomic<int> done{0};
    std::atomic<bool> cancelled{false};
    const Timeline snapshot = m_editor.timeline();
    QFutureWatcher<ExportResult> watcher;
    QEventLoop loop;
    QTimer poll;
    connect(&watcher, &QFutureWatcherBase::finished, &loop, &QEventLoop::quit);
    if (progress) {
        connect(&poll, &QTimer::timeout, progress.get(), [&] { progress->setValue(done.load()); });
        connect(progress.get(), &QProgressDialog::canceled, this, [&] { cancelled = true; });
    }
    watcher.setFuture(QtConcurrent::run([&] {
        return job(snapshot, [&](double fraction) {
            done = static_cast<int>(fraction * kSteps);
            return !cancelled.load();
        });
    }));
    poll.start(50);
    loop.exec();
    poll.stop();
    if (progress) {
        progress->close();
    }
    const ExportResult result = watcher.result();
    if (result.ok()) {
        qInfo("%s: wrote %s in %.1f s", qPrintable(title), qPrintable(path), result.stats.totalMs / 1000.0);
    } else {
        qWarning("%s: %s: %s", qPrintable(title), qPrintable(path), result.cancelled ? "cancelled" : qPrintable(result.error));
    }
    if (!showProgress) {
        statusBar()->showMessage(result.ok() ? tr("Produced %1").arg(QDir::toNativeSeparators(path)) : result.error,
                                 kStatusMessageMs);
    }
    return result;
}

void MainWindow::showProductionComplete(const QString& path, const QString& details) {
    const QString nativePath = QDir::toNativeSeparators(path);
    QMessageBox box(this);
    box.setWindowTitle(tr("Production complete"));
    box.setIcon(QMessageBox::Information);
    box.setTextFormat(Qt::RichText);
    box.setTextInteractionFlags(Qt::TextBrowserInteraction);
    // The path is a link that shows the file in the file manager.
    box.setText(tr("Your video is ready:<br><a href=\"%1\">%2</a><br><br>%3")
                    .arg(QUrl::fromLocalFile(QFileInfo(path).absolutePath()).toString(), nativePath.toHtmlEscaped(),
                         details.toHtmlEscaped()));
    if (auto* label = box.findChild<QLabel*>(QStringLiteral("qt_msgbox_label"))) {
        label->setOpenExternalLinks(true);
    }
    QPushButton* openFolder = box.addButton(tr("Open folder"), QMessageBox::ActionRole);
    openFolder->setIcon(Icons::icon(IconKind::OpenProject));
    QPushButton* play = box.addButton(tr("Play video"), QMessageBox::ActionRole);
    play->setIcon(Icons::icon(IconKind::Play, Colors::text));
    box.addButton(QMessageBox::Ok);
    box.setDefaultButton(QMessageBox::Ok);
    box.exec();
    if (box.clickedButton() == openFolder) {
        showInFileManager(path);
    } else if (box.clickedButton() == play) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    }
}

void MainWindow::showInFileManager(const QString& path) {
#if defined(Q_OS_WIN)
    // Explorer opens the folder with the file selected.
    QProcess::startDetached(QStringLiteral("explorer.exe"), {QStringLiteral("/select,"), QDir::toNativeSeparators(path)});
#elif defined(Q_OS_MACOS)
    QProcess::startDetached(QStringLiteral("open"), {QStringLiteral("-R"), path});
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

// Playback and preview ------------------------------------------------------------------------------------------

void MainWindow::playPause() {
    if (m_playback.isPlaying()) {
        m_playback.stop();
        return;
    }
    // With a playhead selection (green and red handles) only the selection plays, as in the reference editor.
    const TimeRange range = m_source ? TimeRange{} : m_editor.range();
    if (!range.isEmpty()) {
        const std::int64_t at = shownPositionUs();
        playFrom(at >= range.startUs && at < range.endUs ? at : range.startUs, range.endUs);
        return;
    }
    const std::int64_t end = shownTimeline().durationUs();
    playFrom(shownPositionUs() >= end ? 0 : shownPositionUs());
}

void MainWindow::playFrom(std::int64_t positionUs, std::optional<std::int64_t> endUs) {
    const Timeline& timeline = shownTimeline();
    const std::int64_t end = std::min(endUs.value_or(timeline.durationUs()), timeline.durationUs());
    if (end <= 0 || positionUs >= end) {
        return;
    }
    showPlaybackPosition(positionUs);
    qInfo("playback from %lld to %lld us%s", static_cast<long long>(positionUs), static_cast<long long>(end),
          m_source ? " (Clip Bin preview)" : "");
    // The sound card sets the pace when there is one, so the picture stays with the sound. The device runs on
    // its own thread; if it fails, the clock carries on by the wall clock.
    if (m_options.audioOutput) {
        m_audio.start(timeline, positionUs);
        m_playback.play(positionUs, end, [this] { return m_audio.playedUs(); });
    } else {
        m_playback.play(positionUs, end);
    }
}

void MainWindow::followPlayhead() {
    if (!m_source) {
        m_timelinePanel->ensureVisible(m_editor.playheadUs());
    }
}

QString MainWindow::autosavePath() const {
    const QString folder = m_options.autosaveFolder.isEmpty() ? QDir(Workspace::folder()).filePath(QStringLiteral("Autosave"))
                                                              : m_options.autosaveFolder;
    return QDir(folder).filePath(tr("Untitled (autosave).%1").arg(QLatin1String(ProjectFile::kExtension)));
}

QString MainWindow::autosave() {
    if (!hasUnsavedChanges() || (m_editor.revision() == m_autosavedRevision && m_binRevision == m_autosavedBinRevision)) {
        return {};
    }
    m_autosavedRevision = m_editor.revision();
    m_autosavedBinRevision = m_binRevision;
    if (!m_projectPath.isEmpty()) {
        const QString error = saveProject(m_projectPath);
        if (!error.isEmpty()) {
            qWarning("autosave failed: %s", qPrintable(error));
            statusBar()->showMessage(tr("Autosave failed: %1").arg(error), kStatusMessageMs);
            return {};
        }
        qInfo("autosaved %s", qPrintable(m_projectPath));
        statusBar()->showMessage(tr("Autosaved %1").arg(QDir::toNativeSeparators(m_projectPath)), kStatusMessageMs);
        return m_projectPath;
    }
    // An untitled project goes to a file of its own; the project stays untitled (Save still asks where).
    const QString path = autosavePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    const QString error = ProjectFile::save(path, ProjectData{m_editor.timeline(), m_clipBin->paths(), m_clipBin->groups()});
    if (!error.isEmpty()) {
        qWarning("autosave failed: %s", qPrintable(error));
        statusBar()->showMessage(tr("Autosave failed: %1").arg(error), kStatusMessageMs);
        return {};
    }
    rememberRecent(path);
    qInfo("autosaved the untitled project to %s", qPrintable(path));
    statusBar()->showMessage(tr("Autosaved to %1 (File › Recent projects)").arg(QDir::toNativeSeparators(path)), kStatusMessageMs);
    return path;
}

QString MainWindow::clipforgeMcpPath() {
#if defined(Q_OS_WIN)
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("sillyclipforge-mcp.exe"));
#else
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("sillyclipforge-mcp"));
#endif
}

bool MainWindow::isPreviewFullScreen() const { return m_preview->isFullScreen(); }

void MainWindow::stopAndReturn() {
    const bool wasPlaying = m_playback.isPlaying();
    m_playback.stop();
    if (wasPlaying) {
        showPlaybackPosition(m_playback.startedAtUs());
    }
}

void MainWindow::onEditorChanged() {
    // Working on the timeline leaves a Clip Bin preview.
    if (m_source) {
        m_playback.stop();
        m_source.reset();
    }
    const bool hasRange = !m_editor.range().isEmpty();
    const bool hasSelection = hasRange || !m_editor.selection().isEmpty();
    m_actions.undo->setEnabled(m_editor.canUndo());
    m_actions.redo->setEnabled(m_editor.canRedo());
    m_actions.cut->setEnabled(hasSelection);
    m_actions.copy->setEnabled(hasSelection);
    m_actions.paste->setEnabled(m_editor.hasClipboard());

    for (const ClipId id : m_editor.timeline().clipIds()) {
        const Clip* clip = m_editor.timeline().clip(id);
        if (clip->hasAudio) {
            m_waveforms.request(clip->mediaPath);
        }
        if (clip->hasVideo) {
            m_thumbnails.request(clip->mediaPath, clip->mediaDurationUs > 0 ? clip->mediaDurationUs : clip->durationUs);
        }
    }
    updatePreview();
    updateTitle();
}

void MainWindow::updatePreview() {
    const Timeline& timeline = shownTimeline();
    const std::int64_t position = shownPositionUs();
    m_preview->setDuration(timeline.durationUs());
    m_preview->setPosition(position);
    const QSize canvas = timeline.canvasSize();
    const QString size = canvas.isEmpty() ? tr("No editing dimensions yet") : tr("%1 × %2").arg(canvas.width()).arg(canvas.height());
    if (m_source) {
        m_preview->setTitle(tr("Clip Bin preview: %1").arg(QFileInfo(m_source->media.path).fileName()), size);
    } else {
        m_preview->setTitle(tr("Timeline"), size);
    }
    m_preview->canvas()->setCanvas(canvas, timeline.calloutsAt(position), position, timeline.background());
    // Callouts are edited on the canvas only on the timeline itself, not in a Clip Bin preview.
    m_preview->canvas()->setEditable(!m_source.has_value());
    const QSet<ClipId>& selection = m_editor.selection();
    m_preview->canvas()->setSelectedCallout(selection.size() == 1 ? *selection.begin() : 0);
    requestPreviewFrame();
}

void MainWindow::requestPreviewFrame() {
    const Timeline& timeline = shownTimeline();
    // At the very end of the timeline show the last frame rather than black.
    const std::int64_t duration = timeline.durationUs();
    const std::int64_t position = duration > 0 ? std::min(shownPositionUs(), duration - 1) : shownPositionUs();
    const auto shown = timeline.videoClipAt(position);
    if (!shown) {
        if (!m_lastRequest.path.isEmpty() || m_preview->canvas()->hasFrame()) {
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
    qWarning("preview frame: %s", qPrintable(error));
    statusBar()->showMessage(error, kStatusMessageMs);
}

} // namespace clipforge
