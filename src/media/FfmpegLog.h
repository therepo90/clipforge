#pragma once

namespace clipforge {

// Sends FFmpeg's own error messages (corrupt data, failing decoders and encoders) to the Qt log, and with it
// to the app's log file. Warnings and chatter stay out.
class FfmpegLog final {
public:
    static void install();
};

} // namespace clipforge
