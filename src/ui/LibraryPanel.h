#pragma once

#include "media/MediaModels.h"

#include <QMap>
#include <QWidget>

class QToolButton;

namespace clipforge {

class MediaProbe;
class MediaTileList;
class ThumbnailCache;

// The Library tab: ready-made media that ships with SillyClipforge, in sections by type (Images: backgrounds and title
// cards, Video: intros and loops, Audio: music and sound effects; each folds). Tiles drag to the timeline like Clip
// Bin tiles; the context menu adds them to the Clip Bin or the timeline, or previews them.
class LibraryPanel final : public QWidget {
    Q_OBJECT

public:
    LibraryPanel(ThumbnailCache& thumbnails, const QString& folder, QWidget* parent = nullptr);

    // Probes the folder's files (once, when the tab is first shown).
    void load(MediaProbe& probe);
    QStringList paths() const;
    // The files of one section.
    QStringList paths(MediaType type) const;
    // Where the samples are installed: library/ next to the executable.
    static QString defaultFolder();

signals:
    void addToClipBinRequested(const clipforge::MediaInfo& media);
    void addToTimelineRequested(const clipforge::MediaInfo& media);
    void previewRequested(const clipforge::MediaInfo& media);

private:
    void showContextMenu(MediaTileList* list, const QPoint& position);
    // Hides empty sections and shows each header's count.
    void updateHeaders();

    QString m_folder;
    QMap<MediaType, MediaTileList*> m_lists;
    QMap<MediaType, QToolButton*> m_headers;
    QMap<MediaType, QString> m_titles;
    QWidget* m_emptyHint = nullptr;
    bool m_loaded = false;
};

} // namespace clipforge
