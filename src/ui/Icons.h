#pragma once

#include <QColor>
#include <QIcon>

namespace clipforge {

enum class IconKind {
    Record,
    Import,
    Produce,
    NewProject,
    OpenProject,
    SaveProject,
    ClipBin,
    Library,
    Callouts,
    ZoomPan,
    Audio,
    Transitions,
    CursorEffects,
    VisualProperties,
    VoiceNarration,
    Play,
    Pause,
    StepBackward,
    StepForward,
    PreviousClip,
    NextClip,
    Undo,
    Redo,
    Cut,
    Copy,
    Paste,
    Split,
    ZoomIn,
    ZoomOut,
    Keyboard,
    Film,
    Speaker,
    Text,
    Eye,
    EyeOff,
    Magnet,
    ShapeRectangle,
    ShapeEllipse,
    ShapeArrow,
    Highlight,
    Spotlight,
    Blur,
    Folder,
    VolumeUp,
    VolumeDown,
    FadeIn,
    FadeOut,
    Silence,
    FullScreen,
};

// The editor's icons, drawn as vector line art so they stay sharp at any scale and need no image files.
class Icons final {
public:
    static QIcon icon(IconKind kind);
    static QIcon icon(IconKind kind, const QColor& color);
    // Paints the glyph into a square (used directly by custom-painted widgets).
    static void paint(QPainter& painter, IconKind kind, const QRectF& box, const QColor& color);

    // The application's own icon (window, taskbar, the .exe): a play button over timeline tracks with a playhead.
    static QIcon appIcon();
    static QImage appIconImage(int size);
};

} // namespace clipforge
