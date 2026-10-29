#pragma once

class QApplication;

namespace clipforge {

// Dark editor look; Fusion so it is the same on Windows and macOS.
class Theme final {
public:
    static void apply(QApplication& application);
};

} // namespace clipforge
