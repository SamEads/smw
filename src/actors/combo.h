#pragma once

class GameObject;
class Room;

// What knocking out enemies in a row earns: a chain of stomps without
// landing, the run of a kicked shell, one slide down a hill (SMWplus's
// hit_combo).
namespace Combo
{
    // This many in a row score points, more each time; every one after that
    // is an extra life.
    constexpr int SCORED = 7;

    // Which kick sound the first of a row makes; each one after is the next
    // one up.
    enum class Sounds
    {
        None = 0,       // a spin jump: its own sound
        FromFirst = 1,  // stomps
        FromSecond = 2  // a shell's run and a slide, which a kick started
    };

    // `count`: which one in the row this is, from 1. The reward shows over `victim`.
    void reward(Room* room, const GameObject& victim, int count, Sounds sounds);
    // The points the `count`th in a row scores (0 past the scored ones).
    int pointsFor(int count);
}
