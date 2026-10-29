#include "core/EditHistory.h"

namespace clipforge {

void EditHistory::record(const Timeline& before) {
    m_undo.append(before);
    if (m_undo.size() > kMaxSteps) {
        m_undo.removeFirst();
    }
    m_redo.clear();
}

std::optional<Timeline> EditHistory::undo(const Timeline& current) {
    if (m_undo.isEmpty()) {
        return std::nullopt;
    }
    m_redo.append(current);
    return m_undo.takeLast();
}

std::optional<Timeline> EditHistory::redo(const Timeline& current) {
    if (m_redo.isEmpty()) {
        return std::nullopt;
    }
    m_undo.append(current);
    return m_redo.takeLast();
}

void EditHistory::clear() {
    m_undo.clear();
    m_redo.clear();
}

} // namespace clipforge
