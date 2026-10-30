#pragma once

#include <QList>
#include <QSize>
#include <QString>

#include <optional>

namespace clipforge {

// One choice in the Editing dimensions list. "Recording dimensions" has no size of its own: it is the size of the
// first video on the timeline (the reference editor's default).
struct DimensionsPreset {
    QString id;
    QString name;
    QSize size;

    bool isRecordingDimensions() const { return size.isEmpty(); }
};

// The canvas sizes the Editing dimensions dialog and automation offer, and the rules a size must follow.
class EditingDimensions final {
public:
    static constexpr int kMinSide = 16;
    static constexpr int kMaxSide = 8192;
    static constexpr const char* kRecordingDimensionsId = "recording";

    static QList<DimensionsPreset> presets();
    static std::optional<DimensionsPreset> fromId(const QString& id);
    // The preset with exactly this size (not Recording dimensions), if any.
    static std::optional<DimensionsPreset> forSize(QSize size);
    // Both sides even and within kMinSide..kMaxSide (H.264 needs even sides).
    static QSize valid(QSize size);
    // The other side for a new width or height with the aspect ratio of `shape`.
    static int heightFor(int width, QSize shape);
    static int widthFor(int height, QSize shape);
};

} // namespace clipforge
