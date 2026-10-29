#include "media/FrameRenderer.h"

#include <QMetaObject>
#include <QMutexLocker>

namespace clipforge {

namespace {

// Open decoders hold file handles and buffers; a project rarely shows more files than this at once.
constexpr std::size_t kMaxOpenDecoders = 8;

} // namespace

FrameRenderer::FrameRenderer(QObject* parent) : QObject(parent) {}

FrameRenderer::~FrameRenderer() = default;

void FrameRenderer::request(const FrameRequest& request) {
    const QMutexLocker locker(&m_mutex);
    m_pending = request;
    if (!m_scheduled) {
        m_scheduled = true;
        QMetaObject::invokeMethod(this, &FrameRenderer::processLatest, Qt::QueuedConnection);
    }
}

void FrameRenderer::processLatest() {
    FrameRequest request;
    {
        const QMutexLocker locker(&m_mutex);
        m_scheduled = false;
        if (!m_pending) {
            return;
        }
        request = *m_pending;
        m_pending.reset();
    }

    QString error;
    FrameDecoder* decoder = decoderFor(request.path, error);
    if (decoder == nullptr) {
        emit frameFailed(request.id, error);
        return;
    }
    const FrameResult result = decoder->frameAt(request.sourceUs, request.maxSize);
    if (result.ok()) {
        emit frameReady(request.id, result.frame->image);
    } else {
        emit frameFailed(request.id, result.error);
    }
}

FrameDecoder* FrameRenderer::decoderFor(const QString& path, QString& error) {
    if (const auto found = m_decoders.find(path); found != m_decoders.end()) {
        return found->second.get();
    }
    // Remember failures so files without video (audio clips) are not reopened on every playhead move.
    if (const auto failed = m_openErrors.find(path); failed != m_openErrors.end()) {
        error = failed->second;
        return nullptr;
    }

    auto decoder = std::make_unique<FrameDecoder>();
    error = decoder->open(path);
    if (!error.isEmpty()) {
        m_openErrors.emplace(path, error);
        return nullptr;
    }
    if (m_decoders.size() >= kMaxOpenDecoders) {
        m_decoders.clear();
    }
    return m_decoders.emplace(path, std::move(decoder)).first->second.get();
}

} // namespace clipforge
