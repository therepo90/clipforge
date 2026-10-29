#pragma once

#include <QWidget>

class QLineEdit;

namespace clipforge {

class TimelineEditor;

// The Callouts task tab: the text of a new callout and the button that adds it at the playhead. With one
// callout selected on the timeline, the field edits that callout's text.
class CalloutsPanel final : public QWidget {
    Q_OBJECT

public:
    explicit CalloutsPanel(TimelineEditor& editor, QWidget* parent = nullptr);

    // What key C and the button do.
    void addCallout();

private:
    void onEditorChanged();
    void applyText();

    TimelineEditor& m_editor;
    QLineEdit* m_text = nullptr;
};

} // namespace clipforge
