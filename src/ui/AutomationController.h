#pragma once

#include "automation/AutomationModels.h"
#include "core/TimelineModels.h"

#include <QJsonObject>
#include <QSet>

#include <map>
#include <memory>

namespace clipforge {

class FrameDecoder;
class MainWindow;

// Runs the automation tools (AutomationTools::definitions) on a main window, on the GUI thread: the same editor
// methods the user's clicks and keys call, so an agent's edits show live, can be undone and saved. Never shows a
// dialog and never plays sound. Times are seconds in the API and microseconds inside.
class AutomationController final {
public:
    explicit AutomationController(MainWindow& window);
    ~AutomationController();

    AutomationResult execute(const QString& tool, const QJsonObject& arguments);

private:
    AutomationResult state() const;
    AutomationResult snapshot(const QJsonObject& arguments);
    AutomationResult importMedia(const QJsonObject& arguments);
    AutomationResult addToTimeline(const QJsonObject& arguments);
    AutomationResult split(const QJsonObject& arguments);
    AutomationResult deleteClips(const QJsonObject& arguments);
    AutomationResult deleteRange(const QJsonObject& arguments);
    AutomationResult moveClip(const QJsonObject& arguments);
    AutomationResult trimClip(const QJsonObject& arguments);
    AutomationResult addCallout(const QJsonObject& arguments);
    AutomationResult updateCallout(const QJsonObject& arguments);
    AutomationResult setTrack(const QJsonObject& arguments);
    AutomationResult createGroup(const QJsonObject& arguments);
    AutomationResult moveToGroup(const QJsonObject& arguments);
    AutomationResult openProject(const QJsonObject& arguments);
    AutomationResult saveProject(const QJsonObject& arguments);
    AutomationResult produce(const QJsonObject& arguments);
    AutomationResult editAudio(const QJsonObject& arguments);
    AutomationResult setAudioPoints(const QJsonObject& arguments);
    AutomationResult setAudioEnhancements(const QJsonObject& arguments);
    AutomationResult exportAudio(const QJsonObject& arguments);
    AutomationResult setEditingDimensions(const QJsonObject& arguments);

    // Probes the file and adds it to the Clip Bin when it is not there yet; an error, empty on success.
    QString ensureInClipBin(const QString& path);
    // Selects exactly these clips; an error naming the first unknown id.
    QString selectClips(const QJsonObject& arguments);
    // The clip_ids argument as ids; an error naming the first unknown id.
    QString readClipIds(const QJsonObject& arguments, QSet<ClipId>& ids) const;
    // Applies the callout's timing arguments (start_seconds, duration_seconds) to a placed callout.
    QString applyTiming(ClipId id, const QJsonObject& arguments);
    QString defaultOutputPath() const;

    MainWindow& m_window;
    // Decoders for snapshots, kept open between calls.
    std::map<QString, std::unique_ptr<FrameDecoder>> m_decoders;
};

} // namespace clipforge
