#include "objects.h"

#include <algorithm>
#include <stdexcept>

#include "beachkoopa.h"
#include "blueblock.h"
#include "koopa.h"
#include "level.h"
#include "palette.h"
#include "qblock.h"
#include "shell.h"
#include "sineqblock.h"
#include "squirrel.h"
#include "warp.h"

// ------------------------------------------------------------------ the table
//
// To add a kind of object: write its class, then add an entry here. `create`
// makes one from its level data, reading any fields through `type`; list the
// fields after it. Nothing else needs to know: levels can place it, and the
// editor offers it, with a control for each field, drawn by its own
// drawInEditor().

namespace
{
    using Json = nlohmann::json;

    // The koopa family comes in colours: rows of one palette, in this order.
    ObjectField shellColor()
    {
        return ObjectField::choice("color", { "green", "red", "blue", "yellow" }, "sprites/palettes/koopa.png");
    }

    // Dresses an object in the palette row its "color" field picks.
    template <typename T>
    T* colored(T* object, const ObjectType& type, const Json& data)
    {
        const ObjectField* color = type.field("color");
        object->setPalette(&Palette::get(color->palette), color->optionOf(data));
        return object;
    }

    Warp* makeWarp(Room& room, const ObjectType& type, Warp::Kind kind, const Json& data, float x, float y)
    {
        Warp* warp = room.create<Warp>(&room, x, y, kind);
        warp->name = type.text("name", data);
        warp->to = type.text("to", data);
        return warp;
    }

    std::vector<ObjectType> table()
    {
        using Type = const ObjectType&;
        return {
            { "player_start", [](Type, Room& room, const Json&, float x, float y) -> GameObject*
                {
                    static_cast<Level&>(room).playerStart = { x, y };
                    return nullptr;
                } },

            // (The directions are in the order of Warp::Kind.)
            { "pipe", [](Type type, Room& room, const Json& data, float x, float y) -> GameObject*
                { return makeWarp(room, type, static_cast<Warp::Kind>(type.option("direction", data)), data, x, y); },
                false,
                { ObjectField::choice("direction", { "down", "up", "left", "right" }), ObjectField::text("name"), ObjectField::text("to") },
                { 32.0f, 32.0f } },
            { "door", [](Type type, Room& room, const Json& data, float x, float y) -> GameObject*
                { return makeWarp(room, type, Warp::Kind::Door, data, x, y); },
                false,
                { ObjectField::text("name"), ObjectField::text("to") },
                { 16.0f, 32.0f } },

            { "qblock", [](Type, Room& room, const Json&, float x, float y) -> GameObject*
                { return room.create<QBlock>(&room, x, y); } },
            { "sineqblock", [](Type, Room& room, const Json&, float x, float y) -> GameObject*
                { return room.create<SineQBlock>(&room, x, y); } },
            // (Placed by its top-left corner, like the other blocks.)
            { "blue_block", [](Type, Room& room, const Json&, float x, float y) -> GameObject*
                { return room.create<BlueBlock>(&room, x + 8.0f, y + 16.0f); } },

            { "beach_koopa", [](Type type, Room& room, const Json& data, float x, float y) -> GameObject*
                { return colored(room.create<BeachKoopa>(&room, x, y), type, data); },
                true, { shellColor() } },
            { "koopa", [](Type type, Room& room, const Json& data, float x, float y) -> GameObject*
                { return colored(room.create<Koopa>(&room, x, y), type, data); },
                true, { shellColor() } },
            { "shell", [](Type type, Room& room, const Json& data, float x, float y) -> GameObject*
                { return colored(room.create<Shell>(&room, x, y), type, data); },
                true, { shellColor() } },

            { "squirrel", [](Type type, Room& room, const Json& data, float x, float y) -> GameObject*
                {
                    auto* squirrel = room.create<Squirrel>(&room, x, y);
                    squirrel->setFeral(type.flag("feral", data));
                    return squirrel;
                },
                true, { ObjectField::flag("feral") } },
        };
    }
}

const std::vector<ObjectType>& Objects::all()
{
    static const std::vector<ObjectType> types = table();
    return types;
}

// --------------------------------------------------------------------- fields

ObjectField ObjectField::choice(std::string name, std::vector<std::string> options, std::string palette)
{
    ObjectField field;
    field.name = std::move(name);
    field.fallback = options.at(0);
    field.options = std::move(options);
    field.palette = std::move(palette);
    return field;
}

ObjectField ObjectField::text(std::string name, std::string fallback)
{
    ObjectField field;
    field.name = std::move(name);
    field.fallback = std::move(fallback);
    return field;
}

ObjectField ObjectField::flag(std::string name, bool fallback)
{
    ObjectField field;
    field.name = std::move(name);
    field.fallback = fallback;
    return field;
}

ObjectField ObjectField::number(std::string name, double fallback)
{
    ObjectField field;
    field.name = std::move(name);
    field.fallback = fallback;
    return field;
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

// ---------------------------------------------------------------------- types

const ObjectField* ObjectType::field(const std::string& fieldName) const
{
    for (const ObjectField& candidate : fields)
        if (candidate.name == fieldName)
            return &candidate;
    return nullptr;
}

namespace
{
    const ObjectField& need(const ObjectType& type, const std::string& fieldName)
    {
        const ObjectField* found = type.field(fieldName);
        if (!found)
            throw std::logic_error("object type '" + type.name + "' has no field '" + fieldName + "' (see world/objects.cpp)");
        return *found;
    }
}

int ObjectType::option(const std::string& fieldName, const nlohmann::json& object) const
{
    return need(*this, fieldName).optionOf(object);
}

std::string ObjectType::text(const std::string& fieldName, const nlohmann::json& object) const
{
    const nlohmann::json value = need(*this, fieldName).valueOf(object);
    return value.is_string() ? value.get<std::string>() : std::string();
}

bool ObjectType::flag(const std::string& fieldName, const nlohmann::json& object) const
{
    const nlohmann::json value = need(*this, fieldName).valueOf(object);
    return value.is_boolean() && value.get<bool>();
}

double ObjectType::number(const std::string& fieldName, const nlohmann::json& object) const
{
    const nlohmann::json value = need(*this, fieldName).valueOf(object);
    return value.is_number() ? value.get<double>() : 0.0;
}

void ObjectType::check(const nlohmann::json& object) const
{
    for (const ObjectField& candidate : fields)
    {
        if (candidate.options.empty())
            continue;
        try
        {
            candidate.optionOf(object);
        }
        catch (const std::exception& error)
        {
            throw std::runtime_error("object '" + name + "' at (" + object.value("x", nlohmann::json(0)).dump() + ", " +
                object.value("y", nlohmann::json(0)).dump() + "): " + error.what());
        }
    }
}

const ObjectType* Objects::find(const std::string& name)
{
    for (const ObjectType& type : all())
        if (type.name == name)
            return &type;
    return nullptr;
}

nlohmann::json Objects::describe()
{
    nlohmann::json list = nlohmann::json::array();
    for (const ObjectType& type : all())
    {
        nlohmann::json entry = { { "type", type.name }, { "fields", nlohmann::json::array() } };
        if (type.zone.x > 0.0f && type.zone.y > 0.0f)
            entry["zone"] = { type.zone.x, type.zone.y };
        for (const ObjectField& field : type.fields)
        {
            nlohmann::json described = { { "name", field.name }, { "default", field.fallback } };
            if (!field.options.empty())
                described["options"] = field.options;
            entry["fields"].push_back(described);
        }
        list.push_back(entry);
    }
    return list;
}
