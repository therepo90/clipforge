#include "ui/AutomationController.h"

#include "core/AudioEnvelope.h"
#include "core/Callouts.h"
#include "core/EditingDimensions.h"
#include "core/Compositor.h"
#include "media/FrameDecoder.h"
#include "media/ProducePresets.h"
#include "ui/ClipBinPanel.h"
#include "ui/MainWindow.h"
#include "ui/Workspace.h"

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>

#include <algorithm>
#include <cmath>

namespace clipforge {

namespace {

constexpr int kDefaultSnapshotWidth = 960;
constexpr int kDefaultMaxShorterSide = 1080;
const QSize kFallbackCanvas{1280, 720};

std::int64_t micros(double seconds) { return std::llround(seconds * 1'000'000.0); }
double seconds(std::int64_t us) { return static_cast<double>(us) / 1'000'000.0; }

QString colorName(const QColor& color) { return color.name(color.alpha() == 255 ? QColor::HexRgb : QColor::HexArgb); }

QJsonObject clipJson(const Clip& clip) {
    QJsonObject json{{"id", static_cast<qint64>(clip.id)},
                     {"start_seconds", seconds(clip.startUs)},
                     {"end_seconds", seconds(clip.endUs())},
                     {"duration_seconds", seconds(clip.durationUs)}};
    if (clip.kind == ClipKind::Callout) {
        const CalloutStyle& style = clip.callout;
        json.insert("kind", "callout");
        json.insert("shape", Callouts::name(style.shape));
        json.insert("text", clip.text);
        json.insert("x", style.rect.x());
        json.insert("y", style.rect.y());
        json.insert("width", style.rect.width());
        json.insert("height", style.rect.height());
        json.insert("font", style.fontFamily);
        json.insert("font_size", style.fontSize);
        json.insert("bold", style.bold);
        json.insert("italic", style.italic);
        json.insert("text_color", colorName(style.textColor));
        json.insert("fill_color", colorName(style.fillColor));
        json.insert("border_color", colorName(style.borderColor));
        json.insert("border_width", style.borderWidth);
        json.insert("strength", style.strength);
        json.insert("fade_in_seconds", seconds(style.fadeInUs));
        json.insert("fade_out_seconds", seconds(style.fadeOutUs));
    } else {
        json.insert("kind", "media");
        json.insert("name", clip.name);
        json.insert("path", QDir::toNativeSeparators(clip.mediaPath));
        json.insert("source_in_seconds", seconds(clip.sourceInUs));
        json.insert("has_video", clip.hasVideo);
        json.insert("has_audio", clip.hasAudio);
        if (clip.hasAudio) {
            QJsonArray points;
            for (const AudioPoint& point : clip.audio.points) {
                points.append(QJsonObject{{"seconds", seconds(clip.startUs + point.sourceUs - clip.sourceInUs)}, {"volume", point.volume}});
            }
            json.insert("volume_points", points);
            json.insert("leveling", AudioEnvelope::levelingName(clip.audio.leveling));
            json.insert("noise_removal", clip.audio.noiseRemoval);
            json.insert("noise_sensitivity", clip.audio.noiseSensitivity);
        }
    }
    return json;
}

// Applies the look arguments of add_callout / update_callout; an error for a colour it cannot read.
QString applyStyle(const QJsonObject& arguments, CalloutStyle& style) {
    QRectF rect = style.rect;
    if (arguments.contains("x")) rect.moveLeft(arguments["x"].toDouble());
    if (arguments.contains("y")) rect.moveTop(arguments["y"].toDouble());
    if (arguments.contains("width")) rect.setWidth(arguments["width"].toDouble());
    if (arguments.contains("height")) rect.setHeight(arguments["height"].toDouble());
    if (rect.width() <= 0 || rect.height() <= 0) {
        return QStringLiteral("width and height must be above 0");
    }
    style.rect = rect;
    if (arguments.contains("font")) style.fontFamily = arguments["font"].toString();
    if (arguments.contains("font_size")) style.fontSize = arguments["font_size"].toDouble();
    if (arguments.contains("bold")) style.bold = arguments["bold"].toBool();
    if (arguments.contains("shadow")) style.shadow = arguments["shadow"].toBool();
    if (arguments.contains("gradient")) style.gradient = arguments["gradient"].toBool();
    if (arguments.contains("tail_x")) style.tail.setX(arguments["tail_x"].toDouble());
    if (arguments.contains("tail_y")) style.tail.setY(arguments["tail_y"].toDouble());
    if (arguments.contains("italic")) style.italic = arguments["italic"].toBool();
    if (arguments.contains("border_width")) style.borderWidth = std::max(0.0, arguments["border_width"].toDouble());
    if (arguments.contains("strength")) style.strength = std::clamp(arguments["strength"].toDouble(), 0.0, 1.0);
    if (arguments.contains("fade_in_seconds")) style.fadeInUs = std::max<std::int64_t>(0, micros(arguments["fade_in_seconds"].toDouble()));
    if (arguments.contains("fade_out_seconds")) style.fadeOutUs = std::max<std::int64_t>(0, micros(arguments["fade_out_seconds"].toDouble()));
    const std::pair<const char*, QColor*> colors[] = {
        {"text_color", &style.textColor}, {"fill_color", &style.fillColor}, {"border_color", &style.borderColor}};
    for (const auto& [key, color] : colors) {
        if (!arguments.contains(key)) {
            continue;
        }
        const QColor parsed = QColor::fromString(arguments[key].toString());
        if (!parsed.isValid()) {
            return QStringLiteral("%1: not a colour: %2").arg(QLatin1String(key), arguments[key].toString());
        }
        *color = parsed;
    }
    return {};
}

QStringList stringList(const QJsonValue& value) {
    QStringList list;
    for (const QJsonValue& item : value.toArray()) {
        list.append(QDir::fromNativeSeparators(item.toString()));
    }
    return list;
}

} // namespace

AutomationController::AutomationController(MainWindow& window) : m_window(window) {}

AutomationController::~AutomationController() = default;

AutomationResult AutomationController::execute(const QString& tool, const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    if (tool == "get_state") return state();
    if (tool == "snapshot") return snapshot(arguments);
    if (tool == "import_media") return importMedia(arguments);
    if (tool == "add_to_timeline") return addToTimeline(arguments);
    if (tool == "set_playhead") {
        m_window.leaveMediaPreview();
        editor.setPlayhead(micros(arguments["seconds"].toDouble()));
        return state();
    }
    if (tool == "split") return split(arguments);
    if (tool == "delete_clips") return deleteClips(arguments);
    if (tool == "delete_range") return deleteRange(arguments);
    if (tool == "move_clip") return moveClip(arguments);
    if (tool == "trim_clip") return trimClip(arguments);
    if (tool == "add_callout") return addCallout(arguments);
    if (tool == "update_callout") return updateCallout(arguments);
    if (tool == "add_track") {
        editor.addTrack();
        return {{{"track", editor.timeline().trackCount() - 1}}, {}};
    }
    if (tool == "set_track") return setTrack(arguments);
    if (tool == "create_group") return createGroup(arguments);
    if (tool == "move_to_group") return moveToGroup(arguments);
    if (tool == "undo" || tool == "redo") {
        const bool undo = tool == "undo";
        if (!(undo ? editor.canUndo() : editor.canRedo())) {
            return AutomationResult::failure(undo ? QStringLiteral("Nothing to undo") : QStringLiteral("Nothing to redo"));
        }
        undo ? editor.undo() : editor.redo();
        return state();
    }
    if (tool == "new_project") {
        m_window.newProject();
        return state();
    }
    if (tool == "open_project") return openProject(arguments);
    if (tool == "save_project") return saveProject(arguments);
    if (tool == "produce") return produce(arguments);
    if (tool == "edit_audio") return editAudio(arguments);
    if (tool == "set_audio_points") return setAudioPoints(arguments);
    if (tool == "set_audio_enhancements") return setAudioEnhancements(arguments);
    if (tool == "export_audio") return exportAudio(arguments);
    if (tool == "set_editing_dimensions") return setEditingDimensions(arguments);
    return AutomationResult::failure(QStringLiteral("Unknown tool: %1").arg(tool));
}

AutomationResult AutomationController::state() const {
    const TimelineEditor& editor = m_window.m_editor;
    const Timeline& timeline = editor.timeline();
    QJsonArray tracks;
    for (int index = 0; index < timeline.trackCount(); ++index) {
        const Track& track = timeline.track(index);
        QJsonArray clips;
        for (const Clip& clip : track.clips) {
            clips.append(clipJson(clip));
        }
        tracks.append(QJsonObject{{"index", index},
                                  {"name", QStringLiteral("Track %1").arg(index + 1)},
                                  {"enabled", track.enabled},
                                  {"locked", track.locked},
                                  {"clips", clips}});
    }
    QJsonArray bin;
    for (const QString& path : m_window.m_clipBin->paths()) {
        const MediaInfo* media = m_window.m_clipBin->mediaFor(path);
        bin.append(QJsonObject{{"path", QDir::toNativeSeparators(path)},
                               {"group", m_window.m_clipBin->groupOf(path)},
                               {"duration_seconds", seconds(media->durationUs)},
                               {"has_video", media->video.has_value()},
                               {"has_audio", media->audio.has_value()}});
    }
    QJsonArray groups;
    for (const ClipBinGroup& group : m_window.m_clipBin->groups()) {
        groups.append(group.name);
    }
    QJsonArray selection;
    for (const ClipId id : editor.selection()) {
        selection.append(static_cast<qint64>(id));
    }
    const QSize canvas = timeline.canvasSize();
    return {{{"project", QDir::toNativeSeparators(m_window.projectPath())},
             {"unsaved_changes", m_window.hasUnsavedChanges()},
             {"canvas", QJsonObject{{"width", canvas.width()}, {"height", canvas.height()}, {"background", timeline.background().name()}}},
             {"duration_seconds", seconds(timeline.durationUs())},
             {"playhead_seconds", seconds(editor.playheadUs())},
             {"selection", selection},
             {"tracks", tracks},
             {"clip_bin", bin},
             {"groups", groups}},
            {}};
}

AutomationResult AutomationController::snapshot(const QJsonObject& arguments) {
    const Timeline& timeline = m_window.m_editor.timeline();
    const std::int64_t position =
        arguments.contains("seconds") ? std::max<std::int64_t>(0, micros(arguments["seconds"].toDouble())) : m_window.m_editor.playheadUs();
    const QSize canvas = timeline.canvasSize().isEmpty() ? kFallbackCanvas : timeline.canvasSize();
    QImage frame;
    if (const auto shown = timeline.videoClipAt(position)) {
        auto& decoder = m_decoders[shown->clip.mediaPath];
        if (!decoder) {
            decoder = std::make_unique<FrameDecoder>();
            if (const QString error = decoder->open(shown->clip.mediaPath); !error.isEmpty()) {
                m_decoders.erase(shown->clip.mediaPath);
                return AutomationResult::failure(error);
            }
        }
        const FrameResult result = decoder->frameAt(shown->sourceUs, canvas);
        if (!result.frame) {
            return AutomationResult::failure(result.error);
        }
        frame = result.frame->image;
    }
    QImage image = Compositor::render(canvas, frame, timeline.calloutsAt(position), position, timeline.background());
    const int maxWidth = arguments["max_width"].toInt(kDefaultSnapshotWidth);
    if (maxWidth > 0 && image.width() > maxWidth) {
        image = image.scaledToWidth(maxWidth, Qt::SmoothTransformation);
    }
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return {{{"seconds", seconds(position)},
             {"width", image.width()},
             {"height", image.height()},
             {AutomationKeys::kImage, QString::fromLatin1(png.toBase64())}},
            {}};
}

QString AutomationController::ensureInClipBin(const QString& path) {
    if (m_window.m_clipBin->mediaFor(path) != nullptr) {
        return {};
    }
    const ProbeResult result = m_window.m_probe.probe(path);
    if (!result.ok()) {
        return result.error;
    }
    m_window.m_clipBin->addMedia(*result.info);
    return {};
}

AutomationResult AutomationController::importMedia(const QJsonObject& arguments) {
    QJsonArray imported;
    QStringList errors;
    for (const QString& path : stringList(arguments["paths"])) {
        if (const QString error = ensureInClipBin(path); error.isEmpty()) {
            imported.append(QDir::toNativeSeparators(path));
        } else {
            errors.append(error);
        }
    }
    if (imported.isEmpty() && !errors.isEmpty()) {
        return AutomationResult::failure(errors.join(QLatin1Char('\n')));
    }
    return {{{"imported", imported}, {"errors", QJsonArray::fromStringList(errors)}}, {}};
}

AutomationResult AutomationController::addToTimeline(const QJsonObject& arguments) {
    const QString path = QDir::fromNativeSeparators(arguments["path"].toString());
    if (const QString error = ensureInClipBin(path); !error.isEmpty()) {
        return AutomationResult::failure(error);
    }
    m_window.leaveMediaPreview();
    TimelineEditor& editor = m_window.m_editor;
    const int track = arguments["track"].toInt(0);
    if (track < 0 || track > editor.timeline().trackCount()) {
        return AutomationResult::failure(QStringLiteral("No track %1").arg(track));
    }
    const std::int64_t start =
        arguments.contains("start_seconds") ? std::max<std::int64_t>(0, micros(arguments["start_seconds"].toDouble())) : editor.playheadUs();
    const ClipId id = editor.addMedia(*m_window.m_clipBin->mediaFor(path), track, start);
    if (id == 0) {
        return AutomationResult::failure(QStringLiteral("The clip does not fit there"));
    }
    QJsonObject result = clipJson(*editor.timeline().clip(id));
    result.insert("track", editor.timeline().trackOf(id));
    return {result, {}};
}

QString AutomationController::selectClips(const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    editor.clearSelection();
    for (const QJsonValue& value : arguments["clip_ids"].toArray()) {
        const auto id = static_cast<ClipId>(value.toInteger());
        if (editor.timeline().clip(id) == nullptr) {
            return QStringLiteral("No clip %1").arg(id);
        }
        editor.selectClip(id, SelectMode::Add);
    }
    return {};
}

AutomationResult AutomationController::split(const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    m_window.leaveMediaPreview();
    if (arguments.contains("seconds")) {
        editor.setPlayhead(micros(arguments["seconds"].toDouble()));
    }
    const quint64 before = editor.revision();
    if (arguments["clip_ids"].toArray().isEmpty()) {
        editor.splitAll();
    } else {
        if (const QString error = selectClips(arguments); !error.isEmpty()) {
            return AutomationResult::failure(error);
        }
        editor.split();
    }
    if (editor.revision() == before) {
        return AutomationResult::failure(QStringLiteral("No unlocked clip runs across %1 s").arg(seconds(editor.playheadUs())));
    }
    return state();
}

AutomationResult AutomationController::deleteClips(const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    if (arguments["clip_ids"].toArray().isEmpty()) {
        return AutomationResult::failure(QStringLiteral("clip_ids is empty"));
    }
    // A playhead range would make Delete/Cut act on the range instead of the clips.
    editor.setPlayhead(editor.playheadUs());
    if (const QString error = selectClips(arguments); !error.isEmpty()) {
        return AutomationResult::failure(error);
    }
    if (editor.selection().isEmpty()) {
        return AutomationResult::failure(QStringLiteral("The clips are on locked tracks"));
    }
    arguments["close_gap"].toBool(false) ? editor.cut() : editor.deleteSelection();
    return state();
}

AutomationResult AutomationController::deleteRange(const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    const std::int64_t start = micros(arguments["start_seconds"].toDouble());
    const std::int64_t end = micros(arguments["end_seconds"].toDouble());
    if (end <= start) {
        return AutomationResult::failure(QStringLiteral("end_seconds must be after start_seconds"));
    }
    m_window.leaveMediaPreview();
    editor.clearSelection();
    editor.setPlayhead(start);
    editor.setRangeOut(end);
    arguments["close_gap"].toBool(true) ? editor.cut() : editor.deleteSelection();
    return state();
}

AutomationResult AutomationController::moveClip(const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    const auto id = static_cast<ClipId>(arguments["clip_id"].toInteger());
    const Clip* clip = editor.timeline().clip(id);
    if (clip == nullptr) {
        return AutomationResult::failure(QStringLiteral("No clip %1").arg(id));
    }
    const int trackDelta = arguments["track"].toInt() - editor.timeline().trackOf(id);
    const std::int64_t timeDelta = micros(arguments["start_seconds"].toDouble()) - clip->startUs;
    if (!editor.moveClips({id}, trackDelta, timeDelta, false)) {
        return AutomationResult::failure(QStringLiteral("The clip cannot go there (overlap, locked track or no such track)"));
    }
    return state();
}

AutomationResult AutomationController::trimClip(const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    const auto id = static_cast<ClipId>(arguments["clip_id"].toInteger());
    if (editor.timeline().clip(id) == nullptr) {
        return AutomationResult::failure(QStringLiteral("No clip %1").arg(id));
    }
    if (arguments.contains("start_seconds") && !editor.trimClip(id, ClipEdge::Start, micros(arguments["start_seconds"].toDouble()), false)) {
        return AutomationResult::failure(QStringLiteral("Cannot trim the start there (outside the media, overlap or locked)"));
    }
    if (arguments.contains("end_seconds") && !editor.trimClip(id, ClipEdge::End, micros(arguments["end_seconds"].toDouble()), false)) {
        return AutomationResult::failure(QStringLiteral("Cannot trim the end there (outside the media, overlap or locked)"));
    }
    return {clipJson(*editor.timeline().clip(id)), {}};
}

QString AutomationController::applyTiming(ClipId id, const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    if (arguments.contains("start_seconds")) {
        const std::int64_t delta = micros(arguments["start_seconds"].toDouble()) - editor.timeline().clip(id)->startUs;
        if (delta != 0 && !editor.moveClips({id}, 0, delta, false)) {
            return QStringLiteral("The callout cannot start there (overlap on its track)");
        }
    }
    if (arguments.contains("duration_seconds")) {
        const std::int64_t end = editor.timeline().clip(id)->startUs + micros(arguments["duration_seconds"].toDouble());
        if (!editor.trimClip(id, ClipEdge::End, end, false)) {
            return QStringLiteral("The callout cannot be that long (overlap on its track)");
        }
    }
    return {};
}

AutomationResult AutomationController::addCallout(const QJsonObject& arguments) {
    const std::optional<CalloutShape> shape = Callouts::fromName(arguments["shape"].toString());
    if (!shape) {
        return AutomationResult::failure(QStringLiteral("Unknown shape: %1").arg(arguments["shape"].toString()));
    }
    CalloutStyle style = Callouts::defaults(*shape);
    if (const QString error = applyStyle(arguments, style); !error.isEmpty()) {
        return AutomationResult::failure(error);
    }
    m_window.leaveMediaPreview();
    TimelineEditor& editor = m_window.m_editor;
    if (arguments.contains("start_seconds")) {
        editor.setPlayhead(micros(arguments["start_seconds"].toDouble()));
    }
    const ClipId id = editor.addCallout(style, arguments.contains("text") ? arguments["text"].toString() : QStringLiteral("Text"));
    if (id == 0) {
        return AutomationResult::failure(QStringLiteral("The callout could not be placed"));
    }
    // Its start is the playhead already; only the length is left to apply.
    QJsonObject timing = arguments;
    timing.remove("start_seconds");
    if (const QString error = applyTiming(id, timing); !error.isEmpty()) {
        return AutomationResult::failure(error);
    }
    QJsonObject result = clipJson(*editor.timeline().clip(id));
    result.insert("track", editor.timeline().trackOf(id));
    return {result, {}};
}

AutomationResult AutomationController::updateCallout(const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    const auto id = static_cast<ClipId>(arguments["clip_id"].toInteger());
    const Clip* clip = editor.timeline().clip(id);
    if (clip == nullptr || clip->kind != ClipKind::Callout) {
        return AutomationResult::failure(QStringLiteral("No callout %1").arg(id));
    }
    CalloutStyle style = clip->callout;
    if (const QString error = applyStyle(arguments, style); !error.isEmpty()) {
        return AutomationResult::failure(error);
    }
    m_window.leaveMediaPreview();
    editor.setCalloutStyle(id, style);
    if (arguments.contains("text")) {
        editor.setCalloutText(id, arguments["text"].toString());
    }
    if (const QString error = applyTiming(id, arguments); !error.isEmpty()) {
        return AutomationResult::failure(error);
    }
    return {clipJson(*editor.timeline().clip(id)), {}};
}

AutomationResult AutomationController::setTrack(const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    const int track = arguments["track"].toInt(-1);
    if (track < 0 || track >= editor.timeline().trackCount()) {
        return AutomationResult::failure(QStringLiteral("No track %1").arg(track));
    }
    if (arguments.contains("enabled")) editor.setTrackEnabled(track, arguments["enabled"].toBool());
    if (arguments.contains("locked")) editor.setTrackLocked(track, arguments["locked"].toBool());
    return state();
}

AutomationResult AutomationController::createGroup(const QJsonObject& arguments) {
    const QStringList paths = stringList(arguments["paths"]);
    for (const QString& path : paths) {
        if (const QString error = ensureInClipBin(path); !error.isEmpty()) {
            return AutomationResult::failure(error);
        }
    }
    if (!m_window.m_clipBin->createGroup(arguments["name"].toString().trimmed(), paths)) {
        return AutomationResult::failure(QStringLiteral("The group name is empty or taken"));
    }
    return state();
}

AutomationResult AutomationController::moveToGroup(const QJsonObject& arguments) {
    const QStringList paths = stringList(arguments["paths"]);
    for (const QString& path : paths) {
        if (m_window.m_clipBin->mediaFor(path) == nullptr) {
            return AutomationResult::failure(QStringLiteral("Not in the Clip Bin: %1").arg(QDir::toNativeSeparators(path)));
        }
    }
    const QString group = arguments["group"].toString();
    const QVector<ClipBinGroup> groups = m_window.m_clipBin->groups();
    if (!group.isEmpty() && std::none_of(groups.begin(), groups.end(), [&](const ClipBinGroup& g) { return g.name == group; })) {
        return AutomationResult::failure(QStringLiteral("No group %1 (create_group makes one)").arg(group));
    }
    m_window.m_clipBin->moveToGroup(paths, group);
    return state();
}

AutomationResult AutomationController::openProject(const QJsonObject& arguments) {
    const QString error = m_window.openProject(QDir::fromNativeSeparators(arguments["path"].toString()));
    if (!error.isEmpty() && m_window.projectPath().isEmpty()) {
        return AutomationResult::failure(error);
    }
    AutomationResult result = state();
    if (!error.isEmpty()) {
        result.value.insert("warning", error);
    }
    return result;
}

AutomationResult AutomationController::saveProject(const QJsonObject& arguments) {
    QString path = QDir::fromNativeSeparators(arguments["path"].toString());
    if (path.isEmpty()) {
        path = m_window.projectPath().isEmpty() ? QDir(Workspace::folder()).filePath(QStringLiteral("Untitled.cfproj"))
                                                : m_window.projectPath();
    }
    if (const QString error = m_window.saveProject(path); !error.isEmpty()) {
        return AutomationResult::failure(error);
    }
    return {{{"path", QDir::toNativeSeparators(path)}}, {}};
}

QString AutomationController::defaultOutputPath() const {
    const QString name = m_window.projectPath().isEmpty() ? QStringLiteral("Untitled Project")
                                                          : QFileInfo(m_window.projectPath()).completeBaseName();
    return QDir(Workspace::folder()).filePath(name + QStringLiteral(".mp4"));
}

AutomationResult AutomationController::produce(const QJsonObject& arguments) {
    if (m_window.m_editor.timeline().durationUs() <= 0) {
        return AutomationResult::failure(QStringLiteral("The timeline is empty"));
    }
    QString path = QDir::fromNativeSeparators(arguments["path"].toString());
    if (path.isEmpty()) {
        path = defaultOutputPath();
    }
    // A preset id wins; the older max_shorter_side picks one of the MP4-only presets.
    ProducePreset preset = ProducePreset::Mp4Up1080;
    if (arguments.contains("preset")) {
        const auto chosen = ProducePresets::fromId(arguments["preset"].toString());
        if (!chosen) {
            return AutomationResult::failure(QStringLiteral("Unknown preset: %1").arg(arguments["preset"].toString()));
        }
        preset = *chosen;
    } else {
        const int shorter = arguments["max_shorter_side"].toInt(kDefaultMaxShorterSide);
        preset = shorter <= 480 ? ProducePreset::Mp4Up480 : shorter <= 720 ? ProducePreset::Mp4Up720 : ProducePreset::Mp4Up1080;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSize custom;
    if (preset == ProducePreset::Custom) {
        custom = QSize(arguments["width"].toInt(), arguments["height"].toInt());
        if (custom.isEmpty()) {
            return AutomationResult::failure(QStringLiteral("The custom preset needs width and height"));
        }
    }
    const ExportSettings settings = m_window.productionSettings(path, preset, custom);
    const ExportResult result = m_window.runProduction(settings, false);
    if (!result.ok()) {
        return AutomationResult::failure(result.cancelled ? QStringLiteral("Production cancelled") : result.error);
    }
    return {{{"path", QDir::toNativeSeparators(path)},
             {"width", settings.size.width()},
             {"height", settings.size.height()},
             {"video_encoder", result.videoEncoder},
             {"frames", result.stats.frames},
             {"render_seconds", result.stats.totalMs / 1000.0},
             {"render_fps", result.stats.framesPerSecond()},
             {"stage_ms", QJsonObject{{"decode", result.stats.decodeMs},
                                      {"compose", result.stats.composeMs},
                                      {"convert", result.stats.convertMs},
                                      {"encode", result.stats.encodeMs}}}},
            {}};
}

// Audio tab ------------------------------------------------------------------------------------------------------

QString AutomationController::readClipIds(const QJsonObject& arguments, QSet<ClipId>& ids) const {
    for (const QJsonValue& value : arguments["clip_ids"].toArray()) {
        const auto id = static_cast<ClipId>(value.toInteger());
        if (m_window.m_editor.timeline().clip(id) == nullptr) {
            return QStringLiteral("No clip %1").arg(id);
        }
        ids.insert(id);
    }
    return {};
}

AutomationResult AutomationController::editAudio(const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    QSet<ClipId> ids;
    if (const QString error = readClipIds(arguments, ids); !error.isEmpty()) {
        return AutomationResult::failure(error);
    }
    TimeRange range;
    if (arguments.contains("start_seconds") || arguments.contains("end_seconds")) {
        range = {micros(arguments["start_seconds"].toDouble(0.0)), micros(arguments["end_seconds"].toDouble(seconds(editor.timeline().durationUs())))};
        if (range.isEmpty()) {
            return AutomationResult::failure(QStringLiteral("end_seconds must be after start_seconds"));
        }
    }
    const QString action = arguments["action"].toString();
    bool changed = false;
    if (action == QLatin1String(AudioActions::kVolumeUp)) {
        changed = editor.changeVolume(ids, range, AudioEnvelope::kVolumeUpFactor);
    } else if (action == QLatin1String(AudioActions::kVolumeDown)) {
        changed = editor.changeVolume(ids, range, AudioEnvelope::kVolumeDownFactor);
    } else if (action == QLatin1String(AudioActions::kFadeIn) || action == QLatin1String(AudioActions::kFadeOut)) {
        changed = editor.fadeAudio(ids, range, action == QLatin1String(AudioActions::kFadeIn));
    } else if (action == QLatin1String(AudioActions::kSilence)) {
        changed = editor.silenceAudio(ids, range);
    } else {
        return AutomationResult::failure(QStringLiteral("Unknown action %1").arg(action));
    }
    if (!changed) {
        return AutomationResult::failure(QStringLiteral("No unlocked clip with sound there: give clip_ids or start_seconds/end_seconds"));
    }
    return state();
}

AutomationResult AutomationController::setAudioPoints(const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    const auto id = static_cast<ClipId>(arguments["clip_id"].toInteger());
    const Clip* clip = editor.timeline().clip(id);
    if (clip == nullptr || !clip->hasAudio) {
        return AutomationResult::failure(QStringLiteral("No clip with sound %1").arg(id));
    }
    QVector<AudioPoint> points;
    for (const QJsonValue& value : arguments["points"].toArray()) {
        const QJsonObject point = value.toObject();
        points.append({TimelineEditor::sourceAt(*clip, micros(point["seconds"].toDouble())), point["volume"].toDouble(1.0)});
    }
    editor.setAudioPoints(id, points);
    return {clipJson(*editor.timeline().clip(id)), {}};
}

AutomationResult AutomationController::setAudioEnhancements(const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    QSet<ClipId> ids;
    if (const QString error = readClipIds(arguments, ids); !error.isEmpty() || ids.isEmpty()) {
        return AutomationResult::failure(error.isEmpty() ? QStringLiteral("clip_ids is empty") : error);
    }
    if (arguments.contains("leveling")) {
        const auto leveling = AudioEnvelope::levelingFromName(arguments["leveling"].toString());
        if (!leveling) {
            return AutomationResult::failure(QStringLiteral("leveling is off, low, medium or high"));
        }
        editor.setVolumeLeveling(ids, *leveling);
    }
    if (arguments.contains("noise_removal") || arguments.contains("noise_sensitivity")) {
        const Clip* first = editor.timeline().clip(*ids.begin());
        editor.setNoiseRemoval(ids, arguments["noise_removal"].toBool(first->audio.noiseRemoval),
                               arguments["noise_sensitivity"].toDouble(first->audio.noiseSensitivity));
    }
    return state();
}

AutomationResult AutomationController::exportAudio(const QJsonObject& arguments) {
    if (m_window.m_editor.timeline().durationUs() <= 0) {
        return AutomationResult::failure(QStringLiteral("The timeline is empty"));
    }
    QString path = QDir::fromNativeSeparators(arguments["path"].toString());
    if (path.isEmpty()) {
        const QFileInfo video(defaultOutputPath());
        path = video.dir().filePath(video.completeBaseName() + QStringLiteral(".m4a"));
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    const ExportResult result = m_window.runAudioExport(path, false);
    if (!result.ok()) {
        return AutomationResult::failure(result.cancelled ? QStringLiteral("Export cancelled") : result.error);
    }
    return {{{"path", QDir::toNativeSeparators(path)}, {"audio_encoder", result.audioEncoder}}, {}};
}

AutomationResult AutomationController::setEditingDimensions(const QJsonObject& arguments) {
    TimelineEditor& editor = m_window.m_editor;
    QSize size = editor.timeline().canvasSize();
    if (arguments.contains("preset")) {
        const auto preset = EditingDimensions::fromId(arguments["preset"].toString());
        if (!preset) {
            return AutomationResult::failure(QStringLiteral("Unknown preset %1").arg(arguments["preset"].toString()));
        }
        size = preset->isRecordingDimensions() ? m_window.recordingDimensions() : preset->size;
        if (size.isEmpty()) {
            return AutomationResult::failure(QStringLiteral("Recording dimensions need a video on the timeline"));
        }
    }
    if (arguments.contains("width") || arguments.contains("height")) {
        size = QSize(arguments["width"].toInt(size.width()), arguments["height"].toInt(size.height()));
    }
    if (size.isEmpty()) {
        return AutomationResult::failure(QStringLiteral("Give a preset or width and height"));
    }
    QColor background = editor.timeline().background();
    if (arguments.contains("background")) {
        background = QColor(arguments["background"].toString());
        if (!background.isValid()) {
            return AutomationResult::failure(QStringLiteral("background is #RRGGBB"));
        }
    }
    editor.setEditingDimensions(size, background, m_window.recordingDimensions());
    return state();
}
} // namespace clipforge
