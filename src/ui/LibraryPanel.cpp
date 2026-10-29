#include "ui/LibraryPanel.h"

#include "media/MediaProbe.h"
#include "ui/Icons.h"
#include "ui/MediaTileList.h"
#include "ui/Theme.h"

#include <QCoreApplication>
#include <QDir>
#include <QLabel>
#include <QMenu>
#include <QVBoxLayout>

namespace clipforge {

LibraryPanel::LibraryPanel(ThumbnailCache& thumbnails, const QString& folder, QWidget* parent)
    : QWidget(parent), m_folder(folder), m_list(new MediaTileList(thumbnails, this)) {
    m_list->setObjectName(QStringLiteral("library"));
    m_list->setEmptyHint(tr("No library media found in\n%1").arg(QDir::toNativeSeparators(folder)));
    auto* intro = new QLabel(tr("Ready-made backgrounds, intros, music and sounds. Drag them to the timeline."), this);
    intro->setObjectName(QStringLiteral("hint"));
    intro->setWordWrap(true);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 10, 10, 0);
    layout->addWidget(intro);
    layout->addWidget(m_list, 1);

    connect(m_list, &MediaTileList::customContextMenuRequested, this, &LibraryPanel::showContextMenu);
    connect(m_list, &MediaTileList::tileActivated, this, [this](const QString& path) {
        if (const MediaInfo* media = m_list->mediaFor(path)) {
            emit previewRequested(*media);
        }
    });
}

QString LibraryPanel::defaultFolder() { return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("library")); }

void LibraryPanel::load(MediaProbe& probe) {
    if (m_loaded) {
        return;
    }
    m_loaded = true;
    const QDir folder(m_folder);
    for (const QString& name : folder.entryList(QDir::Files, QDir::Name)) {
        if (name.endsWith(QLatin1String(".md"), Qt::CaseInsensitive)) {
            continue;
        }
        const ProbeResult result = probe.probe(folder.filePath(name));
        if (result.ok()) {
            m_list->addMedia(*result.info);
        }
    }
}

QStringList LibraryPanel::paths() const { return m_list->paths(); }

void LibraryPanel::showContextMenu(const QPoint& position) {
    QListWidgetItem* item = m_list->itemAt(position);
    if (item == nullptr) {
        return;
    }
    const MediaInfo* found = m_list->mediaFor(item->data(Qt::UserRole).toString());
    if (found == nullptr) {
        return;
    }
    const MediaInfo media = *found;
    QMenu menu(this);
    menu.addAction(Icons::icon(IconKind::Film), tr("Add to timeline at playhead"), this, [this, media] { emit addToTimelineRequested(media); });
    menu.addAction(Icons::icon(IconKind::ClipBin), tr("Add to Clip Bin"), this, [this, media] { emit addToClipBinRequested(media); });
    menu.addAction(Icons::icon(IconKind::Play, Colors::text), tr("Preview"), this, [this, media] { emit previewRequested(media); });
    menu.exec(m_list->viewport()->mapToGlobal(position));
}

} // namespace clipforge
