#include "core/EditingDimensions.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>

namespace clipforge {

namespace {

int evenWithin(int side) {
    const int even = static_cast<int>(std::lround(side / 2.0)) * 2;
    return std::clamp(even, EditingDimensions::kMinSide, EditingDimensions::kMaxSide);
}

QString tr(const char* text) { return QCoreApplication::translate("EditingDimensions", text); }

} // namespace

QList<DimensionsPreset> EditingDimensions::presets() {
    return {
        {QString::fromLatin1(kRecordingDimensionsId), tr("Recording dimensions"), {}},
        {QStringLiteral("480p"), tr("480p (854 × 480)"), {854, 480}},
        {QStringLiteral("720p"), tr("720p HD (1280 × 720)"), {1280, 720}},
        {QStringLiteral("1080p"), tr("1080p Full HD (1920 × 1080)"), {1920, 1080}},
        {QStringLiteral("1440p"), tr("1440p QHD (2560 × 1440)"), {2560, 1440}},
        {QStringLiteral("2160p"), tr("4K UHD (3840 × 2160)"), {3840, 2160}},
        {QStringLiteral("vertical"), tr("Vertical: Shorts, Reels, TikTok (1080 × 1920)"), {1080, 1920}},
        {QStringLiteral("square"), tr("Square (1080 × 1080)"), {1080, 1080}},
        {QStringLiteral("4:3"), tr("4:3 (1024 × 768)"), {1024, 768}},
    };
}

std::optional<DimensionsPreset> EditingDimensions::fromId(const QString& id) {
    for (const DimensionsPreset& preset : presets()) {
        if (preset.id.compare(id, Qt::CaseInsensitive) == 0) {
            return preset;
        }
    }
    return std::nullopt;
}

std::optional<DimensionsPreset> EditingDimensions::forSize(QSize size) {
    for (const DimensionsPreset& preset : presets()) {
        if (!preset.isRecordingDimensions() && preset.size == size) {
            return preset;
        }
    }
    return std::nullopt;
}

QSize EditingDimensions::valid(QSize size) { return {evenWithin(size.width()), evenWithin(size.height())}; }

int EditingDimensions::heightFor(int width, QSize shape) {
    return shape.width() > 0 ? evenWithin(static_cast<int>(std::lround(static_cast<double>(width) * shape.height() / shape.width())))
                             : evenWithin(width);
}

int EditingDimensions::widthFor(int height, QSize shape) {
    return shape.height() > 0 ? evenWithin(static_cast<int>(std::lround(static_cast<double>(height) * shape.width() / shape.height())))
                              : evenWithin(height);
}

} // namespace clipforge
