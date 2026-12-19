#pragma once

#include <QString>

namespace clipforge {

// The user's SillyClipforge folder (~/SillyClipforge): where projects are saved and videos produced unless they choose
// otherwise.
class Workspace final {
public:
    static constexpr const char* kFolderName = "SillyClipforge";
    // The folder's name before the rename to SillyClipforge (ADR 0018).
    static constexpr const char* kLegacyFolderName = "Clipforge";

    // The folder, created when missing; an existing ~/Clipforge is used while there is no ~/SillyClipforge.
    static QString folder();
};

} // namespace clipforge
