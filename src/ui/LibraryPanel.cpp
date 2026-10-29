#include "ui/LibraryPanel.h"

#include "media/MediaProbe.h"
#include "ui/Icons.h"
#include "ui/MediaTileList.h"
#include "ui/Theme.h"

#include <QCoreApplication>
#include <QDir>
#include <QLabel>
#include <QMenu>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

namespace clipforge {

namespace {

// The sections in the order they are shown.
constexpr MediaType kSectionOrder[] = {MediaType::Image, MediaType::Video, MediaType::Audio};

} // namespace

LibraryPanel::LibraryPanel(ThumbnailCache& thumbnails, const QString& folder, QWidget* parent) : QWidget(parent), m_folder(folder) {
    auto* page = new QWidget;
    page->setObjectName(QStringLiteral("clipBinPage"));
    auto* sections = new QVBoxLayout(page);
    sections->setContentsMargins(6, 6, 6, 6);
    sections->setSpacing(4);

    auto* intro = new QLabel(tr("Ready-made backgrounds, title cards, intros, music and sounds. Drag them to the timeline."), page);
    intro->setObjectName(QStringLiteral("hint"));
    intro->setWordWrap(true);
    sections->addWidget(intro);

    const QMap<MediaType, std::pair<QString, IconKind>> titles{
        {MediaType::Image, {tr("Images"), IconKind::Library}},
        {MediaType::Video, {tr("Video"), IconKind::Film}},
        {MediaType::Audio, {tr("Audio"), IconKind::Speaker}},
    };
    for (const MediaType type : kSectionOrder) {
        auto* header = new QToolButton(page);
        header->setObjectName(QStringLiteral("groupHeader"));
        header->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        header->setIcon(Icons::icon(titles.value(type).second));
        header->setCheckable(true);
        header->setChecked(true);
        header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        header->setFocusPolicy(Qt::NoFocus);
        header->setToolTip(tr("Click to fold"));
        auto* list = new MediaTileList(thumbnails, page);
        list->setObjectName(QStringLiteral("library"));
        list->setFitsContent(true);
        connect(header, &QToolButton::toggled, this, [this, list](bool open) {
            list->setVisible(open);
            updateHeaders();
        });
        connect(list, &MediaTileList::customContextMenuRequested, this,
                [this, list](const QPoint& position) { showContextMenu(list, position); });
        connect(list, &MediaTileList::tileActivated, this, [this, list](const QString& path) {
            if (const MediaInfo* media = list->mediaFor(path)) {
                emit previewRequested(*media);
            }
        });
        sections->addWidget(header);
        sections->addWidget(list);
        m_headers.insert(type, header);
        m_lists.insert(type, list);
        m_titles.insert(type, titles.value(type).first);
    }
    auto* empty = new QLabel(tr("No library media found in\n%1").arg(QDir::toNativeSeparators(folder)), page);
    empty->setObjectName(QStringLiteral("hint"));
    empty->setAlignment(Qt::AlignCenter);
    sections->addWidget(empty);
    m_emptyHint = empty;
    sections->addStretch();

    auto* scroll = new QScrollArea(this);
    scroll->setWidget(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(scroll);
    updateHeaders();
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
            m_lists.value(MediaProbe::typeOf(*result.info))->addMedia(*result.info);
        }
    }
    updateHeaders();
}

void LibraryPanel::updateHeaders() {
    bool any = false;
    for (const MediaType type : kSectionOrder) {
        MediaTileList* list = m_lists.value(type);
        QToolButton* header = m_headers.value(type);
        const int count = list->count();
        any = any || count > 0;
        header->setText(QStringLiteral("%1 %2   %3")
                            .arg(header->isChecked() ? QStringLiteral("▾") : QStringLiteral("▸"), m_titles.value(type))
                            .arg(count));
        header->setVisible(count > 0);
        list->setVisible(count > 0 && header->isChecked());
    }
    m_emptyHint->setVisible(!any);
}

QStringList LibraryPanel::paths() const {
    QStringList all;
    for (const MediaType type : kSectionOrder) {
        all += paths(type);
    }
    return all;
}

QStringList LibraryPanel::paths(MediaType type) const { return m_lists.value(type)->paths(); }

void LibraryPanel::showContextMenu(MediaTileList* list, const QPoint& position) {
    QListWidgetItem* item = list->itemAt(position);
    if (item == nullptr) {
        return;
    }
    const MediaInfo* found = list->mediaFor(item->data(Qt::UserRole).toString());
    if (found == nullptr) {
        return;
    }
    const MediaInfo media = *found;
    QMenu menu(this);
    menu.addAction(Icons::icon(IconKind::Film), tr("Add to timeline at playhead"), this, [this, media] { emit addToTimelineRequested(media); });
    menu.addAction(Icons::icon(IconKind::ClipBin), tr("Add to Clip Bin"), this, [this, media] { emit addToClipBinRequested(media); });
    menu.addAction(Icons::icon(IconKind::Play, Colors::text), tr("Preview"), this, [this, media] { emit previewRequested(media); });
    menu.exec(list->viewport()->mapToGlobal(position));
}

} // namespace clipforge
