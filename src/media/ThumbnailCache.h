#pragma once

#include "media/MediaModels.h"

#include <QHash>
#include <QObject>
#include <QSet>

#include <optional>

namespace clipforge {

// Filmstrip frames of video files, decoded in the background and kept per path.
class ThumbnailCache final : public QObject {
    Q_OBJECT

public:
    static constexpr int kHeight = 90;
    static constexpr int kMaxFrames = 48;
    static constexpr std::int64_t kMinIntervalUs = 1'000'000;

    explicit ThumbnailCache(QObject* parent = nullptr);

    void request(const QString& path, std::int64_t durationUs);
    // nullptr until ready (or for files without video).
    const Thumbnails* thumbnails(const QString& path) const;
    // The frame that stands for the whole file (a little in, past black first frames).
    QImage poster(const QString& path) const;

    // Decodes the frames; used by request() on a worker thread.
    static std::optional<Thumbnails> build(const QString& path, std::int64_t durationUs);

signals:
    void ready(const QString& path);

private:
    QHash<QString, Thumbnails> m_thumbnails;
    QSet<QString> m_requested;
};

} // namespace clipforge
