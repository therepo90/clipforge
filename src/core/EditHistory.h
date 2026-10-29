#pragma once

#include "core/Timeline.h"

#include <QVector>

#include <optional>

namespace clipforge {

// Undo/redo as whole timeline snapshots: a timeline is small, and snapshots cannot get out of step with
// the operations the way hand-written inverse commands can.
class EditHistory final {
public:
    static constexpr int kMaxSteps = 200;

    // Call with the state before an edit.
    void record(const Timeline& before);
    // Returns the state to restore, given the current one.
    std::optional<Timeline> undo(const Timeline& current);
    std::optional<Timeline> redo(const Timeline& current);
    void clear();

    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }

private:
    QVector<Timeline> m_undo;
    QVector<Timeline> m_redo;
};

} // namespace clipforge
