#include "level.h"

#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "backgroundlayer.h"
#include "beachkoopa.h"
#include "blueblock.h"
#include "koopa.h"
#include "palette.h"
#include "player.h"
#include "project.h"
#include "qblock.h"
#include "shell.h"
#include "sineqblock.h"
#include "tilecollision.h"
#include "tilemaplayer.h"
#include "warp.h"
#include "tiles.h"

namespace
{
    constexpr int FORMAT_VERSION = 1;

    sf::Color parseColor(const std::string& text)
    {
        std::string hex = !text.empty() && text[0] == '#' ? text.substr(1) : text;
        if (hex.size() == 6)
            hex += "FF";
        if (hex.size() != 8)
            throw std::runtime_error("bad color '" + text + "' (expected #RRGGBB or #RRGGBBAA)");
        const unsigned long value = std::stoul(hex, nullptr, 16);
        return sf::Color(static_cast<std::uint8_t>((value >> 24) & 0xFF), static_cast<std::uint8_t>((value >> 16) & 0xFF),
            static_cast<std::uint8_t>((value >> 8) & 0xFF), static_cast<std::uint8_t>(value & 0xFF));
    }

    sf::Vector2f parsePoint(const nlohmann::json& data)
    {
        return { data.at(0).get<float>(), data.at(1).get<float>() };
    }

    // Object types a level can place. `create` makes the object at (x, y)
    // and returns it (or nullptr for markers like player_start). `spawns`:
    // the object comes and goes with the camera through a spawn point (see
    // SpawnPoint) instead of existing from the start.
    struct ObjectType
    {
        std::function<GameObject*(Room&, const nlohmann::json&, float, float)> create;
        bool spawns = false;
    };

    // Dresses an object in the palette row its "color" field picks (the
    // field, its options and its palette are in project.json). Without such a
    // field it keeps the colours it's painted in.
    template <typename T>
    T* colored(T* object, const char* type, const nlohmann::json& data)
    {
        const ObjectField* field = Project::get().field(type, "color");
        if (field && !field->palette.empty())
            object->setPalette(&Palette::get(field->palette), field->optionOf(data));
        return object;
    }

    // An object's text field: its own value, else project.json's default
    // for the field, else `fallback`.
    std::string textField(const char* type, const char* name, const nlohmann::json& data, const char* fallback)
    {
        const ObjectField* field = Project::get().field(type, name);
        const nlohmann::json value = field ? field->valueOf(data) : data.value(name, nlohmann::json(fallback));
        return value.is_string() ? value.get<std::string>() : fallback;
    }

    Warp* makeWarp(Room& room, const char* type, Warp::Kind kind, const nlohmann::json& data, float x, float y)
    {
        Warp* warp = room.create<Warp>(&room, x, y, kind);
        warp->name = textField(type, "name", data, "");
        warp->to = textField(type, "to", data, "");
        return warp;
    }

    Warp::Kind pipeKind(const nlohmann::json& data)
    {
        const std::string direction = textField("pipe", "direction", data, "down");
        if (direction == "down") return Warp::Kind::PipeDown;
        if (direction == "up") return Warp::Kind::PipeUp;
        if (direction == "left") return Warp::Kind::PipeLeft;
        if (direction == "right") return Warp::Kind::PipeRight;
        throw std::runtime_error("pipe: direction is '" + direction + "', which isn't down, up, left or right");
    }

    std::string describe(const Warp& warp)
    {
        const std::string what = warp.kind == Warp::Kind::Door ? "door" : "pipe";
        return what + (warp.name.empty() ? "" : " '" + warp.name + "'") + " at (" + std::to_string(static_cast<int>(warp.x)) + ", " +
            std::to_string(static_cast<int>(warp.y)) + ")";
    }

    const std::unordered_map<std::string, ObjectType>& objectTypes()
    {
        static const std::unordered_map<std::string, ObjectType> types = {
            { "player_start", { [](Room& room, const nlohmann::json&, float x, float y) -> GameObject*
                {
                    static_cast<Level&>(room).playerStart = { x, y };
                    return nullptr;
                } } },
            { "pipe", { [](Room& room, const nlohmann::json& data, float x, float y) -> GameObject*
                { return makeWarp(room, "pipe", pipeKind(data), data, x, y); } } },
            { "door", { [](Room& room, const nlohmann::json& data, float x, float y) -> GameObject*
                { return makeWarp(room, "door", Warp::Kind::Door, data, x, y); } } },
            { "qblock", { [](Room& room, const nlohmann::json&, float x, float y) -> GameObject*
                { return room.create<QBlock>(&room, x, y); } } },
            { "sineqblock", { [](Room& room, const nlohmann::json&, float x, float y) -> GameObject*
                { return room.create<SineQBlock>(&room, x, y); } } },
            // (Placed by its top-left corner, like the other blocks.)
            { "blue_block", { [](Room& room, const nlohmann::json&, float x, float y) -> GameObject*
                { return room.create<BlueBlock>(&room, x + 8.0f, y + 16.0f); } } },
            { "beach_koopa", { [](Room& room, const nlohmann::json& data, float x, float y) -> GameObject*
                { return colored(room.create<BeachKoopa>(&room, x, y), "beach_koopa", data); }, true } },
            { "koopa", { [](Room& room, const nlohmann::json& data, float x, float y) -> GameObject*
                { return colored(room.create<Koopa>(&room, x, y), "koopa", data); }, true } },
            { "shell", { [](Room& room, const nlohmann::json& data, float x, float y) -> GameObject*
                { return colored(room.create<Shell>(&room, x, y), "shell", data); }, true } },
        };
        return types;
    }
}

Level::Level(const std::filesystem::path& path, Game* game) : Room(game), path(path)
{
    std::ifstream input(path);
    if (!input)
        throw std::runtime_error("can't open level " + path.string());
    nlohmann::json data;
    try
    {
        data = nlohmann::json::parse(input);
    }
    catch (const nlohmann::json::exception& error)
    {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
    load(data);
}

Level::Level(const nlohmann::json& data, Game* game) : Room(game)
{
    load(data);
}

void Level::load(const nlohmann::json& data)
{
    const Project& project = Project::get();
    const int tileSize = project.tileSize;

    int version = data.value("version", 0);
    if (version != FORMAT_VERSION)
        throw std::runtime_error("level format version " + std::to_string(version) + " (expected " +
            std::to_string(FORMAT_VERSION) + ")");

    const int columns = data.at("size").at(0).get<int>();
    const int rows = data.at("size").at(1).get<int>();
    width = columns * tileSize;
    height = rows * tileSize;
    const std::string levelTheme = data.value("theme", "");

    music = data.value("music", "");
    if (!music.empty() && !project.song(music))
        throw std::runtime_error("no music '" + music + "' in project.json");
    timeLimit = data.value("time", 0);
    if (timeLimit < 0)
        throw std::runtime_error("time must be 0 (no limit) or more seconds");
    levelTime = timeLimit;

    const auto background = data.value("background", nlohmann::json::object());
    bgColor = parseColor(background.value("color", "#000000"));
    if (background.contains("images"))
        throw std::runtime_error("background.images: background images are image layers now (see docs/level-format.md)");

    if (data.contains("objects"))
        throw std::runtime_error("objects: objects belong to object layers now (see docs/level-format.md)");

    playerStart = { 48.0f, 48.0f };
    bool hasPlayerStart = false;
    for (const auto& layerData : data.value("layers", nlohmann::json::array()))
    {
        const std::string name = layerData.value("name", "");
        const std::string where = "layer '" + name + "'";

        if (layerData.contains("objects"))
        {
            const int layerDepth = layerData.value("depth", 0);
            for (const auto& objectData : layerData["objects"])
            {
                const std::string type = objectData.at("type").get<std::string>();
                auto found = objectTypes().find(type);
                if (found == objectTypes().end())
                {
                    std::cerr << "Level: unknown object type '" << type << "', skipped\n";
                    continue;
                }
                // A value its type doesn't offer stops the load here, not when it spawns.
                Project::get().checkObject(objectData);
                hasPlayerStart = hasPlayerStart || type == "player_start";
                const float x = objectData.at("x").get<float>();
                const float y = objectData.at("y").get<float>();
                const int depth = objectData.value("depth", layerDepth);
                const auto& create = found->second.create;
                if (found->second.spawns)
                {
                    SpawnPoint spawn;
                    spawn.x = x;
                    spawn.y = y;
                    spawn.create = [create, objectData, x, y, depth](Room& room)
                    {
                        GameObject* object = create(room, objectData, x, y);
                        if (object)
                            object->depth = depth;
                        return object;
                    };
                    spawns.push_back(std::move(spawn));
                }
                else if (GameObject* object = create(*this, objectData, x, y))
                    object->depth = depth;
            }
            continue;
        }

        if (layerData.contains("image"))
        {
            auto* layer = create<BackgroundLayer>(this, layerData["image"].get<std::string>());
            layer->depth = layerData.value("depth", 0);
            if (layerData.contains("parallax"))
            {
                const sf::Vector2f parallax = parsePoint(layerData["parallax"]);
                layer->parallaxX = parallax.x;
                layer->parallaxY = parallax.y;
            }
            if (layerData.contains("repeat"))
            {
                layer->repeatX = layerData["repeat"].at(0).get<bool>();
                layer->repeatY = layerData["repeat"].at(1).get<bool>();
            }
            if (layerData.contains("offset"))
            {
                const sf::Vector2f offset = parsePoint(layerData["offset"]);
                layer->offsetX = offset.x;
                layer->offsetY = offset.y;
            }
            continue;
        }

        if (!layerData.contains("tileset"))
            throw std::runtime_error(where + ": a layer needs a tileset (tiles) or an image");
        const TilesetInfo& tileset = project.tileset(layerData.at("tileset").get<std::string>());
        // The layer's own theme must exist. Without one it uses the level's
        // theme if the tileset has it (props won't have "grass"), else its first.
        std::string theme = layerData.value("theme", "");
        if (!theme.empty() && !tileset.hasTheme(theme))
            throw std::runtime_error(where + ": tileset '" + tileset.name + "' has no theme '" + theme + "'");
        if (theme.empty())
            theme = tileset.hasTheme(levelTheme) ? levelTheme : tileset.themes.front();

        const auto& rowData = layerData.at("tiles");
        if (rowData.size() != static_cast<size_t>(rows))
            throw std::runtime_error(where + ": " + std::to_string(rowData.size()) + " rows of tiles, level is " +
                std::to_string(rows) + " tall");
        std::vector<std::uint32_t> tiles;
        tiles.reserve(static_cast<size_t>(columns) * rows);
        for (size_t row = 0; row < rowData.size(); ++row)
        {
            if (rowData[row].size() != static_cast<size_t>(columns))
                throw std::runtime_error(where + ": row " + std::to_string(row) + " has " +
                    std::to_string(rowData[row].size()) + " tiles, level is " + std::to_string(columns) + " wide");
            for (const auto& value : rowData[row])
            {
                std::uint32_t tile = value.get<std::uint32_t>();
                int index = Tile::index(tile);
                if (index >= tileset.columns * tileset.rows)
                    throw std::runtime_error(where + ": tile " + std::to_string(index) + " isn't in tileset '" +
                        tileset.name + "'");
                tiles.push_back(tile);
            }
        }

        auto* layer = create<TilemapLayer>(this, tileset, theme, columns, rows, std::move(tiles), tileSize);
        layer->depth = layerData.value("depth", 0);
        if (layerData.value("collides", false))
            buildTileCollision(*this, *layer, tileset);
    }

    // Freeform collision shapes.
    for (const auto& shapeData : data.value("shapes", nlohmann::json::array()))
    {
        const std::string kind = shapeData.at("kind").get<std::string>();
        auto* solid = create<Solid>(this);
        if (kind == "rect")
        {
            sf::Vector2f position = parsePoint(shapeData.at("position"));
            sf::Vector2f size = parsePoint(shapeData.at("size"));
            solid->shape = CollisionShape::Rectangle;
            solid->x = position.x;
            solid->y = position.y;
            solid->width = size.x;
            solid->height = size.y;
            continue;
        }
        if (kind != "polyline" && kind != "polygon")
            throw std::runtime_error("unknown shape kind '" + kind + "'");
        solid->shape = kind == "polyline" ? CollisionShape::Polyline : CollisionShape::Polygon;
        for (const auto& point : shapeData.at("points"))
            solid->points.push_back(parsePoint(point));
        if (solid->points.size() < 2)
            throw std::runtime_error("a " + kind + " needs at least 2 points");
        solid->x = solid->points.front().x;
        solid->y = solid->points.front().y;
    }

    if (!hasPlayerStart)
        std::cerr << "Level: no player_start, using (48, 48)\n";

    player = create<Player>(this, *game);
    player->x = player->xPrevious = playerStart.x;
    player->y = player->yPrevious = playerStart.y;

    checkWarps();
}

GameObject* Level::place(const nlohmann::json& object)
{
    auto found = objectTypes().find(object.value("type", ""));
    if (found == objectTypes().end())
        return nullptr;
    Project::get().checkObject(object);
    return found->second.create(*this, object, object.value("x", 0.0f), object.value("y", 0.0f));
}

Warp* Level::entrance(const std::string& name) const
{
    for (const auto& object : objects)
        if (auto* warp = dynamic_cast<Warp*>(object.get()))
            if (warp->name == name)
                return warp;
    return nullptr;
}

void Level::checkWarps() const
{
    std::vector<const Warp*> warps;
    for (const auto& object : objects)
        if (const auto* warp = dynamic_cast<const Warp*>(object.get()))
            warps.push_back(warp);

    for (const Warp* warp : warps)
        for (const Warp* other : warps)
            if (warp != other && !warp->name.empty() && warp->name == other->name)
                throw std::runtime_error(describe(*warp) + ": another pipe or door here has the same name");

    for (const Warp* warp : warps)
    {
        if (warp->to.empty())
            continue;
        const std::string where = describe(*warp) + " leads to '" + warp->to + "', but ";
        std::string area, entranceName;
        Warp::parse(warp->to, area, entranceName);
        if (area.empty() && entranceName.empty())
            throw std::runtime_error(where + "that names neither an area nor an entrance");
        if (area.empty() || area == name())
        {
            if (!entranceName.empty() && !entrance(entranceName))
                throw std::runtime_error(where + "this area has no pipe or door named '" + entranceName + "'");
            continue;
        }
        // Another area. (A level built from data has no folder to look in.)
        if (path.empty())
            continue;
        const std::filesystem::path file = path.parent_path() / (area + ".json");
        std::ifstream input(file);
        if (!input)
            throw std::runtime_error(where + "there is no level " + file.filename().string());
        if (entranceName.empty())
            continue;
        const nlohmann::json other = nlohmann::json::parse(input, nullptr, false);
        bool found = false;
        if (other.is_object())
            for (const auto& layer : other.value("layers", nlohmann::json::array()))
                for (const auto& object : layer.value("objects", nlohmann::json::array()))
                {
                    const std::string type = object.value("type", "");
                    found = found || ((type == "pipe" || type == "door") && object.value("name", "") == entranceName);
                }
        if (!found)
            throw std::runtime_error(where + file.filename().string() + " has no pipe or door named '" + entranceName + "'");
    }
}

bool Level::followWarp(std::unique_ptr<Level>& level, const Loader& loader)
{
    Game* game = level->game;
    if (!game || !game->pendingWarp)
        return false;
    const std::string to = *game->pendingWarp;
    game->pendingWarp.reset();

    std::string area, entranceName;
    Warp::parse(to, area, entranceName);
    try
    {
        std::unique_ptr<Level> next;
        if (!area.empty() && area != level->name())
        {
            next = loader ? loader(area) : std::make_unique<Level>(level->path.parent_path() / (area + ".json"), game);
            if (!next)
                throw std::runtime_error("there is no area '" + area + "'");
        }
        Level& destination = next ? *next : *level;
        Warp* entrance = entranceName.empty() ? nullptr : destination.entrance(entranceName);
        if (!entranceName.empty() && !entrance)
            throw std::runtime_error("no pipe or door named '" + entranceName + "' there");

        if (next)
            next->continueFrom(*level);
        Player& player = *destination.player;
        if (entrance)
            entrance->receive(player);
        else
        {
            // No entrance named: the area's start, as the screen comes back.
            player.x = player.xPrevious = destination.playerStart.x;
            player.y = player.yPrevious = destination.playerStart.y;
            player.arrivedAt = nullptr;
            Player::Travel leg;
            leg.frames = 8;
            leg.animation = "idle";
            leg.fade = Player::Travel::Fade::In;
            player.travel(leg);
        }
        destination.snapCamera();
        if (!next)
            return false;
        level = std::move(next);
        return true;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Can't go to '" << to << "': " << error.what() << "\n";
        // Back out the way they went in.
        Player& player = *level->player;
        for (const auto& object : level->objects)
            if (object.get() == player.arrivedAt)
            {
                static_cast<Warp*>(object.get())->receive(player);
                return false;
            }
        level->fade = 0.0f;
        return false;
    }
}
