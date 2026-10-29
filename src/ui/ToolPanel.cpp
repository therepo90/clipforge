#include "ui/ToolPanel.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace clipforge {

ToolPanel::ToolPanel(QWidget* parent)
    : QWidget(parent), m_pages(new QStackedWidget(this)), m_buttonRow(new QWidget(this)),
      m_buttons(new QButtonGroup(this)) {
    m_buttons->setExclusive(true);

    auto* rowLayout = new QHBoxLayout(m_buttonRow);
    rowLayout->setContentsMargins(4, 2, 4, 2);
    rowLayout->setSpacing(2);
    rowLayout->addStretch();

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_pages, 1);
    layout->addWidget(m_buttonRow);

    connect(m_buttons, &QButtonGroup::idClicked, m_pages, &QStackedWidget::setCurrentIndex);
}

void ToolPanel::showPage(QWidget* page) {
    const int index = m_pages->indexOf(page);
    if (index >= 0) {
        m_pages->setCurrentIndex(index);
        m_buttons->button(index)->setChecked(true);
    }
}

void ToolPanel::addPage(const QString& title, QWidget* page) {
    const int index = m_pages->addWidget(page);

    auto* button = new QToolButton(m_buttonRow);
    button->setText(title);
    button->setCheckable(true);
    button->setAutoRaise(true);
    button->setChecked(index == 0);
    m_buttons->addButton(button, index);

    auto* rowLayout = static_cast<QHBoxLayout*>(m_buttonRow->layout());
    // Keep the trailing stretch last so the buttons stay left-aligned.
    rowLayout->insertWidget(rowLayout->count() - 1, button);
}

} // namespace clipforge
