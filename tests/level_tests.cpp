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
#include "beachkoopa.h"
#include "blueblock.h"
#include "deadenemy.h"
#include "filewatcher.h"
#include "game.h"
#include "impact.h"
#include "keys.h"
#include "koopa.h"
#include "level.h"
#include "musicplayer.h"
#include "objects.h"
#include "palette.h"
#include "player.h"
#include "points.h"
#include "project.h"
#include "qblock.h"
#include "shard.h"
#include "shell.h"
#include "sineqblock.h"
#include "sprite.h"
#include "squirrel.h"
#include "textures.h"
#include "warp.h"
#include "skidsmoke.h"
#include "smallstars.h"
#include "solid.h"
#include "spinsmoke.h"
#include "tilecollision.h"
#include "tilemaplayer.h"
#include "tiles.h"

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
    // rise, 3 the same rise but solid below it, 4 an underside falling to the
    // right, solid above it.
    void loadSyntheticProject()
    {
        Project::load({
            { "tileSize", TILE },
            { "tilesets",
                { { "test",
                    { { "size", { 5, 1 } }, { "themes", { "plain" } },
                        { "behaviors",
                            { { "0", "solid" }, { "1", "semisolid" },
                                { "2", { { "surface", { 0, 16, 16, 0 } } } },
                                { "3", { { "surface", { 0, 16, 16, 0 } }, { "solid", true } } },
                                { "4", { { "surface", { 0, 0, 16, 16 } }, { "ceiling", true } } } } } } } } },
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
        {
            // A tile drawn as an underside: solid above its line, as it stands.
            Room room;
            auto solids = collisionFor(room, { { 1, 1, S(4) } });
            check(solids.size() == 1 && solids[0]->shape == CollisionShape::Polygon &&
                    samePoints(solids[0]->points, { { 16, 16 }, { 32, 16 }, { 32, 32 } }),
                "a ceiling surface is the triangle above its line");
            Room flipped;
            solids = collisionFor(flipped, { { 1, 1, S(4, Tile::FLIP) } });
            check(solids.size() == 1 && solids[0]->shape == CollisionShape::Polygon &&
                    samePoints(solids[0]->points, { { 16, 32 }, { 32, 32 }, { 32, 16 } }),
                "flipped, it's ground again");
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
        // (How many blocks there are changes with the level too.)
        check(qblocks >= 2 && sines >= 1 && layers == 1, "q-blocks, a sine block, 1 ground layer (%d %d %d)", qblocks,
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

    // An empty level with solid rectangles for floors and walls, koopa spawn
    // points at the given spots and the player parked out of the way at the
    // left. With `spawnAll` every koopa is brought into play at once, walking
    // right, wherever the camera is.
    template <class T>
    int countOf(const Level& level)
    {
        int found = 0;
        for (const auto& object : level.objects)
            if (dynamic_cast<const T*>(object.get()))
                ++found;
        return found;
    }

    struct EnemyRoom
    {
        Game game;
        std::unique_ptr<Level> level;
        std::vector<BeachKoopa*> koopas;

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
                objects.push_back({ { "type", "beach_koopa" }, { "x", spot.x }, { "y", spot.y } });
            level = std::make_unique<Level>(data, &game);
            for (size_t i = 0; spawnAll && i < level->spawns.size(); ++i)
                if (auto* koopa = dynamic_cast<BeachKoopa*>(level->spawnNow(i)))
                {
                    koopa->direction = 1;
                    koopas.push_back(koopa);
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

        bool contains(const BeachKoopa* koopa) const
        {
            for (const auto& object : level->objects)
                if (object.get() == koopa)
                    return true;
            return false;
        }

        // Puts the player's feet `depth` px into the koopa's top, falling.
        void dropPlayerOn(const BeachKoopa& koopa, float depth, float speed)
        {
            Player& player = *level->player;
            player.x = player.xPrevious = koopa.x;
            player.y = player.yPrevious = koopa.y + koopa.collider.position.y + depth;
            player.vspd = speed;
            player.hspd = 0.0f;
        }

        float playerParkedX = 16.0f;
    };

    void testBeachKoopaMovement()
    {
        {
            // Floor from 0 to 320 at y 160, a wall at x 200.
            EnemyRoom room({ { 0, 160, 320, 16 }, { 200, 100, 16, 60 } }, { { 150, 160 } });
            BeachKoopa& koopa = *room.koopas.at(0);
            room.steps(10);
            check(koopa.y == 160.0f, "koopa stands on the floor (y %g)", koopa.y);
            check(koopa.x > 150.0f && koopa.direction == 1, "walks right at first (x %g)", koopa.x);
            room.steps(200);
            check(koopa.direction == -1, "turned at the wall");
            check(koopa.x < 200.0f - 5.0f, "and walked back left (x %g)", koopa.x);
        }
        {
            // A floor that ends at x 160: the koopa walks off and falls...
            EnemyRoom room({ { 0, 160, 160, 16 } }, { { 140, 160 } });
            BeachKoopa& koopa = *room.koopas.at(0);
            room.steps(80);
            check(koopa.y > 160.0f, "a plain koopa walks off the ledge (y %g)", koopa.y);
        }
        {
            // ...unless it turns at ledges.
            EnemyRoom room({ { 0, 160, 160, 16 } }, { { 140, 160 } });
            BeachKoopa& koopa = *room.koopas.at(0);
            koopa.traits.turnAtLedges = true;
            room.steps(120);
            check(koopa.y == 160.0f && koopa.direction == -1 && koopa.x < 160.0f,
                "a ledge-turner stays on (x %g y %g dir %d)", koopa.x, koopa.y, koopa.direction);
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
            auto* koopa = dynamic_cast<BeachKoopa*>(spawn.object);
            if (!check(spawn.state == State::InPlay && koopa, "spawn point near the screen: in play"))
                return;
            // (It takes its first step the frame it spawns.)
            check(std::abs(koopa->x - 200.0f) <= 0.5f && koopa->direction == -1,
                "spawns at its point, facing the player (x %g)", koopa->x);
            koopa->direction = 1;
            room.steps(150);
            check(koopa->x > 250.0f, "walks right while on screen (x %g)", koopa->x);
            room.steps(200);
            check(spawn.state == State::Waiting && !room.contains(koopa), "far off screen: gone, point waiting");
            room.steps(60);
            check(spawn.state == State::Waiting, "doesn't pop back in while its spawn point is in view");
            room.playerParkedX = 1200.0f;
            room.steps(400);
            check(spawn.state == State::Waiting && spawn.armed, "spawn point scrolled away (camera %g)", room.level->camX);
            room.playerParkedX = 16.0f;
            room.steps(400);
            auto* again = dynamic_cast<BeachKoopa*>(spawn.object);
            check(spawn.state == State::InPlay && again && room.contains(again),
                "scrolled back: a fresh koopa is in play (camera %g)", room.level->camX);
        }
        {
            EnemyRoom room({ { 0, 160, 1600, 16 } }, { { 100, 160 } });
            BeachKoopa& koopa = *room.koopas.at(0);
            room.steps(2);
            room.dropPlayerOn(koopa, 3.0f, 3.0f);
            room.level->step();
            room.steps(40);
            check(room.level->spawns.at(0).state == State::Dead && !room.contains(&koopa),
                "a stomped koopa's point is dead");
        }
        {
            // A koopa-style replacement: the spawn point follows the new object,
            // so removing the old one doesn't kill it, and the new one leaving
            // the screen lets the point respawn the original later.
            EnemyRoom room({ { 0, 160, 1600, 16 } }, { { 100, 160 } });
            BeachKoopa* original = room.koopas.at(0);
            SpawnPoint& spawn = room.level->spawns.at(0);
            auto* replacement = room.level->create<BeachKoopa>(room.level.get(), original->x, original->y);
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
            auto* stray = room.level->create<BeachKoopa>(room.level.get(), 900.0f, 160.0f);
            room.steps(2);
            check(!room.contains(stray), "an enemy made during play vanishes off screen");
        }
    }

    // The koopas in levels/test.json stay on the one-way ground, the ledge
    // and the hill's slopes while they walk around.
    void testBeachKoopasInTestLevel()
    {
        Game game;
        Level level(GetAssetDirectory("levels/test.json"), &game);
        std::vector<BeachKoopa*> koopas;
        for (size_t i = 0; i < level.spawns.size(); ++i)
            if (auto* koopa = dynamic_cast<BeachKoopa*>(level.spawnNow(i)))
                koopas.push_back(koopa);
        if (!check(koopas.size() >= 2, "test level has koopas (%zu)", koopas.size()))
            return;
        // The camera is parked far away, so keep them in play.
        for (auto* koopa : koopas)
            koopa->direction = 1, koopa->traits.despawnsOffscreen = false;
        std::vector<float> lowest(koopas.size(), 0.0f);
        // Keep the player out of their way.
        for (int i = 0; i < 600; ++i)
        {
            level.player->x = level.player->xPrevious = 1500.0f;
            level.player->y = level.player->yPrevious = 100.0f;
            level.player->vspd = 0.0f;
            level.step();
            for (size_t w = 0; w < koopas.size(); ++w)
                lowest[w] = std::max(lowest[w], koopas[w]->y);
        }
        for (size_t w = 0; w < koopas.size(); ++w)
            check(lowest[w] <= 400.0f, "koopa %zu never sinks below the ground (lowest y %g)", w, lowest[w]);
        check(koopas[1]->y == 400.0f && koopas[1]->x > 640.0f, "the ledge koopa walked off onto the ground (x %g y %g)",
            koopas[1]->x, koopas[1]->y);
        check(koopas[0]->x > 304.0f, "the first koopa climbed onto the hill (x %g y %g)", koopas[0]->x, koopas[0]->y);
    }

    void testStomping()
    {
        {
            EnemyRoom room({ { 0, 160, 320, 16 } }, { { 100, 160 } });
            BeachKoopa& koopa = *room.koopas.at(0);
            room.steps(2);
            room.dropPlayerOn(koopa, 3.0f, 3.0f);
            room.level->step();
            Player& player = *room.level->player;
            check(!koopa.alive() && koopa.squashFrames > 0, "a jump squashes it");
            check(countOf<Impact>(*room.level) == 1, "with a spark underfoot (%d)", countOf<Impact>(*room.level));
            check(player.vspd < 0.0f && player.consecutiveBounces == 1, "and bounces the player (vspd %g)", player.vspd);
            check(!player.invincible(), "without hurting the player");
            for (int i = 0; i < 40; ++i)
                room.level->step();
            check(!room.contains(&koopa), "the squashed koopa goes away");
        }
        {
            EnemyRoom room({ { 0, 160, 320, 16 } }, { { 100, 160 } });
            BeachKoopa& koopa = *room.koopas.at(0);
            room.steps(2);
            room.dropPlayerOn(koopa, 3.0f, 3.0f);
            room.level->player->spinJumping = true;
            room.level->step();
            check(!room.contains(&koopa), "a spin jump destroys it outright, no squash");
            check(countOf<Impact>(*room.level) == 0 && countOf<SpinSmoke>(*room.level) == 1, "in smoke, not a spark");
            check(!room.level->player->invincible(), "spin kill doesn't hurt");
            room.level->step();
            check(!room.contains(&koopa), "and it's gone");
        }
        {
            EnemyRoom room({ { 0, 160, 320, 16 } }, { { 100, 160 } });
            BeachKoopa& koopa = *room.koopas.at(0);
            room.steps(2);
            Player& player = *room.level->player;
            player.x = player.xPrevious = koopa.x - 8.0f;
            player.y = player.yPrevious = koopa.y;
            player.vspd = 0.0f;
            room.level->step();
            check(player.invincible() && koopa.alive(), "walking into it hurts the player");
            const float flash = player.flashCounter;
            room.level->step();
            check(player.flashCounter < flash, "no second hit while flashing");
        }
        {
            // Two koopas side by side: one stomp lands on both.
            EnemyRoom room({ { 0, 160, 320, 16 } }, { { 100, 160 }, { 108, 160 } });
            room.steps(1);
            BeachKoopa& left = *room.koopas.at(0);
            BeachKoopa& right = *room.koopas.at(1);
            room.dropPlayerOn(left, 3.0f, 3.0f);
            room.level->player->x = room.level->player->xPrevious = (left.x + right.x) / 2.0f;
            room.level->step();
            check(!left.alive() && !right.alive(), "a stomp across two koopas gets both");
            check(!room.level->player->invincible(), "without a hit from the second");
        }
        {
            // Spiny-style traits: stomping hurts, spin jumps bounce off safely.
            EnemyRoom room({ { 0, 160, 320, 16 } }, { { 100, 160 } });
            BeachKoopa& spiky = *room.koopas.at(0);
            spiky.traits.stomp = StompReaction::Hurt;
            spiky.traits.spinStomp = StompReaction::Bounce;
            room.steps(2);
            room.dropPlayerOn(spiky, 3.0f, 3.0f);
            room.level->player->spinJumping = true;
            room.level->step();
            Player& player = *room.level->player;
            check(spiky.alive() && player.vspd < 0.0f && !player.invincible(), "spin bounce: safe, enemy unharmed");
            check(countOf<Impact>(*room.level) == 1, "with a spark underfoot");
            for (int i = 0; i < 6; ++i)
                room.level->step();
            check(!player.invincible(), "rising back out of it doesn't hurt");

            EnemyRoom again({ { 0, 160, 320, 16 } }, { { 100, 160 } });
            BeachKoopa& spiky2 = *again.koopas.at(0);
            spiky2.traits.stomp = StompReaction::Hurt;
            again.steps(2);
            again.dropPlayerOn(spiky2, 3.0f, 3.0f);
            again.level->step();
            check(again.level->player->invincible() && spiky2.alive(), "a plain stomp on spikes hurts");
        }
    }

    // -------------------------------------------------------------- shells

    using Key = sf::Keyboard::Scancode;
    constexpr float SHELL_FLOOR = 160.0f;

    // A long floor at SHELL_FLOOR (plus any extra shapes), shells and
    // stationary koopas at the given spots, all in play with their first
    // cooldown over, and the player standing at x 40, driven by held keys.
    struct ShellRoom
    {
        Game game;
        std::unique_ptr<Level> level;
        std::vector<Shell*> shells;
        std::vector<BeachKoopa*> koopas;
        Player* player = nullptr;

        ShellRoom(std::initializer_list<float> shellSpots, std::initializer_list<float> koopaSpots = {},
            nlohmann::json extraShapes = nlohmann::json::array())
        {
            Keys::keys.fill(false);
            Keys::keysLast.fill(false);
            nlohmann::json data = levelData(100, 15);
            data["shapes"] = extraShapes;
            data["shapes"].push_back({ { "kind", "rect" }, { "position", { 0, SHELL_FLOOR } }, { "size", { 1600, 16 } } });
            auto& objects = data["layers"][1]["objects"];
            objects = { { { "type", "player_start" }, { "x", 40 }, { "y", SHELL_FLOOR } } };
            for (float spot : shellSpots)
                objects.push_back({ { "type", "shell" }, { "x", spot }, { "y", SHELL_FLOOR } });
            for (float spot : koopaSpots)
                objects.push_back({ { "type", "beach_koopa" }, { "x", spot }, { "y", SHELL_FLOOR } });
            level = std::make_unique<Level>(data, &game);
            player = level->player;
            for (size_t i = 0; i < level->spawns.size(); ++i)
            {
                GameObject* object = level->spawnNow(i);
                if (auto* shell = dynamic_cast<Shell*>(object))
                    shells.push_back(shell);
                if (auto* koopa = dynamic_cast<BeachKoopa*>(object))
                {
                    koopa->traits.walkSpeed = 0.0f;
                    koopas.push_back(koopa);
                }
            }
            steps(12);
        }

        ~ShellRoom()
        {
            Keys::keys.fill(false);
            Keys::keysLast.fill(false);
        }

        // One tick with exactly these keys held.
        void step(const std::vector<Key>& held = {})
        {
            Keys::keysLast = Keys::keys;
            Keys::keys.fill(false);
            for (Key key : held)
                Keys::keys[static_cast<size_t>(key)] = true;
            level->step();
        }

        void steps(int count, const std::vector<Key>& held = {})
        {
            for (int i = 0; i < count; ++i)
                step(held);
        }

        // Steps with these keys held until `done`, for at most `limit` ticks.
        template<typename Done>
        bool stepUntil(const std::vector<Key>& held, Done done, int limit = 120)
        {
            for (int i = 0; i < limit; ++i)
            {
                step(held);
                if (done())
                    return true;
            }
            return false;
        }

        // Stands the player on the floor at x, still.
        void place(float x)
        {
            player->x = player->xPrevious = x;
            player->y = player->yPrevious = SHELL_FLOOR;
            player->hspd = player->vspd = 0.0f;
        }

        // Walks right into shell 0 with the run button held until it's in hand,
        // then stands still (still holding run) until the pick-up pose is over.
        bool pickUpFirstShell()
        {
            place(shells.at(0)->x - 20.0f);
            if (!stepUntil({ Key::Right, Key::Z }, [this] { return player->held != nullptr; }))
                return false;
            stepUntil({ Key::Z }, [this] { return player->hspd == 0.0f && !player->pickingUp; });
            return player->held == shells.at(0);
        }

        // Sends a shell sliding as if kicked a while ago.
        static void slide(Shell& shell, float speed)
        {
            shell.moving = true;
            shell.hspd = speed;
            shell.cooldown = 0;
        }

        bool contains(const GameObject* target) const
        {
            for (const auto& object : level->objects)
                if (object.get() == target)
                    return true;
            return false;
        }

        template <class T>
        int count() const { return countOf<T>(*level); }

        // The first object of a type in the level, if any.
        template <class T>
        T* find() const
        {
            for (const auto& object : level->objects)
                if (auto* found = dynamic_cast<T*>(object.get()))
                    return found;
            return nullptr;
        }

        // Drops the player onto `target`, feet a little into its top.
        void stompOn(const PhysicsEntity& target)
        {
            player->x = player->xPrevious = target.x;
            player->y = player->yPrevious = target.y + target.collider.position.y + 3.0f;
            player->vspd = 3.0f;
            step();
        }

        int deadEnemies() const { return count<DeadEnemy>(); }
    };

    void testShellKicking()
    {
        {
            ShellRoom room({ 100 });
            Shell& shell = *room.shells.at(0);
            check(shell.x == 100.0f && shell.y == SHELL_FLOOR && !shell.moving && shell.cooldown == 0,
                "a shell rests on the floor (x %g y %g)", shell.x, shell.y);

            // Walking into it kicks it the way the player faces.
            room.place(80.0f);
            bool kicked = room.stepUntil({ Key::Right }, [&] { return shell.moving; });
            check(kicked && shell.hspd == 3.0f && !shell.held, "walking into it kicks it away (hspd %g)", shell.hspd);
            check(room.player->kicking && room.player->held == nullptr, "with the kick pose, nothing in hand");
            check(room.count<Impact>() == 1, "and a spark on the shell (%d)", room.count<Impact>());
            room.steps(9, { Key::Right });
            check(room.count<Impact>() == 0, "that's gone again");
            check(!room.player->kicking, "the kick pose ends");
            const float x = shell.x;
            room.steps(10);
            check(shell.x > x + 25.0f && shell.hspd == 3.0f && shell.y == SHELL_FLOOR, "and it keeps sliding (x %g)", shell.x);
            check(!room.player->invincible(), "without hurting the kicker");
        }
        {
            // Facing left, from its right side.
            ShellRoom room({ 100 });
            Shell& shell = *room.shells.at(0);
            room.place(120.0f);
            bool kicked = room.stepUntil({ Key::Left }, [&] { return shell.moving; });
            check(kicked && shell.hspd == -3.0f, "kicked left from the other side (hspd %g)", shell.hspd);
        }
        {
            // A wall turns it around.
            ShellRoom room({ 100 }, {}, { { { "kind", "rect" }, { "position", { 200, 100 } }, { "size", { 16, 60 } } } });
            Shell& shell = *room.shells.at(0);
            ShellRoom::slide(shell, 3.0f);
            bool turned = room.stepUntil({}, [&] { return shell.hspd < 0.0f; });
            check(turned && shell.hspd == -3.0f && shell.moving && shell.x <= 194.0f,
                "a sliding shell bounces off a wall (x %g hspd %g)", shell.x, shell.hspd);
        }
        {
            // A jump on a sliding shell stops it.
            ShellRoom room({ 100 });
            Shell& shell = *room.shells.at(0);
            ShellRoom::slide(shell, 3.0f);
            Player& player = *room.player;
            player.x = player.xPrevious = shell.x;
            player.y = player.yPrevious = shell.y + shell.collider.position.y + 3.0f;
            player.vspd = 3.0f;
            room.step();
            check(!shell.moving && player.vspd < 0.0f && player.consecutiveBounces == 1 && !player.invincible(),
                "a jump on a sliding shell stops it and bounces the player (vspd %g)", player.vspd);
            check(room.count<Impact>() == 1, "with a spark underfoot (%d)", room.count<Impact>());
            room.steps(8);
            check(shell.hspd == 0.0f, "it skids to a stop (hspd %g)", shell.hspd);
        }
        {
            // From the side, a sliding shell hurts; a resting one never does.
            ShellRoom room({ 100 });
            Shell& shell = *room.shells.at(0);
            room.place(130.0f);
            ShellRoom::slide(shell, 3.0f);
            bool hurt = room.stepUntil({}, [&] { return room.player->invincible(); }, 30);
            check(hurt && shell.moving, "a sliding shell hurts the player from the side");
        }
        {
            // A spin jump destroys it (run held, so landing on it isn't a kick).
            ShellRoom room({ 100 });
            Shell& shell = *room.shells.at(0);
            Player& player = *room.player;
            // (A tick in the air first, so the spin isn't ended as a landing.)
            player.y = player.yPrevious = 60.0f;
            room.step({ Key::Z });
            player.x = player.xPrevious = shell.x;
            player.y = player.yPrevious = shell.y + shell.collider.position.y + 3.0f;
            player.vspd = 3.0f;
            player.jumping = player.spinJumping = true;
            room.step({ Key::Z });
            check(!room.contains(&shell) && player.held == nullptr && player.vspd < 0.0f, "a spin jump destroys a shell");
            check(room.count<SpinSmoke>() == 1 && room.count<SmallStars>() == 1, "in a puff of smoke and stars");
            check(room.find<SpinSmoke>()->depth < player.depth && room.find<SmallStars>()->depth < player.depth,
                "drawn in front of the player");
            room.steps(30, { Key::X });
            check(room.count<SpinSmoke>() == 0 && room.count<SmallStars>() == 0, "that clears");
            room.step({ Key::Z });
            check(!room.contains(&shell) && room.level->spawns.at(0).state == SpawnPoint::State::Dead, "and it's gone for good");
        }
        {
            // Skidding kicks up smoke, in front of the player.
            ShellRoom room({});
            room.steps(60, { Key::Right, Key::Z });
            bool smoked = room.stepUntil({ Key::Left, Key::Z }, [&] { return room.find<SkidSmoke>() != nullptr; }, 30);
            check(smoked && room.find<SkidSmoke>()->depth < room.player->depth, "skid smoke is drawn in front of the player");
        }
    }

    void testShellCarrying()
    {
        {
            ShellRoom room({ 100 });
            Shell& shell = *room.shells.at(0);
            Player& player = *room.player;
            room.place(80.0f);
            bool grabbed = room.stepUntil({ Key::Right, Key::Z }, [&] { return player.held != nullptr; });
            check(grabbed && player.held == &shell && shell.held && !shell.moving && shell.hspd == 0.0f,
                "touching it with run held picks it up instead of kicking it");
            check(player.pickingUp && !player.kicking, "with the pick-up pose");
            check(shell.x == player.x + 12.0f && shell.y == player.y - 1.0f && shell.depth == 1,
                "it's carried in front, behind the player's arms (dx %g dy %g depth %d)", shell.x - player.x,
                shell.y - player.y, shell.depth);

            room.steps(30, { Key::Right, Key::Z });
            check(shell.held && shell.x == player.x + 12.0f && shell.y == player.y - 1.0f && player.x > 110.0f,
                "and goes where the player goes (player x %g)", player.x);
            check(!player.pickingUp, "the pick-up pose ends");

            // Stop, then turn around: it swings across the front.
            room.stepUntil({ Key::Z }, [&] { return player.hspd == 0.0f && player.holdTurnTimer == 0; });
            room.step({ Key::Left, Key::Z });
            check(player.facingDirection == -1 && shell.x == player.x + 4.0f && shell.depth == -1,
                "turning around, it starts on the old side, in front (dx %g depth %d)", shell.x - player.x, shell.depth);
            room.steps(3, { Key::Left, Key::Z });
            check(shell.x == player.x - 4.0f && shell.depth == -1, "then passes to the new side (dx %g)", shell.x - player.x);
            room.steps(4, { Key::Left, Key::Z });
            check(shell.x == player.x - 12.0f && shell.depth == 1, "and ends up carried on the new side (dx %g)",
                shell.x - player.x);

            // Skidding, it stays out in front.
            room.stepUntil({ Key::Left, Key::Z }, [&] { return player.hspd <= -2.0f; });
            room.step({ Key::Right, Key::Z });
            check(player.hspd < 0.0f && shell.x == player.x && shell.depth == -1,
                "skidding, it's held in the middle (dx %g)", shell.x - player.x);

            // The spin button is a plain jump with something in hand.
            room.stepUntil({ Key::Z }, [&] { return player.hspd == 0.0f && player.holdTurnTimer == 0; });
            room.step({ Key::Z, Key::C });
            check(player.jumping && !player.spinJumping && player.vspd < 0.0f && shell.held,
                "the spin button does a normal jump while carrying");
            room.steps(5, { Key::Z, Key::C });
            check(shell.y == player.y - 1.0f && shell.y < SHELL_FLOOR - 10.0f, "and the shell goes up with the player (y %g)",
                shell.y);
        }
        {
            // In hand it takes out an enemy, and goes with it.
            ShellRoom room({ 100 }, { 180 });
            Shell& shell = *room.shells.at(0);
            BeachKoopa& koopa = *room.koopas.at(0);
            check(room.pickUpFirstShell(), "picked up");
            bool hit = room.stepUntil({ Key::Right, Key::Z }, [&] { return !room.contains(&koopa); });
            check(hit && !room.contains(&shell) && room.player->held == nullptr, "a carried shell and an enemy take each other out");
            check(!room.player->invincible(), "before the enemy reaches the player");
            room.step({ Key::Z });
            check(room.deadEnemies() == 2 && !room.contains(&shell) && !room.contains(&koopa),
                "both are knocked out of the level (%d)", room.deadEnemies());
            room.steps(120, { Key::Z });
            check(room.deadEnemies() == 0, "and fall out of it");
        }
    }

    void testKoopaShells()
    {
        {
            // A beach koopa that comes across an empty shell hops in, and a
            // Koopa walks out.
            ShellRoom room({ 100 }, { 130 });
            Shell& shell = *room.shells.at(0);
            BeachKoopa& koopa = *room.koopas.at(0);
            koopa.traits.walkSpeed = 0.5f;
            float highest = SHELL_FLOOR;
            bool in = room.stepUntil({}, [&]
            {
                if (room.contains(&koopa))
                    highest = std::min(highest, koopa.y);
                return shell.occupied();
            }, 200);
            check(in && !room.contains(&koopa), "a beach koopa walks up to an empty shell and gets in");
            check(highest < SHELL_FLOOR - 5.0f, "with a hop (%g px high)", SHELL_FLOOR - highest);
            check(shell.inPlay() && shell.x == 100.0f && room.count<Koopa>() == 0, "the shell stays put for a moment");
            room.steps(28);
            check(room.contains(&shell) && room.count<Koopa>() == 0, "it takes half a second");
            bool hatched = room.stepUntil({}, [&] { return room.count<Koopa>() == 1; }, 3);
            Koopa* out = room.find<Koopa>();
            check(hatched && out && !room.contains(&shell), "then a Koopa comes out and the shell is gone");
            if (out)
            {
                check(out->x == 100.0f && out->y == SHELL_FLOOR && out->direction == -1,
                    "where the shell was, facing the player (x %g y %g)", out->x, out->y);
                check(room.level->spawns.at(0).object == out, "and takes over the shell's spawn point");
                room.steps(20);
                check(out->x < 100.0f && out->alive(), "it walks off (x %g)", out->x);
            }
        }
        {
            // A jump knocks a Koopa out of its shell.
            ShellRoom room({});
            Koopa* koopa = room.level->create<Koopa>(room.level.get(), 100.0f, SHELL_FLOOR);
            koopa->direction = -1;
            room.steps(4);
            const float x = koopa->x;
            room.stompOn(*koopa);
            Shell* shell = room.find<Shell>();
            BeachKoopa* loose = room.find<BeachKoopa>();
            check(!room.contains(koopa) && shell && loose, "a stomped Koopa leaves its shell and a beach koopa");
            check(room.player->vspd < 0.0f && !room.player->invincible(), "and bounces the player");
            if (shell && loose)
            {
                check(std::fabs(shell->x - x) <= 0.5f && shell->y == SHELL_FLOOR && !shell->moving && !shell->occupied(),
                    "the empty shell stays where it stood (x %g)", shell->x);
                check(loose->dazed() && loose->hspd > 2.5f, "the koopa slides out the back (hspd %g)", loose->hspd);
                // (Out of the way, or the player lands on the shell and kicks it into the koopa.)
                room.place(40.0f);
                bool stopped = room.stepUntil({}, [&] { return loose->hspd == 0.0f; }, 80);
                check(stopped && loose->x > x + 40.0f && loose->dazed(), "and comes to a stop on its back (x %g)", loose->x);
                room.steps(90);
                check(loose->dazed(), "where it lies dazed");
                bool up = room.stepUntil({}, [&] { return !loose->dazed(); }, 20);
                check(up && loose->direction == -1 && loose->alive(), "before it gets up and comes for the player");
                // It finds its shell on the way and the round starts again.
                bool back = room.stepUntil({}, [&] { return room.count<Koopa>() == 1; }, 400);
                check(back && !room.contains(loose) && !room.contains(shell), "walking back, it gets into its shell again");
            }
        }
        {
            // Touching a dazed beach koopa kicks it away.
            ShellRoom room({}, { 100 });
            BeachKoopa& koopa = *room.koopas.at(0);
            koopa.knockLoose(0.0f);
            room.place(60.0f);
            bool kicked = room.stepUntil({ Key::Right }, [&] { return !room.contains(&koopa); });
            check(kicked && room.deadEnemies() == 1 && room.count<Impact>() == 1, "touching a dazed koopa kicks it out of the level");
            check(room.player->kicking && !room.player->invincible(), "with the kick pose, unhurt");
        }
        {
            // Sent sliding before the koopa has settled in, the shell keeps it.
            ShellRoom room({ 100 });
            Shell& shell = *room.shells.at(0);
            shell.takeIn();
            ShellRoom::slide(shell, 3.0f);
            room.steps(60);
            check(room.contains(&shell) && shell.occupied() && room.count<Koopa>() == 0,
                "a shell kicked away with a koopa settling in keeps it inside");
            shell.moving = false;
            shell.hspd = 0.0f;
            int waited = 0;
            bool out = room.stepUntil({}, [&] { ++waited; return room.count<Koopa>() == 1; }, 700);
            check(out && waited > 500 && !room.contains(&shell), "which comes out once it has lain still a good while (%d)", waited);
        }
        {
            // A second koopa leaves a taken shell alone.
            ShellRoom room({ 100 }, { 112 });
            room.shells.at(0)->takeIn();
            ShellRoom::slide(*room.shells.at(0), 0.0f);
            room.steps(10);
            check(room.contains(room.koopas.at(0)), "a koopa doesn't get into a shell that's taken");
        }
        {
            // A sliding shell knocks a Koopa out, shell and all.
            ShellRoom room({ 100 });
            Koopa* koopa = room.level->create<Koopa>(room.level.get(), 160.0f, SHELL_FLOOR);
            koopa->direction = -1;
            ShellRoom::slide(*room.shells.at(0), 3.0f);
            bool hit = room.stepUntil({}, [&] { return !room.contains(koopa); }, 60);
            check(hit && room.deadEnemies() == 1 && room.count<BeachKoopa>() == 0, "a sliding shell knocks out a Koopa whole");
        }
    }

    void testBlueBlock()
    {
        const nlohmann::json wall = { { { "kind", "rect" }, { "position", { 240, 0 } }, { "size", { 16, 160 } } } };
        {
            // Until it's picked up it's a solid block.
            ShellRoom room({});
            BlueBlock& block = *room.level->create<BlueBlock>(room.level.get(), 100.0f, SHELL_FLOOR);
            Player& player = *room.player;
            room.place(70.0f);
            room.steps(60, { Key::Right });
            const float right = player.x + player.collider.position.x + player.collider.size.x;
            check(right <= 92.0f && block.x == 100.0f && !block.moving && block.solid(),
                "walking into it is walking into a wall (right edge %g)", right);
            player.x = player.xPrevious = 100.0f;
            player.y = player.yPrevious = 120.0f;
            player.hspd = 0.0f;
            room.steps(40);
            check(player.isOnFloor() && player.y == SHELL_FLOOR - 16.0f, "and it can be stood on (y %g)", player.y);

            // Run held on the way in doesn't pick it up; pressing it there does.
            room.place(70.0f);
            room.steps(60, { Key::Right, Key::Z });
            check(player.held == nullptr && block.solid(), "having run held as you reach it doesn't pick it up");
            room.step();
            room.step({ Key::Z });
            check(player.held == &block && block.held && !block.solid(), "pressing run next to it does");
            room.steps(12, { Key::Z });

            // Set down from a standstill, it's no longer solid, and gets kicked like a shell.
            room.step();
            check(player.held == nullptr && !block.moving && std::fabs(block.hspd) < 1.0f, "let go standing still, it's set down");
            room.steps(60);
            check(room.contains(&block) && block.hspd == 0.0f && block.y == SHELL_FLOOR, "where it comes to rest");
            room.place(block.x - 30.0f);
            bool kicked = room.stepUntil({ Key::Right }, [&] { return block.moving; });
            check(kicked && block.hspd == 3.0f, "now walking into it kicks it (hspd %g)", block.hspd);
        }
        {
            // Thrown, it knocks out what's in its way and breaks on a wall.
            ShellRoom room({}, { 200 }, wall);
            BlueBlock& block = *room.level->create<BlueBlock>(room.level.get(), 100.0f, SHELL_FLOOR);
            room.place(70.0f);
            room.steps(40, { Key::Right });
            room.step();
            room.step({ Key::Z });
            check(room.player->held == &block, "picked up");
            room.steps(30, { Key::Right, Key::Z });
            room.step({ Key::Right });
            check(block.moving && block.hspd == 3.0f, "thrown on the move, it flies off (hspd %g)", block.hspd);
            bool hit = room.stepUntil({}, [&] { return !room.contains(room.koopas.at(0)); }, 60);
            check(hit && room.contains(&block) && room.deadEnemies() == 1, "and knocks out an enemy on the way");
            bool broke = room.stepUntil({}, [&] { return !room.contains(&block); }, 60);
            check(broke && room.count<Shard>() == 4, "it breaks against a wall (%d shards)", room.count<Shard>());
        }
        {
            // Once picked up it doesn't last.
            ShellRoom room({});
            BlueBlock& block = *room.level->create<BlueBlock>(room.level.get(), 100.0f, SHELL_FLOOR);
            room.steps(300);
            check(room.contains(&block) && block.solid(), "left alone, it stays a block");
            room.place(70.0f);
            room.steps(40, { Key::Right });
            room.step();
            room.step({ Key::Z });
            int carried = 0;
            bool gone = room.stepUntil({ Key::Z }, [&] { ++carried; return !room.contains(&block); }, 700);
            check(gone && carried > 590 && carried < 610, "ten seconds after it's picked up it's gone (%d)", carried);
            check(room.player->held == nullptr && room.count<SpinSmoke>() == 1, "in a puff of smoke, out of the player's hands");
        }
    }

    void testShellThrowing()
    {
        {
            // Standing still: thrown ahead at the slowest throw speed.
            ShellRoom room({ 100 });
            Shell& shell = *room.shells.at(0);
            Player& player = *room.player;
            check(room.pickUpFirstShell(), "picked up");
            room.step();
            check(player.held == nullptr && !shell.held && shell.moving && shell.hspd == 2.6f && shell.cooldown == 10,
                "letting go of run throws it ahead (hspd %g)", shell.hspd);
            check(player.kicking && shell.depth == 0, "with the kick pose, back at its own depth (%d)", shell.depth);
            check(room.count<Impact>() == 1, "and a spark on the shell (%d)", room.count<Impact>());
            const float x = shell.x;
            room.steps(30);
            check(shell.x > x + 70.0f && shell.y == SHELL_FLOOR && !player.invincible(),
                "it lands and slides away without hurting the thrower (x %g)", shell.x);
            check(!player.kicking, "the kick pose ends");
        }
        {
            // Running: faster, and the same both ways.
            for (int facing : { 1, -1 })
            {
                ShellRoom room({ 100 });
                Shell& shell = *room.shells.at(0);
                Player& player = *room.player;
                const Key ahead = facing > 0 ? Key::Right : Key::Left;
                check(room.pickUpFirstShell(), "picked up");
                bool running = room.stepUntil({ ahead, Key::Z }, [&] {
                    return std::abs(player.hspd) == 2.25f && player.holdTurnTimer == 0; }, 200);
                room.step({ ahead });
                check(running && shell.moving && shell.hspd == facing * 3.5f, "thrown on the run it's faster (facing %d: hspd %g)",
                    facing, shell.hspd);
            }
        }
        {
            // Up: tossed overhead, harmless to the player, and it settles.
            ShellRoom room({ 100 });
            Shell& shell = *room.shells.at(0);
            Player& player = *room.player;
            check(room.pickUpFirstShell(), "picked up");
            const float heldY = shell.y;
            room.step({ Key::Up });
            check(!shell.held && !shell.moving && shell.vspd == -7.0f && shell.hspd == 0.0f && shell.y < heldY,
                "with up held it's tossed straight up (vspd %g hspd %g)", shell.vspd, shell.hspd);
            float highest = shell.y;
            bool bounced = false;
            for (int i = 0; i < 240; ++i)
            {
                const bool wasFalling = shell.vspd > 1.0f;
                room.step();
                highest = std::min(highest, shell.y);
                bounced = bounced || (wasFalling && shell.vspd < -1.0f);
            }
            check(highest < SHELL_FLOOR - 100.0f, "it goes well overhead (top y %g)", highest);
            check(bounced, "bounces when it lands");
            check(shell.y == SHELL_FLOOR && shell.vspd == 0.0f && shell.hspd == 0.0f && !shell.moving,
                "and comes to rest (y %g)", shell.y);
            check(!player.invincible(), "without hurting anyone");
        }
        {
            // Down: set down in front, no kick.
            ShellRoom room({ 100 });
            Shell& shell = *room.shells.at(0);
            Player& player = *room.player;
            check(room.pickUpFirstShell(), "picked up");
            room.steps(3, { Key::Down, Key::Z });
            check(player.ducking && shell.held, "ducking keeps hold of it");
            room.step({ Key::Down });
            check(!shell.held && !shell.moving && !player.kicking && shell.hspd == 0.7f,
                "ducking and letting go sets it down (hspd %g)", shell.hspd);
            room.steps(15, { Key::Down });
            check(shell.hspd == 0.0f && shell.y == SHELL_FLOOR && std::abs(shell.x - (player.x + 12.0f)) < 2.0f,
                "right in front of the player (dx %g)", shell.x - player.x);
            // ...and standing back up doesn't kick it until the cooldown is over.
            check(shell.cooldown == 0 && !shell.moving, "where it stays");
        }
        {
            // Down in the air: dropped, no kick either.
            ShellRoom room({ 100 });
            Shell& shell = *room.shells.at(0);
            Player& player = *room.player;
            check(room.pickUpFirstShell(), "picked up");
            room.step({ Key::Z, Key::X });
            room.steps(10, { Key::Z, Key::X });
            check(!player.isOnFloor() && shell.held, "jumped with it");
            room.step({ Key::Down, Key::X });
            check(!shell.held && !shell.moving && !player.kicking && player.poseTimer == 0 && shell.vspd == 0.0f,
                "letting go in the air with down held drops it without a kick (hspd %g)", shell.hspd);
            room.steps(90);
            check(shell.y == SHELL_FLOOR && shell.hspd == 0.0f && !shell.moving && !player.invincible(),
                "and it falls to the floor and stays there (y %g)", shell.y);
        }
        {
            // Against a wall it isn't let go inside it.
            ShellRoom room({ 100 }, {}, { { { "kind", "rect" }, { "position", { 150, 100 } }, { "size", { 16, 60 } } } });
            Shell& shell = *room.shells.at(0);
            Player& player = *room.player;
            check(room.pickUpFirstShell(), "picked up");
            room.stepUntil({ Key::Right, Key::Z }, [&] { return player.x >= 143.0f; });
            room.stepUntil({ Key::Z }, [&] { return player.hspd == 0.0f && player.holdTurnTimer == 0; });
            check(shell.held && shell.x + 6.0f > 150.0f, "carried, it pokes into the wall (shell x %g player x %g)", shell.x,
                player.x);
            room.step();
            check(!shell.held && shell.x + 6.0f <= 150.0f, "let go, it starts on the player's side of it (x %g)", shell.x);
            float farthest = shell.x;
            for (int i = 0; i < 40; ++i)
            {
                room.step();
                farthest = std::max(farthest, shell.x);
            }
            check(farthest + 6.0f <= 150.0f && shell.x < player.x, "and bounces back off it instead of passing through (x %g)",
                shell.x);
        }
        {
            // Carried up a slope it's under the surface in front; let go, it comes out on top.
            ShellRoom room({ 100 }, {}, { { { "kind", "polyline" }, { "points", { { 160, 160 }, { 288, 96 } } } } });
            Shell& shell = *room.shells.at(0);
            Player& player = *room.player;
            check(room.pickUpFirstShell(), "picked up");
            bool climbed = room.stepUntil({ Key::Right, Key::Z }, [&] { return player.x >= 220.0f; }, 300);
            const auto surface = [](float x) { return 160.0f - (x - 160.0f) * 0.5f; };
            check(climbed && player.isOnFloor() && shell.held && shell.y > surface(shell.x) + 2.0f,
                "carried uphill, the shell is inside the slope (shell y %g, surface %g)", shell.y, surface(shell.x));
            room.step({ Key::Right });
            check(!shell.held && shell.moving, "thrown");
            float deepest = -1000.0f;
            for (int i = 0; i < 12 && shell.x < 286.0f; ++i)
            {
                deepest = std::max(deepest, shell.y - surface(shell.x));
                room.step({ Key::Right });
            }
            check(deepest <= 1.0f, "and slides up the slope instead of falling through it (deepest %g below)", deepest);
        }

        // A hill with its top at (248, 112), 45 degrees either side.
        const nlohmann::json hill = { { { "kind", "polygon" }, { "points", { { 200, 160 }, { 248, 112 }, { 296, 160 } } } } };
        {
            // Sliding up it, a shell flies off the top the way it was going.
            ShellRoom room({ 150 }, {}, hill);
            Shell& shell = *room.shells.at(0);
            shell.traits.despawnsOffscreen = false;
            ShellRoom::slide(shell, 3.0f);
            bool tookOff = room.stepUntil({}, [&] { return !shell.isOnFloor(); });
            check(tookOff && shell.x > 246.0f && shell.x < 252.0f && std::abs(shell.vspd + 3.0f) < 0.01f && shell.hspd == 3.0f,
                "off the top of a hill it takes off as steeply as it climbed (x %g vspd %g hspd %g)", shell.x, shell.vspd,
                shell.hspd);
            float highest = shell.y;
            bool landed = room.stepUntil({}, [&] {
                highest = std::min(highest, shell.y);
                return shell.isOnFloor();
            });
            check(landed && highest < 112.0f - 6.0f && shell.x > 296.0f && shell.moving && shell.hspd == 3.0f,
                "clears the far side and lands still going (highest %g, landed x %g hspd %g)", highest, shell.x, shell.hspd);
        }
        {
            // The same from the other side.
            ShellRoom room({ 310 }, {}, hill);
            Shell& shell = *room.shells.at(0);
            shell.traits.despawnsOffscreen = false;
            ShellRoom::slide(shell, -3.0f);
            bool tookOff = room.stepUntil({}, [&] { return !shell.isOnFloor(); });
            check(tookOff && shell.x > 244.0f && shell.x < 250.0f && std::abs(shell.vspd + 3.0f) < 0.01f,
                "and going left (x %g vspd %g)", shell.x, shell.vspd);
        }
        {
            // Without the option it follows the ground over the top.
            ShellRoom room({ 150 }, {}, hill);
            Shell& shell = *room.shells.at(0);
            shell.traits.despawnsOffscreen = false;
            shell.traits.launchesOffSlopes = false;
            ShellRoom::slide(shell, 3.0f);
            bool grounded = true;
            bool over = room.stepUntil({}, [&] {
                grounded = grounded && shell.isOnFloor();
                return shell.x > 300.0f;
            });
            check(over && grounded, "with launching off, it hugs the hill all the way over (x %g)", shell.x);
        }
        {
            // Only climbing launches it: off flat ground it still follows a slope down.
            ShellRoom room({ 60 }, {},
                { { { "kind", "polygon" }, { "points", { { 100, 160 }, { 100, 112 }, { 200, 112 }, { 248, 160 } } } } });
            Shell& shell = *room.shells.at(0);
            shell.traits.despawnsOffscreen = false;
            shell.x = shell.xPrevious = 150.0f;
            shell.y = shell.yPrevious = 112.0f;
            room.steps(3);
            ShellRoom::slide(shell, 3.0f);
            bool grounded = shell.isOnFloor();
            bool down = room.stepUntil({}, [&] {
                grounded = grounded && shell.isOnFloor();
                return shell.x > 260.0f;
            });
            check(down && grounded && shell.y == SHELL_FLOOR, "flat to downhill, it stays on the ground (x %g y %g)", shell.x,
                shell.y);
        }
        {
            // A blue block thrown up the hill does the same.
            ShellRoom room({}, {}, hill);
            BlueBlock& block = *room.level->create<BlueBlock>(room.level.get(), 100.0f, SHELL_FLOOR);
            room.place(70.0f);
            room.steps(40, { Key::Right });
            room.step();
            room.step({ Key::Z });
            room.steps(12, { Key::Z });
            room.steps(10, { Key::Right, Key::Z });
            room.step({ Key::Right });
            bool thrown = block.moving && block.x < 200.0f;
            // It's let go in the air: down first, then up the hill.
            bool tookOff = room.stepUntil({}, [&] { return !room.contains(&block) || block.isOnFloor(); }) &&
                room.stepUntil({}, [&] { return !room.contains(&block) || !block.isOnFloor(); });
            check(thrown && tookOff && room.contains(&block) && block.x > 244.0f && block.x < 254.0f && block.vspd < -2.0f,
                "a thrown blue block flies off the top too (x %g vspd %g)", block.x, block.vspd);
        }
    }

    // Enemies knocked out in a row: the same rising reward whether it's by
    // sliding into them, by stomping without landing, or with a kicked shell.
    void testCombos()
    {
        {
            ShellRoom room({}, { 100, 116, 132, 148, 164, 180, 196, 212 });
            Player& player = *room.player;
            const auto data = [&]() -> Game::CharacterData& { return room.game.dataFor(room.game.playerCharacter); };
            const int livesBefore = data().lives;
            room.place(70.0f);
            player.sliding = player.doSlideAnimation = true;
            bool seven = false;
            // (The knocked-out ones drop out of the level as it goes.)
            for (int i = 0; i < 200 && room.count<BeachKoopa>() > 0; ++i)
            {
                player.hspd = 2.0f;
                room.step();
                if (room.count<BeachKoopa>() == 1 && !seven)
                {
                    seven = true;
                    check(player.sliding && player.slideChain == 7 && data().lives == livesBefore &&
                            data().score == 200 + 400 + 800 + 1000 + 2000 + 4000 + 8000,
                        "sliding through seven enemies scores more for each, up to 8000 (chain %d, score %d)",
                        player.slideChain, data().score);
                }
            }
            check(seven && room.count<BeachKoopa>() == 0 && player.slideChain == 8 && data().lives == livesBefore + 1 &&
                    data().score == 16400,
                "the eighth in one slide is an extra life instead (%d left, chain %d, lives +%d)", room.count<BeachKoopa>(),
                player.slideChain, data().lives - livesBefore);
            Points* last = nullptr;
            for (const auto& object : room.level->objects)
                if (auto* points = dynamic_cast<Points*>(object.get()))
                    last = points;
            check(last != nullptr && last->lives == 1 && last->value == 0, "shown as a 1UP");
            player.hspd = 0.0f;
            room.steps(3);
            check(!player.sliding && player.slideChain == 0, "the row ends with the slide (chain %d)", player.slideChain);
        }
        {
            // A shell slid into counts too.
            ShellRoom room({ 100 }, { 130 });
            Player& player = *room.player;
            room.place(70.0f);
            player.sliding = player.doSlideAnimation = true;
            for (int i = 0; i < 80 && room.count<BeachKoopa>() > 0; ++i)
            {
                player.hspd = 2.0f;
                room.step();
            }
            check(room.count<Shell>() == 0 && room.count<BeachKoopa>() == 0 && player.slideChain == 2 &&
                    room.game.dataFor(room.game.playerCharacter).score == 600,
                "a shell and an enemy in one slide are a row of two (%d)", player.slideChain);
        }
        {
            // Stomps: a row lasts until the player's back on the ground.
            ShellRoom room({}, { 100, 200 });
            Player& player = *room.player;
            const auto data = [&]() -> Game::CharacterData& { return room.game.dataFor(room.game.playerCharacter); };
            room.stompOn(*room.koopas.at(0));
            check(player.stompChain == 1 && data().score == 200, "a stomp scores 200 (chain %d, score %d)", player.stompChain,
                data().score);
            Points* points = room.find<Points>();
            check(points != nullptr && points->value == 200 && points->x == 100.0f && points->y == SHELL_FLOOR - 12.0f,
                "shown over what was stomped (%g, %g)", points ? points->x : 0.0f, points ? points->y : 0.0f);
            room.stompOn(*room.koopas.at(1));
            check(player.stompChain == 2 && data().score == 600, "the next without landing scores 400 (chain %d, score %d)",
                player.stompChain, data().score);
            bool landed = room.stepUntil({}, [&] { return player.isOnFloor(); }, 200);
            room.steps(2);
            check(landed && player.stompChain == 0, "landing ends the row (chain %d)", player.stompChain);

            const int livesBefore = data().lives;
            player.stompChain = Combo::SCORED;
            player.stompReward(player, Combo::Sounds::FromFirst);
            check(data().lives == livesBefore + 1 && data().score == 600, "past 8000 a stomp is an extra life, not points");
        }
        {
            // A kicked shell: 200 for the kick, then its own row for what it hits.
            ShellRoom room({ 100 }, { 150, 200 });
            const auto score = [&] { return room.game.dataFor(room.game.playerCharacter).score; };
            room.place(80.0f);
            bool kicked = room.stepUntil({ Key::Right }, [&] { return room.shells.at(0)->moving; }, 60);
            check(kicked && score() == 200, "kicking a shell away scores 200 (%d)", score());
            room.stepUntil({}, [&] { return room.count<BeachKoopa>() == 0; }, 120);
            check(score() == 200 + 200 + 400, "and what it knocks out scores 200, then 400 (%d)", score());
        }
        {
            // Knocking something out with a shell still in hand.
            ShellRoom room({ 100 }, { 160 });
            const auto score = [&] { return room.game.dataFor(room.game.playerCharacter).score; };
            check(room.pickUpFirstShell() && score() == 0, "picking a shell up scores nothing");
            room.stepUntil({ Key::Right, Key::Z }, [&] { return room.count<BeachKoopa>() == 0; }, 120);
            check(score() == 1000, "hitting an enemy with it in hand scores 1000 (%d)", score());
        }
        {
            // The number rises, eases to a stop and goes.
            ShellRoom room({});
            Points* points = room.level->create<Points>(room.level.get(), 100.0f, 100.0f, 200);
            room.steps(10);
            check(points->y == 90.0f, "it goes up a pixel a tick (%g)", points->y);
            room.steps(20);
            const float top = points->y;
            check(top < 84.0f && top > 76.0f, "eases to a stop about 20 up (%g)", top);
            room.steps(10);
            check(room.contains(points) && points->y == top, "hangs there");
            room.steps(20);
            check(!room.contains(points), "and is gone");
        }
    }

    void testShellHits()
    {
        {
            // A sliding shell knocks out everything in its way, with a combo.
            ShellRoom room({ 100 }, { 150, 200 });
            Shell& shell = *room.shells.at(0);
            ShellRoom::slide(shell, 3.0f);
            const int lives = room.game.dataFor(room.game.playerCharacter).lives;
            bool sparked = room.stepUntil({}, [&] { return !room.contains(room.koopas.at(0)); });
            check(sparked && room.count<Impact>() == 1, "a spark where it hits an enemy (%d)", room.count<Impact>());
            room.steps(40);
            check(!room.contains(room.koopas.at(0)) && !room.contains(room.koopas.at(1)) && shell.combo == 2 && shell.inPlay(),
                "a sliding shell knocks out the enemies in its way (combo %d)", shell.combo);
            check(!room.contains(room.koopas.at(0)) && room.deadEnemies() == 2, "they drop out of the level (%d)",
                room.deadEnemies());
            check(room.level->spawns.at(1).state == SpawnPoint::State::Dead, "for good");
            check(shell.moving && shell.hspd == 3.0f, "and it keeps going (hspd %g)", shell.hspd);
            check(room.game.dataFor(room.game.playerCharacter).lives == lives, "no extra life for two");
        }
        {
            // A resting shell is harmless to enemies.
            // (The shell is behind the koopa, or it would hop in.)
            ShellRoom room({ 104 }, { 100 });
            room.steps(20);
            check(room.contains(room.koopas.at(0)) && room.koopas.at(0)->alive() && room.shells.at(0)->inPlay() &&
                !room.shells.at(0)->occupied(), "a resting shell doesn't hurt enemies");
        }
        {
            // The eighth in a row is an extra life.
            ShellRoom room({ 60 }, { 90, 110, 130, 150, 170, 190, 210, 230 });
            Shell& shell = *room.shells.at(0);
            ShellRoom::slide(shell, 3.0f);
            const int lives = room.game.dataFor(room.game.playerCharacter).lives;
            room.place(20.0f);
            room.steps(70);
            check(shell.combo == 8 && room.game.dataFor(room.game.playerCharacter).lives == lives + 1,
                "eight in a row earns an extra life (combo %d)", shell.combo);
        }
        {
            // A sliding shell knocks out a resting one; two sliding ones take each other out.
            ShellRoom room({ 100, 160 });
            Shell& first = *room.shells.at(0);
            Shell& second = *room.shells.at(1);
            ShellRoom::slide(first, 3.0f);
            room.steps(30);
            check(first.inPlay() && !room.contains(&second) && first.combo == 1, "a sliding shell knocks out a resting one");

            ShellRoom both({ 100, 200 });
            ShellRoom::slide(*both.shells.at(0), 3.0f);
            ShellRoom::slide(*both.shells.at(1), -3.0f);
            both.steps(30);
            check(!both.contains(both.shells.at(0)) && !both.contains(both.shells.at(1)) && both.deadEnemies() == 2,
                "two sliding shells take each other out");
        }
        {
            // Far off screen a loose shell leaves play; its spawn point can bring a new one.
            ShellRoom room({ 100 });
            Shell& shell = *room.shells.at(0);
            ShellRoom::slide(shell, 3.0f);
            bool left = room.stepUntil({}, [&] { return !room.contains(&shell); }, 200);
            room.step();
            check(left && !room.contains(&shell) && room.level->spawns.at(0).state == SpawnPoint::State::Waiting,
                "a shell that slides far off screen leaves play");
        }
    }

    // ------------------------------------------------------- image layers

    // The koopa family's "color" field: declared in project.json, picks a row
    // of the koopa palette, and survives koopa -> shell -> koopa.
    void testObjectFields()
    {
        // The palette the koopa family's colours are rows of.
        const auto colorOf = [](const char* type) {
            const ObjectType* found = Objects::find(type);
            return found ? found->field("color") : nullptr;
        };
        for (const char* type : { "koopa", "shell", "beach_koopa" })
        {
            const ObjectField* color = colorOf(type);
            if (!check(color && !color->palette.empty(), "%s has a color field with a palette", type))
                return;
            // One palette row per option, or a colour would silently draw as another.
            const sf::Image palette(GetAssetDirectory(color->palette));
            check(palette.getSize().y == color->options.size(), "%s: %zu color options but %u palette rows", type,
                color->options.size(), palette.getSize().y);
            check(color->optionOf(nlohmann::json::object()) == 0, "%s: the default color is the palette's row 0", type);
        }
        check(Objects::find("koopa")->field("colour") == nullptr && colorOf("qblock") == nullptr && Objects::find("squid") == nullptr,
            "a field or a type that isn't declared isn't there");
        bool caught = false;
        try
        {
            Objects::find("koopa")->flag("winged", nlohmann::json::object());
        }
        catch (const std::logic_error&)
        {
            caught = true;
        }
        check(caught, "code that asks a type for a field it doesn't declare is told so");

        // What the editor is told.
        const nlohmann::json described = Objects::describe();
        nlohmann::json koopa, pipe;
        std::vector<std::string> order;
        for (const auto& entry : described)
        {
            order.push_back(entry["type"]);
            if (entry["type"] == "koopa")
                koopa = entry;
            if (entry["type"] == "pipe")
                pipe = entry;
        }
        check(order.size() == Objects::all().size() && order.front() == "player_start", "the editor's list has every type, in the table's order");
        check(koopa["fields"].size() == 1 && koopa["fields"][0]["name"] == "color" && koopa["fields"][0]["default"] == "green" &&
                koopa["fields"][0]["options"].size() == 4 && !koopa.contains("zone"),
            "a koopa is described with its color options (%s)", koopa.dump().c_str());
        check(pipe["zone"] == nlohmann::json({ 32.0, 32.0 }) && pipe["fields"].size() == 3 && pipe["fields"][1]["name"] == "name" &&
                pipe["fields"][1]["default"] == "" && !pipe["fields"][1].contains("options"),
            "a pipe is described with its zone and text fields (%s)", pipe.dump().c_str());

        // Every colour painted in the family's strips is in row 0, so every pixel can be recoloured.
        {
            const sf::Image palette(GetAssetDirectory(colorOf("koopa")->palette));
            for (const char* folder : { "sprites/koopa", "sprites/shell_green", "sprites/beach_koopa" })
                for (const auto& entry : std::filesystem::directory_iterator(GetAssetDirectory(folder)))
                {
                    const sf::Image strip(entry.path());
                    bool covered = true;
                    for (unsigned y = 0; y < strip.getSize().y && covered; ++y)
                        for (unsigned x = 0; x < strip.getSize().x && covered; ++x)
                        {
                            const sf::Color pixel = strip.getPixel({ x, y });
                            if (pixel.a == 0)
                                continue;
                            covered = false;
                            for (unsigned column = 0; column < palette.getSize().x && !covered; ++column)
                            {
                                const sf::Color entryColour = palette.getPixel({ column, 0 });
                                covered = entryColour.r == pixel.r && entryColour.g == pixel.g && entryColour.b == pixel.b;
                            }
                            check(covered, "%s: colour #%02x%02x%02x isn't in the koopa palette's row 0",
                                entry.path().filename().string().c_str(), pixel.r, pixel.g, pixel.b);
                        }
                }
        }

        // In a level: each object gets the row its color names, or row 0.
        {
            nlohmann::json data = levelData(100, 15);
            auto& objects = data["layers"][1]["objects"];
            objects.push_back({ { "type", "koopa" }, { "x", 100 }, { "y", 100 }, { "color", "red" } });
            objects.push_back({ { "type", "shell" }, { "x", 140 }, { "y", 100 }, { "color", "yellow" } });
            objects.push_back({ { "type", "koopa" }, { "x", 180 }, { "y", 100 } });
            Game game;
            Level level(data, &game);
            auto* red = dynamic_cast<Koopa*>(level.spawnNow(0));
            auto* yellow = dynamic_cast<Shell*>(level.spawnNow(1));
            auto* plain = dynamic_cast<Koopa*>(level.spawnNow(2));
            if (check(red && yellow && plain, "the three objects spawn"))
            {
                check(red->paletteRow() == 1 && red->palette(), "a red koopa draws with row 1 (got %d)", red->paletteRow());
                check(yellow->paletteRow() == 3, "a yellow shell draws with row 3 (got %d)", yellow->paletteRow());
                check(plain->paletteRow() == 0, "a koopa with no color is the default (row %d)", plain->paletteRow());
            }

            // A color the type doesn't offer stops the level loading, and says which object.
            objects.push_back({ { "type", "koopa" }, { "x", 220 }, { "y", 100 }, { "color", "purple" } });
            std::string message;
            try
            {
                Level bad(data, &game);
            }
            catch (const std::exception& error)
            {
                message = error.what();
            }
            check(message.find("koopa") != std::string::npos && message.find("purple") != std::string::npos &&
                    message.find("220") != std::string::npos,
                "a level with a purple koopa is refused, naming it (\"%s\")", message.c_str());
        }

        // Stomped, a blue koopa leaves a blue shell and a blue beach koopa;
        // and whoever gets into a blue shell, a blue koopa walks out.
        {
            ShellRoom room({});
            const Palette* palette = &Palette::get(colorOf("koopa")->palette);
            Koopa* koopa = room.level->create<Koopa>(room.level.get(), 100.0f, SHELL_FLOOR);
            koopa->setPalette(palette, 2);
            koopa->direction = -1;
            room.steps(4);
            room.stompOn(*koopa);
            Shell* shell = room.find<Shell>();
            BeachKoopa* loose = room.find<BeachKoopa>();
            if (check(shell && loose, "a stomped koopa leaves a shell and a beach koopa"))
            {
                check(shell->paletteRow() == 2 && shell->palette() == palette, "the shell keeps its colour (row %d)", shell->paletteRow());
                check(loose->paletteRow() == 2 && loose->palette() == palette, "so does the beach koopa (row %d)", loose->paletteRow());
                room.place(40.0f);
                bool back = room.stepUntil({}, [&] { return room.count<Koopa>() == 1; }, 800);
                Koopa* again = room.find<Koopa>();
                if (check(back && again, "it gets back into its shell"))
                    check(again->paletteRow() == 2 && again->palette() == palette, "and walks out the same colour (row %d)", again->paletteRow());
            }
        }
    }

    // ------------------------------------------------------- pipes and doors

    // Two areas joined by pipes, built from data: "main" (a floor at y 160,
    // time 300) and "bonus" (a floor at y 100, its own time 50, which must be
    // ignored). `tick` steps the level and follows warps, as the game loop does.
    struct WarpWorld
    {
        Game game;
        std::unique_ptr<Level> level;
        int swaps = 0;
        bool failLoads = false;

        static nlohmann::json area(const std::string& name)
        {
            nlohmann::json data = levelData(40, 15);
            data["shapes"] = nlohmann::json::array();
            auto floor = [&](float x, float y, float w) {
                data["shapes"].push_back({ { "kind", "rect" }, { "position", { x, y } }, { "size", { w, 16.0f } } });
            };
            auto& objects = data["layers"][1]["objects"];
            if (name == "main")
            {
                data["time"] = 300;
                floor(0, 160, 640);
                objects = { { { "type", "player_start" }, { "x", 40 }, { "y", 160 } } };
                objects.push_back({ { "type", "pipe" }, { "x", 96 }, { "y", 160 }, { "name", "a" }, { "to", "bonus:b" } });
                objects.push_back({ { "type", "door" }, { "x", 200 }, { "y", 128 }, { "name", "d1" }, { "to", ":d2" } });
                objects.push_back({ { "type", "door" }, { "x", 520 }, { "y", 128 }, { "name", "d2" } });
                // A wall with a sideways pipe in it, and where that comes out.
                data["shapes"].push_back({ { "kind", "rect" }, { "position", { 320, 96 } }, { "size", { 32, 64 } } });
                objects.push_back({ { "type", "pipe" }, { "x", 320 }, { "y", 128 }, { "direction", "right" }, { "name", "r1" }, { "to", ":r2" } });
                objects.push_back({ { "type", "pipe" }, { "x", 440 }, { "y", 128 }, { "direction", "right" }, { "name", "r2" } });
                // A hanging pipe (its mouth at y 100) that leads to the bonus area's start.
                objects.push_back({ { "type", "pipe" }, { "x", 260 }, { "y", 68 }, { "direction", "up" }, { "name", "u" }, { "to", "bonus" } });
            }
            else
            {
                data["time"] = 50;
                floor(0, 100, 640);
                objects = { { { "type", "player_start" }, { "x", 60 }, { "y", 100 } } };
                objects.push_back({ { "type", "pipe" }, { "x", 200 }, { "y", 100 }, { "name", "b" }, { "to", "main:a" } });
            }
            return data;
        }

        std::unique_ptr<Level> load(const std::string& name)
        {
            if (failLoads)
                throw std::runtime_error("no such area");
            auto loaded = std::make_unique<Level>(area(name), &game);
            loaded->path = name + ".json";
            return loaded;
        }

        WarpWorld()
        {
            Keys::keys.fill(false);
            Keys::keysLast.fill(false);
            level = load("main");
        }

        ~WarpWorld()
        {
            Keys::keys.fill(false);
            Keys::keysLast.fill(false);
        }

        Player& player() { return *level->player; }

        void place(float x, float y)
        {
            player().x = player().xPrevious = x;
            player().y = player().yPrevious = y;
            player().hspd = player().vspd = 0.0f;
        }

        void tick(std::initializer_list<sf::Keyboard::Scancode> held = {})
        {
            Keys::keysLast = Keys::keys;
            Keys::keys.fill(false);
            for (auto key : held)
                Keys::keys[static_cast<size_t>(key)] = true;
            level->step();
            if (Level::followWarp(level, [this](const std::string& name) { return load(name); }))
                ++swaps;
        }

        void ticks(int count, std::initializer_list<sf::Keyboard::Scancode> held = {})
        {
            for (int i = 0; i < count; ++i)
                tick(held);
        }

        // Steps until the player is under control again; false if that takes too long.
        bool arrive(std::initializer_list<sf::Keyboard::Scancode> held = {}, int limit = 200)
        {
            for (int i = 0; i < limit && player().travelling(); ++i)
                tick(held);
            return !player().travelling();
        }
    };

    void testWarps()
    {
        const auto DOWN = sf::Keyboard::Scancode::Down, UP = sf::Keyboard::Scancode::Up, RIGHT = sf::Keyboard::Scancode::Right;

        {
            // Down a pipe into another area and back.
            WarpWorld world;
            world.place(112, 160);
            world.ticks(90);
            check(world.player().isOnFloor() && !world.player().travelling() && world.level->levelTime == 298,
                "standing on a pipe does nothing by itself (time %d)", world.level->levelTime);
            world.place(140, 160);
            world.ticks(5, { DOWN });
            check(!world.player().travelling(), "nor does ducking beside it");

            world.place(112, 160);
            world.ticks(2);
            const int timeBefore = world.level->levelTime;
            world.tick({ DOWN });
            check(world.player().travelling(), "holding Down on top of it starts the trip");
            world.ticks(10, { DOWN });
            check(world.player().y > 165.0f && world.player().x == 112.0f && world.swaps == 0, "the player sinks into it (y %g)", world.player().y);
            for (int i = 0; i < 40 && world.swaps == 0; ++i)
                world.tick({ DOWN });
            check(world.swaps == 1 && world.level->name() == "bonus", "and ends up in the other area ('%s')", world.level->name().c_str());
            check(!world.game.pendingWarp, "the trip is over as far as the game knows");
            check(world.player().travelling() && world.player().x == 216.0f && world.player().y > 100.0f && world.level->fade > 0.0f,
                "inside the pipe it leads to, coming out in the dark (x %g y %g)", world.player().x, world.player().y);
            const bool out = world.arrive({ DOWN });
            check(out && world.player().x == 216.0f && world.player().y == 100.0f && world.level->fade == 0.0f,
                "out on top of that pipe (x %g y %g)", world.player().x, world.player().y);
            check(world.level->timeLimit == 300 && world.level->levelTime == timeBefore,
                "the clock came along and didn't run during the trip (%d of %d, was %d)", world.level->levelTime,
                world.level->timeLimit, timeBefore);
            // (The player rests 14 px left of the middle of the screen.)
            check(world.level->camX == 216.0f + 14.0f - GAME_WIDTH / 2.0f, "the camera is there already (camX %g)", world.level->camX);
            const float camX = world.level->camX;
            world.ticks(30, { DOWN });
            check(!world.player().travelling() && world.swaps == 1, "still holding Down doesn't send them straight back");
            check(std::fabs(world.level->camX - camX) <= 2.0f, "and the camera isn't still catching up (%g -> %g)", camX, world.level->camX);
            world.ticks(3);
            world.tick({ DOWN });
            check(world.player().travelling(), "letting go and pressing again does");
            for (int i = 0; i < 40 && world.swaps == 1; ++i)
                world.tick({ DOWN });
            const bool back = world.arrive();
            check(world.swaps == 2 && back && world.level->name() == "main" && world.player().x == 112.0f && world.player().y == 160.0f,
                "back out of the first pipe (x %g y %g)", world.player().x, world.player().y);
        }
        {
            // A door to another door in the same area.
            WarpWorld world;
            world.place(208, 160);
            world.ticks(3);
            world.ticks(3, { DOWN });
            check(!world.player().travelling(), "a door doesn't open for Down");
            world.tick({ UP });
            check(world.player().travelling(), "it opens for Up");
            const Level* before = world.level.get();
            const bool there = world.arrive({ UP });
            check(there && world.level.get() == before && world.swaps == 0, "a trip within the area doesn't reload it");
            check(world.player().x == 528.0f && world.player().y == 160.0f, "the player stands at the other door (x %g y %g)",
                world.player().x, world.player().y);
            check(world.level->camX > 300.0f, "with the camera on them (camX %g)", world.level->camX);
            world.ticks(20, { UP });
            check(!world.player().travelling(), "which, having no destination, takes them nowhere");
        }
        {
            // Sideways: walk into the mouth of a pipe in a wall.
            WarpWorld world;
            world.place(300, 160);
            bool in = false;
            for (int i = 0; i < 60 && !in; ++i)
            {
                world.tick({ RIGHT });
                in = world.player().travelling();
            }
            check(in && world.player().x >= 314.0f && world.player().x <= 317.0f, "walking into a sideways pipe goes in (x %g)", world.player().x);
            const bool out = world.arrive({ RIGHT });
            check(out && world.player().x == 428.0f && world.player().y == 160.0f && world.player().facingDirection == -1,
                "and comes out of the other one's mouth, facing away from it (x %g y %g)", world.player().x, world.player().y);
        }
        {
            // Up into a hanging pipe, to an area's start.
            WarpWorld world;
            world.place(276, 114);
            world.tick({ UP });
            check(world.player().travelling(), "head at the mouth of a hanging pipe, Up goes in");
            for (int i = 0; i < 40 && world.swaps == 0; ++i)
                world.tick({ UP });
            const bool out = world.arrive();
            check(world.swaps == 1 && out && world.level->name() == "bonus" && world.player().x == 60.0f && world.player().y == 100.0f,
                "a destination with no entrance is that area's start (x %g y %g)", world.player().x, world.player().y);
        }
        {
            // The destination won't load: the player comes back out where they went in.
            WarpWorld world;
            world.place(112, 160);
            world.ticks(2);
            world.failLoads = true;
            world.ticks(40, { DOWN });
            const bool out = world.arrive();
            check(out && world.swaps == 0 && world.level->name() == "main" && world.player().x == 112.0f && world.player().y == 160.0f &&
                    world.level->fade == 0.0f,
                "a trip that can't finish puts the player back on the pipe (x %g y %g)", world.player().x, world.player().y);
        }
        {
            // In a pipe, only the part of the player outside the mouth is drawn.
            WarpWorld world;
            world.place(112, 160);
            world.ticks(2);
            sf::RenderTexture target({ GAME_WIDTH, GAME_HEIGHT });
            auto drawn = [&](int& below) {
                target.clear(sf::Color::Transparent);
                target.setView(world.level->getCameraView(1.0f));
                world.player().draw(target, 1.0f);
                // (The player stands a pixel into the ground, so the mouth is at 161.)
                const int mouth = target.mapCoordsToPixel({ 0.0f, 161.0f }).y;
                target.display();
                const sf::Image image = target.getTexture().copyToImage();
                int pixels = 0;
                below = 0;
                for (unsigned y = 0; y < image.getSize().y; ++y)
                    for (unsigned x = 0; x < image.getSize().x; ++x)
                        if (image.getPixel({ x, y }).a > 0)
                        {
                            ++pixels;
                            below += static_cast<int>(y) >= mouth;
                        }
                return pixels;
            };
            int below = 0;
            const int whole = drawn(below);
            check(whole > 100 && below == 0, "on the pipe the whole player shows (%d px)", whole);
            world.ticks(11, { DOWN });
            const int part = drawn(below);
            check(part > 0 && part < whole && below == 0, "10 px in, less of them shows and nothing below the mouth (%d px, %d below)", part, below);
            world.ticks(18, { DOWN });
            const int none = drawn(below);
            check(none == 0, "nearly all the way in, nothing shows (%d px)", none);
        }
        {
            // Bad destinations stop the level loading.
            auto refusal = [](const nlohmann::json& data, const std::filesystem::path& file = {}) {
                Game game;
                try
                {
                    if (file.empty())
                        Level level(data, &game);
                    else
                    {
                        std::ofstream(file) << data.dump();
                        Level level(file, &game);
                    }
                }
                catch (const std::exception& error)
                {
                    return std::string(error.what());
                }
                return std::string();
            };
            auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };

            nlohmann::json data = WarpWorld::area("main");
            check(refusal(data).empty(), "the test area loads");
            auto& objects = data["layers"][1]["objects"];
            objects[2]["to"] = ":nowhere";
            std::string message = refusal(data);
            check(has(message, "nowhere") && has(message, "door 'd1'") && has(message, "200"), "a door to an entrance that isn't there is refused (\"%s\")", message.c_str());
            objects[2]["to"] = ":d2";
            objects[3]["name"] = "a";
            message = refusal(data);
            check(has(message, "same name"), "two entrances with one name are refused (\"%s\")", message.c_str());
            objects[3]["name"] = "d2";
            objects[4]["direction"] = "sideways";
            message = refusal(data);
            check(has(message, "sideways"), "a pipe with a made-up direction is refused (\"%s\")", message.c_str());
            objects[4]["direction"] = "right";

            // From files, the other area is checked too.
            const std::filesystem::path folder = std::filesystem::temp_directory_path() / "smw_warp_test";
            std::filesystem::remove_all(folder);
            std::filesystem::create_directories(folder);
            std::ofstream(folder / "bonus.json") << WarpWorld::area("bonus").dump();
            check(refusal(data, folder / "main.json").empty(), "areas saved as files load");
            objects[1]["to"] = "bonus:zzz";
            message = refusal(data, folder / "main.json");
            check(has(message, "bonus.json") && has(message, "zzz"), "a pipe to a missing entrance in another file is refused (\"%s\")", message.c_str());
            objects[1]["to"] = "cellar:b";
            message = refusal(data, folder / "main.json");
            check(has(message, "cellar.json"), "so is a pipe to an area with no file (\"%s\")", message.c_str());

            // And the game finds the other file by itself.
            objects[1]["to"] = "bonus:b";
            std::ofstream(folder / "main.json") << data.dump();
            Game game;
            auto level = std::make_unique<Level>(folder / "main.json", &game);
            game.pendingWarp = "bonus:b";
            const bool swapped = Level::followWarp(level);
            check(swapped && level->name() == "bonus" && level->path == folder / "bonus.json" && level->player->travelling(),
                "following a warp loads the area's file from the same folder");
            std::filesystem::remove_all(folder);
        }
    }

    // What the level editor's backend relies on: making a single object from
    // its level data, the editor's view of an object, and dropping cached art.
    void testEditorSupport()
    {
        Game game;
        Level level(levelData(16, 16), &game);
        auto* koopa = dynamic_cast<Koopa*>(level.place({ { "type", "koopa" }, { "x", 96 }, { "y", 96 }, { "color", "red" } }));
        check(koopa && koopa->x == 96.0f && koopa->y == 96.0f && koopa->paletteRow() == 1,
            "place() makes a waiting kind of object at once, with its fields");
        check(level.place({ { "type", "nonsense" }, { "x", 0 }, { "y", 0 } }) == nullptr, "an unknown type makes nothing");
        check(level.place({ { "type", "player_start" }, { "x", 40 }, { "y", 40 } }) == nullptr, "nor does player_start, which isn't an object");
        bool refused = false;
        try
        {
            level.place({ { "type", "koopa" }, { "x", 0 }, { "y", 0 }, { "color", "purple" } });
        }
        catch (const std::exception&)
        {
            refused = true;
        }
        check(refused, "a field value the type doesn't offer is refused");

        // drawInEditor: the same as draw() unless overridden; the orbiting block adds its path.
        auto drawn = [](GameObject& object, bool editor) {
            sf::RenderTexture target({ 192, 192 });
            target.clear(sf::Color::Transparent);
            if (editor)
                object.drawInEditor(target);
            else
                object.draw(target, 1.0f);
            target.display();
            const sf::Image image = target.getTexture().copyToImage();
            int pixels = 0;
            for (unsigned y = 0; y < image.getSize().y; ++y)
                for (unsigned x = 0; x < image.getSize().x; ++x)
                    pixels += image.getPixel({ x, y }).a > 0;
            return pixels;
        };
        if (koopa)
            check(drawn(*koopa, true) == drawn(*koopa, false) && drawn(*koopa, false) > 50, "a koopa looks the same in the editor as in the game");
        GameObject* orbiting = level.place({ { "type", "sineqblock" }, { "x", 96 }, { "y", 96 } });
        if (check(orbiting != nullptr, "place() makes an orbiting block"))
            check(drawn(*orbiting, false) > 200 && drawn(*orbiting, true) > drawn(*orbiting, false) + 100,
                "the orbiting block draws its path as well, in the editor only (%d px vs %d)", drawn(*orbiting, true), drawn(*orbiting, false));
    }

    // The editor drops cached art when files change on disk (only ever with
    // nothing alive that was drawn from it): everything loads again afterwards.
    void testForgettingArt()
    {
        Sprite::forgetAll();
        Palette::clear();
        Textures::clear();
        Game game;
        Level level(GetAssetDirectory("levels/test.json"), &game);
        auto* koopa = dynamic_cast<Koopa*>(level.place({ { "type", "koopa" }, { "x", 96 }, { "y", 96 }, { "color", "blue" } }));
        sf::RenderTexture target({ 192, 192 });
        target.clear(sf::Color::Transparent);
        if (check(koopa != nullptr, "objects can be made after the art was forgotten"))
            koopa->draw(target, 1.0f);
        target.display();
        const sf::Image image = target.getTexture().copyToImage();
        int blue = 0;
        for (unsigned y = 0; y < image.getSize().y; ++y)
            for (unsigned x = 0; x < image.getSize().x; ++x)
            {
                const sf::Color pixel = image.getPixel({ x, y });
                blue += pixel.a > 0 && pixel.b > 200 && pixel.r < 100;
            }
        check(blue > 0, "and are drawn, palette and all (%d blue px)", blue);
    }

    // A squirrel is plain unless its "feral" field says otherwise; feral ones
    // look different and run twice as fast.
    void testSquirrel()
    {
        nlohmann::json data = levelData(40, 15);
        data["shapes"] = nlohmann::json::array({ { { "kind", "rect" }, { "position", { 0, 160 } }, { "size", { 640, 16 } } } });
        Game game;
        Level level(data, &game);
        auto* plain = dynamic_cast<Squirrel*>(level.place({ { "type", "squirrel" }, { "x", 200 }, { "y", 160 } }));
        auto* feral = dynamic_cast<Squirrel*>(level.place({ { "type", "squirrel" }, { "x", 300 }, { "y", 160 }, { "feral", true } }));
        if (!check(plain && feral, "squirrels can be placed"))
            return;
        check(!plain->isFeral() && feral->isFeral(), "one is feral because its field says so");

        // Red eyes only on the feral one, and it draws more (the smoke).
        auto drawn = [](GameObject& object, int& red) {
            sf::RenderTexture target({ 400, 200 });
            target.clear(sf::Color::Transparent);
            object.draw(target, 1.0f);
            target.display();
            const sf::Image image = target.getTexture().copyToImage();
            int pixels = 0;
            red = 0;
            for (unsigned y = 0; y < image.getSize().y; ++y)
                for (unsigned x = 0; x < image.getSize().x; ++x)
                {
                    const sf::Color pixel = image.getPixel({ x, y });
                    pixels += pixel.a > 0;
                    red += pixel.a > 0 && pixel.r > 230 && pixel.g < 60 && pixel.b < 60;
                }
            return pixels;
        };
        int plainRed = 0, feralRed = 0;
        const int plainPixels = drawn(*plain, plainRed), feralPixels = drawn(*feral, feralRed);
        check(plainRed == 0 && feralRed > 0, "only the feral one has red eyes (%d and %d red px)", plainRed, feralRed);
        check(feralPixels > plainPixels + 10, "and smoke over its head (%d px against %d)", feralPixels, plainPixels);

        // Both walk toward the player (at the far left); the feral one covers twice the ground.
        level.player->x = level.player->xPrevious = 16.0f;
        level.player->y = level.player->yPrevious = 160.0f;
        for (int i = 0; i < 40; ++i)
        {
            level.player->x = level.player->xPrevious = 16.0f;
            level.step();
        }
        const float plainMoved = 200.0f - plain->x, feralMoved = 300.0f - feral->x;
        check(plainMoved > 15.0f && std::fabs(feralMoved - 2.0f * plainMoved) <= 2.0f,
            "in 40 frames the plain one walks %g px and the feral one %g", plainMoved, feralMoved);
    }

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

        // Every song's files open, and their loops fit inside them. (The songs
        // are built by resources/music/compose.py and aren't in the repository,
        // so one that hasn't been built is skipped rather than failed.)
        int notBuilt = 0;
        for (const auto& [name, song] : project.music)
        {
            for (const MusicInfo::Part* part : { &song.normal, &song.hurry })
            {
                if (part->file.empty())
                    continue;
                if (!std::filesystem::exists(GetAssetDirectory(part->file)))
                {
                    ++notBuilt;
                    continue;
                }
                sf::Music music;
                if (!check(music.openFromFile(GetAssetDirectory(part->file)), "%s: open %s", name.c_str(),
                        part->file.c_str()))
                    continue;
                const float duration = music.getDuration().asSeconds();
                check(part->loopStart < duration && part->loopEnd <= duration + 0.01f,
                    "%s: loop [%g, %g] inside the %gs file", part->file.c_str(), part->loopStart, part->loopEnd, duration);
            }
        }
        if (notBuilt > 0)
            std::printf("    (%d music files aren't built, skipped)\n", notBuilt);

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
        { "forgetting_art", testForgettingArt },
        { "tile_transform", testTileTransform },
        { "tile_orientation_rendering", testTileOrientationRendering },
        { "tile_collision", testTileCollision },
        { "test_level_loads", testTestLevelLoads },
        { "level_errors", testLevelErrors },
        { "file_watcher", testFileWatcher },
        { "reload_carries_state", testReloadCarriesState },
        { "koopa_movement", testBeachKoopaMovement },
        { "spawning", testSpawning },
        { "stomping", testStomping },
        { "koopas_in_test_level", testBeachKoopasInTestLevel },
        { "shell_kicking", testShellKicking },
        { "shell_carrying", testShellCarrying },
        { "shell_throwing", testShellThrowing },
        { "shell_hits", testShellHits },
        { "combos", testCombos },
        { "koopa_shells", testKoopaShells },
        { "blue_block", testBlueBlock },
        { "object_fields", testObjectFields },
        { "pipes_and_doors", testWarps },
        { "editor_support", testEditorSupport },
        { "squirrel", testSquirrel },
        { "image_layers", testImageLayers },
        { "music_and_time", testMusicAndTime },
    };
}
