#include "ui/ToolPanel.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace clipforge {

namespace {

constexpr int kTabIconSize = 26;

} // namespace

ToolPanel::ToolPanel(QWidget* parent)
    : QWidget(parent), m_pages(new QStackedWidget(this)), m_tabs(new QWidget(this)), m_buttons(new QButtonGroup(this)) {
    m_pages->setObjectName(QStringLiteral("toolPages"));
    m_tabs->setObjectName(QStringLiteral("toolTabs"));
    m_tabs->setAttribute(Qt::WA_StyledBackground);
    m_buttons->setExclusive(true);

    auto* rowLayout = new QHBoxLayout(m_tabs);
    rowLayout->setContentsMargins(6, 4, 6, 4);
    rowLayout->setSpacing(2);
    rowLayout->addStretch();

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_pages, 1);
    layout->addWidget(m_tabs);

    connect(m_buttons, &QButtonGroup::idClicked, m_pages, &QStackedWidget::setCurrentIndex);
    connect(m_pages, &QStackedWidget::currentChanged, this, [this](int index) { emit pageChanged(m_pages->widget(index)); });
}

void ToolPanel::addPage(const QString& title, const QIcon& icon, const QString& toolTip, QWidget* page) {
    const int index = m_pages->addWidget(page);

    auto* button = new QToolButton(m_tabs);
    button->setObjectName(QStringLiteral("toolTab"));
    button->setText(title);
    button->setIcon(icon);
    button->setIconSize(QSize(kTabIconSize, kTabIconSize));
    button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    button->setToolTip(toolTip);
    button->setCheckable(true);
    button->setChecked(index == 0);
    button->setFocusPolicy(Qt::NoFocus);
    m_buttons->addButton(button, index);

    auto* rowLayout = static_cast<QHBoxLayout*>(m_tabs->layout());
    // Keep the trailing stretch last so the tabs stay left-aligned.
    rowLayout->insertWidget(rowLayout->count() - 1, button);
}

void ToolPanel::showPage(QWidget* page) {
    const int index = m_pages->indexOf(page);
    if (index >= 0) {
        m_pages->setCurrentIndex(index);
        m_buttons->button(index)->setChecked(true);
    }
}

QWidget* ToolPanel::currentPage() const { return m_pages->currentWidget(); }

} // namespace clipforge
