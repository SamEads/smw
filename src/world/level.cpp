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

    const std::unordered_map<std::string, ObjectType>& objectTypes()
    {
        static const std::unordered_map<std::string, ObjectType> types = {
            { "player_start", { [](Room& room, const nlohmann::json&, float x, float y) -> GameObject*
                {
                    static_cast<Level&>(room).playerStart = { x, y };
                    return nullptr;
                } } },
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

Level::Level(const std::filesystem::path& path, Game* game) : Room(game)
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
}
