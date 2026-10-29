#pragma once

#include <QIcon>
#include <QWidget>

class QButtonGroup;
class QStackedWidget;

namespace clipforge {

// The left panel: one page per editing task, switched by the row of tabs under it (icon above the name, as in
// the reference editor).
class ToolPanel final : public QWidget {
    Q_OBJECT

public:
    explicit ToolPanel(QWidget* parent = nullptr);

    // The first page added is the one shown.
    void addPage(const QString& title, const QIcon& icon, const QString& toolTip, QWidget* page);
    void showPage(QWidget* page);
    QWidget* currentPage() const;

signals:
    // Another page is shown (the Audio tab switches the timeline to audio editing).
    void pageChanged(QWidget* page);

private:
    QStackedWidget* m_pages = nullptr;
    QWidget* m_tabs = nullptr;
    QButtonGroup* m_buttons = nullptr;
};

} // namespace clipforge
