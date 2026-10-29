#pragma once

#include "core/ProjectModels.h"

#include <optional>

namespace clipforge {

// Reads and writes projects (*.cfproj, JSON). Media paths are stored relative to the project file as well as
// absolute, so a project folder can be moved or copied to another machine with its media.
class ProjectFile final {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kExtension = "cfproj";

    // Returns an error message, empty on success.
    static QString save(const QString& path, const ProjectData& project);
    static std::optional<ProjectData> load(const QString& path, QString& error);
};

} // namespace clipforge
