#pragma once

#include <QColor>

class QApplication;

namespace clipforge {

// The editor's colours, shared by the style sheet and the custom-painted widgets.
class Colors final {
public:
    static inline const QColor deep{0x18, 0x19, 0x1c};
    static inline const QColor panel{0x21, 0x22, 0x26};
    static inline const QColor window{0x29, 0x2b, 0x30};
    static inline const QColor raised{0x33, 0x35, 0x3b};
    static inline const QColor hover{0x40, 0x43, 0x4a};
    static inline const QColor border{0x3b, 0x3e, 0x45};
    static inline const QColor shadow{0x10, 0x11, 0x13};
    static inline const QColor text{0xe6, 0xe8, 0xeb};
    static inline const QColor textMuted{0xa3, 0xa8, 0xb0};
    static inline const QColor textDim{0x6e, 0x73, 0x7c};
    static inline const QColor accent{0x3b, 0x8e, 0xea};
    static inline const QColor accentLight{0x6c, 0xae, 0xf5};
    static inline const QColor record{0xe5, 0x48, 0x4d};
    static inline const QColor produce{0x2f, 0xb5, 0x7c};
    static inline const QColor videoClip{0x2f, 0x67, 0xa8};
    static inline const QColor audioClip{0x2d, 0x7d, 0x52};
    static inline const QColor waveform{0x8d, 0xe0, 0x9f};
    // The volume line and audio points in audio editing: brighter than the waveform under them.
    static inline const QColor volumeLine{0xb8, 0xff, 0x3d};
    static inline const QColor calloutClip{0x7c, 0x55, 0xc4};
    static inline const QColor selection{0xff, 0xcf, 0x40};
    static inline const QColor inPoint{0x3c, 0xcf, 0x6d};
    static inline const QColor outPoint{0xff, 0x5c, 0x5c};
};

// Dark editor look; Fusion with a style sheet so it is the same on Windows and macOS.
class Theme final {
public:
    static void apply(QApplication& application);
};

} // namespace clipforge
