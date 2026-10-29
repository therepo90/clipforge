#pragma once

#include <QString>

namespace clipforge {

// The user's Clipforge folder (~/Clipforge): where projects are saved and videos produced unless they choose
// otherwise.
class Workspace final {
public:
    // The folder, created when missing.
    static QString folder();
};

} // namespace clipforge
