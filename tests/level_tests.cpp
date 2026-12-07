// Level format tests: tile orientation math and rendering, collision built from
// tile behaviors, loading levels/test.json, load errors, hot reload, music
// and the time limit.

#include <SFML/Audio/Music.hpp>
#include <SFML/Graphics.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <json.hpp>

#include "assets.h"
#include "backgroundlayer.h"
#include "filewatcher.h"
#include "game.h"
#include "level.h"
#include "musicplayer.h"
#include "player.h"
#include "project.h"
#include "qblock.h"
#include "sineqblock.h"
#include "solid.h"
#include "tilecollision.h"
#include "tilemaplayer.h"
#include "tiles.h"
#include "walker.h"

#include "harness.h"

using namespace test;

namespace
{
    constexpr int TILE = 16;

    // All 8 orientations, in a fixed order.
    const std::uint32_t ORIENTATIONS[8] = {
        0,
        Tile::MIRROR,
        Tile::FLIP,
        Tile::MIRROR | Tile::FLIP,
        Tile::ROTATE,
        Tile::ROTATE | Tile::MIRROR,
        Tile::ROTATE | Tile::FLIP,
        Tile::ROTATE | Tile::MIRROR | Tile::FLIP,
    };

    std::string orientationName(std::uint32_t orientation)
    {
        std::string name;
        if (orientation & Tile::ROTATE)
            name += "rotate ";
        if (orientation & Tile::MIRROR)
            name += "mirror ";
        if (orientation & Tile::FLIP)
            name += "flip ";
        return name.empty() ? "none" : name.substr(0, name.size() - 1);
    }

    bool near(sf::Vector2f a, sf::Vector2f b)
    {
        return std::abs(a.x - b.x) < 0.001f && std::abs(a.y - b.y) < 0.001f;
    }

    // ------------------------------------------------------------ tile math

    void testTileTransform()
    {
        const float size = TILE;
        // What each flag does to a point on its own.
        check(near(Tile::transform({ 3, 5 }, Tile::make(0, Tile::MIRROR), size), { 13, 5 }), "mirror flips x");
        check(near(Tile::transform({ 3, 5 }, Tile::make(0, Tile::FLIP), size), { 3, 11 }), "flip flips y");
        // Clockwise: the top-left corner goes to the top-right.
        check(near(Tile::transform({ 0, 0 }, Tile::make(0, Tile::ROTATE), size), { 16, 0 }), "rotate is clockwise");
        check(near(Tile::transform({ 3, 5 }, Tile::make(0, Tile::ROTATE), size), { 11, 3 }), "rotate (3,5)");
        // Order: rotate, then mirror. Top-left -> (rotate) top-right -> (mirror) top-left.
        check(near(Tile::transform({ 0, 0 }, Tile::make(0, Tile::ROTATE | Tile::MIRROR), size), { 0, 0 }),
            "rotate+mirror keeps the top-left corner (a transpose)");

        std::set<std::vector<long>> distinct;
        for (std::uint32_t orientation : ORIENTATIONS)
        {
            std::uint32_t value = Tile::make(7, orientation);
            check(Tile::index(value) == 7, "%s: index survives the flags", orientationName(orientation).c_str());
            check(!Tile::isEmpty(value), "%s: not empty", orientationName(orientation).c_str());

            std::vector<long> image;
            for (sf::Vector2f point : { sf::Vector2f(3, 5), sf::Vector2f(0, 0), sf::Vector2f(16, 9) })
            {
                sf::Vector2f placed = Tile::transform(point, value, size);
                check(near(Tile::inverseTransform(placed, value, size), point),
                    "%s: inverseTransform undoes transform for (%g,%g)", orientationName(orientation).c_str(),
                    point.x, point.y);
                image.push_back(std::lround(placed.x));
                image.push_back(std::lround(placed.y));
            }
            distinct.insert(image);
        }
        check(distinct.size() == 8, "the 8 orientations are all different (%zu distinct)", distinct.size());
        check(Tile::isEmpty(0) && Tile::isEmpty(Tile::MIRROR), "0 is empty, flags or not");
    }

    // ------------------------------------------------- orientation rendering

    // The source tile, oriented with plain image operations (independent of
    // Tile::transform): rotate clockwise, then mirror, then flip.
    std::vector<sf::Color> orientedPixels(const sf::Image& sheet, int index, int sheetColumns, std::uint32_t orientation)
    {
        std::vector<sf::Color> pixels(TILE * TILE);
        const unsigned left = static_cast<unsigned>((index % sheetColumns) * TILE);
        const unsigned top = static_cast<unsigned>((index / sheetColumns) * TILE);
        for (int y = 0; y < TILE; ++y)
            for (int x = 0; x < TILE; ++x)
                pixels[y * TILE + x] = sheet.getPixel({ left + static_cast<unsigned>(x), top + static_cast<unsigned>(y) });

        auto at = [](const std::vector<sf::Color>& p, int x, int y) { return p[y * TILE + x]; };
        std::vector<sf::Color> out(pixels.size());
        if (orientation & Tile::ROTATE)
        {
            for (int y = 0; y < TILE; ++y)
                for (int x = 0; x < TILE; ++x)
                    out[y * TILE + x] = at(pixels, y, TILE - 1 - x);
            pixels = out;
        }
        if (orientation & Tile::MIRROR)
        {
            for (int y = 0; y < TILE; ++y)
                for (int x = 0; x < TILE; ++x)
                    out[y * TILE + x] = at(pixels, TILE - 1 - x, y);
            pixels = out;
        }
        if (orientation & Tile::FLIP)
        {
            for (int y = 0; y < TILE; ++y)
                for (int x = 0; x < TILE; ++x)
                    out[y * TILE + x] = at(pixels, x, TILE - 1 - y);
            pixels = out;
        }
        return pixels;
    }

    nlohmann::json emptyRows(int columns, int rows)
    {
        return nlohmann::json(std::vector<std::vector<std::uint32_t>>(rows, std::vector<std::uint32_t>(columns, 0)));
    }

    // A minimal valid level: `columns` x `rows`, one ground-tileset layer.
    nlohmann::json levelData(int columns, int rows)
    {
        return {
            { "version", 1 },
            { "size", { columns, rows } },
            { "theme", "grass" },
            { "layers",
                { { { "name", "main" }, { "tileset", "ground" }, { "depth", 10 }, { "collides", true },
                      { "tiles", emptyRows(columns, rows) } },
                    { { "name", "objects" }, { "depth", 0 },
                        { "objects", { { { "type", "player_start" }, { "x", 8 }, { "y", 8 } } } } } } },

        };
    }

    // Draws every orientation of an asymmetric tile through the real
    // TilemapLayer and compares each 16x16 cell against the source tile
    // oriented by hand.
    void testTileOrientationRendering()
    {
        const TilesetInfo& tileset = Project::get().tileset("ground");
        // The ledge's top-left corner: rounded on one side only, so no two
        // orientations look alike.
        constexpr int INDEX = 0;
        sf::Image sheet;
        if (!check(sheet.loadFromFile(GetAssetDirectory(tileset.texturePath("grass"))), "load the grass sheet"))
            return;

        std::set<std::vector<std::uint32_t>> distinctExpected;
        for (std::uint32_t orientation : ORIENTATIONS)
        {
            std::vector<std::uint32_t> packed;
            for (const sf::Color& c : orientedPixels(sheet, INDEX, tileset.columns, orientation))
                packed.push_back(c.toInteger());
            distinctExpected.insert(packed);
        }
        check(distinctExpected.size() == 8, "test tile must look different in all 8 orientations (%zu)",
            distinctExpected.size());

        Game game;
        nlohmann::json data = levelData(8, 1);
        for (int i = 0; i < 8; ++i)
            data["layers"][0]["tiles"][0][i] = Tile::make(INDEX, ORIENTATIONS[i]);
        Level level(data, &game);

        TilemapLayer* layer = nullptr;
        for (auto& object : level.objects)
            if (auto* found = dynamic_cast<TilemapLayer*>(object.get()))
                layer = found;
        if (!check(layer != nullptr, "level has a tile layer"))
            return;

        sf::RenderTexture target({ 8 * TILE, TILE });
        target.setView(sf::View(sf::FloatRect({ 0, 0 }, { 8.0f * TILE, static_cast<float>(TILE) })));
        target.clear(sf::Color::Transparent);
        layer->draw(target, 1.0f);
        target.display();
        sf::Image frame = target.getTexture().copyToImage();

        for (int i = 0; i < 8; ++i)
        {
            std::vector<sf::Color> expected = orientedPixels(sheet, INDEX, tileset.columns, ORIENTATIONS[i]);
            int wrong = 0;
            for (int y = 0; y < TILE; ++y)
                for (int x = 0; x < TILE; ++x)
                {
                    sf::Color got = frame.getPixel({ static_cast<unsigned>(i * TILE + x), static_cast<unsigned>(y) });
                    sf::Color want = expected[y * TILE + x];
                    if (want.a == 0 ? got.a != 0 : got != want)
                        ++wrong;
                }
            check(wrong == 0, "%s: %d of 256 pixels differ from the hand-oriented tile",
                orientationName(ORIENTATIONS[i]).c_str(), wrong);
        }
    }

    // ----------------------------------------------------- tile collision

    // A synthetic project: tile 0 solid, 1 semisolid, 2 a one-way 45-degree
    // rise, 3 the same rise but solid below it.
    void loadSyntheticProject()
    {
        Project::load({
            { "tileSize", TILE },
            { "tilesets",
                { { "test",
                    { { "size", { 4, 1 } }, { "themes", { "plain" } },
                        { "behaviors",
                            { { "0", "solid" }, { "1", "semisolid" },
                                { "2", { { "surface", { 0, 16, 16, 0 } } } },
                                { "3", { { "surface", { 0, 16, 16, 0 } }, { "solid", true } } } } } } } } },
        });
    }

    struct Placed
    {
        int column, row;
        std::uint32_t value;
    };

    // Builds collision for the given tiles in a 10x10 layer.
    std::vector<const Solid*> collisionFor(Room& room, std::initializer_list<Placed> placed)
    {
        constexpr int SIZE = 10;
        std::vector<std::uint32_t> tiles(SIZE * SIZE, 0);
        for (const Placed& p : placed)
            tiles[p.row * SIZE + p.column] = p.value;
        const TilesetInfo& tileset = Project::get().tileset("test");
        auto* layer = room.create<TilemapLayer>(&room, tileset, "plain", SIZE, SIZE, tiles, TILE);
        int added = buildTileCollision(room, *layer, tileset);

        std::vector<const Solid*> solids;
        for (auto& object : room.objects)
            if (auto* solid = dynamic_cast<const Solid*>(object.get()))
                solids.push_back(solid);
        check(static_cast<int>(solids.size()) == added, "buildTileCollision's count (%d) matches the solids (%zu)",
            added, solids.size());
        return solids;
    }

    bool samePoints(const std::vector<sf::Vector2f>& got, std::vector<sf::Vector2f> want)
    {
        if (got.size() != want.size())
            return false;
        for (const auto& point : got)
        {
            auto found = std::find_if(want.begin(), want.end(), [&](sf::Vector2f w) { return near(w, point); });
            if (found == want.end())
                return false;
            want.erase(found);
        }
        return true;
    }

    bool isLine(const Solid* solid, sf::Vector2f from, sf::Vector2f to)
    {
        return solid->shape == CollisionShape::Polyline && solid->points.size() == 2 &&
            near(solid->points[0], from) && near(solid->points[1], to);
    }

    void testTileCollision()
    {
        loadSyntheticProject();
        const auto S = [](int index, std::uint32_t orientation = 0) { return Tile::make(index, orientation); };

        {
            Room room;
            auto solids = collisionFor(room, { { 2, 3, S(0) }, { 3, 3, S(0) }, { 4, 3, S(0) },
                                                 { 2, 4, S(0) }, { 3, 4, S(0) }, { 4, 4, S(0) } });
            check(solids.size() == 1 && solids[0]->shape == CollisionShape::Rectangle && solids[0]->x == 32 &&
                    solids[0]->y == 48 && solids[0]->width == 48 && solids[0]->height == 32,
                "a 3x2 patch of solid tiles is one 48x32 rectangle at (32,48)");
            // Solid ignores orientation.
            Room rotated;
            check(collisionFor(rotated, { { 0, 0, S(0, Tile::ROTATE | Tile::FLIP) } }).size() == 1,
                "an oriented solid tile is still solid");
        }
        {
            Room room;
            auto solids = collisionFor(room, { { 1, 5, S(1) }, { 2, 5, S(1) }, { 3, 5, S(1) }, { 4, 5, S(1) } });
            check(solids.size() == 1 && isLine(solids[0], { 16, 80 }, { 80, 80 }),
                "4 semisolid tiles in a row are one 2-point line along their tops");
        }
        {
            Room room;
            auto solids = collisionFor(room, { { 1, 5, S(1, Tile::FLIP) }, { 2, 5, S(1, Tile::ROTATE) },
                                                 { 3, 5, S(2, Tile::FLIP) } });
            check(solids.empty(), "flipped / rotated one-way tiles whose top no longer faces up add nothing (%zu)",
                solids.size());
        }
        {
            // A 45-degree hill: two rising tiles, a peak, two mirrored ones, on a semisolid floor.
            Room room;
            auto solids = collisionFor(room, { { 0, 5, S(1) }, { 1, 4, S(2) }, { 2, 3, S(2) },
                                                 { 3, 3, S(2, Tile::MIRROR) }, { 4, 4, S(2, Tile::MIRROR) },
                                                 { 5, 5, S(1) } });
            bool ok = solids.size() == 1 && solids[0]->shape == CollisionShape::Polyline &&
                samePoints(solids[0]->points, { { 0, 80 }, { 16, 80 }, { 48, 48 }, { 80, 80 }, { 96, 80 } });
            check(ok, "floor + mirrored 45-degree hill chain into one polyline (0,80)(16,80)(48,48)(80,80)(96,80)");
            if (ok)
                check(near(solids[0]->points.front(), { 0, 80 }) && near(solids[0]->points.back(), { 96, 80 }),
                    "the hill polyline runs left to right");
        }
        {
            // Rotating a rising slope clockwise makes it fall; rotate+mirror rises again.
            Room room;
            auto solids = collisionFor(room, { { 0, 0, S(2, Tile::ROTATE) } });
            check(solids.size() == 1 && isLine(solids[0], { 0, 0 }, { 16, 16 }), "rotated rise becomes a fall");
            Room other;
            solids = collisionFor(other, { { 0, 0, S(2, Tile::ROTATE | Tile::MIRROR) } });
            check(solids.size() == 1 && isLine(solids[0], { 0, 16 }, { 16, 0 }),
                "rotate+mirror is a transpose, which leaves a 45-degree rise as it was");
        }
        {
            Room room;
            auto solids = collisionFor(room, { { 1, 1, S(3) } });
            check(solids.size() == 1 && solids[0]->shape == CollisionShape::Polygon &&
                    samePoints(solids[0]->points, { { 16, 32 }, { 32, 32 }, { 32, 16 } }),
                "a solid surface is the triangle under its line");
            Room flipped;
            solids = collisionFor(flipped, { { 1, 1, S(3, Tile::FLIP) } });
            check(solids.size() == 1 && solids[0]->shape == CollisionShape::Polygon &&
                    samePoints(solids[0]->points, { { 16, 16 }, { 32, 16 }, { 32, 32 } }),
                "a flipped solid surface is a ceiling triangle");
        }

        Project::reload();
    }

    // ---------------------------------------------------------- the level

    float feetAfterDrop(Level& level, float x, float fromY, int ticks = 90)
    {
        level.player->x = level.player->xPrevious = x;
        level.player->y = level.player->yPrevious = fromY;
        level.player->hspd = level.player->vspd = 0.0f;
        for (int i = 0; i < ticks; ++i)
            level.step();
        return level.player->y + level.player->collider.position.y + level.player->collider.size.y;
    }

    void testTestLevelLoads()
    {
        Game game;
        Level level(GetAssetDirectory("levels/test.json"), &game);
        check(level.width == 96 * TILE && level.height == 28 * TILE, "size 96x28 tiles (%d x %d px)", level.width,
            level.height);
        check(level.bgColor == sf::Color(0xf8, 0xe0, 0xb0), "background color");
        check(level.player && level.player->x == 48.0f && level.player->y == 400.0f, "player at player_start");

        // (Other layers and the theme change as the level is edited; the ground stays.)
        int qblocks = 0, sines = 0, layers = 0;
        for (auto& object : level.objects)
        {
            if (dynamic_cast<SineQBlock*>(object.get()))
                ++sines;
            else if (dynamic_cast<QBlock*>(object.get()))
                ++qblocks;
            else if (auto* layer = dynamic_cast<TilemapLayer*>(object.get()))
                layers += layer->depth == 10 && layer->tilesetName == "ground" ? 1 : 0;
        }
        check(qblocks == 2 && sines == 1 && layers == 1, "2 q-blocks, 1 sine block, 1 ground layer (%d %d %d)", qblocks,
            sines, layers);

        // Stand on the generated collision.
        check(feetAfterDrop(level, 100.0f, 300.0f) == 400.0f, "lands on the ground top at y 400");
        // Hill: rises from (304,400) to (368,336), then falls to (432,400).
        // Steep slopes auto-walk the player downhill, so check where he
        // lands, not where he ends up.
        auto hill = [](float x) { return x < 368.0f ? 400.0f - (x - 304.0f) : 336.0f + (x - 368.0f); };
        for (float dropX : { 320.0f, 352.0f, 384.0f, 416.0f })
        {
            level.player->x = level.player->xPrevious = dropX;
            level.player->y = level.player->yPrevious = hill(dropX) - 24.0f;
            level.player->hspd = level.player->vspd = 0.0f;
            bool landed = false;
            float feet = 0.0f;
            for (int i = 0; i < 40 && !landed; ++i)
            {
                level.step();
                feet = level.player->y;
                landed = level.player->isOnFloor();
            }
            check(landed && std::abs(feet - hill(level.player->x)) <= 1.0f,
                "dropped at x %.0f: landed %d at x %.2f feet %.2f, hill there is %.2f", dropX, landed,
                level.player->x, feet, hill(level.player->x));
        }
        // Semisolid ledge, top at row 21: land on it from above, jump through it from below.
        check(feetAfterDrop(level, 584.0f, 300.0f) == 336.0f, "lands on the ledge top at y 336");
        level.player->x = level.player->xPrevious = 584.0f;
        level.player->y = level.player->yPrevious = 400.0f;
        level.player->vspd = -8.0f;
        bool passedThrough = false;
        for (int i = 0; i < 40; ++i)
        {
            level.step();
            passedThrough = passedThrough || level.player->y < 336.0f;
        }
        check(passedThrough, "jumps up through the semisolid ledge");
        for (int i = 0; i < 60; ++i)
            level.step();
        check(level.player->y == 336.0f, "and lands on top of it (feet %.2f)", level.player->y);
    }

    void testLevelErrors()
    {
        Game game;
        auto fails = [&](nlohmann::json data, const char* expectInMessage, const char* what)
        {
            try
            {
                Level level(data, &game);
                check(false, "%s: loaded without an error", what);
            }
            catch (const std::exception& error)
            {
                check(std::string(error.what()).find(expectInMessage) != std::string::npos,
                    "%s: error '%s' should mention '%s'", what, error.what(), expectInMessage);
            }
        };

        nlohmann::json data = levelData(4, 3);
        data["version"] = 2;
        fails(data, "version", "wrong version");

        data = levelData(4, 3);
        data["layers"][0]["tiles"].erase(0);
        fails(data, "rows", "too few rows");

        data = levelData(4, 3);
        data["layers"][0]["tiles"][1].push_back(0);
        fails(data, "row 1", "row too long");

        data = levelData(4, 3);
        data["layers"][0]["tileset"] = "nope";
        fails(data, "nope", "unknown tileset");

        data = levelData(4, 3);
        data["layers"][0]["theme"] = "plaid";
        fails(data, "plaid", "unknown theme");

        // A tileset without the level's theme falls back to its first theme.
        data = levelData(4, 3);
        data["layers"][0]["tileset"] = "props";
        try
        {
            Level level(data, &game);
            TilemapLayer* layer = nullptr;
            for (auto& object : level.objects)
                if (auto* found = dynamic_cast<TilemapLayer*>(object.get()))
                    layer = found;
            check(layer && layer->theme == "default", "props layer in a grass level uses theme 'default'");
        }
        catch (const std::exception& error)
        {
            check(false, "props layer in a grass level: %s", error.what());
        }

        data = levelData(4, 3);
        data["layers"][0]["tiles"][0][0] = Tile::make(20 * 13);
        fails(data, "isn't in tileset", "tile index past the end of the tileset");

        data = levelData(4, 3);
        data["layers"][1]["objects"].push_back({ { "type", "mystery" }, { "x", 0 }, { "y", 0 } });
        try
        {
            Level level(data, &game);
            check(true, "unknown object types are skipped");
        }
        catch (const std::exception& error)
        {
            check(false, "unknown object type should be skipped, got '%s'", error.what());
        }
    }

    // ------------------------------------------------------- hot reload

    void testFileWatcher()
    {
        namespace fs = std::filesystem;
        fs::path path = fs::temp_directory_path() / "smw_filewatcher_test.json";
        fs::remove(path);

        FileWatcher watcher;
        watcher.watch(path);
        check(!watcher.changed(), "missing file, nothing happened");

        std::ofstream(path) << "{}";
        check(watcher.changed(), "file created");
        check(!watcher.changed(), "reported once per change");

        fs::last_write_time(path, fs::last_write_time(path) + std::chrono::seconds(2));
        check(watcher.changed(), "file modified");
        check(!watcher.changed(), "quiet again");

        fs::remove(path);
        check(watcher.changed(), "file deleted");
    }

    void testReloadCarriesState()
    {
        Game game;
        Level before(GetAssetDirectory("levels/test.json"), &game);
        // Run right, then turn back left, so the reload lands mid camera swing
        // (camera state that differs from a fresh room's).
        before.player->x = before.player->xPrevious = 700.0f;
        before.player->y = before.player->yPrevious = 400.0f;
        for (int i = 0; i < 100; ++i)
        {
            before.player->hspd = i < 60 ? 2.0f : -2.0f;
            before.step();
        }

        Level after(GetAssetDirectory("levels/test.json"), &game);
        after.carryOverFrom(before);
        check(after.player->x == before.player->x && after.player->y == before.player->y &&
                after.player->hspd == before.player->hspd,
            "player position and speed carry over");
        sf::Vector2f camBefore = before.getRenderCamera(1.0f), camAfter = after.getRenderCamera(1.0f);
        check(camBefore == camAfter, "camera carries over: (%g,%g) vs (%g,%g)", camBefore.x, camBefore.y, camAfter.x,
            camAfter.y);

        for (int i = 0; i < 20; ++i)
        {
            before.step();
            after.step();
        }
        check(after.player->x == before.player->x && after.getRenderCamera(1.0f) == before.getRenderCamera(1.0f),
            "and they keep moving identically (x %.2f vs %.2f)", after.player->x, before.player->x);
    }
    // ------------------------------------------------------------- enemies

    // An empty level with solid rectangles for floors and walls, walker spawn
    // points at the given spots and the player parked out of the way at the
    // left. With `spawnAll` every walker is brought into play at once, walking
    // right, wherever the camera is.
    struct EnemyRoom
    {
        Game game;
        std::unique_ptr<Level> level;
        std::vector<Walker*> walkers;

        EnemyRoom(std::initializer_list<std::array<float, 4>> rects, std::initializer_list<sf::Vector2f> spots,
            bool spawnAll = true)
        {
            nlohmann::json data = levelData(100, 15);
            data["shapes"] = nlohmann::json::array();
            for (const auto& r : rects)
                data["shapes"].push_back({ { "kind", "rect" }, { "position", { r[0], r[1] } }, { "size", { r[2], r[3] } } });
            auto& objects = data["layers"][1]["objects"];
            objects = { { { "type", "player_start" }, { "x", 16 }, { "y", 16 } } };
            for (const auto& spot : spots)
                objects.push_back({ { "type", "walker" }, { "x", spot.x }, { "y", spot.y } });
            level = std::make_unique<Level>(data, &game);
            for (size_t i = 0; spawnAll && i < level->spawns.size(); ++i)
                if (auto* walker = dynamic_cast<Walker*>(level->spawnNow(i)))
                {
                    walker->direction = 1;
                    walkers.push_back(walker);
                }
            // Park the player on a high ledge of its own, out of the way.
            level->player->x = level->player->xPrevious = 16.0f;
            level->player->y = level->player->yPrevious = 16.0f;
            level->player->vspd = 0.0f;
        }

        void steps(int count)
        {
            for (int i = 0; i < count; ++i)
            {
                level->player->x = level->player->xPrevious = playerParkedX;
                level->player->y = level->player->yPrevious = 16.0f;
                level->player->vspd = 0.0f;
                level->step();
            }
        }

        bool contains(const Walker* walker) const
        {
            for (const auto& object : level->objects)
                if (object.get() == walker)
                    return true;
            return false;
        }

        // Puts the player's feet `depth` px into the walker's top, falling.
        void dropPlayerOn(const Walker& walker, float depth, float speed)
        {
            Player& player = *level->player;
            player.x = player.xPrevious = walker.x;
            player.y = player.yPrevious = walker.y + walker.collider.position.y + depth;
            player.vspd = speed;
            player.hspd = 0.0f;
        }

        float playerParkedX = 16.0f;
    };

    void testWalkerMovement()
    {
        {
            // Floor from 0 to 320 at y 160, a wall at x 200.
            EnemyRoom room({ { 0, 160, 320, 16 }, { 200, 100, 16, 60 } }, { { 150, 160 } });
            Walker& walker = *room.walkers.at(0);
            room.steps(10);
            check(walker.y == 160.0f, "walker stands on the floor (y %g)", walker.y);
            check(walker.x > 150.0f && walker.direction == 1, "walks right at first (x %g)", walker.x);
            room.steps(200);
            check(walker.direction == -1, "turned at the wall");
            check(walker.x < 200.0f - 5.0f, "and walked back left (x %g)", walker.x);
        }
        {
            // A floor that ends at x 160: the walker walks off and falls...
            EnemyRoom room({ { 0, 160, 160, 16 } }, { { 140, 160 } });
            Walker& walker = *room.walkers.at(0);
            room.steps(80);
            check(walker.y > 160.0f, "a plain walker walks off the ledge (y %g)", walker.y);
        }
        {
            // ...unless it turns at ledges.
            EnemyRoom room({ { 0, 160, 160, 16 } }, { { 140, 160 } });
            Walker& walker = *room.walkers.at(0);
            walker.traits.turnAtLedges = true;
            room.steps(120);
            check(walker.y == 160.0f && walker.direction == -1 && walker.x < 160.0f,
                "a ledge-turner stays on (x %g y %g dir %d)", walker.x, walker.y, walker.direction);
        }
    }

    // Spawn points: enemies come into play near the screen, leave far off it,
    // come back after scrolling away and back, and never after being defeated.
    void testSpawning()
    {
        using State = SpawnPoint::State;
        {
            EnemyRoom room({ { 0, 160, 1600, 16 } }, { { 1000, 160 } }, false);
            room.steps(30);
            check(room.level->spawns.at(0).state == State::Waiting && !room.level->spawns.at(0).object,
                "an enemy far from the screen isn't in the level yet");
        }
        {
            EnemyRoom room({ { 0, 160, 1600, 16 } }, { { 200, 160 } }, false);
            SpawnPoint& spawn = room.level->spawns.at(0);
            room.steps(1);
            auto* walker = dynamic_cast<Walker*>(spawn.object);
            if (!check(spawn.state == State::InPlay && walker, "spawn point near the screen: in play"))
                return;
            // (It takes its first step the frame it spawns.)
            check(std::abs(walker->x - 200.0f) <= 0.5f && walker->direction == -1,
                "spawns at its point, facing the player (x %g)", walker->x);
            walker->direction = 1;
            room.steps(150);
            check(walker->x > 250.0f, "walks right while on screen (x %g)", walker->x);
            room.steps(200);
            check(spawn.state == State::Waiting && !room.contains(walker), "far off screen: gone, point waiting");
            room.steps(60);
            check(spawn.state == State::Waiting, "doesn't pop back in while its spawn point is in view");
            room.playerParkedX = 1200.0f;
            room.steps(400);
            check(spawn.state == State::Waiting && spawn.armed, "spawn point scrolled away (camera %g)", room.level->camX);
            room.playerParkedX = 16.0f;
            room.steps(400);
            auto* again = dynamic_cast<Walker*>(spawn.object);
            check(spawn.state == State::InPlay && again && room.contains(again),
                "scrolled back: a fresh walker is in play (camera %g)", room.level->camX);
        }
        {
            EnemyRoom room({ { 0, 160, 1600, 16 } }, { { 100, 160 } });
            Walker& walker = *room.walkers.at(0);
            room.steps(2);
            room.dropPlayerOn(walker, 3.0f, 3.0f);
            room.level->step();
            room.steps(40);
            check(room.level->spawns.at(0).state == State::Dead && !room.contains(&walker),
                "a stomped walker's point is dead");
        }
        {
            // A koopa-style replacement: the spawn point follows the new object,
            // so removing the old one doesn't kill it, and the new one leaving
            // the screen lets the point respawn the original later.
            EnemyRoom room({ { 0, 160, 1600, 16 } }, { { 100, 160 } });
            Walker* original = room.walkers.at(0);
            SpawnPoint& spawn = room.level->spawns.at(0);
            auto* replacement = room.level->create<Walker>(room.level.get(), original->x, original->y);
            room.level->handOff(original, replacement);
            room.level->queueFree(original);
            room.steps(1);
            check(spawn.state == State::InPlay && spawn.object == replacement && !room.contains(original),
                "handed off: the replacement holds the spawn point");
            room.level->despawn(replacement);
            room.steps(1);
            check(spawn.state == State::Waiting, "the replacement leaving lets the point respawn later");
        }
        {
            // An enemy made during play has no spawn point: off screen, it's just gone.
            EnemyRoom room({ { 0, 160, 1600, 16 } }, {}, false);
            auto* stray = room.level->create<Walker>(room.level.get(), 900.0f, 160.0f);
            room.steps(2);
            check(!room.contains(stray), "an enemy made during play vanishes off screen");
        }
    }

    // The walkers in levels/test.json stay on the one-way ground, the ledge
    // and the hill's slopes while they walk around.
    void testWalkersInTestLevel()
    {
        Game game;
        Level level(GetAssetDirectory("levels/test.json"), &game);
        std::vector<Walker*> walkers;
        for (size_t i = 0; i < level.spawns.size(); ++i)
            if (auto* walker = dynamic_cast<Walker*>(level.spawnNow(i)))
                walkers.push_back(walker);
        check(walkers.size() == 4, "test level has 4 walkers");
        // The camera is parked far away, so keep them in play.
        for (auto* walker : walkers)
            walker->direction = 1, walker->traits.despawnsOffscreen = false;
        std::vector<float> lowest(walkers.size(), 0.0f);
        // Keep the player out of their way.
        for (int i = 0; i < 600; ++i)
        {
            level.player->x = level.player->xPrevious = 1500.0f;
            level.player->y = level.player->yPrevious = 100.0f;
            level.player->vspd = 0.0f;
            level.step();
            for (size_t w = 0; w < walkers.size(); ++w)
                lowest[w] = std::max(lowest[w], walkers[w]->y);
        }
        for (size_t w = 0; w < walkers.size(); ++w)
            check(lowest[w] <= 400.0f, "walker %zu never sinks below the ground (lowest y %g)", w, lowest[w]);
        check(walkers[1]->y == 400.0f && walkers[1]->x > 640.0f, "the ledge walker walked off onto the ground (x %g y %g)",
            walkers[1]->x, walkers[1]->y);
        check(walkers[0]->x > 304.0f, "the first walker climbed onto the hill (x %g y %g)", walkers[0]->x, walkers[0]->y);
    }

    void testStomping()
    {
        {
            EnemyRoom room({ { 0, 160, 320, 16 } }, { { 100, 160 } });
            Walker& walker = *room.walkers.at(0);
            room.steps(2);
            room.dropPlayerOn(walker, 3.0f, 3.0f);
            room.level->step();
            Player& player = *room.level->player;
            check(!walker.alive() && walker.squashFrames > 0, "a jump squashes it");
            check(player.vspd < 0.0f && player.consecutiveBounces == 1, "and bounces the player (vspd %g)", player.vspd);
            check(!player.invincible(), "without hurting the player");
            for (int i = 0; i < 40; ++i)
                room.level->step();
            check(!room.contains(&walker), "the squashed walker goes away");
        }
        {
            EnemyRoom room({ { 0, 160, 320, 16 } }, { { 100, 160 } });
            Walker& walker = *room.walkers.at(0);
            room.steps(2);
            room.dropPlayerOn(walker, 3.0f, 3.0f);
            room.level->player->spinJumping = true;
            room.level->step();
            check(!walker.alive() && walker.squashFrames == 0, "a spin jump destroys it outright, no squash");
            check(!room.level->player->invincible(), "spin kill doesn't hurt");
            room.level->step();
            check(!room.contains(&walker), "and it's gone");
        }
        {
            EnemyRoom room({ { 0, 160, 320, 16 } }, { { 100, 160 } });
            Walker& walker = *room.walkers.at(0);
            room.steps(2);
            Player& player = *room.level->player;
            player.x = player.xPrevious = walker.x - 8.0f;
            player.y = player.yPrevious = walker.y;
            player.vspd = 0.0f;
            room.level->step();
            check(player.invincible() && walker.alive(), "walking into it hurts the player");
            const float flash = player.flashCounter;
            room.level->step();
            check(player.flashCounter < flash, "no second hit while flashing");
        }
        {
            // Two walkers side by side: one stomp lands on both.
            EnemyRoom room({ { 0, 160, 320, 16 } }, { { 100, 160 }, { 108, 160 } });
            room.steps(1);
            Walker& left = *room.walkers.at(0);
            Walker& right = *room.walkers.at(1);
            room.dropPlayerOn(left, 3.0f, 3.0f);
            room.level->player->x = room.level->player->xPrevious = (left.x + right.x) / 2.0f;
            room.level->step();
            check(!left.alive() && !right.alive(), "a stomp across two walkers gets both");
            check(!room.level->player->invincible(), "without a hit from the second");
        }
        {
            // Spiny-style traits: stomping hurts, spin jumps bounce off safely.
            EnemyRoom room({ { 0, 160, 320, 16 } }, { { 100, 160 } });
            Walker& spiky = *room.walkers.at(0);
            spiky.traits.stomp = StompReaction::Hurt;
            spiky.traits.spinStomp = StompReaction::Bounce;
            room.steps(2);
            room.dropPlayerOn(spiky, 3.0f, 3.0f);
            room.level->player->spinJumping = true;
            room.level->step();
            Player& player = *room.level->player;
            check(spiky.alive() && player.vspd < 0.0f && !player.invincible(), "spin bounce: safe, enemy unharmed");
            for (int i = 0; i < 6; ++i)
                room.level->step();
            check(!player.invincible(), "rising back out of it doesn't hurt");

            EnemyRoom again({ { 0, 160, 320, 16 } }, { { 100, 160 } });
            Walker& spiky2 = *again.walkers.at(0);
            spiky2.traits.stomp = StompReaction::Hurt;
            again.steps(2);
            again.dropPlayerOn(spiky2, 3.0f, 3.0f);
            again.level->step();
            check(again.level->player->invincible() && spiky2.alive(), "a plain stomp on spikes hurts");
        }
    }

    // ------------------------------------------------------- image layers

    void testImageLayers()
    {
        Game game;
        nlohmann::json data = levelData(20, 14);
        data["layers"].push_back({ { "name", "hills" }, { "image", "bg/hills_light.png" }, { "depth", 500 },
            { "parallax", { 0.5, 0.25 } } });
        data["layers"].push_back({ { "name", "fog" }, { "image", "bg/hills_light.png" }, { "depth", -10 },
            { "parallax", { -0.5, 0 } }, { "repeat", { false, true } }, { "offset", { 8, -4 } } });
        Level level(data, &game);
        std::vector<BackgroundLayer*> images;
        for (auto& object : level.objects)
            if (auto* image = dynamic_cast<BackgroundLayer*>(object.get()))
                images.push_back(image);
        if (!check(images.size() == 2, "two image layers, got %zu", images.size()))
            return;
        const BackgroundLayer& hills = *images[0];
        check(hills.depth == 500 && hills.parallaxX == 0.5f && hills.parallaxY == 0.25f, "hills: depth and parallax");
        check(hills.repeatX && !hills.repeatY && hills.offsetX == 0 && hills.offsetY == 0, "hills: default repeat/offset");
        const BackgroundLayer& fog = *images[1];
        check(fog.depth == -10 && fog.parallaxX == -0.5f, "fog: in front, negative parallax");
        check(!fog.repeatX && fog.repeatY && fog.offsetX == 8 && fog.offsetY == -4, "fog: repeat and offset");

        // Repeat Y tiles the image down the whole view; without it there's one row.
        auto coverage = [&](bool repeatY)
        {
            nlohmann::json one = levelData(20, 14);
            // A small image, so one copy can't fill the view by itself.
            one["layers"] = { { { "name", "img" }, { "image", "sprites/qblock.png" }, { "repeat", { true, repeatY } } } };
            one["background"] = { { "color", "#00000000" } };
            Level only(one, &game);
            sf::RenderTexture target({ 320, 224 });
            target.clear(sf::Color::Transparent);
            only.draw(target, 1.0f);
            target.display();
            const sf::Image shot = target.getTexture().copyToImage();
            int covered = 0;
            for (unsigned y = 0; y < 224; ++y)
                covered += shot.getPixel({ 160, y }).a > 0 ? 1 : 0;
            return covered;
        };
        const int single = coverage(false), tiled = coverage(true);
        check(tiled > single, "repeat Y covers more of the column (%d vs %d rows)", tiled, single);

        nlohmann::json old = levelData(4, 3);
        old["background"] = { { "color", "#000000" }, { "images", nlohmann::json::array() } };
        try
        {
            Level failing(old, &game);
            check(false, "background.images should be refused");
        }
        catch (const std::exception& error)
        {
            check(std::string(error.what()).find("image layers") != std::string::npos, "old format: '%s'", error.what());
        }
    }

    // ------------------------------------------------------- music and time

    void testMusicAndTime()
    {
        const Project& project = Project::get();
        const MusicInfo* overworld = project.song("overworld");
        if (check(overworld != nullptr, "project has the overworld song"))
        {
            check(overworld->normal.loopStart > 0.0f && overworld->normal.loopEnd > overworld->normal.loopStart, "overworld loops after its intro");
            check(!overworld->hurry.file.empty(), "overworld has a hurry file");
        }
        const MusicInfo* baci = project.song("baci_perugina");
        check(baci && baci->hurry.file.empty() && baci->pitch == 1.1f, "baci_perugina: no hurry file, pitch 1.1");
        check(project.song("nope") == nullptr, "unknown song is nullptr");

        // Every song's files open, and their loops fit inside them.
        for (const auto& [name, song] : project.music)
        {
            for (const MusicInfo::Part* part : { &song.normal, &song.hurry })
            {
                if (part->file.empty())
                    continue;
                sf::Music music;
                if (!check(music.openFromFile(GetAssetDirectory(part->file)), "%s: open %s", name.c_str(),
                        part->file.c_str()))
                    continue;
                const float duration = music.getDuration().asSeconds();
                check(part->loopStart < duration && part->loopEnd <= duration + 0.01f,
                    "%s: loop [%g, %g] inside the %gs file", part->file.c_str(), part->loopStart, part->loopEnd, duration);
            }
        }

        Game game;
        nlohmann::json data = levelData(4, 3);
        data["music"] = "overworld";
        data["time"] = 150;
        Level level(data, &game);
        check(level.music == "overworld", "level music");
        check(level.timeLimit == 150 && level.levelTime == 150, "time limit 150, got %d/%d", level.levelTime,
            level.timeLimit);
        for (int i = 0; i < 45 * 3; ++i)
            level.step();
        check(level.levelTime == 147, "three seconds tick off, at %d", level.levelTime);
        level.levelTime = 100;
        check(!level.hurried(), "100 left: not hurried yet");
        level.levelTime = 99;
        check(level.hurried(), "99 left: hurried");

        // Reload keeps the clock, unless the limit itself changed.
        Level same(data, &game);
        same.carryOverFrom(level);
        check(same.levelTime == 99, "same limit: the clock carries over");
        data["time"] = 400;
        Level edited(data, &game);
        edited.carryOverFrom(level);
        check(edited.levelTime == 400, "edited limit: the clock restarts at it");

        data = levelData(4, 3);
        Level untimed(data, &game);
        for (int i = 0; i < 45 * 3; ++i)
            untimed.step();
        check(untimed.timeLimit == 0 && untimed.levelTime == 0 && !untimed.hurried(), "no time: no countdown, no hurry");
        check(untimed.music.empty(), "no music");

        auto fails = [&](nlohmann::json bad, const char* expect, const char* what)
        {
            try
            {
                Level failing(bad, &game);
                check(false, "%s: loaded without an error", what);
            }
            catch (const std::exception& error)
            {
                check(std::string(error.what()).find(expect) != std::string::npos, "%s: '%s'", what, error.what());
            }
        };
        data = levelData(4, 3);
        data["music"] = "kazoo";
        fails(data, "kazoo", "unknown music");
        data = levelData(4, 3);
        data["time"] = -5;
        fails(data, "time", "negative time");

        // The player's phases, muted so nothing actually plays.
        MusicPlayer player;
        player.setMuted(true);
        using Phase = MusicPlayer::Phase;
        player.update("overworld", false);
        check(player.phase() == Phase::Normal && player.song() == "overworld", "starts the song");
        player.update("overworld", false);
        check(player.phase() == Phase::Normal, "same song keeps playing");
        player.update("overworld", true);
        check(player.phase() == Phase::Jingle, "hurry: jingle first");
        int frames = 0;
        while (player.phase() == Phase::Jingle && frames < 1000)
        {
            player.update("overworld", true);
            ++frames;
        }
        check(player.phase() == Phase::Hurry, "then the hurry music (after %d frames)", frames);
        player.update("baci_perugina", true);
        check(player.phase() == Phase::Hurry && player.song() == "baci_perugina",
            "a new song while hurried starts hurried, no jingle");
        player.update("baci_perugina", false);
        check(player.phase() == Phase::Normal, "time added back: normal again");
        player.update("", false);
        check(player.phase() == Phase::Silent, "no song: silent");
        player.update("kazoo", false);
        check(player.phase() == Phase::Silent, "unknown song: silent");

        // Bad loop points in project.json.
        try
        {
            Project::load({ { "music", { { "x", { { "file", "music/x.ogg" }, { "loop", { 5, 2 } } } } } } });
            check(false, "loop ending before it starts should fail");
        }
        catch (const std::exception& error)
        {
            check(std::string(error.what()).find("loop") != std::string::npos, "bad loop: '%s'", error.what());
        }
        Project::reload();
    }
}

std::vector<test::TestCase> test::levelTests()
{
    return {
        { "tile_transform", testTileTransform },
        { "tile_orientation_rendering", testTileOrientationRendering },
        { "tile_collision", testTileCollision },
        { "test_level_loads", testTestLevelLoads },
        { "level_errors", testLevelErrors },
        { "file_watcher", testFileWatcher },
        { "reload_carries_state", testReloadCarriesState },
        { "walker_movement", testWalkerMovement },
        { "spawning", testSpawning },
        { "stomping", testStomping },
        { "walkers_in_test_level", testWalkersInTestLevel },
        { "image_layers", testImageLayers },
        { "music_and_time", testMusicAndTime },
    };
}
