#pragma once

#include "core/Playback.h"
#include "core/TimelineEditor.h"
#include "media/AudioOutput.h"
#include "media/MediaProbe.h"
#include "media/ThumbnailCache.h"
#include "media/WaveformCache.h"
#include "ui/Icons.h"
#include "ui/UiModels.h"

#include <QKeySequence>
#include <QMainWindow>
#include <QThread>

#include <functional>
#include <optional>

namespace clipforge {

class CalloutsPanel;
class ClipBinPanel;
class FrameRenderer;
class PreviewPanel;
class TimelinePanel;
class ToolPanel;

struct MainWindowOptions {
    // Off in tests, so running them never plays sound on the owner's speakers.
    bool audioOutput = true;
};

class MainWindow final : public QMainWindow {
    Q_OBJECT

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

    // Shows a Clip Bin clip on its own in the preview (as a double-click in the Clip Bin does).
    void previewMedia(const MediaInfo& media);
    bool isPreviewingMedia() const { return m_source.has_value(); }

    // Every key and gesture, for Help › Keyboard Shortcuts.
    QList<ShortcutGroup> shortcutGroups() const;

    // For the integration tests, which check the state behind what the user did.
    const TimelineEditor& editor() const { return m_editor; }
    bool isPlaying() const { return m_playback.isPlaying(); }
    std::int64_t shownPositionUs() const;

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
    };

    // An action with its keys; its tooltip names the keys, and the Keyboard Shortcuts window lists it under group.
    QAction* makeAction(const QString& group, const QString& text, const QList<QKeySequence>& shortcuts,
                        std::function<void()> handler, std::optional<IconKind> icon = std::nullopt);
    QAction* makeDisabledAction(const QString& text, const QKeySequence& shortcut, std::optional<IconKind> icon = std::nullopt);
    void createMenus();
    void createToolBar();
    void createHiddenShortcuts();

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
    void playPause();
    void playFrom(std::int64_t positionUs);
    void stopAndReturn();
    void leaveMediaPreview();
    const Timeline& shownTimeline() const;
    void setShownPosition(std::int64_t positionUs);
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
    ToolPanel* m_tools = nullptr;
    CalloutsPanel* m_callouts = nullptr;
    ClipBinPanel* m_clipBin = nullptr;
    PreviewPanel* m_preview = nullptr;
    TimelinePanel* m_timelinePanel = nullptr;

    std::optional<SourcePreview> m_source;
    QString m_projectPath;
    quint64 m_savedRevision = 0;
    quint64 m_binRevision = 0;
    quint64 m_savedBinRevision = 0;

    QThread m_renderThread;
    FrameRenderer* m_renderer = nullptr;
    quint64 m_requestId = 0;
    quint64 m_shownRequestId = 0;
    // The last request, to skip asking again for the same frame on every unrelated change.
    FrameRequest m_lastRequest;
};

} // namespace clipforge
