#pragma once

#include "core/Playback.h"
#include "core/TimelineEditor.h"
#include "media/AudioOutput.h"
#include "media/MediaProbe.h"
#include "media/WaveformCache.h"

#include <QKeySequence>
#include <QMainWindow>
#include <QThread>

#include <functional>

namespace clipforge {

class CalloutsPanel;
class ClipBinPanel;
class ToolPanel;
class FrameRenderer;
class PreviewPanel;
class TimelinePanel;

struct MainWindowOptions {
    // Off in tests, so running them never plays sound on the owner's speakers.
    bool audioOutput = true;
};

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(MainWindowOptions options = {}, QWidget* parent = nullptr);
    ~MainWindow() override;

    // Probes the files and adds them to the Clip Bin; reports the ones that are not media.
    void importFiles(const QStringList& paths);

    // For the integration tests, which check the state behind what the user did.
    const TimelineEditor& editor() const { return m_editor; }
    bool isPlaying() const { return m_playback.isPlaying(); }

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

    QAction* makeAction(const QString& text, const QList<QKeySequence>& shortcuts, std::function<void()> handler);
    QAction* makeDisabledAction(const QString& text, const QKeySequence& shortcut);
    void createMenus();
    void createToolBar();
    void createHiddenShortcuts();

    void importMedia();
    // Produce and share: the wizard, then rendering with a progress dialog.
    void produce();
    void playPause();
    void playFrom(std::int64_t positionUs);
    void stopAndReturn();
    void onEditorChanged();
    void requestPreviewFrame();
    void showFrame(quint64 requestId, const QImage& image);
    void showFrameError(quint64 requestId, const QString& error);

    MainWindowOptions m_options;
    TimelineEditor m_editor;
    MediaProbe m_probe;
    Playback m_playback;
    AudioOutput m_audio;
    WaveformCache m_waveforms;
    Actions m_actions;
    ToolPanel* m_tools = nullptr;
    CalloutsPanel* m_callouts = nullptr;
    ClipBinPanel* m_clipBin = nullptr;
    PreviewPanel* m_preview = nullptr;
    TimelinePanel* m_timelinePanel = nullptr;

    QThread m_renderThread;
    FrameRenderer* m_renderer = nullptr;
    quint64 m_requestId = 0;
    quint64 m_shownRequestId = 0;
    // The last request, to skip asking again for the same frame on every unrelated change.
    FrameRequest m_lastRequest;
};

} // namespace clipforge
