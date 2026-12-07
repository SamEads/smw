#include "project.h"

#include <algorithm>
#include <fstream>
#include <memory>
#include <stdexcept>

#include "assets.h"

namespace
{
    std::unique_ptr<Project>& current()
    {
        static std::unique_ptr<Project> project;
        return project;
    }

    nlohmann::json readProjectFile()
    {
        std::ifstream input(GetAssetDirectory("project.json"));
        if (!input)
            throw std::runtime_error("can't open assets/project.json");
        return nlohmann::json::parse(input);
    }

    TileBehavior parseBehavior(const nlohmann::json& data, const std::string& where)
    {
        TileBehavior behavior;
        if (data.is_string())
        {
            const std::string kind = data.get<std::string>();
            if (kind == "solid")
                behavior.kind = TileBehavior::Kind::Solid;
            else if (kind == "semisolid")
                behavior.kind = TileBehavior::Kind::Semisolid;
            else if (kind != "none")
                throw std::runtime_error(where + ": unknown behavior '" + kind + "'");
            return behavior;
        }

        if (!data.is_object() || !data.contains("surface"))
            throw std::runtime_error(where + ": expected \"solid\", \"semisolid\" or { \"surface\": [...] }");

        const auto& line = data["surface"];
        if (!line.is_array() || line.size() != 4)
            throw std::runtime_error(where + ": surface must be [x0, y0, x1, y1]");
        behavior.kind = TileBehavior::Kind::Surface;
        behavior.from = { line[0].get<float>(), line[1].get<float>() };
        behavior.to = { line[2].get<float>(), line[3].get<float>() };
        behavior.solid = data.value("solid", false);
        behavior.ceiling = data.value("ceiling", false);
        if (behavior.from.x == behavior.to.x)
            throw std::runtime_error(where + ": a surface can't be vertical");
        return behavior;
    }
}

const TileBehavior& TilesetInfo::behavior(int index) const
{
    static const TileBehavior none;
    auto found = behaviors.find(index);
    return found == behaviors.end() ? none : found->second;
}

bool TilesetInfo::hasTheme(const std::string& theme) const
{
    return std::find(themes.begin(), themes.end(), theme) != themes.end();
}

std::string TilesetInfo::texturePath(const std::string& theme) const
{
    return "tilesets/" + name + "/" + theme + ".png";
}

const Project& Project::get()
{
    if (!current())
        current() = std::make_unique<Project>(parse(readProjectFile()));
    return *current();
}

void Project::reload()
{
    // Parse first so a bad file leaves the current project in place.
    Project fresh = parse(readProjectFile());
    current() = std::make_unique<Project>(std::move(fresh));
}

void Project::load(const nlohmann::json& data)
{
    Project fresh = parse(data);
    current() = std::make_unique<Project>(std::move(fresh));
}

nlohmann::json ObjectField::valueOf(const nlohmann::json& object) const
{
    return object.contains(name) ? object[name] : fallback;
}

int ObjectField::optionOf(const nlohmann::json& object) const
{
    const nlohmann::json value = valueOf(object);
    if (value.is_string())
    {
        auto found = std::find(options.begin(), options.end(), value.get<std::string>());
        if (found != options.end())
            return static_cast<int>(found - options.begin());
    }
    std::string allowed;
    for (const std::string& option : options)
        allowed += (allowed.empty() ? "" : ", ") + option;
    throw std::runtime_error(name + " is " + value.dump() + ", which isn't one of: " + allowed);
}

const ObjectField* Project::field(const std::string& type, const std::string& name) const
{
    auto object = objects.find(type);
    if (object == objects.end())
        return nullptr;
    auto found = object->second.fields.find(name);
    return found == object->second.fields.end() ? nullptr : &found->second;
}

void Project::checkObject(const nlohmann::json& object) const
{
    auto found = objects.find(object.value("type", ""));
    if (found == objects.end())
        return;
    for (const auto& [name, field] : found->second.fields)
    {
        if (field.options.empty())
            continue;
        try
        {
            field.optionOf(object);
        }
        catch (const std::exception& error)
        {
            throw std::runtime_error("object '" + found->first + "' at (" + object.value("x", nlohmann::json(0)).dump() + ", " +
                object.value("y", nlohmann::json(0)).dump() + "): " + error.what());
        }
    }
}

const TilesetInfo& Project::tileset(const std::string& name) const
{
    auto found = tilesets.find(name);
    if (found == tilesets.end())
        throw std::runtime_error("project.json has no tileset '" + name + "'");
    return found->second;
}

const MusicInfo* Project::song(const std::string& name) const
{
    auto found = music.find(name);
    return found == music.end() ? nullptr : &found->second;
}

namespace
{
    // "music/x.ogg" or { "file": "music/x.ogg", "loop": [start, end?] }
    MusicInfo::Part parseMusicPart(const nlohmann::json& data, const std::string& where)
    {
        MusicInfo::Part part;
        if (data.is_string())
        {
            part.file = data.get<std::string>();
            return part;
        }
        part.file = data.at("file").get<std::string>();
        if (data.contains("loop"))
        {
            const auto& loop = data["loop"];
            if (!loop.is_array() || loop.empty() || loop.size() > 2)
                throw std::runtime_error(where + ": loop is [start] or [start, end], in seconds");
            part.loopStart = loop[0].get<float>();
            if (loop.size() == 2)
                part.loopEnd = loop[1].get<float>();
            if (part.loopStart < 0 || (part.loopEnd != 0 && part.loopEnd <= part.loopStart))
                throw std::runtime_error(where + ": loop end must come after its start");
        }
        return part;
    }
}

Project Project::parse(const nlohmann::json& data)
{
    Project project;
    project.tileSize = data.value("tileSize", 16);

    // (Keep value()'s results in locals: items() over a temporary dangles.)
    const nlohmann::json tilesets = data.value("tilesets", nlohmann::json::object());
    for (const auto& [name, tilesetData] : tilesets.items())
    {
        TilesetInfo tileset;
        tileset.name = name;
        const auto& size = tilesetData.at("size");
        tileset.columns = size.at(0).get<int>();
        tileset.rows = size.at(1).get<int>();
        tileset.themes = tilesetData.at("themes").get<std::vector<std::string>>();
        if (tileset.themes.empty())
            throw std::runtime_error("tileset '" + name + "' has no themes");

        const nlohmann::json behaviors = tilesetData.value("behaviors", nlohmann::json::object());
        for (const auto& [key, behaviorData] : behaviors.items())
        {
            const std::string where = "tileset '" + name + "' tile " + key;
            int index = 0;
            try
            {
                index = std::stoi(key);
            }
            catch (const std::exception&)
            {
                throw std::runtime_error(where + ": behavior keys must be tile numbers");
            }
            if (index < 0 || index >= tileset.columns * tileset.rows)
                throw std::runtime_error(where + ": no such tile in a " + std::to_string(tileset.columns) + "x" +
                    std::to_string(tileset.rows) + " tileset");
            tileset.behaviors[index] = parseBehavior(behaviorData, where);
        }

        project.tilesets.emplace(name, std::move(tileset));
    }

    const nlohmann::json objects = data.value("objects", nlohmann::json::object());
    for (const auto& [name, objectData] : objects.items())
    {
        ObjectInfo object;
        object.sprite = objectData.value("sprite", "");
        if (objectData.contains("origin"))
            object.origin = { objectData["origin"].at(0).get<float>(), objectData["origin"].at(1).get<float>() };
        if (objectData.contains("size"))
            object.size = { objectData["size"].at(0).get<float>(), objectData["size"].at(1).get<float>() };
        const nlohmann::json fields = objectData.value("fields", nlohmann::json::object());
        for (const auto& [fieldName, fieldData] : fields.items())
        {
            const std::string where = "object '" + name + "', field '" + fieldName + "'";
            if (fieldName == "type" || fieldName == "x" || fieldName == "y" || fieldName == "depth")
                throw std::runtime_error(where + ": every object already has that");
            ObjectField field;
            field.name = fieldName;
            if (fieldData.contains("options"))
            {
                field.options = fieldData["options"].get<std::vector<std::string>>();
                if (field.options.empty())
                    throw std::runtime_error(where + ": options is empty");
            }
            field.fallback = fieldData.value("default", field.options.empty() ? nlohmann::json() : nlohmann::json(field.options[0]));
            field.palette = fieldData.value("palette", "");
            if (!field.palette.empty() && field.options.empty())
                throw std::runtime_error(where + ": a palette needs options (one palette row each)");
            if (!field.options.empty())
            {
                try
                {
                    field.optionOf(nlohmann::json::object());
                }
                catch (const std::exception&)
                {
                    throw std::runtime_error(where + ": the default isn't one of the options");
                }
            }
            object.fields.emplace(fieldName, std::move(field));
        }
        project.objects.emplace(name, std::move(object));
    }

    const nlohmann::json music = data.value("music", nlohmann::json::object());
    for (const auto& [name, songData] : music.items())
    {
        const std::string where = "music '" + name + "'";
        MusicInfo song;
        song.name = name;
        song.normal = parseMusicPart(songData, where);
        if (songData.is_object())
        {
            if (songData.contains("hurry"))
                song.hurry = parseMusicPart(songData["hurry"], where + " hurry");
            song.volume = songData.value("volume", song.volume);
            song.pitch = songData.value("pitch", song.pitch);
        }
        project.music.emplace(name, std::move(song));
    }

    return project;
}
