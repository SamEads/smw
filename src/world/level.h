#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#include <json.hpp>

#include "room.h"

class Warp;

// A room loaded from a level file (assets/levels/*.json, see docs/level-format.md).
class Level : public Room
{
public:
    Level(const std::filesystem::path& path, Game* game);
    // From already-parsed level data (tests, tools).
    Level(const nlohmann::json& data, Game* game);

    // Where player_start put the player (or the default if there was none).
    sf::Vector2f playerStart;

    // The file the level came from; empty if it was built from data.
    std::filesystem::path path;
    // Its name as an area, which is what pipes and doors call it: the file
    // name without ".json".
    std::string name() const { return path.stem().string(); }
    // Makes the object a level file describes ({ "type", "x", "y", ... }) here
    // and now, whether or not its type waits for the camera. nullptr if the
    // type is unknown or isn't an object in the room (player_start).
    GameObject* place(const nlohmann::json& object);
    // The pipe or door with that name, or nullptr.
    Warp* entrance(const std::string& name) const;

    // Loads an area by name.
    using Loader = std::function<std::unique_ptr<Level>(const std::string& area)>;
    // Finishes the trip the player started by going into a pipe or door
    // (game->pendingWarp): has them come out at the entrance it leads to,
    // first swapping `level` for the destination area if that's another one.
    // The clock carries on (Room::continueFrom). If the destination can't be
    // loaded or has no such entrance, says why and brings the player back out
    // where they went in. Returns whether `level` was replaced.
    // `loader`: by default, <area>.json next to `level`'s own file.
    static bool followWarp(std::unique_ptr<Level>& level, const Loader& loader = nullptr);

private:
    void load(const nlohmann::json& data);
    // Throws if a pipe or door leads somewhere that doesn't exist.
    void checkWarps() const;
};
