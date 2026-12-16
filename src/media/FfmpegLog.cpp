#include "media/FfmpegLog.h"

extern "C" {
#include <libavutil/log.h>
}

#include <QString>
#include <QtGlobal>

#include <cstdarg>

namespace clipforge {

namespace {

void onFfmpegMessage(void* context, int level, const char* format, va_list arguments) {
    if (level > AV_LOG_ERROR) {
        return;
    }
    char line[1024] = {};
    int printPrefix = 1;
    av_log_format_line(context, level, format, arguments, line, sizeof line, &printPrefix);
    const QString text = QString::fromUtf8(line).trimmed();
    if (!text.isEmpty()) {
        qWarning("ffmpeg: %s", qUtf8Printable(text));
    }
}

} // namespace

void FfmpegLog::install() {
    av_log_set_level(AV_LOG_ERROR);
    av_log_set_callback(onFfmpegMessage);
}

} // namespace clipforge
