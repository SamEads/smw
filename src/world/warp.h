#pragma once

#include <string>

#include <SFML/Graphics/Rect.hpp>

#include "gameobject.h"

class Player;

// A pipe mouth or a door: a way out of an area, a way into it, or both.
//
// Each one may have a `name`, which is what other warps call it, and a `to`,
// which says where it leads:
//
//   "bonus:b"   the entrance named b in the area bonus (levels/bonus.json)
//   ":b"        the entrance named b in this area
//   "bonus"     the area bonus, at its player_start
//
// Without a `to` it's only an entrance. The player goes in by holding the
// pipe's direction at its mouth (Up at a door), and comes out of the
// destination the other way. Nothing is drawn: the pipe or door itself is
// tiles. See docs/level-format.md.
class Warp : public GameObject
{
public:
    // A pipe's direction is the way the player travels into it.
    enum class Kind
    {
        PipeDown,  // into the top of an upright pipe
        PipeUp,    // into the bottom of a hanging pipe
        PipeLeft,  // into a pipe whose mouth faces right
        PipeRight, // into a pipe whose mouth faces left
        Door
    };

    // A pipe: (x, y) is the top-left of the 32x32 end of the pipe that has
    // the mouth. A door: the top-left of its 16x32.
    Warp(Room* room, float x, float y, Kind kind);

    Kind kind;
    std::string name;
    std::string to;

    void step() override;
    // The player arrives here: puts them in the mouth and has them come out.
    void receive(Player& player);

    // The area the pipe end or door covers.
    sf::FloatRect zone() const;
    // Whether the player is where they can go in from.
    bool inReach(const Player& player) const;

    // Splits a `to` into area and entrance; either may be empty.
    static void parse(const std::string& to, std::string& area, std::string& entrance);
};
