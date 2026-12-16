#include "core/Snapping.h"

#include <cstdlib>

namespace clipforge {

std::int64_t Snapping::snap(std::int64_t value, const QVector<std::int64_t>& targets, std::int64_t thresholdUs) {
    const auto result = snapEdges({value}, targets, thresholdUs);
    return result ? result->targetUs : value;
}

std::optional<Snapping::Result> Snapping::snapEdges(const QVector<std::int64_t>& edges, const QVector<std::int64_t>& targets,
                                                    std::int64_t thresholdUs) {
    std::optional<Result> best;
    std::int64_t bestDistance = thresholdUs + 1;
    for (const std::int64_t edge : edges) {
        for (const std::int64_t target : targets) {
            const std::int64_t distance = std::llabs(target - edge);
            if (distance < bestDistance) {
                best = Result{target - edge, target};
                bestDistance = distance;
            }
        }
    }
    return best;
}

std::int64_t Snapping::reachable(std::int64_t validFrom, std::int64_t wanted, const std::function<bool(std::int64_t)>& valid) {
    if (valid(wanted)) {
        return wanted;
    }
    // Bisection between the last valid value and the wanted one, to the microsecond.
    std::int64_t good = validFrom;
    std::int64_t bad = wanted;
    while (std::llabs(bad - good) > 1) {
        const std::int64_t middle = good + (bad - good) / 2;
        (valid(middle) ? good : bad) = middle;
    }
    return good;
}

} // namespace clipforge
