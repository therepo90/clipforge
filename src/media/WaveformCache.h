#pragma once

#include "media/MediaModels.h"

#include <QHash>
#include <QObject>
#include <QSet>

#include <optional>

namespace clipforge {

// Waveforms of media files, built in the background (decoding a whole file takes a moment) and kept per path.
class WaveformCache final : public QObject {
    Q_OBJECT

public:
    static constexpr int kPeaksPerSecond = 100;

    explicit WaveformCache(QObject* parent = nullptr);

    // Starts building the waveform unless it is there or on its way.
    void request(const QString& path);
    // nullptr until ready (or when the file has no audio).
    const Waveform* waveform(const QString& path) const;

    // Decodes the whole file; used by request() on a worker thread.
    static std::optional<Waveform> build(const QString& path);

signals:
    void ready(const QString& path);

private:
    QHash<QString, Waveform> m_waveforms;
    QSet<QString> m_requested;
};

} // namespace clipforge
