#include "ui/MediaTileList.h"

#include "core/Timecode.h"
#include "media/ThumbnailCache.h"
#include "ui/Icons.h"
#include "ui/Theme.h"
#include "ui/TimelineView.h"

#include <QDataStream>
#include <QDir>
#include <QDrag>
#include <QDragEnterEvent>
#include <QPainter>
#include <QFileInfo>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>

#include <cmath>

namespace clipforge {

namespace {

constexpr int kPathRole = Qt::UserRole;
constexpr QSize kTileSize(150, 84);
constexpr QSize kGridSize(170, 124);
constexpr int kDisplayFramesPerSecond = 30;

QStringList localFiles(const QMimeData* mime) {
    QStringList files;
    for (const QUrl& url : mime->urls()) {
        if (url.isLocalFile() && QFileInfo(url.toLocalFile()).isFile()) {
            files.append(url.toLocalFile());
        }
    }
    return files;
}

// The tile shown for a file: its poster frame (or a speaker for audio) with the duration in a badge.
QPixmap tile(const QImage& poster, const MediaInfo& media) {
    QPixmap pixmap(kTileSize * 2);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box(QPointF(0, 0), QSizeF(kTileSize));
    QPainterPath shape;
    shape.addRoundedRect(box, 6, 6);
    painter.setClipPath(shape);
    painter.fillRect(box, Colors::deep);
    if (!poster.isNull()) {
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        const QSizeF fitted = QSizeF(poster.size()).scaled(box.size(), Qt::KeepAspectRatio);
        painter.drawImage(QRectF(QPointF((box.width() - fitted.width()) / 2, (box.height() - fitted.height()) / 2), fitted), poster);
    } else {
        Icons::paint(painter, media.video ? IconKind::Film : IconKind::Speaker, QRectF(box.center().x() - 18, box.center().y() - 18, 36, 36), Colors::textDim);
    }
    if (media.durationUs > 0) {
        const QString duration = Timecode::format(media.durationUs, kDisplayFramesPerSecond).left(8);
        QFont font = painter.font();
        font.setPixelSize(11);
        font.setBold(true);
        painter.setFont(font);
        const QRectF badge(box.right() - 62, box.bottom() - 20, 58, 16);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 170));
        painter.drawRoundedRect(badge, 4, 4);
        painter.setPen(Qt::white);
        painter.drawText(badge, Qt::AlignCenter, duration);
    }
    return pixmap;
}

QString describe(const MediaInfo& media) {
    QStringList lines{QDir::toNativeSeparators(media.path)};
    if (media.durationUs > 0) {
        lines << QObject::tr("Duration: %1").arg(Timecode::format(media.durationUs, kDisplayFramesPerSecond));
    }
    if (media.video) {
        lines << QObject::tr("Video: %1×%2, %3").arg(media.video->width).arg(media.video->height).arg(media.video->codec);
    }
    if (media.audio) {
        lines << QObject::tr("Audio: %1 Hz, %2 ch, %3").arg(media.audio->sampleRate).arg(media.audio->channels).arg(media.audio->codec);
    }
    lines << QObject::tr("Drag to the timeline, double-click to preview, right-click for more");
    return lines.join(QLatin1Char('\n'));
}

} // namespace

MediaTileList::MediaTileList(ThumbnailCache& thumbnails, QWidget* parent) : QListWidget(parent), m_thumbnails(thumbnails) {
    setObjectName(QStringLiteral("clipBin"));
    setViewMode(QListView::IconMode);
    setIconSize(kTileSize);
    setGridSize(kGridSize);
    setResizeMode(QListView::Adjust);
    setMovement(QListView::Static);
    setWordWrap(true);
    setTextElideMode(Qt::ElideMiddle);
    setUniformItemSizes(true);
    setSpacing(2);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDragDropMode(QAbstractItemView::DragDrop);
    setDefaultDropAction(Qt::CopyAction);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(&m_thumbnails, &ThumbnailCache::ready, this, &MediaTileList::updateIcon);
    connect(this, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem* item) { emit tileActivated(item->data(kPathRole).toString()); });
}

void MediaTileList::addMedia(const MediaInfo& media) {
    if (m_media.contains(media.path)) {
        return;
    }
    m_media.insert(media.path, media);
    auto* item = new QListWidgetItem(QFileInfo(media.path).fileName());
    item->setData(kPathRole, media.path);
    item->setToolTip(describe(media));
    item->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
    item->setFlags(item->flags() | Qt::ItemIsDragEnabled);
    addItem(item);
    updateIcon(media.path);
    if (media.video) {
        m_thumbnails.request(media.path, media.durationUs);
    }
    fitHeight();
}

void MediaTileList::removePath(const QString& path) {
    delete itemFor(path);
    m_media.remove(path);
    fitHeight();
    viewport()->update();
}

QStringList MediaTileList::paths() const {
    QStringList result;
    for (int row = 0; row < count(); ++row) {
        result.append(item(row)->data(kPathRole).toString());
    }
    return result;
}

QStringList MediaTileList::selectedPaths() const {
    QStringList result;
    for (const QListWidgetItem* selected : selectedItems()) {
        result.append(selected->data(kPathRole).toString());
    }
    return result;
}

QListWidgetItem* MediaTileList::itemFor(const QString& path) const {
    for (int row = 0; row < count(); ++row) {
        if (item(row)->data(kPathRole).toString() == path) {
            return item(row);
        }
    }
    return nullptr;
}

const MediaInfo* MediaTileList::mediaFor(const QString& path) const {
    const auto found = m_media.constFind(path);
    return found == m_media.constEnd() ? nullptr : &found.value();
}

void MediaTileList::setFitsContent(bool fits) {
    m_fitsContent = fits;
    setVerticalScrollBarPolicy(fits ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
    fitHeight();
}

void MediaTileList::setEmptyHint(const QString& hint) {
    m_emptyHint = hint;
    viewport()->update();
}

void MediaTileList::setAcceptsMoves(bool accepts) { m_acceptsMoves = accepts; }

QSize MediaTileList::sizeHint() const {
    if (!m_fitsContent) {
        return QListWidget::sizeHint();
    }
    return {QListWidget::sizeHint().width(), height()};
}

void MediaTileList::fitHeight() {
    if (!m_fitsContent) {
        return;
    }
    const int columns = std::max(1, (viewport()->width() > 0 ? viewport()->width() : width()) / kGridSize.width());
    const int rows = std::max(1, static_cast<int>(std::ceil(static_cast<double>(count()) / columns)));
    setFixedHeight(rows * kGridSize.height() + 2 * frameWidth() + 8);
}

void MediaTileList::resizeEvent(QResizeEvent* event) {
    QListWidget::resizeEvent(event);
    fitHeight();
}

QStringList MediaTileList::mimeTypes() const { return {QString::fromLatin1(TimelineView::kMediaMimeType)}; }

QMimeData* MediaTileList::mimeData(const QList<QListWidgetItem*>& items) const {
    if (items.isEmpty()) {
        return nullptr;
    }
    // The timeline reads the first tile's path and duration (to draw where the clip will land); moves between
    // tile lists take every selected path.
    const QString path = items.first()->data(kPathRole).toString();
    const MediaInfo* media = mediaFor(path);
    QByteArray payload;
    QDataStream stream(&payload, QIODevice::WriteOnly);
    stream << path << static_cast<qint64>(media != nullptr ? media->durationUs : 0);
    QStringList all;
    for (const QListWidgetItem* item : items) {
        all.append(item->data(kPathRole).toString());
    }
    stream << all;
    auto* mime = new QMimeData;
    mime->setData(QString::fromLatin1(TimelineView::kMediaMimeType), payload);
    return mime;
}

QStringList MediaTileList::draggedPaths(const QMimeData* mime) {
    if (!mime->hasFormat(QString::fromLatin1(TimelineView::kMediaMimeType))) {
        return {};
    }
    QByteArray payload = mime->data(QString::fromLatin1(TimelineView::kMediaMimeType));
    QDataStream stream(&payload, QIODevice::ReadOnly);
    QString first;
    qint64 duration = 0;
    QStringList all;
    stream >> first >> duration >> all;
    return all.isEmpty() && !first.isEmpty() ? QStringList{first} : all;
}

bool MediaTileList::acceptsDrop(const QDropEvent* event) const {
    if (!localFiles(event->mimeData()).isEmpty()) {
        return true;
    }
    return m_acceptsMoves && event->mimeData()->hasFormat(QString::fromLatin1(TimelineView::kMediaMimeType)) &&
           event->source() != this && qobject_cast<MediaTileList*>(event->source()) != nullptr;
}

void MediaTileList::startDrag(Qt::DropActions supportedActions) {
    const QList<QListWidgetItem*> items = selectedItems();
    if (items.isEmpty()) {
        return;
    }
    auto* drag = new QDrag(this);
    drag->setMimeData(mimeData(items));
    constexpr int kWidth = 64;
    const QPixmap thumbnail = items.first()->icon().pixmap(iconSize()).scaledToWidth(kWidth, Qt::SmoothTransformation);
    QPixmap faded(thumbnail.size());
    faded.fill(Qt::transparent);
    QPainter painter(&faded);
    painter.setOpacity(0.6);
    painter.drawPixmap(0, 0, thumbnail);
    painter.end();
    drag->setPixmap(faded);
    // The pointer sits past the thumbnail's lower-right corner: the drop point stays in view.
    drag->setHotSpot(QPoint(faded.width() + 12, faded.height() + 12));
    drag->exec(supportedActions, Qt::CopyAction);
}

void MediaTileList::dragEnterEvent(QDragEnterEvent* event) {
    if (acceptsDrop(event)) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void MediaTileList::dragMoveEvent(QDragMoveEvent* event) {
    if (acceptsDrop(event)) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void MediaTileList::dropEvent(QDropEvent* event) {
    const QStringList files = localFiles(event->mimeData());
    if (!files.isEmpty()) {
        event->acceptProposedAction();
        emit filesDropped(files);
        return;
    }
    if (acceptsDrop(event)) {
        event->acceptProposedAction();
        emit tilesMovedHere(draggedPaths(event->mimeData()));
    }
}

void MediaTileList::paintEvent(QPaintEvent* event) {
    QListWidget::paintEvent(event);
    if (count() > 0 || m_emptyHint.isEmpty()) {
        return;
    }
    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF area = QRectF(viewport()->rect()).adjusted(16, 16, -16, -16);
    painter.setPen(QPen(Colors::border, 1.5, Qt::DashLine));
    painter.drawRoundedRect(area, 10, 10);
    if (area.height() > 140) {
        Icons::paint(painter, IconKind::Import, QRectF(area.center().x() - 24, area.center().y() - 56, 48, 48), Colors::textDim);
    }
    painter.setPen(Colors::textMuted);
    painter.drawText(area.adjusted(0, area.height() > 140 ? 40 : 0, 0, 0), Qt::AlignCenter, m_emptyHint);
}

void MediaTileList::updateIcon(const QString& path) {
    QListWidgetItem* item = itemFor(path);
    const MediaInfo* media = mediaFor(path);
    if (item != nullptr && media != nullptr) {
        item->setIcon(QIcon(tile(m_thumbnails.poster(path), *media)));
    }
}

} // namespace clipforge
