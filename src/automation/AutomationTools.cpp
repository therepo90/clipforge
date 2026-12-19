#include "automation/AutomationTools.h"

#include "automation/AutomationModels.h"
#include "core/Callouts.h"

#include <QJsonObject>
#include <QStringList>
#include <QtGlobal>

namespace clipforge {

namespace {

QJsonObject number(const QString& description) { return {{"type", "number"}, {"description", description}}; }
QJsonObject integer(const QString& description) { return {{"type", "integer"}, {"description", description}}; }
QJsonObject string(const QString& description) { return {{"type", "string"}, {"description", description}}; }
QJsonObject boolean(const QString& description) { return {{"type", "boolean"}, {"description", description}}; }
QJsonObject strings(const QString& description) {
    return {{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}, {"description", description}};
}
QJsonObject integers(const QString& description) {
    return {{"type", "array"}, {"items", QJsonObject{{"type", "integer"}}}, {"description", description}};
}

QJsonObject tool(const QString& name, const QString& description, const QJsonObject& properties = {},
                 const QStringList& required = {}) {
    QJsonObject schema{{"type", "object"}, {"properties", properties}};
    if (!required.isEmpty()) {
        schema.insert("required", QJsonArray::fromStringList(required));
    }
    return {{"name", name}, {"description", description}, {"inputSchema", schema}};
}

// The look of a callout, shared by add_callout and update_callout.
QJsonObject calloutProperties(bool forUpdate) {
    QJsonObject properties{
        {"text", string("Text shown in shapes with text, bubbles and keystrokes (e.g. \"Ctrl + S\")")},
        {"x", number("Left edge as a fraction of the canvas width (0..1)")},
        {"y", number("Top edge as a fraction of the canvas height (0..1)")},
        {"width", number("Width as a fraction of the canvas width")},
        {"height", number("Height as a fraction of the canvas height")},
        {"font", string("Font family, e.g. Segoe UI")},
        {"font_size", number("Text height as a fraction of the canvas height (e.g. 0.05)")},
        {"bold", boolean("Bold text")},
        {"italic", boolean("Italic text")},
        {"text_color", string("Text colour, #RRGGBB or #AARRGGBB")},
        {"fill_color", string("Fill colour (also the arrow's and highlight's colour), #RRGGBB or #AARRGGBB")},
        {"border_color", string("Border colour, #RRGGBB or #AARRGGBB")},
        {"border_width", number("Border or arrow thickness as a fraction of the canvas's shorter side (e.g. 0.006)")},
        {"strength", number("0..1: how strongly Blur blurs or Spotlight darkens")},
        {"shadow", boolean("Soft drop shadow")},
        {"gradient", boolean("Glossy gradient fill")},
        {"tail_x", number("Speech/thought bubble: where the tail points, in callout widths from its left edge")},
        {"tail_y", number("Speech/thought bubble: where the tail points, in callout heights from its top edge")},
        {"fade_in_seconds", number("Fade-in length")},
        {"fade_out_seconds", number("Fade-out length")},
        {"start_seconds", number("Where on the timeline it starts")},
        {"duration_seconds", number("How long it shows")},
    };
    if (!forUpdate) {
        QJsonArray shapes;
        for (const CalloutShape shape : Callouts::all()) {
            shapes.append(Callouts::name(shape));
        }
        properties.insert("shape", QJsonObject{{"type", "string"}, {"enum", shapes}, {"description", "The callout tool"}});
    }
    return properties;
}

} // namespace

QJsonArray AutomationTools::definitions() {
    return {
        tool("get_state",
             "The open project: canvas size, duration, playhead, tracks with their clips and callouts (ids, times in seconds), "
             "the Clip Bin with groups. Call this first and after edits to see the result."),
        tool("snapshot", "A PNG of the composed frame (video and callouts) at a time, to see what the edit looks like.",
             {{"seconds", number("Time on the timeline (default: the playhead)")}, {"max_width", integer("Largest width of the image (default 960)")}}),
        tool("import_media", "Imports media files (video, audio, images) into the Clip Bin.", {{"paths", strings("Absolute file paths")}},
             {"paths"}),
        tool("add_to_timeline",
             "Puts a media file on the timeline (imports it into the Clip Bin first if needed). Without a track it goes on Track 1 "
             "at the playhead, or on a new track when that place is taken.",
             {{"path", string("Absolute path of the media file")},
              {"track", integer("Track index, 0 = Track 1 (bottom); the number of tracks = a new track on top")},
              {"start_seconds", number("Where it starts (default: the playhead)")}},
             {"path"}),
        tool("set_playhead", "Moves the playhead.", {{"seconds", number("Time on the timeline")}}, {"seconds"}),
        tool("split", "Splits clips at a time (default: the playhead). With clip_ids only those clips; without, every unlocked track.",
             {{"seconds", number("Where to split")}, {"clip_ids", integers("Clips to split")}}),
        tool("delete_clips", "Removes clips. close_gap moves later clips on their tracks left (like Cut); otherwise a gap stays.",
             {{"clip_ids", integers("Clips to remove")}, {"close_gap", boolean("Close the gaps (default false)")}}, {"clip_ids"}),
        tool("delete_range", "Removes everything between two times on all unlocked tracks, cutting clips at the edges.",
             {{"start_seconds", number("Start")}, {"end_seconds", number("End")}, {"close_gap", boolean("Close the gap (default true)")}},
             {"start_seconds", "end_seconds"}),
        tool("move_clip", "Moves a clip to a track and time; fails when it would overlap another clip.",
             {{"clip_id", integer("The clip")}, {"track", integer("Target track index")}, {"start_seconds", number("New start")}},
             {"clip_id", "track", "start_seconds"}),
        tool("trim_clip", "Trims a clip to new start and/or end times on the timeline (within its media).",
             {{"clip_id", integer("The clip")}, {"start_seconds", number("New start")}, {"end_seconds", number("New end")}}, {"clip_id"}),
        tool("add_callout",
             "Adds a callout over the video: a shape with text, a speech or thought bubble, an arrow, a sketch that "
             "draws itself on, a keystroke, or a Highlight, Spotlight or Blur effect. Blur hides what is under it.",
             calloutProperties(false), {"shape"}),
        tool("update_callout", "Changes a callout's text, look, place on the canvas or timing.",
             [] {
                 QJsonObject properties = calloutProperties(true);
                 properties.insert("clip_id", integer("The callout"));
                 return properties;
             }(),
             {"clip_id"}),
        tool("edit_audio",
             "Audio tab: changes the sound of clips like the Volume up / Volume down / Fade in / Fade out / Silence buttons. "
             "Works on clip_ids (whole clips) and/or between start_seconds and end_seconds on the timeline (all clips with "
             "sound there when clip_ids is left out). Volume up is +25 %, down -20 %; a fade on a whole clip lasts 1 s.",
             {{"action", QJsonObject{{"type", "string"},
                                     {"enum", QJsonArray{AudioActions::kVolumeUp, AudioActions::kVolumeDown, AudioActions::kFadeIn,
                                                         AudioActions::kFadeOut, AudioActions::kSilence}},
                                     {"description", "What to do"}}},
              {"clip_ids", integers("Clips (optional)")},
              {"start_seconds", number("Start of the part to change (optional)")},
              {"end_seconds", number("End of the part to change (optional)")}},
             {"action"}),
        tool("set_audio_points",
             "Sets a clip's volume line (audio points): volume 1 = as recorded, 0 = silent, up to 4. Between points the "
             "volume changes in a straight line. An empty list restores full volume.",
             {{"clip_id", integer("The clip")},
              {"points", QJsonObject{{"type", "array"},
                                     {"items", QJsonObject{{"type", "object"},
                                                           {"properties", QJsonObject{{"seconds", number("Timeline time")},
                                                                                      {"volume", number("0..4")}}},
                                                           {"required", QJsonArray{"seconds", "volume"}}}},
                                     {"description", "Audio points"}}}},
             {"clip_id", "points"}),
        tool("set_audio_enhancements",
             "Audio tab enhancements of clips: volume leveling (evens loud and quiet parts) and noise removal (turns hiss "
             "down in pauses, cuts rumble).",
             {{"clip_ids", integers("Clips")},
              {"leveling", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"off", "low", "medium", "high"}},
                                       {"description", "Volume leveling strength"}}},
              {"noise_removal", boolean("Noise removal on or off")},
              {"noise_sensitivity", number("0..1: higher treats louder sound as noise (default 0.5)")}},
             {"clip_ids"}),
        tool("export_audio", "Export audio as: the timeline's sound alone, as .m4a (AAC) or .wav. Default: ~/SillyClipforge/<project name>.m4a.",
             {{"path", string("Output .m4a or .wav (optional)")}}),
        tool("set_editing_dimensions",
             "Editing dimensions: the canvas size everything is composed on, and the background colour around videos of "
             "another shape. Presets: recording (the first video's size), 480p, 720p, 1080p, 1440p, 2160p, vertical "
             "(1080x1920), square, 4:3; or width and height.",
             {{"preset", string("A preset id")},
              {"width", integer("Canvas width")},
              {"height", integer("Canvas height")},
              {"background", string("Background colour, #RRGGBB")}}),
        tool("add_track", "Adds an empty track on top."),
        tool("set_track", "Enables or disables a track (a disabled track takes no part in the video or sound) or locks it.",
             {{"track", integer("Track index, 0 = Track 1")}, {"enabled", boolean("In the scene")}, {"locked", boolean("Locked against edits")}},
             {"track"}),
        tool("create_group", "Creates a Clip Bin group, optionally moving files into it.",
             {{"name", string("Group name")}, {"paths", strings("Files to put in it")}}, {"name"}),
        tool("move_to_group", "Moves Clip Bin files into a group (empty name = ungrouped).",
             {{"paths", strings("Files")}, {"group", string("Group name")}}, {"paths", "group"}),
        tool("undo", "Undoes the last edit."),
        tool("redo", "Redoes the last undone edit."),
        tool("new_project", "Starts a new, empty project (unsaved changes are discarded)."),
        tool("open_project", "Opens a project file (*.cfproj); unsaved changes are discarded.", {{"path", string("Project file")}}, {"path"}),
        tool("save_project", "Saves the project (to its file, the given path, or ~/SillyClipforge/<name>.cfproj).",
             {{"path", string("Where to save (optional)")}}),
        tool("produce",
             "Renders the timeline to an MP4 (H.264 + AAC) and returns its path. Default: ~/SillyClipforge/<project name>.mp4 at up to "
             "1080p. Presets youtube (1920x1080) and youtube_short (1080x1920 vertical) fit a project of another shape over a "
             "blurred copy of itself.",
             {{"path", string("Output .mp4 (optional)")},
              {"preset", string("editing_dimensions (the canvas as it is), youtube, youtube_short, mp4_1080, mp4_720, mp4_480 or custom (default mp4_1080)")},
              {"width", integer("Frame width for preset custom")},
              {"height", integer("Frame height for preset custom")},
              {"max_shorter_side", integer("Instead of preset: 1080, 720 or 480")}}),
    };
}

QString AutomationTools::defaultPipeName() {
    // One pipe per user: two users on one machine each drive their own SillyClipforge.
    const QString user = qEnvironmentVariable("USERNAME", qEnvironmentVariable("USER", QStringLiteral("user")));
    return QStringLiteral("sillyclipforge-automation-%1").arg(user);
}

} // namespace clipforge
