#pragma once

#include "media/MediaModels.h"

#include <memory>

namespace clipforge {

// Decodes the video frame shown at a given time of one media file. Keeps the decoder open between calls so
// that stepping forward continues decoding instead of seeking again. Not thread-safe; use from one thread.
class FrameDecoder final {
public:
    FrameDecoder();
    ~FrameDecoder();
    FrameDecoder(const FrameDecoder&) = delete;
    FrameDecoder& operator=(const FrameDecoder&) = delete;

    // Returns an error message, empty on success.
    QString open(const QString& path);

    // The frame visible at positionUs (the last frame when past the end), scaled to fit maxSize.
    FrameResult frameAt(std::int64_t positionUs, QSize maxSize);

private:
    struct State;
    // FFmpeg types stay out of this header (ADR 0002).
    std::unique_ptr<State> m_state;
};

} // namespace clipforge
