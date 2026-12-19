#pragma once

#include <QJsonObject>
#include <QString>

namespace clipforge {

// What a tool call returns: a JSON object, or an error the agent reads.
struct AutomationResult {
    QJsonObject value;
    QString error;

    bool ok() const { return error.isEmpty(); }
    static AutomationResult failure(const QString& message) { return {{}, message}; }
};

// The pipe protocol between sillyclipforge-mcp and the app, one JSON object per line:
//   request  {"id": 1, "tool": "split", "arguments": {...}}
//   response {"id": 1, "result": {...}}  or  {"id": 1, "error": "..."}
// A result with "image_png_base64" carries a picture (snapshot).
namespace AutomationKeys {
inline constexpr char kId[] = "id";
inline constexpr char kTool[] = "tool";
inline constexpr char kArguments[] = "arguments";
inline constexpr char kResult[] = "result";
inline constexpr char kError[] = "error";
inline constexpr char kImage[] = "image_png_base64";
} // namespace AutomationKeys

// The edit_audio tool's actions (the Audio tab's Editing audio buttons).
namespace AudioActions {
inline constexpr char kVolumeUp[] = "volume_up";
inline constexpr char kVolumeDown[] = "volume_down";
inline constexpr char kFadeIn[] = "fade_in";
inline constexpr char kFadeOut[] = "fade_out";
inline constexpr char kSilence[] = "silence";
} // namespace AudioActions

} // namespace clipforge
