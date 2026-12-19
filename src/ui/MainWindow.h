#pragma once

#include "core/Playback.h"
#include "core/TimelineEditor.h"
#include "media/AudioOutput.h"
#include "media/Exporter.h"
#include "media/MediaModels.h"
#include "media/MediaProbe.h"
#include "media/ThumbnailCache.h"
#include "media/WaveformCache.h"
#include "ui/Icons.h"
#include "ui/UiModels.h"

#include <QKeySequence>
#include <QMainWindow>
#include <QThread>

#include <QSettings>

#include <functional>
#include <memory>
#include <optional>

class QTimer;

namespace clipforge {

class AutomationController;
class AutomationServer;
class AudioPanel;
class CalloutsPanel;
class ClipBinPanel;
class FrameRenderer;
class LibraryPanel;
class PreviewPanel;
class TimelinePanel;
class ToolPanel;

struct MainWindowOptions {
    // Off in tests, so running them never plays sound on the owner's speakers.
    bool audioOutput = true;
    // An INI file for preferences and recent projects instead of the user's settings store (tests).
    QString settingsFile;
    // Where the Library's media is (default: library/ next to the executable).
    QString libraryFolder;
    // The local pipe agents drive the app through (sillyclipforge-mcp); empty = no automation (tests).
    QString automationPipe;
    // Unsaved work is saved this often (0 = never): into the project file, or for an untitled project into
    // autosaveFolder (default ~/SillyClipforge/Autosave).
    int autosaveIntervalMs = 60'000;
    QString autosaveFolder;
};

class MainWindow final : public QMainWindow {
    Q_OBJECT
    // Runs the agents' tools with the same editor, Clip Bin and production code the menus use.
    friend class AutomationController;

public:
    explicit MainWindow(MainWindowOptions options = {}, QWidget* parent = nullptr);
    ~MainWindow() override;

    // Probes the files and adds them to the Clip Bin; reports the ones that are not media. Project files
    // (*.cfproj) are opened instead.
    void importFiles(const QStringList& paths);

    // Project files without dialogs or questions (the menu commands ask first). Return an error, empty on success.
    void newProject();
    QString openProject(const QString& path);
    QString saveProject(const QString& path);
    QString projectPath() const { return m_projectPath; }
    bool hasUnsavedChanges() const;
    // Projects opened or saved lately, newest first (File › Recent projects); missing files are left out.
    QStringList recentProjects() const;

    // Shows a Clip Bin clip on its own in the preview (as a double-click in the Clip Bin does).
    void previewMedia(const MediaInfo& media);
    bool isPreviewingMedia() const { return m_source.has_value(); }

    // Every key and gesture, for Help › Keyboard Shortcuts.
    QList<ShortcutGroup> shortcutGroups() const;

    // For the integration tests, which check the state behind what the user did.
    const TimelineEditor& editor() const { return m_editor; }
    bool isPlaying() const { return m_playback.isPlaying(); }
    std::int64_t shownPositionUs() const;
    // Where an untitled project is autosaved.
    QString autosavePath() const;
    // Saves unsaved work now (the autosave timer calls this); returns the file written, empty when nothing was.
    QString autosave();
    bool isPreviewFullScreen() const;
    // The MCP server agents start (next to this executable).
    static QString clipforgeMcpPath();

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    struct Actions {
        QAction* importMedia = nullptr;
        QAction* produce = nullptr;
        QAction* undo = nullptr;
        QAction* redo = nullptr;
        QAction* cut = nullptr;
        QAction* copy = nullptr;
        QAction* paste = nullptr;
        QAction* remove = nullptr;
        QAction* split = nullptr;
        QAction* playPause = nullptr;
        QAction* stepBackward = nullptr;
        QAction* stepForward = nullptr;
        QAction* previousClip = nullptr;
        QAction* nextClip = nullptr;
        QAction* snapping = nullptr;
        QAction* snapToEdges = nullptr;
        QAction* snapToPlayhead = nullptr;
    };

    // An action with its keys; its tooltip names the keys, and the Keyboard Shortcuts window lists it under group.
    QAction* makeAction(const QString& group, const QString& text, const QList<QKeySequence>& shortcuts,
                        std::function<void()> handler, std::optional<IconKind> icon = std::nullopt);
    QAction* makeDisabledAction(const QString& text, const QKeySequence& shortcut, std::optional<IconKind> icon = std::nullopt);
    void createMenus();
    void createToolBar();
    void createHiddenShortcuts();
    void applySnapping();
    std::unique_ptr<QSettings> settings() const;
    void rememberRecent(const QString& path);
    void fillRecentMenu();

    // Menu commands: they ask about unsaved changes and show the file dialogs.
    void newProjectCommand();
    void openProjectCommand();
    bool saveProjectCommand();
    bool saveProjectAsCommand();
    // True when it is fine to drop the current project (saved, discarded, or nothing to lose).
    bool maybeSave();

    void importMedia();
    void addFilesToTimeline(const QStringList& paths, int track, std::int64_t startUs);
    void removeUnusedMedia();
    void produce();
    // Export audio as (Ctrl+D): the timeline's sound alone, to .m4a or .wav.
    void exportAudio();
    // Editing dimensions (Edit menu, or the size above the preview): canvas size and background.
    void editDimensions();
    // The size of the earliest video on the timeline (the Recording dimensions preset); empty without video.
    QSize recordingDimensions() const;
    // Produce's output size and frame rate for a file at path.
    ExportSettings productionSettings(const QString& path, ProducePreset preset, QSize customSize = {}) const;
    // Renders the timeline on a worker while the event loop runs; with showProgress, a progress dialog that can
    // cancel.
    ExportResult runProduction(const ExportSettings& settings, bool showProgress);
    ExportResult runAudioExport(const QString& path, bool showProgress);
    using ExportJob = std::function<ExportResult(const Timeline&, const Exporter::Progress&)>;
    // Runs an export of a copy of the timeline on a worker, with a progress dialog (or a status message).
    ExportResult runExport(const QString& title, const QString& path, bool showProgress, const ExportJob& job);
    // The result of Produce with buttons that open the folder (file selected) or play the video.
    void showProductionComplete(const QString& path, const QString& details);
    void showInFileManager(const QString& path);
    void playPause();
    // Plays to endUs, or to the end of what is shown.
    void playFrom(std::int64_t positionUs, std::optional<std::int64_t> endUs = std::nullopt);
    // After a key moved the playhead: the timeline scrolls so it stays in view.
    void followPlayhead();
    void stopAndReturn();
    void leaveMediaPreview();
    const Timeline& shownTimeline() const;
    void setShownPosition(std::int64_t positionUs);
    // Where playback is: moves the playhead and keeps the playhead selection.
    void showPlaybackPosition(std::int64_t positionUs);
    void onEditorChanged();
    void updatePreview();
    void updateTitle();
    void requestPreviewFrame();
    void showFrame(quint64 requestId, const QImage& image);
    void showFrameError(quint64 requestId, const QString& error);

    MainWindowOptions m_options;
    TimelineEditor m_editor;
    MediaProbe m_probe;
    Playback m_playback;
    AudioOutput m_audio;
    WaveformCache m_waveforms;
    ThumbnailCache m_thumbnails;
    Actions m_actions;
    QList<QPair<QString, QAction*>> m_shortcutActions;
    QMenu* m_recentMenu = nullptr;
    ToolPanel* m_tools = nullptr;
    CalloutsPanel* m_callouts = nullptr;
    AudioPanel* m_audioPanel = nullptr;
    LibraryPanel* m_library = nullptr;
    ClipBinPanel* m_clipBin = nullptr;
    PreviewPanel* m_preview = nullptr;
    TimelinePanel* m_timelinePanel = nullptr;

    std::optional<SourcePreview> m_source;
    QString m_projectPath;
    quint64 m_savedRevision = 0;
    quint64 m_binRevision = 0;
    quint64 m_savedBinRevision = 0;
    QTimer* m_autosaveTimer = nullptr;
    quint64 m_autosavedRevision = 0;
    quint64 m_autosavedBinRevision = 0;

    QThread m_renderThread;
    FrameRenderer* m_renderer = nullptr;
    quint64 m_requestId = 0;
    quint64 m_shownRequestId = 0;
    // The last request, to skip asking again for the same frame on every unrelated change.
    FrameRequest m_lastRequest;

    std::unique_ptr<AutomationController> m_automation;
    AutomationServer* m_automationServer = nullptr;
};

} // namespace clipforge
