#pragma once

#include <QWidget>

class QButtonGroup;
class QStackedWidget;

namespace clipforge {

// The left panel: one page per editing tool, switched by the button row under it.
class ToolPanel final : public QWidget {
    Q_OBJECT

public:
    explicit ToolPanel(QWidget* parent = nullptr);

    // The first page added is the one shown.
    void addPage(const QString& title, QWidget* page);
    void showPage(QWidget* page);

private:
    QStackedWidget* m_pages = nullptr;
    QWidget* m_buttonRow = nullptr;
    QButtonGroup* m_buttons = nullptr;
};

} // namespace clipforge
