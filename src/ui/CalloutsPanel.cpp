#include "ui/CalloutsPanel.h"

#include "core/TimelineEditor.h"

#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace clipforge {

namespace {

const QString kDefaultText = QStringLiteral("Your text here");

} // namespace

CalloutsPanel::CalloutsPanel(TimelineEditor& editor, QWidget* parent)
    : QWidget(parent), m_editor(editor), m_text(new QLineEdit(this)) {
    m_text->setPlaceholderText(kDefaultText);
    auto* add = new QPushButton(tr("+ Add callout"), this);
    add->setFocusPolicy(Qt::NoFocus);
    add->setToolTip(tr("Add a text callout at the playhead (C)"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->addWidget(new QLabel(tr("Text"), this));
    layout->addWidget(m_text);
    layout->addWidget(add, 0, Qt::AlignLeft);
    layout->addStretch();

    connect(add, &QPushButton::clicked, this, &CalloutsPanel::addCallout);
    connect(m_text, &QLineEdit::editingFinished, this, &CalloutsPanel::applyText);
    connect(&m_editor, &TimelineEditor::changed, this, &CalloutsPanel::onEditorChanged);
}

void CalloutsPanel::addCallout() {
    m_editor.addCallout(m_text->text().isEmpty() ? kDefaultText : m_text->text());
}

void CalloutsPanel::onEditorChanged() {
    if (m_editor.selection().size() != 1 || m_text->hasFocus()) {
        return;
    }
    const Clip* clip = m_editor.timeline().clip(*m_editor.selection().begin());
    if (clip != nullptr && clip->kind == ClipKind::Callout) {
        m_text->setText(clip->text);
    }
}

void CalloutsPanel::applyText() {
    if (m_editor.selection().size() == 1) {
        m_editor.setCalloutText(*m_editor.selection().begin(), m_text->text());
    }
}

} // namespace clipforge
