#pragma once

#include <SFML/System/Vector2.hpp>

#include <json.hpp>

#include <string>
#include <unordered_map>
#include <vector>

// What a tile does to actors, before its orientation is applied.
struct TileBehavior
{
    enum class Kind
    {
        None,      // decoration: no collision
        Solid,     // a full solid block
        Semisolid, // stand on the top edge, pass through from below and the sides
        Surface    // a line through the tile (slopes); see `solid` and `ceiling`
    };

    Kind kind = Kind::None;
    // Surface: the line, tile-local pixels, in the tile's unrotated orientation.
    sf::Vector2f from, to;
    // Surface: false = one-way from above, like Semisolid; true = solid below the line.
    bool solid = false;
    // Surface: solid above the line instead, for a slope drawn as an underside.
    bool ceiling = false;
};

struct TilesetInfo
{
    std::string name;
    int columns = 0;
    int rows = 0;
    std::vector<std::string> themes;
    std::unordered_map<int, TileBehavior> behaviors;

    // None for tiles with no behavior.
    const TileBehavior& behavior(int index) const;
    bool hasTheme(const std::string& theme) const;
    // Asset-relative path of the PNG for a theme: tilesets/<name>/<theme>.png
    std::string texturePath(const std::string& theme) const;
};

// A setting each placed object of a type can have (the editor shows a control
// for it). An object that doesn't set it has the default.
struct ObjectField
{
    std::string name;
    // The choices, if it's a pick-one field. Empty: any value.
    std::vector<std::string> options;
    nlohmann::json fallback;
    // For a pick-one field that recolours the object: the palette image whose
    // rows are the options, in order (see render/palette.h). Empty: none.
    std::string palette;

    // The object's value: its own, or the default.
    nlohmann::json valueOf(const nlohmann::json& object) const;
    // Which option the object has, counting from 0. Throws if its value isn't
    // one of the options.
    int optionOf(const nlohmann::json& object) const;
};

// An object type. `sprite`, `origin` and `size` are what the editor needs to
// draw it; the game uses the type name and the fields.
struct ObjectInfo
{
    std::string sprite;    // asset-relative image (a strip's first frame is used)
    sf::Vector2f origin;   // the pixel of the image placed at the object's (x, y)
    sf::Vector2f size;     // frame size in the image; 0 = the whole image / one strip frame
    std::unordered_map<std::string, ObjectField> fields;
};

// A song. It plays `file` once up to loop.end, then repeats loop.start..loop.end
// (end 0 = the end of the file). When the level's time runs low the game
// switches to `hurry` (its own file and loop), or, if there is none, plays the
// normal file faster.
struct MusicInfo
{
    struct Part
    {
        std::string file;        // asset-relative
        float loopStart = 0.0f;  // seconds
        float loopEnd = 0.0f;    // seconds; 0 = end of file
    };

    std::string name;
    Part normal;
    Part hurry;                  // hurry.file empty: play `normal` faster
    float volume = 0.9f;
    float pitch = 1.0f;
};

// assets/project.json: the tilesets, themes, tile behaviors and object types
// shared by the game and the level editor. See docs/level-format.md.
class Project
{
public:
    int tileSize = 16;
    std::unordered_map<std::string, TilesetInfo> tilesets;
    std::unordered_map<std::string, ObjectInfo> objects;
    std::unordered_map<std::string, MusicInfo> music;

public:
    // Loaded from assets/project.json on first use.
    static const Project& get();
    // Re-reads assets/project.json (hot reload). Throws, keeping the old
    // project, if the file can't be parsed.
    static void reload();
    // Replaces the project with one built from `data` (tests).
    static void load(const nlohmann::json& data);

    // Throws if there is no such tileset.
    const TilesetInfo& tileset(const std::string& name) const;
    // nullptr if there is no such song.
    const MusicInfo* song(const std::string& name) const;
    // nullptr if the object type has no such field (or doesn't exist).
    const ObjectField* field(const std::string& type, const std::string& name) const;
    // Throws, naming the object, if one of its values isn't allowed by its
    // type's fields. Types and fields project.json doesn't list pass.
    void checkObject(const nlohmann::json& object) const;

private:
    static Project parse(const nlohmann::json& data);
};
