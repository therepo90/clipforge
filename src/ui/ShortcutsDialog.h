#pragma once

#include "ui/UiModels.h"

#include <QDialog>

namespace clipforge {

// Help › Keyboard Shortcuts: every key and mouse gesture of the editor, grouped like the reference editor's
// hotkeys document, with a filter box.
class ShortcutsDialog final : public QDialog {
    Q_OBJECT

public:
    ShortcutsDialog(const QList<ShortcutGroup>& groups, QWidget* parent = nullptr);
};

} // namespace clipforge
