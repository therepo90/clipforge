#pragma once

#include "core/ProjectModels.h"
#include "media/MediaModels.h"

#include <QVector>
#include <QWidget>

class QLabel;
class QVBoxLayout;

namespace clipforge {

class MediaTileList;
class ThumbnailCache;

// Imported media as thumbnail tiles, in groups the user makes (any files, not by type): New group, Move to group,
// Rename, Delete from the context menus, or drag tiles from one group to another. Files come in from File › Import
// media, the context menu, or by dropping them from the file manager; clips go to the timeline by dragging or with
// "Add to timeline at playhead"; double-click previews a clip.
class ClipBinPanel final : public QWidget {
    Q_OBJECT

public:
    explicit ClipBinPanel(ThumbnailCache& thumbnails, QWidget* parent = nullptr);

    // Ignores a file that is already in the bin. A new file is ungrouped.
    void addMedia(const MediaInfo& media);
    void removeMedia(const QStringList& paths);
    void clear();
    const MediaInfo* mediaFor(const QString& path) const;
    QStringList paths() const;
    // The bin's lists have the keyboard focus (Delete then removes from the bin, not from the timeline).
    bool hasListFocus() const;
    void removeSelected();
    QStringList selectedPaths() const;
    // Selects and previews the file, as a double-click does.
    void activate(const QString& path);

    // Groups. A file is in at most one group; moving it to "" ungroups it.
    QVector<ClipBinGroup> groups() const { return m_groups; }
    void setGroups(const QVector<ClipBinGroup>& groups);
    // Returns false when the name is empty or taken.
    bool createGroup(const QString& name, const QStringList& paths = {});
    void moveToGroup(const QStringList& paths, const QString& group);
    bool renameGroup(const QString& from, const QString& to);
    // The group's files become ungrouped.
    void deleteGroup(const QString& name);
    // The group a file is in, empty when ungrouped.
    QString groupOf(const QString& path) const;

signals:
    void addToTimelineRequested(const clipforge::MediaInfo& media);
    void previewRequested(const clipforge::MediaInfo& media);
    void importRequested();
    void filesDropped(const QStringList& paths);
    void removeUnusedRequested();
    // The files or groups changed (for the project's unsaved state).
    void contentsChanged();

private:
    void rebuild();
    void addSection(const QString& group, const QString& title, const QStringList& paths, bool collapsed);
    void showContextMenu(MediaTileList* list, const QPoint& position);
    void showGroupMenu(const QString& group, const QPoint& globalPosition);
    void newGroupFromSelection();
    // Tiles dropped on a group (empty = Ungrouped); files not in the bin yet are imported first.
    void dropInto(const QStringList& paths, const QString& group);
    // "Group N" that no group has yet.
    QString nextGroupName() const;
    QList<MediaTileList*> lists() const;

    ThumbnailCache& m_thumbnails;
    QWidget* m_page = nullptr;
    QVBoxLayout* m_sections = nullptr;
    QVector<MediaInfo> m_media;
    QVector<ClipBinGroup> m_groups;
};

} // namespace clipforge
