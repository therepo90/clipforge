#include "media/ProducePresets.h"

#include "media/Exporter.h"

namespace clipforge {

namespace {

const QSize kYouTubeVideoSize(1920, 1080);
const QSize kYouTubeShortSize(1080, 1920);

} // namespace

QList<ProducePreset> ProducePresets::all() {
    return {ProducePreset::YouTubeVideo, ProducePreset::YouTubeShort, ProducePreset::Mp4Up1080, ProducePreset::Mp4Up720,
            ProducePreset::Mp4Up480};
}

QString ProducePresets::name(ProducePreset preset) {
    switch (preset) {
    case ProducePreset::YouTubeVideo:
        return QStringLiteral("YouTube video (1920×1080)");
    case ProducePreset::YouTubeShort:
        return QStringLiteral("YouTube Short (1080×1920, vertical)");
    case ProducePreset::Mp4Up1080:
        return QStringLiteral("MP4 only (up to 1080p)");
    case ProducePreset::Mp4Up720:
        return QStringLiteral("MP4 only (up to 720p)");
    case ProducePreset::Mp4Up480:
        return QStringLiteral("MP4 only (up to 480p)");
    }
    return {};
}

QString ProducePresets::id(ProducePreset preset) {
    switch (preset) {
    case ProducePreset::YouTubeVideo:
        return QStringLiteral("youtube");
    case ProducePreset::YouTubeShort:
        return QStringLiteral("youtube_short");
    case ProducePreset::Mp4Up1080:
        return QStringLiteral("mp4_1080");
    case ProducePreset::Mp4Up720:
        return QStringLiteral("mp4_720");
    case ProducePreset::Mp4Up480:
        return QStringLiteral("mp4_480");
    }
    return {};
}

std::optional<ProducePreset> ProducePresets::fromId(const QString& id) {
    for (const ProducePreset preset : all()) {
        if (ProducePresets::id(preset).compare(id, Qt::CaseInsensitive) == 0) {
            return preset;
        }
    }
    return std::nullopt;
}

ExportSettings ProducePresets::settings(ProducePreset preset, QSize canvas, const QString& path) {
    ExportSettings settings;
    settings.path = path;
    switch (preset) {
    case ProducePreset::YouTubeVideo:
    case ProducePreset::YouTubeShort:
        // A fixed frame; the canvas is drawn as large as fits in it and the rest is filled.
        settings.size = preset == ProducePreset::YouTubeVideo ? kYouTubeVideoSize : kYouTubeShortSize;
        settings.canvasSize = QSizeF(canvas).scaled(QSizeF(settings.size), Qt::KeepAspectRatio).toSize();
        settings.videoBitRate = kYouTubeBitRate;
        break;
    case ProducePreset::Mp4Up1080:
    case ProducePreset::Mp4Up720:
    case ProducePreset::Mp4Up480: {
        const int shorter = preset == ProducePreset::Mp4Up1080 ? 1080 : preset == ProducePreset::Mp4Up720 ? 720 : 480;
        settings.size = Exporter::outputSize(canvas, shorter);
        break;
    }
    }
    return settings;
}

} // namespace clipforge
