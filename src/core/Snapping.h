#pragma once

#include <QVector>

#include <cstdint>
#include <functional>
#include <optional>

namespace clipforge {

// Snapping on the timeline: positions that come close to a target (a clip edge, the playhead, a selection end)
// land exactly on it.
class Snapping final {
public:
    // Where moving edges snap: shift them all by offsetUs and the edge that snapped lands on targetUs.
    struct Result {
        std::int64_t offsetUs;
        std::int64_t targetUs;
    };

    // The target closest to value if it is within thresholdUs, otherwise value.
    static std::int64_t snap(std::int64_t value, const QVector<std::int64_t>& targets, std::int64_t thresholdUs);

    // Several edges moving together (every start and end of the clips being dragged): the edge closest to a target
    // within thresholdUs decides; nullopt when none is in reach.
    static std::optional<Result> snapEdges(const QVector<std::int64_t>& edges, const QVector<std::int64_t>& targets,
                                           std::int64_t thresholdUs);

    // The value nearest to wanted, going from validFrom towards it, for which valid() holds: a dragged clip stops
    // touching the neighbour in its way instead of where the mouse last was valid. valid(validFrom) must hold and
    // valid must turn false only once along the way (a collision).
    static std::int64_t reachable(std::int64_t validFrom, std::int64_t wanted, const std::function<bool(std::int64_t)>& valid);
};

} // namespace clipforge
