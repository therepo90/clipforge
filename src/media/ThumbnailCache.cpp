#include "media/ThumbnailCache.h"

#include "media/FrameDecoder.h"

#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

namespace clipforge {

ThumbnailCache::ThumbnailCache(QObject* parent) : QObject(parent) {}

void ThumbnailCache::request(const QString& path, std::int64_t durationUs) {
    if (m_requested.contains(path)) {
        return;
    }
    m_requested.insert(path);
    auto* watcher = new QFutureWatcher<std::optional<Thumbnails>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, path] {
        if (const std::optional<Thumbnails> built = watcher->result()) {
            m_thumbnails.insert(path, *built);
            emit ready(path);
        }
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run(&ThumbnailCache::build, path, durationUs));
}

const Thumbnails* ThumbnailCache::thumbnails(const QString& path) const {
    const auto found = m_thumbnails.constFind(path);
    return found == m_thumbnails.constEnd() ? nullptr : &found.value();
}

QImage ThumbnailCache::poster(const QString& path) const {
    const Thumbnails* found = thumbnails(path);
    if (found == nullptr || found->frames.isEmpty()) {
        return {};
    }
    return found->frames.at(std::min<qsizetype>(1, found->frames.size() - 1));
}

std::optional<Thumbnails> ThumbnailCache::build(const QString& path, std::int64_t durationUs) {
    FrameDecoder decoder;
    if (!decoder.open(path).isEmpty()) {
        return std::nullopt;
    }
    Thumbnails thumbnails;
    thumbnails.intervalUs = std::max(kMinIntervalUs, durationUs / kMaxFrames);
    // Wide enough for any aspect ratio up to 4:1; the height is what matters.
    const QSize box(kHeight * 4, kHeight);
    for (std::int64_t at = 0; at == 0 || at < durationUs; at += thumbnails.intervalUs) {
        // Each frame shows the middle of its interval.
        const FrameResult frame = decoder.frameAt(std::min(at + thumbnails.intervalUs / 2, std::max<std::int64_t>(durationUs - 1, 0)), box);
        if (!frame.ok()) {
            break;
        }
        thumbnails.frames.append(frame.frame->image);
    }
    if (thumbnails.frames.isEmpty()) {
        return std::nullopt;
    }
    return thumbnails;
}

} // namespace clipforge
