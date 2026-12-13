// Tests for reading amaze's ricochet traces, and for the level the editor
// gives amaze to trace matching up with what's drawn

#include "level.h"
#include "levelformat.h"
#include "ricochettrace.h"
#include "ricochettracer.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QFileInfo>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>

using Catch::Approx;
using namespace mgo;

TEST_CASE("A ricochet trace is read from amaze's JSON")
{
    const RicochetTrace trace = parseRicochetTrace(R"({
        "traceVersion": 1, "ticksPerSecond": 120, "ticks": 240, "seed": 1,
        "ricochets": [
            { "specialObject": 2, "startTick": 0, "points": [[500, 500], [502.5, 500], [505, 499.75]],
              "end": "breakable", "struck": 1 },
            { "ejector": 4, "startTick": 60, "points": [[10, 20]], "end": "timeToLive" },
            { "specialObject": 0, "startTick": 0, "points": [[1, 1]], "end": "running" },
            { "specialObject": 3, "startTick": 0, "points": [[1, 1]], "end": "ejector", "struck": 5 },
            { "specialObject": 3, "startTick": 0, "points": [[1, 1]], "end": "ship" } ] })");
    CHECK(trace.ticksPerSecond == 120);
    CHECK(trace.ticks == 240);
    REQUIRE(trace.ricochets.size() == 5);

    const auto& rock = trace.ricochets[0];
    CHECK(rock.specialObject == 2u);
    CHECK_FALSE(rock.ejector.has_value());
    CHECK(rock.startTick == 0);
    REQUIRE(rock.points.size() == 3);
    CHECK(rock.points[1] == QPointF(502.5, 500));
    CHECK(rock.points[2] == QPointF(505, 499.75));
    CHECK(rock.end == TracedRicochet::End::Breakable);
    CHECK(rock.struck == 1u);

    const auto& ejected = trace.ricochets[1];
    CHECK_FALSE(ejected.specialObject.has_value());
    CHECK(ejected.ejector == 4u);
    CHECK(ejected.startTick == 60);
    CHECK(ejected.end == TracedRicochet::End::TimeToLive);
    CHECK_FALSE(ejected.struck.has_value());

    CHECK(trace.ricochets[2].end == TracedRicochet::End::Running);
    CHECK(trace.ricochets[3].end == TracedRicochet::End::Ejector);
    CHECK(trace.ricochets[3].struck == 5u);
    CHECK(trace.ricochets[4].end == TracedRicochet::End::Other);
}

TEST_CASE("A traced ricochet's time is from its first point to its last")
{
    TracedRicochet ricochet;
    CHECK(ricochet.seconds(120) == 0);
    ricochet.points.resize(61);
    CHECK(ricochet.seconds(120) == Approx(0.5));
}

TEST_CASE("Something which isn't a ricochet trace isn't read as one")
{
    CHECK_THROWS_AS(parseRicochetTrace("not JSON"), std::runtime_error);
    CHECK_THROWS_AS(parseRicochetTrace("[1, 2]"), std::runtime_error);
    CHECK_THROWS_AS(parseRicochetTrace(R"({ "traceVersion": 2, "ricochets": [] })"), std::runtime_error);
    CHECK_THROWS_AS(
        parseRicochetTrace(R"({ "traceVersion": 1, "ricochets": [ { "specialObject": -1 } ] })"),
        std::runtime_error);
}

TEST_CASE("The level given to amaze to trace numbers its breakables as the editor does")
{
    const auto path = std::filesystem::temp_directory_path() / "level_designer_test_trace.lvl";
    std::ofstream(path) << R"({ "formatVersion": 2,
        "walls": [ { "points": [[0, 0], [100, 0]] } ],
        "breakables": [
            { "lines": [ { "points": [[10, 10], [20, 10]] } ] },
            { "lines": [ { "points": [[30, 30], [40, 30], [40, 40]] } ] },
            { "lines": [ { "points": [[50, 50], [60, 50]] } ] } ],
        "specialObjects": [
            { "lines": [ { "points": [[200, 200], [210, 200], [210, 210]], "closed": true } ],
              "ricochet": { "angle": 0, "speed": 1 } } ] })";
    Level level;
    level.load(path.string());
    std::filesystem::remove(path);

    const levelformat::LevelData data = level.levelData();
    const auto breakables = level.breakableLines();
    REQUIRE(data.breakables.size() == 3);
    REQUIRE(breakables.size() == 3);
    for (std::size_t i = 0; i < breakables.size(); ++i) {
        INFO(i);
        const auto segments = levelformat::toSegments(data.breakables[i].lines.front());
        REQUIRE(breakables[i].size() == segments.size());
        for (std::size_t j = 0; j < segments.size(); ++j) {
            CHECK(breakables[i][j].p1() == QPointF(segments[j].start.x, segments[j].start.y));
            CHECK(breakables[i][j].p2() == QPointF(segments[j].end.x, segments[j].end.y));
        }
    }
    // The JSON is the level as it would be saved
    CHECK(level.toJson() == levelformat::toJson(data));
    CHECK(levelformat::parseJson(level.toJson()) == data);
}

TEST_CASE("amaze traces amaze's levels as the editor gives them, by the editor's numbering")
{
    const QString app(AMAZE_APP);
    const std::filesystem::path dataDir(AMAZE_DATA_DIR);
    if (!RicochetTracer::isAmazeExecutable(app)
        || !std::filesystem::exists(dataDir)) {
        SKIP("amaze isn't alongside, at " << app.toStdString());
    }
    // RicochetTracer reports back through the event loop
    int argc = 1;
    char name[] = "level_designer_tests";
    char* argv[] = { name, nullptr };
    QCoreApplication application(argc, argv);

    int ricochets = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dataDir)) {
        if (entry.path().extension() != ".lvl") {
            continue;
        }
        INFO(entry.path().string());
        Level level;
        level.load(entry.path().string());
        const levelformat::LevelData data = level.levelData();

        QEventLoop loop;
        std::optional<RicochetTrace> trace;
        QString failure;
        RicochetTracer tracer(
            [&](const RicochetTrace& t) {
                trace = t;
                loop.quit();
            },
            [&](const QString& message, bool) {
                failure = message;
                loop.quit();
            });
        tracer.setAmazePath(app);
        tracer.trace(level.toJson(), 5);
        loop.exec();
        INFO(failure.toStdString());
        REQUIRE(trace.has_value());
        CHECK(trace->ticks == 5 * trace->ticksPerSecond);

        for (const auto& ricochet : trace->ricochets) {
            ++ricochets;
            REQUIRE(ricochet.specialObject.has_value() != ricochet.ejector.has_value());
            if (ricochet.specialObject) {
                REQUIRE(*ricochet.specialObject < data.specialObjects.size());
                CHECK(data.specialObjects[*ricochet.specialObject].ricochet.has_value());
            } else {
                REQUIRE(*ricochet.ejector < data.specialObjects.size());
                CHECK(data.specialObjects[*ricochet.ejector].ejector.has_value());
            }
            if (ricochet.end == TracedRicochet::End::Breakable) {
                REQUIRE(ricochet.struck.has_value());
                CHECK(*ricochet.struck < level.breakableLines().size());
            }
            CHECK_FALSE(ricochet.points.empty());
        }
    }
    CHECK(ricochets > 0);
}

TEST_CASE("A tracer given the wrong path for amaze says amaze couldn't be run")
{
    // RicochetTracer reports back through the event loop
    int argc = 1;
    char name[] = "level_designer_tests";
    char* argv[] = { name, nullptr };
    QCoreApplication application(argc, argv);

    QEventLoop loop;
    bool traced = false;
    std::optional<bool> couldNotRun;
    RicochetTracer tracer(
        [&](const RicochetTrace&) {
            traced = true;
            loop.quit();
        },
        [&](const QString&, bool notRun) {
            couldNotRun = notRun;
            loop.quit();
        });
    tracer.setAmazePath("/nonexistent/amaze");
    tracer.trace(Level().toJson(), 1);
    if (!couldNotRun && !traced) {
        loop.exec();
    }
    CHECK_FALSE(traced);
    REQUIRE(couldNotRun.has_value());
    CHECK(*couldNotRun);
    CHECK_FALSE(tracer.isRunning());
}

TEST_CASE("amaze's app bundle gives its executable, however the bundle's path is written")
{
    if (!QFileInfo(AMAZE_APP).isDir()) {
        SKIP("amaze isn't alongside, at " << AMAZE_APP);
    }
    const QString app = QDir::cleanPath(AMAZE_APP);
    const QString inside = app + "/Contents/MacOS/" + QFileInfo(app).completeBaseName();
    CHECK(RicochetTracer::amazeExecutable(app) == inside);
    CHECK(RicochetTracer::amazeExecutable(app + "/") == inside);
    CHECK(RicochetTracer::isAmazeExecutable(app + "/"));
    // A folder isn't a program, even though it's "executable"
    CHECK_FALSE(RicochetTracer::isAmazeExecutable(QFileInfo(app).absolutePath()));
}
