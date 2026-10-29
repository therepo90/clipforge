#pragma once

#include "media/MediaModels.h"

#include <QVector>
#include <QWidget>

class QListWidget;

namespace clipforge {

// Imported media. Clips go to the timeline by dragging them there or with the context menu's
// "Add to timeline at playhead", as in the reference editor.
class ClipBinPanel final : public QWidget {
    Q_OBJECT

public:
    explicit ClipBinPanel(QWidget* parent = nullptr);

    void addMedia(const MediaInfo& media);
    // Media by the index carried in a drag from this panel.
    const MediaInfo* media(int index) const;

signals:
    void addToTimelineRequested(const clipforge::MediaInfo& media);

private:
    QListWidget* m_list = nullptr;
    QVector<MediaInfo> m_media;
};

} // namespace clipforge
