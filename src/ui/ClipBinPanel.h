#pragma once

#include "media/MediaModels.h"

#include <QVector>
#include <QWidget>

class QListWidget;
class QListWidgetItem;

namespace clipforge {

class ThumbnailCache;

// Imported media as thumbnails. Files come in from File › Import media, the context menu, or by dropping
// them from the file manager; clips go to the timeline by dragging or with "Add to timeline at playhead";
// double-click previews a clip.
class ClipBinPanel final : public QWidget {
    Q_OBJECT

public:
    explicit ClipBinPanel(ThumbnailCache& thumbnails, QWidget* parent = nullptr);

    // Ignores a file that is already in the bin.
    void addMedia(const MediaInfo& media);
    void removeMedia(const QStringList& paths);
    void clear();
    const MediaInfo* mediaFor(const QString& path) const;
    QStringList paths() const;
    // The bin's list has the keyboard focus (Delete then removes from the bin, not from the timeline).
    bool hasListFocus() const;
    void removeSelected();
    // Selects and previews the item, as a double-click does.
    void activate(const QString& path);

signals:
    void addToTimelineRequested(const clipforge::MediaInfo& media);
    void previewRequested(const clipforge::MediaInfo& media);
    void importRequested();
    void filesDropped(const QStringList& paths);
    void removeUnusedRequested();
    // The set of files changed (for the project's unsaved state).
    void contentsChanged();

private:
    void showContextMenu(const QPoint& position);
    void updateIcon(const QString& path);
    QListWidgetItem* itemFor(const QString& path) const;

    ThumbnailCache& m_thumbnails;
    QListWidget* m_list = nullptr;
    QVector<MediaInfo> m_media;
};

} // namespace clipforge
