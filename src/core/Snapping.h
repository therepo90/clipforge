#pragma once

#include <QVector>

#include <cstdint>

namespace clipforge {

class Snapping final {
public:
    // The target closest to value if it is within thresholdUs, otherwise value.
    static std::int64_t snap(std::int64_t value, const QVector<std::int64_t>& targets, std::int64_t thresholdUs);
};

} // namespace clipforge
