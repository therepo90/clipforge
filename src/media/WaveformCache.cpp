#include "media/WaveformCache.h"

#include "media/AudioDecoder.h"

#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <vector>

namespace clipforge {

WaveformCache::WaveformCache(QObject* parent) : QObject(parent) {}

void WaveformCache::request(const QString& path) {
    if (m_requested.contains(path)) {
        return;
    }
    m_requested.insert(path);
    auto* watcher = new QFutureWatcher<std::optional<Waveform>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, path] {
        if (const std::optional<Waveform> built = watcher->result()) {
            m_waveforms.insert(path, *built);
            emit ready(path);
        }
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run(&WaveformCache::build, path));
}

const Waveform* WaveformCache::waveform(const QString& path) const {
    const auto found = m_waveforms.constFind(path);
    return found == m_waveforms.constEnd() ? nullptr : &found.value();
}

std::optional<Waveform> WaveformCache::build(const QString& path) {
    AudioDecoder decoder;
    if (!decoder.open(path).isEmpty()) {
        return std::nullopt;
    }
    constexpr int sliceFrames = AudioDecoder::kSampleRate / kPeaksPerSecond;
    std::vector<float> slice(static_cast<std::size_t>(sliceFrames) * AudioDecoder::kChannels);
    Waveform waveform{kPeaksPerSecond, {}};
    for (std::int64_t sample = 0;; sample += sliceFrames) {
        const int frames = decoder.read(sample, slice.data(), sliceFrames);
        if (frames == 0) {
            break;
        }
        float peak = 0.0f;
        for (const float value : slice) {
            peak = std::max(peak, std::abs(value));
        }
        waveform.peaks.append(std::min(peak, 1.0f));
    }
    return waveform;
}

} // namespace clipforge
