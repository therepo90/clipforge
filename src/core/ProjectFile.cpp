#include "core/ProjectFile.h"

#include "core/AudioEnvelope.h"
#include "core/Callouts.h"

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
constexpr auto groups = "clipBinGroups";
constexpr auto collapsed = "collapsed";
constexpr auto tracks = "tracks";
constexpr auto trackName = "name";
constexpr auto locked = "locked";
constexpr auto enabled = "enabled";
constexpr auto callout = "callout";
constexpr auto shape = "shape";
constexpr auto rect = "rect";
constexpr auto flipX = "flipX";
constexpr auto flipY = "flipY";
constexpr auto font = "font";
constexpr auto fontSize = "fontSize";
constexpr auto bold = "bold";
constexpr auto italic = "italic";
constexpr auto textColor = "textColor";
constexpr auto fillColor = "fillColor";
constexpr auto borderColor = "borderColor";
constexpr auto borderWidth = "borderWidth";
constexpr auto strength = "strength";
constexpr auto fadeIn = "fadeInUs";
constexpr auto fadeOut = "fadeOutUs";
constexpr auto shadow = "shadow";
constexpr auto gradient = "gradient";
constexpr auto tail = "tail";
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
constexpr auto audio = "audio";
constexpr auto background = "background";
constexpr auto points = "points";
constexpr auto source = "sourceUs";
constexpr auto volume = "volume";
constexpr auto leveling = "leveling";
constexpr auto noiseRemoval = "noiseRemoval";
constexpr auto noiseSensitivity = "noiseSensitivity";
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

QJsonObject calloutToJson(const CalloutStyle& style) {
    return {
        {key::shape, Callouts::name(style.shape)},
        {key::rect, QJsonArray{style.rect.x(), style.rect.y(), style.rect.width(), style.rect.height()}},
        {key::flipX, style.flipX},
        {key::flipY, style.flipY},
        {key::font, style.fontFamily},
        {key::fontSize, style.fontSize},
        {key::bold, style.bold},
        {key::italic, style.italic},
        {key::textColor, style.textColor.name(QColor::HexArgb)},
        {key::fillColor, style.fillColor.name(QColor::HexArgb)},
        {key::borderColor, style.borderColor.name(QColor::HexArgb)},
        {key::borderWidth, style.borderWidth},
        {key::strength, style.strength},
        {key::fadeIn, static_cast<qint64>(style.fadeInUs)},
        {key::fadeOut, static_cast<qint64>(style.fadeOutUs)},
        {key::shadow, style.shadow},
        {key::gradient, style.gradient},
        {key::tail, QJsonArray{style.tail.x(), style.tail.y()}},
    };
}

// Missing fields keep the tool's defaults, so older projects open with sensible looks.
QJsonObject audioToJson(const ClipAudio& audio) {
    QJsonArray points;
    for (const AudioPoint& point : audio.points) {
        points.append(QJsonObject{{key::source, static_cast<qint64>(point.sourceUs)}, {key::volume, point.volume}});
    }
    return {{key::points, points},
            {key::leveling, AudioEnvelope::levelingName(audio.leveling)},
            {key::noiseRemoval, audio.noiseRemoval},
            {key::noiseSensitivity, audio.noiseSensitivity}};
}

ClipAudio audioFromJson(const QJsonObject& object) {
    ClipAudio audio;
    for (const QJsonValue& value : object.value(QLatin1String(key::points)).toArray()) {
        const QJsonObject point = value.toObject();
        audio.points.append({number(point, key::source), point.value(QLatin1String(key::volume)).toDouble(1.0)});
    }
    audio.points = AudioEnvelope::normalized(audio.points);
    audio.leveling = AudioEnvelope::levelingFromName(object.value(QLatin1String(key::leveling)).toString()).value_or(VolumeLeveling::Off);
    audio.noiseRemoval = object.value(QLatin1String(key::noiseRemoval)).toBool();
    audio.noiseSensitivity = object.value(QLatin1String(key::noiseSensitivity)).toDouble(audio.noiseSensitivity);
    return audio;
}

CalloutStyle calloutFromJson(const QJsonObject& object) {
    const CalloutShape shape = Callouts::fromName(object.value(QLatin1String(key::shape)).toString()).value_or(CalloutShape::Text);
    CalloutStyle style = Callouts::defaults(shape);
    const QJsonArray rect = object.value(QLatin1String(key::rect)).toArray();
    if (rect.size() == 4) {
        style.rect = QRectF(rect.at(0).toDouble(), rect.at(1).toDouble(), rect.at(2).toDouble(), rect.at(3).toDouble());
    }
    const auto color = [&](const char* name, const QColor& fallback) {
        const QColor value = QColor::fromString(object.value(QLatin1String(name)).toString());
        return value.isValid() ? value : fallback;
    };
    style.flipX = object.value(QLatin1String(key::flipX)).toBool(style.flipX);
    style.flipY = object.value(QLatin1String(key::flipY)).toBool(style.flipY);
    style.fontFamily = object.value(QLatin1String(key::font)).toString(style.fontFamily);
    style.fontSize = object.value(QLatin1String(key::fontSize)).toDouble(style.fontSize);
    style.bold = object.value(QLatin1String(key::bold)).toBool(style.bold);
    style.italic = object.value(QLatin1String(key::italic)).toBool(style.italic);
    style.textColor = color(key::textColor, style.textColor);
    style.fillColor = color(key::fillColor, style.fillColor);
    style.borderColor = color(key::borderColor, style.borderColor);
    style.borderWidth = object.value(QLatin1String(key::borderWidth)).toDouble(style.borderWidth);
    style.strength = object.value(QLatin1String(key::strength)).toDouble(style.strength);
    style.fadeInUs = object.contains(QLatin1String(key::fadeIn)) ? number(object, key::fadeIn) : style.fadeInUs;
    style.fadeOutUs = object.contains(QLatin1String(key::fadeOut)) ? number(object, key::fadeOut) : style.fadeOutUs;
    style.shadow = object.value(QLatin1String(key::shadow)).toBool(style.shadow);
    style.gradient = object.value(QLatin1String(key::gradient)).toBool(style.gradient);
    if (const QJsonArray tail = object.value(QLatin1String(key::tail)).toArray(); tail.size() == 2) {
        style.tail = QPointF(tail.at(0).toDouble(), tail.at(1).toDouble());
    }
    return style;
}

} // namespace

QString ProjectFile::save(const QString& path, const ProjectData& project) {
    const QDir projectDir = QFileInfo(path).absoluteDir();
    const Timeline& timeline = project.timeline;

    QJsonArray clipBin;
    for (const QString& media : project.clipBin) {
        clipBin.append(mediaPath(projectDir, media));
    }
    QJsonArray groups;
    for (const ClipBinGroup& group : project.groups) {
        QJsonArray members;
        for (const QString& media : group.paths) {
            members.append(mediaPath(projectDir, media));
        }
        groups.append(QJsonObject{{key::name, group.name}, {key::collapsed, group.collapsed}, {key::clips, members}});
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
                object.insert(QLatin1String(key::callout), calloutToJson(clip.callout));
            } else {
                const QJsonObject paths = mediaPath(projectDir, clip.mediaPath);
                for (auto it = paths.begin(); it != paths.end(); ++it) {
                    object.insert(it.key(), it.value());
                }
                if (clip.hasAudio) {
                    object.insert(QLatin1String(key::audio), audioToJson(clip.audio));
                }
            }
            clips.append(object);
        }
        tracks.append(QJsonObject{{key::trackName, timeline.track(index).name},
                                  {key::locked, timeline.track(index).locked},
                                  {key::enabled, timeline.track(index).enabled},
                                  {key::clips, clips}});
    }
    const QJsonObject root{
        {key::format, kFormatName},
        {key::version, kFormatVersion},
        {key::canvas, QJsonObject{{key::width, timeline.canvasSize().width()},
                                  {key::height, timeline.canvasSize().height()},
                                  {key::background, timeline.background().name()}}},
        {key::clipBin, clipBin},
        {key::groups, groups},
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
        error = QStringLiteral("%1 is not a SillyClipforge project").arg(path);
        return std::nullopt;
    }
    if (root.value(QLatin1String(key::version)).toInt() > kFormatVersion) {
        error = QStringLiteral("%1 was saved by a newer SillyClipforge").arg(path);
        return std::nullopt;
    }

    const QDir projectDir = QFileInfo(path).absoluteDir();
    ProjectData project;
    const QJsonObject canvas = root.value(QLatin1String(key::canvas)).toObject();
    project.timeline.setCanvasSize({canvas.value(QLatin1String(key::width)).toInt(), canvas.value(QLatin1String(key::height)).toInt()});
    if (const QColor background(canvas.value(QLatin1String(key::background)).toString()); background.isValid()) {
        project.timeline.setBackground(background);
    }
    for (const QJsonValue& media : root.value(QLatin1String(key::clipBin)).toArray()) {
        project.clipBin.append(resolve(projectDir, media.toObject()));
    }
    for (const QJsonValue& value : root.value(QLatin1String(key::groups)).toArray()) {
        const QJsonObject object = value.toObject();
        ClipBinGroup group{object.value(QLatin1String(key::name)).toString(), {}, object.value(QLatin1String(key::collapsed)).toBool()};
        for (const QJsonValue& media : object.value(QLatin1String(key::clips)).toArray()) {
            group.paths.append(resolve(projectDir, media.toObject()));
        }
        project.groups.append(group);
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
                clip.audio = audioFromJson(object.value(QLatin1String(key::audio)).toObject());
            } else {
                clip.callout = calloutFromJson(object.value(QLatin1String(key::callout)).toObject());
            }
            if (!project.timeline.placeClip(index, clip)) {
                error = QStringLiteral("%1 has overlapping or invalid clips on track %2").arg(path).arg(index + 1);
                return std::nullopt;
            }
        }
        project.timeline.setTrackName(index, track.value(QLatin1String(key::trackName)).toString());
        project.timeline.setTrackLocked(index, track.value(QLatin1String(key::locked)).toBool());
        project.timeline.setTrackEnabled(index, track.value(QLatin1String(key::enabled)).toBool(true));
    }
    return project;
}

} // namespace clipforge
