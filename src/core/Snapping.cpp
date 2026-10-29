#include "core/Snapping.h"

#include <cstdlib>

namespace clipforge {

std::int64_t Snapping::snap(std::int64_t value, const QVector<std::int64_t>& targets, std::int64_t thresholdUs) {
    std::int64_t best = value;
    std::int64_t bestDistance = thresholdUs + 1;
    for (const std::int64_t target : targets) {
        const std::int64_t distance = std::llabs(target - value);
        if (distance < bestDistance) {
            best = target;
            bestDistance = distance;
        }
    }
    return best;
}

} // namespace clipforge
