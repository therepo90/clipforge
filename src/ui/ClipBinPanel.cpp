#include "ui/ClipBinPanel.h"

#include "ui/Icons.h"
#include "ui/MediaTileList.h"
#include "ui/Theme.h"

#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QDragEnterEvent>
#include <QScrollArea>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace clipforge {

namespace {

// The object name sections carry their group in, so the context menu knows which group a click was in.
constexpr const char* kGroupProperty = "clipBinGroup";
// Set while tiles are dragged over a drop target, for the style sheet's highlight.
constexpr const char* kDropHoverProperty = "dropHover";

// A button tiles can be dropped on: a group's header (also when the group is folded) and the "New group" zone.
class TileDropButton final : public QToolButton {
public:
    TileDropButton(std::function<void(const QStringList&)> onDrop, QWidget* parent)
        : QToolButton(parent), m_onDrop(std::move(onDrop)) {
        setAcceptDrops(true);
    }

protected:
    void dragEnterEvent(QDragEnterEvent* event) override {
        if (MediaTileList::draggedPaths(event->mimeData()).isEmpty()) {
            event->ignore();
            return;
        }
        event->acceptProposedAction();
        setHover(true);
    }
    void dragMoveEvent(QDragMoveEvent* event) override {
        if (!MediaTileList::draggedPaths(event->mimeData()).isEmpty()) {
            event->acceptProposedAction();
        }
    }
    void dragLeaveEvent(QDragLeaveEvent*) override { setHover(false); }
    void dropEvent(QDropEvent* event) override {
        setHover(false);
        const QStringList paths = MediaTileList::draggedPaths(event->mimeData());
        if (paths.isEmpty()) {
            return;
        }
        event->acceptProposedAction();
        // Deferred: the drop arrives while the drag still runs inside a list about to be rebuilt.
        QMetaObject::invokeMethod(parentWidget(), [onDrop = m_onDrop, paths] { onDrop(paths); }, Qt::QueuedConnection);
    }

private:
    void setHover(bool hover) {
        setProperty(kDropHoverProperty, hover);
        style()->unpolish(this);
        style()->polish(this);
    }

    std::function<void(const QStringList&)> m_onDrop;
};

} // namespace

ClipBinPanel::ClipBinPanel(ThumbnailCache& thumbnails, QWidget* parent) : QWidget(parent), m_thumbnails(thumbnails) {
    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("clipBinScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_page = new QWidget;
    m_page->setObjectName(QStringLiteral("clipBinPage"));
    m_sections = new QVBoxLayout(m_page);
    m_sections->setContentsMargins(6, 6, 6, 6);
    m_sections->setSpacing(4);
    scroll->setWidget(m_page);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(scroll);
    rebuild();
}

QList<MediaTileList*> ClipBinPanel::lists() const { return m_page->findChildren<MediaTileList*>(); }

void ClipBinPanel::rebuild() {
    const QStringList selected = selectedPaths();
    while (QLayoutItem* item = m_sections->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            // Detached at once (so lookups find only the new sections), deleted once events in flight are done.
            widget->hide();
            widget->setParent(nullptr);
            widget->deleteLater();
        }
        delete item;
    }

    QStringList ungrouped;
    for (const MediaInfo& media : m_media) {
        if (groupOf(media.path).isEmpty()) {
            ungrouped.append(media.path);
        }
    }
    for (const ClipBinGroup& group : m_groups) {
        addSection(group.name, group.name, group.paths, group.collapsed);
    }
    // Without groups the bin is one plain grid; with groups, the ungrouped files get their own section (shown even
    // when empty, so tiles can be dragged back out of a group).
    if (m_groups.isEmpty()) {
        addSection(QString(), QString(), ungrouped, false);
    } else {
        addSection(QString(), tr("Ungrouped"), ungrouped, false);
    }
    if (!m_media.isEmpty()) {
        auto* zone = new TileDropButton([this](const QStringList& paths) { createGroup(nextGroupName(), paths); }, m_page);
        zone->setObjectName(QStringLiteral("newGroupZone"));
        zone->setText(tr("+  New group: drop clips here"));
        zone->setToolTip(tr("Drag clips here to put them in a new group, or click to make a group of the selected clips"));
        zone->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        zone->setFocusPolicy(Qt::NoFocus);
        connect(zone, &QToolButton::clicked, this, &ClipBinPanel::newGroupFromSelection);
        m_sections->addWidget(zone);
    }
    m_sections->addStretch();

    for (MediaTileList* list : lists()) {
        for (const QString& path : selected) {
            if (QListWidgetItem* item = list->itemFor(path)) {
                item->setSelected(true);
            }
        }
    }
}

void ClipBinPanel::addSection(const QString& group, const QString& title, const QStringList& paths, bool collapsed) {
    auto* list = new MediaTileList(m_thumbnails, m_page);
    list->setProperty(kGroupProperty, group);
    list->setAcceptsMoves(true);
    const bool plain = title.isEmpty();
    list->setFitsContent(!plain);
    list->setEmptyHint(plain ? tr("Drag media files here\nor use File › Import media… (Ctrl+I)") : tr("Drag clips here"));
    if (plain) {
        list->setMinimumHeight(260);
    }
    for (const QString& path : paths) {
        if (const MediaInfo* media = mediaFor(path)) {
            list->addMedia(*media);
        }
    }

    if (!plain) {
        auto* header = new TileDropButton([this, group](const QStringList& dropped) { dropInto(dropped, group); }, m_page);
        header->setObjectName(QStringLiteral("groupHeader"));
        header->setProperty(kGroupProperty, group);
        header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        header->setIcon(Icons::icon(IconKind::Folder));
        header->setCheckable(true);
        header->setChecked(!collapsed);
        header->setText(QStringLiteral("%1 %2   %3").arg(collapsed ? QStringLiteral("▸") : QStringLiteral("▾"), title).arg(paths.size()));
        header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        header->setToolTip(group.isEmpty() ? tr("Files that are in no group: drop clips here to take them out of their group")
                                           : tr("Click to fold; right-click to rename or delete; drop clips here to move them in"));
        header->setContextMenuPolicy(Qt::CustomContextMenu);
        header->setFocusPolicy(Qt::NoFocus);
        m_sections->addWidget(header);
        list->setVisible(!collapsed);
        connect(header, &QToolButton::toggled, this, [this, group](bool open) {
            for (ClipBinGroup& g : m_groups) {
                if (g.name == group) {
                    g.collapsed = !open;
                }
            }
            emit contentsChanged();
            rebuild();
        });
        if (!group.isEmpty()) {
            connect(header, &QToolButton::customContextMenuRequested, this,
                    [this, group, header](const QPoint& position) { showGroupMenu(group, header->mapToGlobal(position)); });
        }
    }
    m_sections->addWidget(list, plain ? 1 : 0);

    connect(list, &MediaTileList::customContextMenuRequested, this,
            [this, list](const QPoint& position) { showContextMenu(list, position); });
    connect(list, &MediaTileList::tileActivated, this, [this](const QString& path) {
        if (const MediaInfo* media = mediaFor(path)) {
            emit previewRequested(*media);
        }
    });
    connect(list, &MediaTileList::filesDropped, this, &ClipBinPanel::filesDropped);
    connect(list, &MediaTileList::tilesMovedHere, this, [this, group](const QStringList& moved) {
        // Deferred: the drag that delivered this still runs inside the list about to be rebuilt.
        QMetaObject::invokeMethod(this, [this, moved, group] { dropInto(moved, group); }, Qt::QueuedConnection);
    });
    // One selection across all groups.
    connect(list, &QListWidget::itemSelectionChanged, this, [this, list] {
        if (list->selectedItems().isEmpty()) {
            return;
        }
        for (MediaTileList* other : lists()) {
            if (other != list) {
                other->clearSelection();
            }
        }
    });
}

void ClipBinPanel::addMedia(const MediaInfo& media) {
    if (mediaFor(media.path) != nullptr) {
        return;
    }
    m_media.append(media);
    rebuild();
    emit contentsChanged();
}

void ClipBinPanel::removeMedia(const QStringList& paths) {
    if (paths.isEmpty()) {
        return;
    }
    for (const QString& path : paths) {
        m_media.erase(std::remove_if(m_media.begin(), m_media.end(), [&](const MediaInfo& m) { return m.path == path; }), m_media.end());
        for (ClipBinGroup& group : m_groups) {
            group.paths.removeAll(path);
        }
    }
    rebuild();
    emit contentsChanged();
}

void ClipBinPanel::clear() {
    m_media.clear();
    m_groups.clear();
    rebuild();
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

bool ClipBinPanel::hasListFocus() const {
    const QList<MediaTileList*> all = lists();
    return std::any_of(all.begin(), all.end(), [](MediaTileList* list) { return list->hasFocus(); });
}

QStringList ClipBinPanel::selectedPaths() const {
    QStringList result;
    for (MediaTileList* list : lists()) {
        result.append(list->selectedPaths());
    }
    return result;
}

void ClipBinPanel::removeSelected() { removeMedia(selectedPaths()); }

void ClipBinPanel::activate(const QString& path) {
    for (MediaTileList* list : lists()) {
        if (QListWidgetItem* item = list->itemFor(path)) {
            list->setCurrentItem(item);
            emit list->itemDoubleClicked(item);
            return;
        }
    }
}

void ClipBinPanel::setGroups(const QVector<ClipBinGroup>& groups) {
    m_groups.clear();
    for (ClipBinGroup group : groups) {
        group.paths.erase(std::remove_if(group.paths.begin(), group.paths.end(), [this](const QString& p) { return mediaFor(p) == nullptr; }),
                          group.paths.end());
        m_groups.append(group);
    }
    rebuild();
}

QString ClipBinPanel::groupOf(const QString& path) const {
    for (const ClipBinGroup& group : m_groups) {
        if (group.paths.contains(path)) {
            return group.name;
        }
    }
    return {};
}

bool ClipBinPanel::createGroup(const QString& name, const QStringList& paths) {
    const QString trimmed = name.trimmed();
    const bool taken = std::any_of(m_groups.begin(), m_groups.end(), [&](const ClipBinGroup& g) { return g.name == trimmed; });
    if (trimmed.isEmpty() || taken) {
        return false;
    }
    m_groups.append(ClipBinGroup{trimmed, {}, false});
    moveToGroup(paths, trimmed);
    rebuild();
    emit contentsChanged();
    return true;
}

void ClipBinPanel::moveToGroup(const QStringList& paths, const QString& group) {
    for (const QString& path : paths) {
        if (mediaFor(path) == nullptr) {
            continue;
        }
        for (ClipBinGroup& g : m_groups) {
            g.paths.removeAll(path);
        }
        for (ClipBinGroup& g : m_groups) {
            if (g.name == group) {
                g.paths.append(path);
            }
        }
    }
    rebuild();
    emit contentsChanged();
}

bool ClipBinPanel::renameGroup(const QString& from, const QString& to) {
    const QString trimmed = to.trimmed();
    const bool taken = std::any_of(m_groups.begin(), m_groups.end(), [&](const ClipBinGroup& g) { return g.name == trimmed; });
    if (trimmed.isEmpty() || taken) {
        return false;
    }
    for (ClipBinGroup& group : m_groups) {
        if (group.name == from) {
            group.name = trimmed;
        }
    }
    rebuild();
    emit contentsChanged();
    return true;
}

void ClipBinPanel::deleteGroup(const QString& name) {
    m_groups.erase(std::remove_if(m_groups.begin(), m_groups.end(), [&](const ClipBinGroup& g) { return g.name == name; }),
                   m_groups.end());
    rebuild();
    emit contentsChanged();
}

void ClipBinPanel::dropInto(const QStringList& paths, const QString& group) {
    // Library tiles are not in the bin yet: they come in first (MainWindow imports them), then join the group.
    QStringList missing;
    for (const QString& path : paths) {
        if (mediaFor(path) == nullptr) {
            missing.append(path);
        }
    }
    if (!missing.isEmpty()) {
        emit filesDropped(missing);
    }
    moveToGroup(paths, group);
}

QString ClipBinPanel::nextGroupName() const {
    for (int n = static_cast<int>(m_groups.size()) + 1;; ++n) {
        const QString name = tr("Group %1").arg(n);
        if (std::none_of(m_groups.begin(), m_groups.end(), [&](const ClipBinGroup& g) { return g.name == name; })) {
            return name;
        }
    }
}

void ClipBinPanel::newGroupFromSelection() {
    const QStringList selected = selectedPaths();
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("New group"), tr("Group name:"), QLineEdit::Normal,
                                               tr("Group %1").arg(m_groups.size() + 1), &ok);
    if (ok && !createGroup(name, selected)) {
        QMessageBox::warning(this, tr("New group"), tr("A group needs a name that no other group has."));
    }
}

void ClipBinPanel::showGroupMenu(const QString& group, const QPoint& globalPosition) {
    QMenu menu(this);
    menu.addAction(tr("Rename group..."), this, [this, group] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Rename group"), tr("Group name:"), QLineEdit::Normal, group, &ok);
        if (ok) {
            renameGroup(group, name);
        }
    });
    menu.addAction(tr("Delete group (keep its clips)"), this, [this, group] { deleteGroup(group); });
    menu.exec(globalPosition);
}

void ClipBinPanel::showContextMenu(MediaTileList* list, const QPoint& position) {
    QListWidgetItem* item = list->itemAt(position);
    QMenu menu(this);
    if (item != nullptr) {
        if (!item->isSelected()) {
            list->setCurrentItem(item);
        }
        const MediaInfo media = *mediaFor(item->data(Qt::UserRole).toString());
        menu.addAction(Icons::icon(IconKind::Film), tr("Add to timeline at playhead"), this,
                       [this, media] { emit addToTimelineRequested(media); });
        menu.addAction(Icons::icon(IconKind::Play, Colors::text), tr("Preview"), this, [this, media] { emit previewRequested(media); });
        menu.addSeparator();
        QMenu* moveTo = menu.addMenu(Icons::icon(IconKind::Folder), tr("Move to group"));
        moveTo->addAction(tr("New group..."), this, &ClipBinPanel::newGroupFromSelection);
        if (!m_groups.isEmpty()) {
            moveTo->addSeparator();
        }
        const QStringList selected = selectedPaths();
        for (const ClipBinGroup& group : m_groups) {
            moveTo->addAction(group.name, this, [this, selected, name = group.name] { moveToGroup(selected, name); });
        }
        if (!m_groups.isEmpty()) {
            moveTo->addSeparator();
            moveTo->addAction(tr("Ungrouped"), this, [this, selected] { moveToGroup(selected, QString()); });
        }
        menu.addSeparator();
        menu.addAction(tr("Remove from Clip Bin"), this, &ClipBinPanel::removeSelected)->setShortcut(QKeySequence(Qt::Key_Delete));
        menu.addSeparator();
    }
    menu.addAction(Icons::icon(IconKind::Folder), tr("New group..."), this, &ClipBinPanel::newGroupFromSelection);
    const QString group = list->property(kGroupProperty).toString();
    if (!group.isEmpty()) {
        menu.addAction(tr("Rename group..."), this, [this, group] {
            bool ok = false;
            const QString name = QInputDialog::getText(this, tr("Rename group"), tr("Group name:"), QLineEdit::Normal, group, &ok);
            if (ok) {
                renameGroup(group, name);
            }
        });
        menu.addAction(tr("Delete group (keep its clips)"), this, [this, group] { deleteGroup(group); });
    }
    menu.addSeparator();
    menu.addAction(Icons::icon(IconKind::Import), tr("Import media..."), this, [this] { emit importRequested(); })
        ->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_I));
    menu.addAction(tr("Remove unused clips"), this, [this] { emit removeUnusedRequested(); })->setEnabled(!m_media.isEmpty());
    menu.exec(list->viewport()->mapToGlobal(position));
}

} // namespace clipforge
