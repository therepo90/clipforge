#pragma once

#include "media/FrameDecoder.h"
#include "media/MediaModels.h"

#include <QImage>
#include <QMutex>
#include <QObject>

#include <map>
#include <memory>
#include <optional>

namespace clipforge {

// Decodes preview frames on the thread it lives in. Only the newest request is served: while the user drags
// the playhead, requests that were overtaken are dropped instead of queueing up.
class FrameRenderer final : public QObject {
    Q_OBJECT

public:
    explicit FrameRenderer(QObject* parent = nullptr);
    ~FrameRenderer() override;

    // Thread-safe.
    void request(const FrameRequest& request);

signals:
    void frameReady(quint64 requestId, const QImage& image);
    void frameFailed(quint64 requestId, const QString& error);

private:
    void processLatest();
    FrameDecoder* decoderFor(const QString& path, QString& error);

    QMutex m_mutex;
    std::optional<FrameRequest> m_pending;
    bool m_scheduled = false;

    // Used only on the renderer's thread.
    std::map<QString, std::unique_ptr<FrameDecoder>> m_decoders;
    std::map<QString, QString> m_openErrors;
};

} // namespace clipforge
