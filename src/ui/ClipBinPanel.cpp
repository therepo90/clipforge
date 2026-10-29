#include "ui/ClipBinPanel.h"

#include "core/Timecode.h"
#include "media/ThumbnailCache.h"
#include "ui/Icons.h"
#include "ui/Theme.h"
#include "ui/TimelineView.h"

#include <QDataStream>
#include <QDir>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace clipforge {

namespace {

constexpr int kPathRole = Qt::UserRole;
constexpr QSize kTileSize(160, 90);
constexpr QSize kGridSize(184, 136);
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
        Icons::paint(painter, media.video ? IconKind::Film : IconKind::Speaker, QRectF(box.center().x() - 18, box.center().y() - 18, 36, 36),
                     Colors::textDim);
    }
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
    return pixmap;
}

QString describe(const MediaInfo& media) {
    QStringList lines{QDir::toNativeSeparators(media.path),
                      QObject::tr("Duration: %1").arg(Timecode::format(media.durationUs, kDisplayFramesPerSecond))};
    if (media.video) {
        lines << QObject::tr("Video: %1×%2, %3 fps, %4")
                     .arg(media.video->width)
                     .arg(media.video->height)
                     .arg(media.video->framesPerSecond, 0, 'f', 2)
                     .arg(media.video->codec);
    }
    if (media.audio) {
        lines << QObject::tr("Audio: %1 Hz, %2 ch, %3").arg(media.audio->sampleRate).arg(media.audio->channels).arg(media.audio->codec);
    }
    lines << QObject::tr("Drag to the timeline, double-click to preview");
    return lines.join(QLatin1Char('\n'));
}

// Drags carry the file's path and duration (so the timeline can show where the clip will land); drops of
// files from the file manager are imported.
class ClipBinList final : public QListWidget {
public:
    ClipBinList(ClipBinPanel& panel, QWidget* parent) : QListWidget(parent), m_panel(panel) {}

    std::function<qint64(const QString&)> durationOf;

protected:
    QStringList mimeTypes() const override { return {QString::fromLatin1(TimelineView::kMediaMimeType)}; }

    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override {
        if (items.isEmpty()) {
            return nullptr;
        }
        const QString path = items.first()->data(kPathRole).toString();
        QByteArray payload;
        QDataStream stream(&payload, QIODevice::WriteOnly);
        stream << path << durationOf(path);
        auto* mime = new QMimeData;
        mime->setData(QString::fromLatin1(TimelineView::kMediaMimeType), payload);
        return mime;
    }

    void dragEnterEvent(QDragEnterEvent* event) override {
        if (!localFiles(event->mimeData()).isEmpty()) {
            event->acceptProposedAction();
        } else {
            event->ignore();
        }
    }

    void dragMoveEvent(QDragMoveEvent* event) override {
        if (!localFiles(event->mimeData()).isEmpty()) {
            event->acceptProposedAction();
        } else {
            event->ignore();
        }
    }

    void dropEvent(QDropEvent* event) override {
        const QStringList files = localFiles(event->mimeData());
        if (!files.isEmpty()) {
            event->acceptProposedAction();
            emit m_panel.filesDropped(files);
        }
    }

    void paintEvent(QPaintEvent* event) override {
        QListWidget::paintEvent(event);
        if (count() > 0) {
            return;
        }
        QPainter painter(viewport());
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF area = QRectF(viewport()->rect()).adjusted(16, 16, -16, -16);
        painter.setPen(QPen(Colors::border, 1.5, Qt::DashLine));
        painter.drawRoundedRect(area, 10, 10);
        Icons::paint(painter, IconKind::Import, QRectF(area.center().x() - 24, area.center().y() - 56, 48, 48), Colors::textDim);
        painter.setPen(Colors::textMuted);
        painter.drawText(area.adjusted(0, 40, 0, 0), Qt::AlignCenter,
                         QObject::tr("Drag media files here\nor use File › Import media… (Ctrl+I)"));
    }

private:
    ClipBinPanel& m_panel;
};

} // namespace

ClipBinPanel::ClipBinPanel(ThumbnailCache& thumbnails, QWidget* parent) : QWidget(parent), m_thumbnails(thumbnails) {
    auto* list = new ClipBinList(*this, this);
    list->durationOf = [this](const QString& path) {
        const MediaInfo* media = mediaFor(path);
        return media != nullptr ? static_cast<qint64>(media->durationUs) : qint64{0};
    };
    m_list = list;
    m_list->setObjectName(QStringLiteral("clipBin"));
    m_list->setViewMode(QListView::IconMode);
    m_list->setIconSize(kTileSize);
    m_list->setGridSize(kGridSize);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setMovement(QListView::Static);
    m_list->setWordWrap(true);
    m_list->setTextElideMode(Qt::ElideMiddle);
    m_list->setUniformItemSizes(true);
    m_list->setSpacing(4);
    m_list->setDragEnabled(true);
    m_list->setAcceptDrops(true);
    m_list->setDragDropMode(QAbstractItemView::DragDrop);
    m_list->setDefaultDropAction(Qt::CopyAction);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_list);

    connect(m_list, &QListWidget::customContextMenuRequested, this, &ClipBinPanel::showContextMenu);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (const MediaInfo* media = mediaFor(item->data(kPathRole).toString())) {
            emit previewRequested(*media);
        }
    });
    connect(&m_thumbnails, &ThumbnailCache::ready, this, &ClipBinPanel::updateIcon);
}

void ClipBinPanel::addMedia(const MediaInfo& media) {
    if (mediaFor(media.path) != nullptr) {
        return;
    }
    m_media.append(media);
    auto* item = new QListWidgetItem(QFileInfo(media.path).fileName());
    item->setData(kPathRole, media.path);
    item->setToolTip(describe(media));
    item->setTextAlignment(Qt::AlignHCenter | Qt::AlignTop);
    item->setFlags(item->flags() | Qt::ItemIsDragEnabled);
    m_list->addItem(item);
    updateIcon(media.path);
    if (media.video) {
        m_thumbnails.request(media.path, media.durationUs);
    }
    emit contentsChanged();
}

void ClipBinPanel::removeMedia(const QStringList& paths) {
    if (paths.isEmpty()) {
        return;
    }
    for (const QString& path : paths) {
        delete itemFor(path);
        m_media.erase(std::remove_if(m_media.begin(), m_media.end(), [&](const MediaInfo& m) { return m.path == path; }),
                      m_media.end());
    }
    m_list->viewport()->update();
    emit contentsChanged();
}

void ClipBinPanel::clear() {
    m_list->clear();
    m_media.clear();
    emit contentsChanged();
}

const MediaInfo* ClipBinPanel::mediaFor(const QString& path) const {
    const auto found = std::find_if(m_media.begin(), m_media.end(), [&](const MediaInfo& m) { return m.path == path; });
    return found == m_media.end() ? nullptr : &*found;
}

QStringList ClipBinPanel::paths() const {
    QStringList result;
    for (const MediaInfo& media : m_media) {
        result.append(media.path);
    }
    return result;
}

bool ClipBinPanel::hasListFocus() const { return m_list->hasFocus(); }

void ClipBinPanel::removeSelected() {
    QStringList paths;
    for (const QListWidgetItem* item : m_list->selectedItems()) {
        paths.append(item->data(kPathRole).toString());
    }
    removeMedia(paths);
}

void ClipBinPanel::activate(const QString& path) {
    if (QListWidgetItem* item = itemFor(path)) {
        m_list->setCurrentItem(item);
        emit m_list->itemDoubleClicked(item);
    }
}

void ClipBinPanel::showContextMenu(const QPoint& position) {
    QListWidgetItem* item = m_list->itemAt(position);
    QMenu menu(this);
    if (item != nullptr) {
        if (!item->isSelected()) {
            m_list->setCurrentItem(item);
        }
        const MediaInfo media = *mediaFor(item->data(kPathRole).toString());
        menu.addAction(Icons::icon(IconKind::Film), tr("Add to timeline at playhead"), this,
                       [this, media] { emit addToTimelineRequested(media); });
        menu.addAction(Icons::icon(IconKind::Play, Colors::text), tr("Preview"), this, [this, media] { emit previewRequested(media); });
        menu.addSeparator();
        QAction* remove = menu.addAction(tr("Remove from Clip Bin"), this, &ClipBinPanel::removeSelected);
        remove->setShortcut(QKeySequence(Qt::Key_Delete));
        menu.addSeparator();
    }
    menu.addAction(Icons::icon(IconKind::Import), tr("Import media..."), this, [this] { emit importRequested(); })
        ->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_I));
    QAction* unused = menu.addAction(tr("Remove unused clips"), this, [this] { emit removeUnusedRequested(); });
    unused->setEnabled(!m_media.isEmpty());
    menu.exec(m_list->viewport()->mapToGlobal(position));
}

void ClipBinPanel::updateIcon(const QString& path) {
    QListWidgetItem* item = itemFor(path);
    const MediaInfo* media = mediaFor(path);
    if (item != nullptr && media != nullptr) {
        item->setIcon(QIcon(tile(m_thumbnails.poster(path), *media)));
    }
}

QListWidgetItem* ClipBinPanel::itemFor(const QString& path) const {
    for (int row = 0; row < m_list->count(); ++row) {
        if (m_list->item(row)->data(kPathRole).toString() == path) {
            return m_list->item(row);
        }
    }
    return nullptr;
}

} // namespace clipforge
