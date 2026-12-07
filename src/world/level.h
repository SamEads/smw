#pragma once

#include <filesystem>

#include <json.hpp>

#include "room.h"

// A room loaded from a level file (assets/levels/*.json, see docs/level-format.md).
class Level : public Room
{
public:
    Level(const std::filesystem::path& path, Game* game);
    // From already-parsed level data (tests, tools).
    Level(const nlohmann::json& data, Game* game);

    // Where player_start put the player (or the default if there was none).
    sf::Vector2f playerStart;

private:
    void load(const nlohmann::json& data);
};
