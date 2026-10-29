#include "ui/ClipBinPanel.h"

#include "core/Timecode.h"
#include "ui/TimelineView.h"

#include <QDataStream>
#include <QFileInfo>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QVBoxLayout>

namespace clipforge {

namespace {

constexpr int kMediaIndexRole = Qt::UserRole;
constexpr int kMediaDurationRole = Qt::UserRole + 1;
constexpr int kDisplayFramesPerSecond = 30;

QString describe(const MediaInfo& media) {
    QStringList parts{Timecode::format(media.durationUs, kDisplayFramesPerSecond)};
    if (media.video) {
        parts << QStringLiteral("%1×%2").arg(media.video->width).arg(media.video->height);
    }
    if (media.audio) {
        parts << QStringLiteral("%1 Hz").arg(media.audio->sampleRate);
    }
    return parts.join(QStringLiteral("  ·  "));
}

// Packs the media index and duration so the timeline can draw where the clip will land while dragging.
class ClipBinList final : public QListWidget {
public:
    using QListWidget::QListWidget;

protected:
    QStringList mimeTypes() const override { return {QString::fromLatin1(TimelineView::kMediaMimeType)}; }

    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override {
        if (items.isEmpty()) {
            return nullptr;
        }
        QByteArray payload;
        QDataStream stream(&payload, QIODevice::WriteOnly);
        stream << static_cast<qint32>(items.first()->data(kMediaIndexRole).toInt())
               << static_cast<qint64>(items.first()->data(kMediaDurationRole).toLongLong());
        auto* mime = new QMimeData;
        mime->setData(QString::fromLatin1(TimelineView::kMediaMimeType), payload);
        return mime;
    }
};

} // namespace

ClipBinPanel::ClipBinPanel(QWidget* parent) : QWidget(parent), m_list(new ClipBinList(this)) {
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setAlternatingRowColors(true);
    m_list->setDragEnabled(true);
    m_list->setDragDropMode(QAbstractItemView::DragOnly);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->setToolTip(tr("Drag a clip to the timeline, or right-click › Add to timeline at playhead"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_list);

    connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint& position) {
        QListWidgetItem* item = m_list->itemAt(position);
        if (item == nullptr) {
            return;
        }
        QMenu menu(this);
        const MediaInfo media = m_media.at(item->data(kMediaIndexRole).toInt());
        menu.addAction(tr("Add to timeline at playhead"), this, [this, media] { emit addToTimelineRequested(media); });
        menu.exec(m_list->viewport()->mapToGlobal(position));
    });
}

void ClipBinPanel::addMedia(const MediaInfo& media) {
    auto* item = new QListWidgetItem(QStringLiteral("%1\n%2").arg(QFileInfo(media.path).fileName(), describe(media)));
    item->setData(kMediaIndexRole, static_cast<int>(m_media.size()));
    item->setData(kMediaDurationRole, static_cast<qlonglong>(media.durationUs));
    item->setToolTip(media.path);
    item->setFlags(item->flags() | Qt::ItemIsDragEnabled);
    m_media.append(media);
    m_list->addItem(item);
}

const MediaInfo* ClipBinPanel::media(int index) const {
    return index >= 0 && index < m_media.size() ? &m_media.at(index) : nullptr;
}

} // namespace clipforge
