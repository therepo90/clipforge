#include "ui/Icons.h"

#include "ui/Theme.h"

#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <tuple>

namespace clipforge {

namespace {

// Glyphs are designed on a 24 × 24 grid.
constexpr double kGrid = 24.0;
constexpr int kPixmapSize = 64;

QColor defaultColor(IconKind kind) {
    switch (kind) {
    case IconKind::Record:
        return Colors::record;
    case IconKind::Produce:
        return Qt::white;
    case IconKind::Play:
    case IconKind::Pause:
        return Qt::white;
    default:
        return Colors::text;
    }
}

QPainterPath rounded(double x, double y, double w, double h, double r) {
    QPainterPath path;
    path.addRoundedRect(QRectF(x, y, w, h), r, r);
    return path;
}

QPainterPath triangle(QPointF a, QPointF b, QPointF c) {
    QPainterPath path(a);
    path.lineTo(b);
    path.lineTo(c);
    path.closeSubpath();
    return path;
}

void magnifier(QPainter& p, bool plus, bool minus) {
    p.drawEllipse(QPointF(10, 10), 6.5, 6.5);
    p.drawLine(QPointF(15, 15), QPointF(21, 21));
    if (plus || minus) {
        p.drawLine(QPointF(7, 10), QPointF(13, 10));
    }
    if (plus) {
        p.drawLine(QPointF(10, 7), QPointF(10, 13));
    }
}

void draw(QPainter& p, IconKind kind, const QColor& color) {
    QPen pen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    switch (kind) {
    case IconKind::Record:
        p.drawEllipse(QPointF(12, 12), 9, 9);
        p.setBrush(color);
        p.drawEllipse(QPointF(12, 12), 5, 5);
        break;
    case IconKind::Import:
        p.drawPath(rounded(3, 13, 18, 8, 2));
        p.drawLine(QPointF(12, 3), QPointF(12, 15));
        p.drawPolyline(QPolygonF{QPointF(8, 11), QPointF(12, 15), QPointF(16, 11)});
        break;
    case IconKind::Produce:
        p.drawPath(rounded(3, 13, 18, 8, 2));
        p.drawLine(QPointF(12, 3), QPointF(12, 15));
        p.drawPolyline(QPolygonF{QPointF(8, 7), QPointF(12, 3), QPointF(16, 7)});
        break;
    case IconKind::NewProject:
        p.drawPolygon(QPolygonF{QPointF(6, 3), QPointF(14, 3), QPointF(19, 8), QPointF(19, 21), QPointF(6, 21)});
        p.drawLine(QPointF(10, 14), QPointF(15, 14));
        p.drawLine(QPointF(12.5, 11.5), QPointF(12.5, 16.5));
        break;
    case IconKind::OpenProject:
        p.drawPolygon(QPolygonF{QPointF(3, 6), QPointF(9, 6), QPointF(11, 8), QPointF(21, 8), QPointF(21, 19), QPointF(3, 19)});
        p.drawLine(QPointF(3, 11), QPointF(21, 11));
        break;
    case IconKind::SaveProject:
        p.drawPath(rounded(4, 4, 16, 16, 2));
        p.drawRect(QRectF(8, 4, 8, 5));
        p.drawRect(QRectF(7, 13, 10, 7));
        break;
    case IconKind::ClipBin:
    case IconKind::Film:
        p.drawPath(rounded(3, 5, 18, 14, 2));
        p.drawLine(QPointF(7, 5), QPointF(7, 19));
        p.drawLine(QPointF(17, 5), QPointF(17, 19));
        for (const double y : {8.5, 12.0, 15.5}) {
            p.drawPoint(QPointF(5, y));
            p.drawPoint(QPointF(19, y));
        }
        break;
    case IconKind::Library:
        p.drawRect(QRectF(4, 5, 4, 15));
        p.drawRect(QRectF(9, 3, 4, 17));
        p.drawLine(QPointF(15, 6), QPointF(20, 19));
        p.drawLine(QPointF(18.5, 5), QPointF(21.5, 13));
        p.drawLine(QPointF(3, 21), QPointF(21, 21));
        break;
    case IconKind::Callouts:
        p.drawPath(rounded(3, 4, 18, 12, 4));
        p.drawPolyline(QPolygonF{QPointF(8, 16), QPointF(7, 21), QPointF(12, 16)});
        break;
    case IconKind::Text:
        p.drawLine(QPointF(5, 5), QPointF(19, 5));
        p.drawLine(QPointF(12, 5), QPointF(12, 20));
        break;
    case IconKind::ZoomPan:
    case IconKind::ZoomIn:
        magnifier(p, true, false);
        break;
    case IconKind::ZoomOut:
        magnifier(p, false, true);
        break;
    case IconKind::FullScreen:
        // Four corners pointing outwards.
        p.drawPolyline(QPolygonF{QPointF(4, 9), QPointF(4, 4), QPointF(9, 4)});
        p.drawPolyline(QPolygonF{QPointF(15, 4), QPointF(20, 4), QPointF(20, 9)});
        p.drawPolyline(QPolygonF{QPointF(20, 15), QPointF(20, 20), QPointF(15, 20)});
        p.drawPolyline(QPolygonF{QPointF(9, 20), QPointF(4, 20), QPointF(4, 15)});
        break;
    case IconKind::Audio:
    case IconKind::Speaker:
        p.drawPolygon(QPolygonF{QPointF(3, 9), QPointF(7, 9), QPointF(12, 5), QPointF(12, 19), QPointF(7, 15), QPointF(3, 15)});
        p.drawArc(QRectF(10, 8, 6, 8), -60 * 16, 120 * 16);
        p.drawArc(QRectF(10, 4.5, 11, 15), -60 * 16, 120 * 16);
        break;
    case IconKind::Transitions:
        p.drawPath(rounded(3, 3, 12, 12, 2));
        p.setBrush(QColor(color.red(), color.green(), color.blue(), 90));
        p.drawPath(rounded(9, 9, 12, 12, 2));
        break;
    case IconKind::CursorEffects:
        p.drawPolygon(QPolygonF{QPointF(6, 4), QPointF(6, 19), QPointF(10, 15), QPointF(13, 21), QPointF(15.5, 20),
                                QPointF(12.5, 14), QPointF(18, 14)});
        p.drawLine(QPointF(17, 4), QPointF(19, 2));
        p.drawLine(QPointF(19, 8), QPointF(22, 8));
        break;
    case IconKind::VisualProperties:
        for (const auto& [y, knob] : {std::pair{6.0, 15.0}, std::pair{12.0, 8.0}, std::pair{18.0, 13.0}}) {
            p.drawLine(QPointF(3, y), QPointF(21, y));
            p.setBrush(Colors::window);
            p.drawEllipse(QPointF(knob, y), 2.6, 2.6);
            p.setBrush(Qt::NoBrush);
        }
        break;
    case IconKind::VoiceNarration:
        p.drawPath(rounded(9, 3, 6, 11, 3));
        p.drawArc(QRectF(6, 7, 12, 10), 180 * 16, 180 * 16);
        p.drawLine(QPointF(12, 17), QPointF(12, 21));
        p.drawLine(QPointF(9, 21), QPointF(15, 21));
        break;
    case IconKind::Play:
        p.setBrush(color);
        p.drawPath(triangle(QPointF(8, 5), QPointF(19, 12), QPointF(8, 19)));
        break;
    case IconKind::Pause:
        p.setBrush(color);
        p.drawPath(rounded(7, 5, 3.5, 14, 1));
        p.drawPath(rounded(13.5, 5, 3.5, 14, 1));
        break;
    case IconKind::StepBackward:
        p.setBrush(color);
        p.drawPath(triangle(QPointF(12, 6), QPointF(4, 12), QPointF(12, 18)));
        p.drawPath(triangle(QPointF(20, 6), QPointF(12, 12), QPointF(20, 18)));
        break;
    case IconKind::StepForward:
        p.setBrush(color);
        p.drawPath(triangle(QPointF(4, 6), QPointF(12, 12), QPointF(4, 18)));
        p.drawPath(triangle(QPointF(12, 6), QPointF(20, 12), QPointF(12, 18)));
        break;
    case IconKind::PreviousClip:
        p.setBrush(color);
        p.drawPath(rounded(5, 6, 2.5, 12, 1));
        p.drawPath(triangle(QPointF(19, 6), QPointF(9, 12), QPointF(19, 18)));
        break;
    case IconKind::NextClip:
        p.setBrush(color);
        p.drawPath(triangle(QPointF(5, 6), QPointF(15, 12), QPointF(5, 18)));
        p.drawPath(rounded(16.5, 6, 2.5, 12, 1));
        break;
    case IconKind::Undo:
        p.drawArc(QRectF(5, 7, 15, 12), 90 * 16, -200 * 16);
        p.drawPolyline(QPolygonF{QPointF(9, 3.5), QPointF(5.5, 7), QPointF(9, 10.5)});
        break;
    case IconKind::Redo:
        p.drawArc(QRectF(4, 7, 15, 12), 90 * 16, 200 * 16);
        p.drawPolyline(QPolygonF{QPointF(15, 3.5), QPointF(18.5, 7), QPointF(15, 10.5)});
        break;
    case IconKind::Cut:
        p.drawEllipse(QPointF(7, 17), 3, 3);
        p.drawEllipse(QPointF(17, 17), 3, 3);
        p.drawLine(QPointF(9, 15), QPointF(17, 3));
        p.drawLine(QPointF(15, 15), QPointF(7, 3));
        break;
    case IconKind::Copy:
        p.drawPath(rounded(8, 8, 12, 13, 2));
        p.drawPolyline(QPolygonF{QPointF(5, 16), QPointF(4, 16), QPointF(4, 4), QPointF(15, 4), QPointF(15, 5)});
        break;
    case IconKind::Paste:
        p.drawPath(rounded(5, 5, 14, 16, 2));
        p.drawPath(rounded(9, 3, 6, 4, 1));
        p.drawLine(QPointF(9, 12), QPointF(15, 12));
        p.drawLine(QPointF(9, 16), QPointF(15, 16));
        break;
    case IconKind::Split:
        p.drawPath(rounded(2, 7, 8, 10, 1.5));
        p.drawPath(rounded(14, 7, 8, 10, 1.5));
        p.setPen(QPen(Colors::selection, 2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(12, 3), QPointF(12, 21));
        break;
    case IconKind::Keyboard:
        p.drawPath(rounded(2, 6, 20, 12, 2));
        for (const double x : {6.0, 10.0, 14.0, 18.0}) {
            p.drawPoint(QPointF(x, 10));
        }
        p.drawLine(QPointF(7, 14), QPointF(17, 14));
        break;
    case IconKind::Eye:
    case IconKind::EyeOff: {
        QPainterPath eye;
        eye.moveTo(2, 12);
        eye.quadTo(12, 3, 22, 12);
        eye.quadTo(12, 21, 2, 12);
        p.drawPath(eye);
        p.drawEllipse(QPointF(12, 12), 3, 3);
        if (kind == IconKind::EyeOff) {
            p.drawLine(QPointF(4, 20), QPointF(20, 4));
        }
        break;
    }
    case IconKind::Magnet: {
        QPainterPath magnet;
        magnet.moveTo(6, 4);
        magnet.lineTo(6, 13);
        magnet.arcTo(QRectF(6, 7, 12, 12), 180, 180);
        magnet.lineTo(18, 4);
        p.drawPath(magnet);
        p.drawLine(QPointF(4, 8), QPointF(8, 8));
        p.drawLine(QPointF(16, 8), QPointF(20, 8));
        break;
    }
    case IconKind::ShapeRectangle:
        p.drawPath(rounded(3, 6, 18, 12, 2.5));
        break;
    case IconKind::ShapeEllipse:
        p.drawEllipse(QRectF(3, 5, 18, 14));
        break;
    case IconKind::ShapeArrow:
        p.drawLine(QPointF(4, 20), QPointF(19, 5));
        p.drawPolyline(QPolygonF{QPointF(11, 5), QPointF(19, 5), QPointF(19, 13)});
        break;
    case IconKind::Highlight:
        p.setBrush(QColor(0xff, 0xe1, 0x3a, 150));
        p.drawRect(QRectF(3, 8, 18, 8));
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(6, 12), QPointF(18, 12));
        break;
    case IconKind::Spotlight: {
        p.setBrush(QColor(color.red(), color.green(), color.blue(), 70));
        QPainterPath shade;
        shade.addRect(QRectF(2, 3, 20, 18));
        QPainterPath spot;
        spot.addEllipse(QRectF(7, 7, 10, 10));
        p.drawPath(shade.subtracted(spot));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(QRectF(7, 7, 10, 10));
        break;
    }
    case IconKind::Blur:
        for (const auto& [x, y, r] : {std::tuple{8.0, 8.0, 3.5}, std::tuple{16.0, 9.0, 2.5}, std::tuple{10.0, 16.0, 2.5},
                                     std::tuple{17.0, 16.0, 3.0}}) {
            p.setBrush(QColor(color.red(), color.green(), color.blue(), 90));
            p.drawEllipse(QPointF(x, y), r, r);
        }
        p.setBrush(Qt::NoBrush);
        p.drawPath(rounded(3, 3, 18, 18, 3));
        break;
    case IconKind::Folder:
        p.drawPolygon(QPolygonF{QPointF(3, 6), QPointF(9, 6), QPointF(11, 8), QPointF(21, 8), QPointF(21, 19), QPointF(3, 19)});
        break;
    case IconKind::VolumeUp:
    case IconKind::VolumeDown:
    case IconKind::Silence:
        // A small speaker with +, − or a cross beside it.
        p.drawPolygon(QPolygonF{QPointF(2, 9), QPointF(6, 9), QPointF(11, 5), QPointF(11, 19), QPointF(6, 15), QPointF(2, 15)});
        if (kind == IconKind::Silence) {
            p.drawLine(QPointF(15, 9), QPointF(21, 15));
            p.drawLine(QPointF(15, 15), QPointF(21, 9));
        } else {
            p.drawLine(QPointF(15, 12), QPointF(21, 12));
        }
        if (kind == IconKind::VolumeUp) {
            p.drawLine(QPointF(18, 9), QPointF(18, 15));
        }
        break;
    case IconKind::FadeIn:
    case IconKind::FadeOut: {
        // A ramp over a baseline: rising for a fade in, falling for a fade out.
        p.drawLine(QPointF(3, 19), QPointF(21, 19));
        const bool in = kind == IconKind::FadeIn;
        p.drawLine(QPointF(3, in ? 19 : 6), QPointF(14, in ? 6 : 19));
        p.drawLine(QPointF(in ? 14 : 3, 6), QPointF(in ? 21 : 3, 6));
        break;
    }
    }
}

} // namespace

QIcon Icons::icon(IconKind kind) { return icon(kind, defaultColor(kind)); }

QIcon Icons::icon(IconKind kind, const QColor& color) {
    QIcon result;
    for (const auto& [mode, tint] : {std::pair{QIcon::Normal, color}, std::pair{QIcon::Disabled, Colors::textDim}}) {
        QPixmap pixmap(kPixmapSize, kPixmapSize);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        paint(painter, kind, QRectF(0, 0, kPixmapSize, kPixmapSize), tint);
        result.addPixmap(pixmap, mode);
    }
    return result;
}

QIcon Icons::appIcon() {
    QIcon icon;
    for (const int size : {16, 24, 32, 48, 64, 128, 256}) {
        icon.addPixmap(QPixmap::fromImage(appIconImage(size)));
    }
    return icon;
}

QImage Icons::appIconImage(int size) {
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    // Everything is laid out on a 100 × 100 grid. "Flash play" (ADR 0017): flat black and green, no gradients or
    // glow — a black play button on a green disc, struck by a green lightning bolt (video + speed).
    p.scale(size / 100.0, size / 100.0);
    const QColor black(0x0f, 0x12, 0x10);
    const QColor green(0x4a, 0xde, 0x3a);
    p.setPen(Qt::NoPen);

    // The black tile, so the icon reads on light and dark taskbars alike.
    p.setBrush(black);
    p.drawRoundedRect(QRectF(0, 0, 100, 100), 22, 22);

    p.setBrush(green);
    p.drawEllipse(QPointF(50, 50), 38, 38);

    // The play triangle; a round-joined outline softens its corners.
    QPainterPath play;
    play.moveTo(38, 27);
    play.lineTo(76, 50);
    play.lineTo(38, 73);
    play.closeSubpath();
    p.strokePath(play, QPen(black, 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.fillPath(play, black);

    // The bolt would be a smudge at 16 px, where the plain play button reads better.
    if (size >= 24) {
        const QPointF bolt[] = {{47.75, 38},   {40.25, 53.75}, {47, 53.75}, {43.25, 65},
                                {55.25, 47.75}, {48.5, 47.75},  {52.25, 38}};
        p.setBrush(green);
        p.drawPolygon(bolt, static_cast<int>(std::size(bolt)));
    }

    // "silly", handwritten across the button at a slant like SillyNotes' icon (ADR 0018). A black outline keeps the
    // white letters apart from the green and the black. Too small to read below 32 px.
    if (size >= 32) {
        QFont font;
        // A handwritten face where the system has one (Windows: Segoe Script, macOS: Snell Roundhand).
        font.setFamilies({QStringLiteral("Segoe Script"), QStringLiteral("Snell Roundhand"),
                          QStringLiteral("Brush Script MT")});
        font.setPixelSize(30);
        font.setBold(true);
        font.setItalic(true);
        QPainterPath word;
        word.addText(QPointF(0, 0), font, QStringLiteral("silly"));
        const QRectF bounds = word.boundingRect();
        p.save();
        p.translate(50, 76);
        p.rotate(-14);
        p.translate(-bounds.center());
        p.strokePath(word, QPen(black, 7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.fillPath(word, Qt::white);
        p.restore();
    }
    return image;
}

void Icons::paint(QPainter& painter, IconKind kind, const QRectF& box, const QColor& color) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(box.topLeft());
    painter.scale(box.width() / kGrid, box.height() / kGrid);
    draw(painter, kind, color);
    painter.restore();
}

} // namespace clipforge
