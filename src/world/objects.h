#pragma once

#include <functional>
#include <string>
#include <vector>

#include <SFML/System/Vector2.hpp>
#include <json.hpp>

class GameObject;
class Room;

// A setting each placed object of a type can have. In a level file it's one
// more key on the object, written only when it differs from the default; the
// editor shows a control for it (a dropdown for options, a checkbox for
// true/false, a number or text box otherwise).
struct ObjectField
{
    std::string name;
    // The choices, if it's a pick-one field. Empty: any value.
    std::vector<std::string> options;
    // What an object has when it doesn't say.
    nlohmann::json fallback;
    // For a pick-one field that recolours the object: the palette image whose
    // rows are the options, in order (see render/palette.h). Empty: none.
    std::string palette;

    // The object's value: its own, or the default.
    nlohmann::json valueOf(const nlohmann::json& object) const;
    // Which option the object has, counting from 0. Throws if its value isn't
    // one of the options.
    int optionOf(const nlohmann::json& object) const;

    // A pick-one field; the first option is the default.
    static ObjectField choice(std::string name, std::vector<std::string> options, std::string palette = "");
    static ObjectField text(std::string name, std::string fallback = "");
    static ObjectField flag(std::string name, bool fallback = false);
    static ObjectField number(std::string name, double fallback = 0.0);
};

// A kind of object a level can place: how one is made from its entry in a
// level file, and what the editor needs to know to offer it. This is the only
// place an object type is declared; the editor asks the game for the list
// (Objects::describe) and for how each object looks (GameObject::drawInEditor).
struct ObjectType
{
    std::string name;
    // Makes one at (x, y) from its level data. May make nothing and return
    // nullptr (player_start only marks a spot).
    std::function<GameObject*(const ObjectType&, Room&, const nlohmann::json&, float, float)> create;
    // Comes and goes with the camera through a spawn point (see SpawnPoint),
    // like an enemy, instead of existing from the start.
    bool spawns = false;
    std::vector<ObjectField> fields;
    // For something the game doesn't draw (a pipe mouth, a door): the area it
    // covers, which the editor shows as a box. No size: the game draws it.
    sf::Vector2f zone;

    // nullptr if it has no such field.
    const ObjectField* field(const std::string& name) const;
    // An object's value for a field of that kind. Throw if the type has no
    // such field: that's a mistake in the table, not in a level.
    int option(const std::string& name, const nlohmann::json& object) const;
    std::string text(const std::string& name, const nlohmann::json& object) const;
    bool flag(const std::string& name, const nlohmann::json& object) const;
    double number(const std::string& name, const nlohmann::json& object) const;
    // Throws, naming the object, if one of its values isn't allowed.
    void check(const nlohmann::json& object) const;
};

namespace Objects
{
    // Every type, in the order the editor lists them.
    const std::vector<ObjectType>& all();
    // nullptr if there is no such type.
    const ObjectType* find(const std::string& name);
    // The list for the editor:
    //   [{ "type", "zone": [w, h] (if any), "fields": [{ "name", "default", "options" (if any) }] }]
    nlohmann::json describe();
}
