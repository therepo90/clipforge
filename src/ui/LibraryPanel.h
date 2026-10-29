#pragma once

#include "media/MediaModels.h"

#include <QWidget>

namespace clipforge {

class MediaProbe;
class MediaTileList;
class ThumbnailCache;

// The Library tab: ready-made media that ships with Clipforge (backgrounds, a title card, intros, music and
// sound effects). Tiles drag to the timeline like Clip Bin tiles; the context menu adds them to the Clip Bin or
// the timeline, or previews them.
class LibraryPanel final : public QWidget {
    Q_OBJECT

public:
    LibraryPanel(ThumbnailCache& thumbnails, const QString& folder, QWidget* parent = nullptr);

    // Probes the folder's files (once, when the tab is first shown).
    void load(MediaProbe& probe);
    QStringList paths() const;
    // Where the samples are installed: library/ next to the executable.
    static QString defaultFolder();

signals:
    void addToClipBinRequested(const clipforge::MediaInfo& media);
    void addToTimelineRequested(const clipforge::MediaInfo& media);
    void previewRequested(const clipforge::MediaInfo& media);

private:
    void showContextMenu(const QPoint& position);

    QString m_folder;
    MediaTileList* m_list = nullptr;
    bool m_loaded = false;
};

} // namespace clipforge
