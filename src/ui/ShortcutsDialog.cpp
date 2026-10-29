#include "ui/ShortcutsDialog.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace clipforge {

ShortcutsDialog::ShortcutsDialog(const QList<ShortcutGroup>& groups, QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Keyboard Shortcuts"));
    resize(620, 680);

    auto* intro = new QLabel(tr("The same keys as Camtasia Studio 8. Hover any button to see its shortcut."), this);
    intro->setObjectName(QStringLiteral("hint"));
    auto* filter = new QLineEdit(this);
    filter->setPlaceholderText(tr("Search actions or keys…"));
    filter->setClearButtonEnabled(true);

    auto* tree = new QTreeWidget(this);
    tree->setColumnCount(2);
    tree->setHeaderLabels({tr("Action"), tr("Shortcut")});
    tree->setRootIsDecorated(false);
    tree->setAlternatingRowColors(true);
    tree->setUniformRowHeights(true);
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    for (const ShortcutGroup& group : groups) {
        auto* section = new QTreeWidgetItem(tree, {group.title});
        QFont bold = section->font(0);
        bold.setBold(true);
        section->setFont(0, bold);
        section->setFirstColumnSpanned(true);
        for (const auto& [action, keys] : group.rows) {
            new QTreeWidgetItem(section, {action, keys});
        }
        section->setExpanded(true);
    }

    connect(filter, &QLineEdit::textChanged, this, [tree](const QString& text) {
        for (int g = 0; g < tree->topLevelItemCount(); ++g) {
            QTreeWidgetItem* section = tree->topLevelItem(g);
            int shown = 0;
            for (int r = 0; r < section->childCount(); ++r) {
                QTreeWidgetItem* row = section->child(r);
                const bool match = row->text(0).contains(text, Qt::CaseInsensitive) || row->text(1).contains(text, Qt::CaseInsensitive);
                row->setHidden(!match);
                shown += match ? 1 : 0;
            }
            section->setHidden(shown == 0);
        }
    });

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);
    layout->addWidget(intro);
    layout->addWidget(filter);
    layout->addWidget(tree, 1);
    layout->addWidget(buttons);
}

} // namespace clipforge
