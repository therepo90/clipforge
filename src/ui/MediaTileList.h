#pragma once

#include "media/MediaModels.h"

#include <QHash>
#include <QListWidget>

namespace clipforge {

class ThumbnailCache;

// A grid of media tiles (poster frame or speaker, duration badge, name). Tiles drag to the timeline (and to other
// tile lists); files from the file manager can be dropped on it. Used by the Clip Bin's groups and the Library.
class MediaTileList final : public QListWidget {
    Q_OBJECT

public:
    MediaTileList(ThumbnailCache& thumbnails, QWidget* parent = nullptr);

    void addMedia(const MediaInfo& media);
    void removePath(const QString& path);
    QStringList paths() const;
    QStringList selectedPaths() const;
    QListWidgetItem* itemFor(const QString& path) const;
    const MediaInfo* mediaFor(const QString& path) const;
    // Without its own scroll bar the list is as tall as its tiles (sections in a scrolling page).
    void setFitsContent(bool fits);
    void setEmptyHint(const QString& hint);
    // Whether tiles dropped from another tile list are accepted (moved here).
    void setAcceptsMoves(bool accepts);

    QSize sizeHint() const override;

    // The files a tile drag carries (every selected tile); empty when the drag is not of tiles.
    static QStringList draggedPaths(const QMimeData* mime);

signals:
    void filesDropped(const QStringList& paths);
    void tilesMovedHere(const QStringList& paths);
    void tileActivated(const QString& path);

protected:
    QStringList mimeTypes() const override;
    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override;
    // A small, see-through thumbnail above and left of the pointer, so it never hides where the clip lands.
    void startDrag(Qt::DropActions supportedActions) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    bool acceptsDrop(const QDropEvent* event) const;
    void updateIcon(const QString& path);
    void fitHeight();

    ThumbnailCache& m_thumbnails;
    QHash<QString, MediaInfo> m_media;
    bool m_fitsContent = false;
    bool m_acceptsMoves = false;
    QString m_emptyHint;
};

} // namespace clipforge
