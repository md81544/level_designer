// Tests that the editor's model (Level) loads and saves levels without
// changing them

#include "level.h"
#include "levelformat.h"
#include "levelformat_test_utils.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>

using namespace mgo;

namespace {

// A temporary file, deleted when this goes out of scope
class TempFile {
public:
    explicit TempFile(const std::string& name)
        : m_path(std::filesystem::temp_directory_path() / ("level_designer_test_" + name))
    {
    }
    ~TempFile()
    {
        std::filesystem::remove(m_path);
    }
    std::string path() const
    {
        return m_path.string();
    }

private:
    std::filesystem::path m_path;
};

// What matters about a level, ignoring how its lines are split into polylines
struct Contents {
    std::string title;
    std::string introduction;
    std::optional<levelformat::Ship> ship;
    std::optional<levelformat::Exit> exit;
    std::vector<levelformat::Fuel> fuel;
    std::vector<levelformat::Segment> walls;
    std::vector<levelformat::Segment> softWalls;
    std::vector<std::vector<levelformat::Segment>> breakables;
    std::vector<levelformat::Segment> decorations;
    std::vector<std::vector<levelformat::Segment>> specialObjectLines;
    bool operator==(const Contents&) const = default;
};

Contents contentsOf(const levelformat::LevelData& level)
{
    Contents c { level.title, level.introduction, level.ship,
                 level.exit,  level.fuel,         normalised(segmentsOf(level.walls)) };
    for (const auto& b : level.breakables) {
        c.breakables.push_back(normalised(segmentsOf(b.lines)));
    }
    c.softWalls = normalised(segmentsOf(level.softWalls));
    c.decorations = normalised(segmentsOf(level.decorations));
    for (const auto& m : level.specialObjects) {
        c.specialObjectLines.push_back(normalised(segmentsOf(m.lines)));
    }
    return c;
}

// Loads the level into the editor, saves it, and checks nothing changed; then
// checks that loading and saving that gives exactly the same file
void checkLoadAndSave(const std::string& filename)
{
    INFO(filename);
    const levelformat::LevelData original = levelformat::read(filename);
    TempFile first("first.lvl");
    TempFile second("second.lvl");
    {
        Level level;
        level.load(filename);
        level.save(first.path());
        CHECK_FALSE(level.isDirty());
    }
    const levelformat::LevelData saved = levelformat::read(first.path());
    CHECK(contentsOf(saved) == contentsOf(original));
    for (std::size_t i = 0;
         i < std::min(saved.specialObjects.size(), original.specialObjects.size());
         ++i) {
        auto motion = [](levelformat::SpecialObject m) {
            m.lines.clear();
            return m;
        };
        CHECK(motion(saved.specialObjects[i]) == motion(original.specialObjects[i]));
    }
    {
        Level level;
        level.load(first.path());
        level.save(second.path());
    }
    CHECK(readFile(first.path()) == readFile(second.path()));
}

} // namespace

TEST_CASE("The editor saves what it loads, including rotations and thicknesses")
{
    TempFile file("features.lvl");
    {
        std::ofstream out(file.path());
        out << R"({
          "formatVersion": 2,
          "title": "Features",
          "introduction": "<p>Hello</p>\n<p>There</p>",
          "ship": { "x": 100, "y": 200, "rotation": 45 },
          "exit": { "x": 300, "y": 400, "rotation": 30, "thickness": 4 },
          "fuel": [ { "x": 1, "y": 2, "thickness": 3 } ],
          "walls": [ { "points": [[0, 0], [10, 0], [10, 10]], "closed": true, "thickness": 5 } ],
          "softWalls": [ { "points": [[20, 20], [30, 20], [30, 30]], "closed": true, "thickness": 6 },
                         { "points": [[40, 40], [50, 40]] } ],
          "breakables": [
            { "lines": [ { "points": [[700, 550], [700, 650]] }, { "points": [[900, 550], [900, 650]] } ] },
            { "lines": [ { "points": [[1, 1], [2, 2]] } ] }
          ],
          "decorations": [ { "points": [[50, 50], [60, 50], [60, 60]], "thickness": 3 } ],
          "specialObjects": [
            { "lines": [ { "points": [[5, 5], [6, 6]] } ], "speedX": 0.5, "gravity": 20, "name": "m" },
            { "lines": [ { "points": [[5, 5], [6, 6]] } ],
              "path": { "offsets": [[100, -50], [0, 200]], "speed": 0.75, "loop": true }, "spin": 1 },
            { "lines": [ { "points": [[5, 5], [6, 6], [5, 6]], "closed": true } ],
              "ricochet": { "angle": 30, "speed": 1.5, "timeToLive": 12.5 }, "spin": 2 },
            { "lines": [ { "points": [[50, 50], [70, 50], [70, 70]], "closed": true } ],
              "path": { "offsets": [[100, 0]], "speed": 0.5 },
              "ejector": { "angle": 45, "speed": 1.25, "period": 1.5, "timeToLive": 4 }, "spin": 0.5 }
          ]
        })";
    }
    checkLoadAndSave(file.path());
}

TEST_CASE("The editor loads and saves amaze's levels without changing them")
{
    const std::filesystem::path dir(AMAZE_DATA_DIR);
    if (!std::filesystem::exists(dir)) {
        SKIP("amaze isn't alongside, at " << dir);
    }
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        if (entry.path().extension() == ".lvl") {
            checkLoadAndSave(entry.path().string());
        }
    }
}

TEST_CASE("The editor's example level loads and saves without changing")
{
    checkLoadAndSave(SOURCE_DIR "/example.lvl");
}

namespace {

// A level with a closed square of walls, (100, 100) to (300, 300)
const char* SQUARE_LEVEL = R"({
  "formatVersion": 2,
  "title": "Square",
  "walls": [ { "points": [[100, 100], [300, 100], [300, 300], [100, 300]], "closed": true } ]
})";

// The (normalised) wall segments of the level, as saved
std::vector<levelformat::Segment> wallsOf(Level& level)
{
    TempFile file("walls.lvl");
    level.save(file.path());
    return normalised(segmentsOf(levelformat::read(file.path()).walls));
}

std::vector<levelformat::Segment> segments(std::vector<std::array<int, 4>> lines)
{
    std::vector<levelformat::Segment> result;
    for (const auto& [x0, y0, x1, y1] : lines) {
        result.push_back({ { double(x0), double(y0) }, { double(x1), double(y1) } });
    }
    return normalised(result);
}

} // namespace

TEST_CASE("Lines in a closed shape can be edited individually")
{
    TempFile file("square.lvl");
    {
        std::ofstream out(file.path());
        out << SQUARE_LEVEL;
    }
    Level level;
    level.load(file.path());
    level.setSnapMode(SnapMode::NONE);
    const float zoom = 1.0f;

    SECTION("Select is the default mode")
    {
        CHECK(level.mode() == Mode::EDIT);
    }

    SECTION("Deleting one line leaves the others")
    {
        level.deleteLineAt({ 200, 101 }, zoom);
        CHECK(
            wallsOf(level)
            == segments(
                { { 300, 100, 300, 300 }, { 300, 300, 100, 300 }, { 100, 300, 100, 100 } }));
        level.undo();
        CHECK(wallsOf(level).size() == 4);
    }

    SECTION("Splitting a line adds a vertex, which can be dragged")
    {
        REQUIRE(level.canSplitLineAt({ 200, 102 }, zoom));
        level.splitLineAt({ 200, 102 }, zoom);
        CHECK(
            wallsOf(level)
            == segments(
                { { 100, 100, 200, 100 },
                  { 200, 100, 300, 100 },
                  { 300, 100, 300, 300 },
                  { 300, 300, 100, 300 },
                  { 100, 300, 100, 100 } }));
        // Can't split at a vertex
        CHECK_FALSE(level.canSplitLineAt({ 200, 100 }, zoom));

        const auto vertex = level.vertexAt({ 201, 101 }, zoom, false);
        REQUIRE(vertex.has_value());
        CHECK(*vertex == QPointF(200, 100));
        level.beginVertexDrag(*vertex);
        level.moveVertex({ 210, 50 });
        level.moveVertex({ 200, 40 });
        level.endTransform();
        CHECK(
            wallsOf(level)
            == segments(
                { { 100, 100, 200, 40 },
                  { 200, 40, 300, 100 },
                  { 300, 100, 300, 300 },
                  { 300, 300, 100, 300 },
                  { 100, 300, 100, 100 } }));
        // The drag undoes in one go
        level.undo();
        CHECK(wallsOf(level).size() == 5);
        CHECK(level.vertexAt({ 200, 100 }, zoom, false).has_value());

        SECTION("Joining the lines at a vertex removes it")
        {
            REQUIRE(level.canJoinLinesAt({ 200, 100 }, zoom));
            level.joinLinesAt({ 200, 100 }, zoom);
            CHECK(
                wallsOf(level)
                == segments(
                    { { 100, 100, 300, 100 },
                      { 300, 100, 300, 300 },
                      { 300, 300, 100, 300 },
                      { 100, 300, 100, 100 } }));
        }
    }

    SECTION("Dragging a vertex onto its neighbour removes the line between them")
    {
        level.beginVertexDrag({ 300, 100 });
        level.moveVertex({ 300, 300 });
        level.endTransform();
        CHECK(
            wallsOf(level)
            == segments(
                { { 100, 100, 300, 300 }, { 300, 300, 100, 300 }, { 100, 300, 100, 100 } }));
    }

    SECTION("Lines can't be joined where more than two meet")
    {
        level.changeMode(Mode::LINE);
        level.leftClicked({ 100, 100 }, zoom, false, false);
        level.mouseMoved({ 200, 200 });
        level.leftClicked({ 200, 200 }, zoom, false, false);
        level.finishCurrentLine();
        CHECK_FALSE(level.canJoinLinesAt({ 100, 100 }, zoom));
        CHECK(level.canJoinLinesAt({ 300, 300 }, zoom));
    }
}

TEST_CASE("Items can be placed directly, as from the context menu")
{
    Level level;
    level.changeMode(Mode::LINE);
    level.placeShip({ 100, 200 });
    CHECK(level.mode() == Mode::EDIT);
    CHECK(level.selectionBounds()->center() == QPointF(100, 200));
    level.placeExit({ 300, 400 });
    CHECK(level.selectionBounds()->center() == QPointF(300, 400));
    level.addFuel({ 500, 600 });
    level.addFuel({ 500, 600 }); // adds, rather than removing what's there

    TempFile file("placed.lvl");
    level.save(file.path());
    const auto saved = levelformat::read(file.path());
    REQUIRE(saved.ship.has_value());
    CHECK(saved.ship->x == 100);
    CHECK(saved.ship->y == 200);
    REQUIRE(saved.exit.has_value());
    CHECK(saved.exit->x == 300);
    CHECK(saved.exit->y == 400);
    CHECK(saved.fuel.size() == 2);
}

TEST_CASE("A special object's path can be set where clicked, dragged, and turns with the object")
{
    TempFile square("path_square.lvl");
    {
        // A 100 x 100 square centred on (250, 250)
        std::ofstream out(square.path());
        out << R"({ "formatVersion": 2,
                    "walls": [ { "points": [[200, 200], [300, 200], [300, 300], [200, 300]], "closed": true } ] })";
    }
    Level level;
    level.load(square.path());
    level.changeMode(Mode::EDIT);
    level.selectAll();
    level.convertSelectionToSpecialObject();
    REQUIRE(level.selectedSpecialObject().has_value());

    // Bouncing within a box is replaced by the path
    SpecialObject motion = *level.selectedSpecialObject();
    motion.xDelta = 1;
    motion.xMaxDifference = 50;
    level.setSelectedSpecialObjectMotion(motion);
    level.setPathEndAt({ 450, 251.4 });
    auto m = *level.selectedSpecialObject();
    CHECK(m.pathOffsets == std::vector<QPointF> { { 200, 1 } });
    CHECK(m.pathSpeed > 0);
    CHECK(m.xDelta == 0);
    CHECK(m.xMaxDifference == 0);
    CHECK(level.selectedPathPoints() == std::vector<QPointF> { { 450, 251 } });

    level.addPathPointAt({ 250, 450 });
    CHECK(level.pathPointAt({ 452, 250 }, 1) == 0);
    CHECK(level.pathPointAt({ 250, 448 }, 1) == 1);
    CHECK_FALSE(level.pathPointAt({ 350, 350 }, 1).has_value());

    // Dragging snaps to whole grid squares
    level.setSnapMode(SnapMode::GRID);
    level.beginPathPointDrag(0);
    level.movePathPoint({ 380, 170 });
    level.endTransform();
    CHECK(
        level.selectedSpecialObject()->pathOffsets
        == std::vector<QPointF> { { 150, -100 }, { 0, 200 } });

    // Moving the object leaves its path the same relative to it; turning it turns the path
    level.nudgeSelection(10, 0);
    CHECK(level.selectedPathPoints()[0] == QPointF(410, 150));
    level.beginTransform();
    level.rotateSelection(90, level.selectionBounds()->center());
    level.endTransform();
    CHECK(
        level.selectedSpecialObject()->pathOffsets
        == std::vector<QPointF> { { 100, 150 }, { -200, 0 } });

    TempFile file("path.lvl");
    level.save(file.path());
    const auto saved = levelformat::read(file.path());
    REQUIRE(saved.specialObjects.size() == 1);
    REQUIRE(saved.specialObjects[0].path.has_value());
    CHECK(
        saved.specialObjects[0].path->offsets
        == std::vector<levelformat::Point> { { 100, 150 }, { -200, 0 } });
    CHECK(saved.specialObjects[0].speedX == 0);

    level.removePathPoint(1);
    level.removePathPoint(0);
    CHECK(level.selectedSpecialObject()->pathOffsets.empty());
    level.undo();
    level.selectAll(); // undo clears the selection
    REQUIRE(level.selectedSpecialObject().has_value());
    CHECK(level.selectedSpecialObject()->pathOffsets.size() == 1);
}

TEST_CASE(
    "A special object can eject ricochets, as well as moving, and its direction turns with it")
{
    TempFile square("ejector_square.lvl");
    {
        // A 100 x 100 square centred on (250, 250)
        std::ofstream out(square.path());
        out << R"({ "formatVersion": 2,
                    "walls": [ { "points": [[200, 200], [300, 200], [300, 300], [200, 300]], "closed": true } ] })";
    }
    Level level;
    level.load(square.path());
    level.changeMode(Mode::EDIT);
    level.selectAll();
    level.convertSelectionToSpecialObject();
    REQUIRE(level.selectedSpecialObject().has_value());
    level.setPathEndAt({ 450, 250 });

    SpecialObject motion = *level.selectedSpecialObject();
    motion.ejects = true;
    motion.ejectAngle = 80;
    motion.ejectSpeed = 1.5;
    motion.ejectPeriod = 3;
    motion.ejectTimeToLive = 6;
    level.setSelectedSpecialObjectMotion(motion);
    // It still follows its path
    CHECK_FALSE(level.selectedSpecialObject()->pathOffsets.empty());

    // Turning it 90 degrees clockwise turns its direction too
    level.beginTransform();
    level.rotateSelection(90, level.selectionBounds()->center());
    level.endTransform();
    CHECK(level.selectedSpecialObject()->ejectAngle == 350);

    TempFile file("ejector.lvl");
    level.save(file.path());
    auto saved = levelformat::read(file.path());
    REQUIRE(saved.specialObjects.size() == 1);
    CHECK(saved.specialObjects[0].path.has_value());
    CHECK(saved.specialObjects[0].ejector == levelformat::Ejector { 350, 1.5, 3, 6 });

    // A ricochet can't eject ricochets
    motion = *level.selectedSpecialObject();
    motion.ricochets = true;
    motion.ricochetSpeed = 1;
    level.setSelectedSpecialObjectMotion(motion);
    CHECK_FALSE(level.selectedSpecialObject()->ejects);
    level.save(file.path());
    saved = levelformat::read(file.path());
    CHECK(saved.specialObjects[0].ricochet.has_value());
    CHECK_FALSE(saved.specialObjects[0].ejector.has_value());
}

TEST_CASE("A special object can ricochet, replacing other motion, and its direction turns with it")
{
    TempFile square("ricochet_square.lvl");
    {
        // A 100 x 100 square centred on (250, 250)
        std::ofstream out(square.path());
        out << R"({ "formatVersion": 2,
                    "walls": [ { "points": [[200, 200], [300, 200], [300, 300], [200, 300]], "closed": true } ] })";
    }
    Level level;
    level.load(square.path());
    level.changeMode(Mode::EDIT);
    level.selectAll();
    level.convertSelectionToSpecialObject();
    REQUIRE(level.selectedSpecialObject().has_value());
    level.setPathEndAt({ 450, 250 });
    REQUIRE_FALSE(level.selectedSpecialObject()->pathOffsets.empty());

    SpecialObject motion = *level.selectedSpecialObject();
    motion.ricochets = true;
    motion.ricochetAngle = 80;
    motion.ricochetSpeed = 2;
    motion.timeToLive = 5;
    level.setSelectedSpecialObjectMotion(motion);
    CHECK(level.selectedSpecialObject()->pathOffsets.empty());

    // Turning it 90 degrees clockwise turns its direction too
    level.beginTransform();
    level.rotateSelection(90, level.selectionBounds()->center());
    level.endTransform();
    CHECK(level.selectedSpecialObject()->ricochetAngle == 350);

    TempFile file("ricochet.lvl");
    level.save(file.path());
    const auto saved = levelformat::read(file.path());
    REQUIRE(saved.specialObjects.size() == 1);
    CHECK_FALSE(saved.specialObjects[0].path.has_value());
    CHECK(saved.specialObjects[0].ricochet == levelformat::Ricochet { 350, 2, 5 });

    // Giving it a path stops it ricocheting
    level.setPathEndAt({ 450, 250 });
    CHECK_FALSE(level.selectedSpecialObject()->ricochets);
    level.save(file.path());
    CHECK_FALSE(levelformat::read(file.path()).specialObjects[0].ricochet.has_value());
}

TEST_CASE("A standard ricochet object can be placed with a click, and edited like any other")
{
    Level level;
    level.changeMode(Mode::RICOCHET);
    level.leftClicked({ 400, 500 }, 1.f, false, false);
    CHECK(level.mode() == Mode::EDIT);
    auto object = level.selectedSpecialObject();
    REQUIRE(object.has_value());
    CHECK(object->ricochets);
    CHECK(object->ricochetSpeed > 0);
    CHECK(object->lines.size() == 8);
    // A third of the ship's width (24) across, centred where clicked
    CHECK(level.selectionBounds() == QRectF(396, 496, 8, 8));

    SpecialObject motion = *object;
    motion.ricochetAngle = 45;
    motion.ricochetSpeed = 3;
    level.setSelectedSpecialObjectMotion(motion);

    // Kept on the map
    level.placeRicochetObject({ 1, Level::MAP_SIZE });
    CHECK(level.selectionBounds() == QRectF(0, Level::MAP_SIZE - 8, 8, 8));

    TempFile file("ricochet_placed.lvl");
    level.save(file.path());
    const auto saved = levelformat::read(file.path());
    REQUIRE(saved.specialObjects.size() == 2);
    CHECK(saved.specialObjects[0].ricochet == levelformat::Ricochet { 45, 3, 0 });
    CHECK(saved.specialObjects[1].ricochet.has_value());
}

TEST_CASE("A standard ejector can be placed with a click, and edited like any other")
{
    Level level;
    level.changeMode(Mode::EJECTOR);
    level.leftClicked({ 400, 500 }, 1.f, false, false);
    CHECK(level.mode() == Mode::EDIT);
    auto object = level.selectedSpecialObject();
    REQUIRE(object.has_value());
    CHECK(object->ejects);
    CHECK_FALSE(object->ricochets);
    CHECK(object->ejectAngle == 0);
    // A tube on a base, closed
    CHECK(object->lines.size() == 8);
    // Three times the size of a ricochet object, centred where clicked
    CHECK(level.selectionBounds() == QRectF(388, 488, 24, 24));

    // Kept on the map
    level.placeEjector({ Level::MAP_SIZE, 0 });
    CHECK(level.selectionBounds() == QRectF(Level::MAP_SIZE - 24, 0, 24, 24));
    SpecialObject motion = *level.selectedSpecialObject();
    motion.ejectPeriod = 5;
    level.setSelectedSpecialObjectMotion(motion);

    TempFile file("ejector_placed.lvl");
    level.save(file.path());
    const auto saved = levelformat::read(file.path());
    REQUIRE(saved.specialObjects.size() == 2);
    CHECK(saved.specialObjects[0].ejector == levelformat::Ejector { 0, 1, 2, 0 });
    CHECK(saved.specialObjects[1].ejector == levelformat::Ejector { 0, 1, 5, 0 });
    CHECK_FALSE(saved.specialObjects[1].ricochet.has_value());
}

TEST_CASE("Several selected special objects' motion can be set at once, as one undo step")
{
    Level level;
    level.placeRicochetObject({ 100, 100 });
    level.placeEjector({ 500, 500 });
    level.changeMode(Mode::EDIT);
    level.selectAll();
    CHECK_FALSE(level.selectedSpecialObject().has_value()); // not exactly one
    auto objects = level.selectedSpecialObjects();
    REQUIRE(objects.size() == 2);
    CHECK(objects[0].ricochets);
    CHECK(objects[1].ejects);

    objects[0].gravity = 20;
    objects[1].gravity = 20;
    objects[1].ejectPeriod = 7;
    // The lines aren't changed
    objects[1].lines.clear();
    level.setSelectedSpecialObjectsMotion(objects);
    auto changed = level.selectedSpecialObjects();
    CHECK(changed[0].gravity == 20);
    CHECK(changed[0].ricochets);
    CHECK(changed[1].gravity == 20);
    CHECK(changed[1].ejectPeriod == 7);
    CHECK(changed[1].lines.size() == 8);

    // The wrong number of objects is ignored
    level.setSelectedSpecialObjectsMotion({ objects[0] });
    CHECK(level.selectedSpecialObjects()[1].ejectPeriod == 7);

    level.undo();
    level.selectAll();
    changed = level.selectedSpecialObjects();
    REQUIRE(changed.size() == 2);
    CHECK(changed[0].gravity == 0);
    CHECK(changed[1].gravity == 0);
    CHECK(changed[1].ejectPeriod == 2);
}

TEST_CASE("Selected lines can be made decorations and back again")
{
    TempFile square("convert_square.lvl");
    {
        std::ofstream out(square.path());
        out << R"({ "formatVersion": 2,
                    "walls": [ { "points": [[200, 200], [300, 200], [300, 300], [200, 300]], "closed": true } ],
                    "breakables": [ { "lines": [ { "points": [[500, 500], [600, 500]] } ] } ] })";
    }
    Level level;
    level.load(square.path());
    level.changeMode(Mode::EDIT);
    level.selectOnlyItemAt({ 250, 200 }, 1, false); // the whole square
    CHECK(level.canConvertSelectionToDecoration());
    CHECK_FALSE(level.canConvertSelectionToWalls());

    level.convertSelectionToDecoration();
    CHECK_FALSE(level.canConvertSelectionToDecoration());
    CHECK(level.canConvertSelectionToWalls());
    TempFile file("converted.lvl");
    level.save(file.path());
    auto saved = levelformat::read(file.path());
    CHECK(saved.walls.empty());
    REQUIRE(saved.decorations.size() == 1);
    CHECK(saved.decorations[0].closed);
    CHECK(saved.decorations[0].points.size() == 4);
    CHECK(saved.breakables.size() == 1);

    // Back to walls, along with the breakable line
    level.selectAll();
    level.convertSelectionToWalls();
    level.save(file.path());
    saved = levelformat::read(file.path());
    CHECK(saved.decorations.empty());
    CHECK(saved.breakables.empty());
    CHECK(saved.walls.size() == 2);

    level.undo();
    level.save(file.path());
    saved = levelformat::read(file.path());
    CHECK(saved.decorations.size() == 1);
    CHECK(saved.breakables.size() == 1);
    CHECK(saved.walls.empty());
}

TEST_CASE("Soft walls load as soft walls and save to softWalls, apart from ordinary walls")
{
    TempFile file("soft_walls.lvl");
    {
        std::ofstream out(file.path());
        out << R"({ "formatVersion": 2,
                    "walls": [ { "points": [[100, 100], [200, 100]] } ],
                    "softWalls": [
                      { "points": [[300, 300], [400, 300], [400, 400]], "closed": true, "thickness": 4 },
                      { "points": [[500, 500], [600, 500]] } ] })";
    }
    const levelformat::LevelData original = levelformat::read(file.path());
    Level level;
    level.load(file.path());
    TempFile savedFile("soft_walls_saved.lvl");
    level.save(savedFile.path());
    const levelformat::LevelData saved = levelformat::read(savedFile.path());

    CHECK(normalised(segmentsOf(saved.walls)) == normalised(segmentsOf(original.walls)));
    CHECK(normalised(segmentsOf(saved.softWalls)) == normalised(segmentsOf(original.softWalls)));
    REQUIRE(saved.softWalls.size() == 2);
    const auto closed = std::find_if(saved.softWalls.begin(), saved.softWalls.end(), [](auto& p) {
        return p.closed;
    });
    REQUIRE(closed != saved.softWalls.end());
    CHECK(closed->points.size() == 3);
    CHECK(closed->thickness == 4);
    CHECK(saved.decorations.empty());
    CHECK(saved.breakables.empty());

    // The loaded soft walls are soft in the editor, so can only be made ordinary
    level.selectAll();
    CHECK(level.canConvertSelectionToSoftWalls()); // the ordinary wall
    level.selectOnlyItemAt({ 550, 500 }, 1, false);
    CHECK_FALSE(level.canConvertSelectionToSoftWalls());
    CHECK(level.canConvertSelectionToWalls());
}

TEST_CASE("Soft walls are drawn like walls, and saved as soft walls")
{
    Level level;
    level.setSnapMode(SnapMode::NONE);
    const float zoom = 1.0f;
    auto click = [&](QPointF pos) {
        level.mouseMoved(pos);
        level.leftClicked(pos, zoom, false, false);
    };

    // A closed triangle of soft walls
    level.changeMode(Mode::SOFT_WALL);
    click({ 100, 100 });
    click({ 200, 100 });
    click({ 200, 200 });
    click({ 100, 100 });
    level.finishCurrentLine();
    // Then an ordinary wall, which mustn't be soft
    level.changeMode(Mode::LINE);
    click({ 500, 500 });
    click({ 600, 500 });
    level.finishCurrentLine();

    TempFile file("drawn_soft_walls.lvl");
    level.save(file.path());
    const levelformat::LevelData saved = levelformat::read(file.path());
    CHECK(normalised(segmentsOf(saved.walls)) == segments({ { 500, 500, 600, 500 } }));
    CHECK(
        normalised(segmentsOf(saved.softWalls))
        == segments({ { 100, 100, 200, 100 }, { 200, 100, 200, 200 }, { 200, 200, 100, 100 } }));
    REQUIRE(saved.softWalls.size() == 1);
    CHECK(saved.softWalls[0].closed);
    CHECK_FALSE(saved.softWalls[0].thickness.has_value()); // the default, as for walls

    // Loading that gives the same level back
    TempFile again("drawn_soft_walls_again.lvl");
    {
        Level reloaded;
        reloaded.load(file.path());
        reloaded.save(again.path());
    }
    CHECK(readFile(file.path()) == readFile(again.path()));
}

TEST_CASE("Selected walls can be switched between ordinary and soft")
{
    TempFile square("soft_square.lvl");
    {
        std::ofstream out(square.path());
        out << SQUARE_LEVEL;
    }
    Level level;
    level.load(square.path());
    const float zoom = 1.0f;
    level.selectOnlyItemAt({ 200, 100 }, zoom, false); // the whole square
    CHECK(level.canConvertSelectionToSoftWalls());
    CHECK_FALSE(level.canConvertSelectionToWalls());

    level.convertSelectionToSoftWalls();
    CHECK_FALSE(level.canConvertSelectionToSoftWalls());
    CHECK(level.canConvertSelectionToWalls());
    TempFile file("soft_converted.lvl");
    level.save(file.path());
    auto saved = levelformat::read(file.path());
    CHECK(saved.walls.empty());
    REQUIRE(saved.softWalls.size() == 1);
    CHECK(saved.softWalls[0].closed);
    CHECK(saved.softWalls[0].points.size() == 4);

    // Soft walls become decorations, and back, like any wall
    level.convertSelectionToDecoration();
    level.save(file.path());
    saved = levelformat::read(file.path());
    CHECK(saved.softWalls.empty());
    CHECK(saved.decorations.size() == 1);
    level.undo(); // which clears the selection
    level.selectAll();

    // Back to ordinary walls
    level.convertSelectionToWalls();
    level.save(file.path());
    saved = levelformat::read(file.path());
    CHECK(saved.softWalls.empty());
    CHECK(saved.walls.size() == 1);
    level.undo();
    CHECK(wallsOf(level).empty());
    level.save(file.path());
    CHECK(levelformat::read(file.path()).softWalls.size() == 1);

    SECTION("A soft wall and an ordinary wall can't be joined where they meet")
    {
        level.selectAll();
        level.convertSelectionToWalls();
        level.selectOnlyItemAt({ 200, 100 }, zoom, true); // just the top line
        level.convertSelectionToSoftWalls();
        CHECK_FALSE(level.canJoinLinesAt({ 100, 100 }, zoom));
        CHECK(level.canJoinLinesAt({ 300, 300 }, zoom));
        level.save(file.path());
        saved = levelformat::read(file.path());
        CHECK(normalised(segmentsOf(saved.softWalls)) == segments({ { 100, 100, 300, 100 } }));
        CHECK(saved.walls.size() == 1);
        CHECK_FALSE(saved.walls[0].closed);
    }
}

TEST_CASE("The introduction can be set, undone and saved")
{
    TempFile file("introduction.lvl");
    Level level;
    level.setIntroduction("<p>Hello</p>");
    CHECK(level.isDirty());
    level.save(file.path());
    CHECK(levelformat::read(file.path()).introduction == "<p>Hello</p>");

    level.setIntroduction("Changed");
    CHECK(level.isDirty());
    level.undo();
    CHECK(level.introduction() == "<p>Hello</p>");
    CHECK_FALSE(level.isDirty());
}

TEST_CASE("The ship's starting angle can be set exactly, undone and saved")
{
    Level level;
    CHECK_FALSE(level.shipRotation().has_value());
    level.setShipRotation(45); // no ship yet: nothing happens
    CHECK_FALSE(level.canUndo());

    level.placeShip({ 100, 200 });
    CHECK(level.isShipAt({ 100, 200 }, 1.0f));
    CHECK(level.shipRotation() == 0u);
    level.setShipRotation(37);
    CHECK(level.shipRotation() == 37u);
    level.setShipRotation(-90); // clockwise, stored anticlockwise
    CHECK(level.shipRotation() == 270u);
    level.setShipRotation(450);
    CHECK(level.shipRotation() == 90u);

    TempFile file("ship_angle.lvl");
    level.save(file.path());
    REQUIRE(levelformat::read(file.path()).ship.has_value());
    CHECK(levelformat::read(file.path()).ship->rotation == 90);

    level.undo();
    CHECK(level.shipRotation() == 270u);
}
