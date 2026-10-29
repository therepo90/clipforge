#include "core/ProjectFile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace clipforge {

namespace {

// JSON keys and values; one place so writing and reading cannot drift apart.
namespace key {
constexpr auto format = "format";
constexpr auto version = "version";
constexpr auto canvas = "canvas";
constexpr auto width = "width";
constexpr auto height = "height";
constexpr auto clipBin = "clipBin";
constexpr auto tracks = "tracks";
constexpr auto locked = "locked";
constexpr auto clips = "clips";
constexpr auto id = "id";
constexpr auto kind = "kind";
constexpr auto path = "path";
constexpr auto absolutePath = "absolutePath";
constexpr auto name = "name";
constexpr auto text = "text";
constexpr auto start = "startUs";
constexpr auto duration = "durationUs";
constexpr auto sourceIn = "sourceInUs";
constexpr auto mediaDuration = "mediaDurationUs";
constexpr auto hasVideo = "hasVideo";
constexpr auto hasAudio = "hasAudio";
} // namespace key

constexpr auto kFormatName = "clipforge-project";
constexpr auto kKindMedia = "media";
constexpr auto kKindCallout = "callout";

QJsonObject mediaPath(const QDir& projectDir, const QString& path) {
    return {{key::path, projectDir.relativeFilePath(path)}, {key::absolutePath, QDir::cleanPath(path)}};
}

// The relative path wins when it exists: the project moved together with its media.
QString resolve(const QDir& projectDir, const QJsonObject& object) {
    const QString relative = projectDir.absoluteFilePath(object.value(QLatin1String(key::path)).toString());
    if (QFileInfo::exists(relative)) {
        return QDir::cleanPath(relative);
    }
    return object.value(QLatin1String(key::absolutePath)).toString();
}

qint64 number(const QJsonObject& object, const char* name) {
    return static_cast<qint64>(object.value(QLatin1String(name)).toDouble());
}

} // namespace

QString ProjectFile::save(const QString& path, const ProjectData& project) {
    const QDir projectDir = QFileInfo(path).absoluteDir();
    const Timeline& timeline = project.timeline;

    QJsonArray clipBin;
    for (const QString& media : project.clipBin) {
        clipBin.append(mediaPath(projectDir, media));
    }
    QJsonArray tracks;
    for (int index = 0; index < timeline.trackCount(); ++index) {
        QJsonArray clips;
        for (const Clip& clip : timeline.track(index).clips) {
            QJsonObject object{
                {key::id, static_cast<qint64>(clip.id)},
                {key::kind, clip.kind == ClipKind::Callout ? kKindCallout : kKindMedia},
                {key::name, clip.name},
                {key::start, static_cast<qint64>(clip.startUs)},
                {key::duration, static_cast<qint64>(clip.durationUs)},
                {key::sourceIn, static_cast<qint64>(clip.sourceInUs)},
                {key::mediaDuration, static_cast<qint64>(clip.mediaDurationUs)},
                {key::hasVideo, clip.hasVideo},
                {key::hasAudio, clip.hasAudio},
            };
            if (clip.kind == ClipKind::Callout) {
                object.insert(QLatin1String(key::text), clip.text);
            } else {
                const QJsonObject paths = mediaPath(projectDir, clip.mediaPath);
                for (auto it = paths.begin(); it != paths.end(); ++it) {
                    object.insert(it.key(), it.value());
                }
            }
            clips.append(object);
        }
        tracks.append(QJsonObject{{key::locked, timeline.track(index).locked}, {key::clips, clips}});
    }
    const QJsonObject root{
        {key::format, kFormatName},
        {key::version, kFormatVersion},
        {key::canvas, QJsonObject{{key::width, timeline.canvasSize().width()}, {key::height, timeline.canvasSize().height()}}},
        {key::clipBin, clipBin},
        {key::tracks, tracks},
    };

    // Written to a temporary file and renamed, so a failed save never leaves a half-written project.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return QStringLiteral("Cannot write %1: %2").arg(path, file.errorString());
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        return QStringLiteral("Cannot write %1: %2").arg(path, file.errorString());
    }
    return {};
}

std::optional<ProjectData> ProjectFile::load(const QString& path, QString& error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("Cannot open %1: %2").arg(path, file.errorString());
        return std::nullopt;
    }
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    const QJsonObject root = document.object();
    if (parseError.error != QJsonParseError::NoError || root.value(QLatin1String(key::format)).toString() != QLatin1String(kFormatName)) {
        error = QStringLiteral("%1 is not a Clipforge project").arg(path);
        return std::nullopt;
    }
    if (root.value(QLatin1String(key::version)).toInt() > kFormatVersion) {
        error = QStringLiteral("%1 was saved by a newer Clipforge").arg(path);
        return std::nullopt;
    }

    const QDir projectDir = QFileInfo(path).absoluteDir();
    ProjectData project;
    const QJsonObject canvas = root.value(QLatin1String(key::canvas)).toObject();
    project.timeline.setCanvasSize({canvas.value(QLatin1String(key::width)).toInt(), canvas.value(QLatin1String(key::height)).toInt()});
    for (const QJsonValue& media : root.value(QLatin1String(key::clipBin)).toArray()) {
        project.clipBin.append(resolve(projectDir, media.toObject()));
    }

    const QJsonArray tracks = root.value(QLatin1String(key::tracks)).toArray();
    for (int index = 0; index < tracks.size(); ++index) {
        if (index >= project.timeline.trackCount()) {
            project.timeline.addTrack();
        }
        const QJsonObject track = tracks.at(index).toObject();
        for (const QJsonValue& value : track.value(QLatin1String(key::clips)).toArray()) {
            const QJsonObject object = value.toObject();
            Clip clip;
            clip.id = static_cast<ClipId>(number(object, key::id));
            clip.kind = object.value(QLatin1String(key::kind)).toString() == QLatin1String(kKindCallout) ? ClipKind::Callout : ClipKind::Media;
            clip.name = object.value(QLatin1String(key::name)).toString();
            clip.text = object.value(QLatin1String(key::text)).toString();
            clip.startUs = number(object, key::start);
            clip.durationUs = number(object, key::duration);
            clip.sourceInUs = number(object, key::sourceIn);
            clip.mediaDurationUs = number(object, key::mediaDuration);
            clip.hasVideo = object.value(QLatin1String(key::hasVideo)).toBool();
            clip.hasAudio = object.value(QLatin1String(key::hasAudio)).toBool();
            if (clip.kind == ClipKind::Media) {
                clip.mediaPath = resolve(projectDir, object);
            }
            if (!project.timeline.placeClip(index, clip)) {
                error = QStringLiteral("%1 has overlapping or invalid clips on track %2").arg(path).arg(index + 1);
                return std::nullopt;
            }
        }
        project.timeline.setTrackLocked(index, track.value(QLatin1String(key::locked)).toBool());
    }
    return project;
}

} // namespace clipforge
