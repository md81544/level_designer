#pragma once

// Where a level's ricochets go, as traced by amaze (see "Tracing a level" in
// amaze's README.md, and RicochetTracer, which runs it), and drawing that
// over the level.

#include <QByteArray>
#include <QLineF>
#include <QPointF>

#include <cstddef>
#include <optional>
#include <set>
#include <vector>

class QPainter;
class QTransform;

namespace mgo {

struct TracedRicochet {
    // The special object (by its index in the level) which this is, or for a
    // ricochet ejected during play, which ejected it
    std::optional<std::size_t> specialObject;
    std::optional<std::size_t> ejector;
    // The tick of the first point (0 is as the level starts)
    int startTick { 0 };
    // Its position after each tick from startTick, ending where it implodes
    // (if it does)
    std::vector<QPointF> points;
    enum class End {
        Running, // still going when the trace ended
        TimeToLive,
        Breakable, // it broke one (struck)
        Ejector, // it destroyed one (struck)
        Other // e.g. the ship, which isn't traced
    };
    End end { End::Running };
    // The breakable (by its index in Level::breakableLines()) or ejector (by
    // its index in the level's special objects) it struck
    std::optional<std::size_t> struck;

    // How long it went on for, in seconds (e.g. how long before it imploded)
    double seconds(int ticksPerSecond) const;
};

struct RicochetTrace {
    int ticksPerSecond { 120 };
    int ticks { 0 };
    std::vector<TracedRicochet> ricochets;
};

// Parses amaze's JSON. Throws std::runtime_error if it isn't a trace.
RicochetTrace parseRicochetTrace(const QByteArray& json);

// Draws the ricochets' paths, with a dot each second along those of the
// level's own ricochets (rather than ejected ones), and where each ended. If
// any special objects are selected, the paths of those (and of the ricochets
// ejected by those) stand out. breakables are the level's breakables' lines
// (see Level::breakableLines()), so those the ricochets break can be shown.
// The painter draws in viewport coordinates; toViewport maps workspace
// coordinates to them.
void drawRicochetTrace(
    QPainter& painter,
    const RicochetTrace& trace,
    const QTransform& toViewport,
    const std::set<std::size_t>& selectedSpecialObjects,
    const std::vector<std::vector<QLineF>>& breakables);

} // namespace mgo
