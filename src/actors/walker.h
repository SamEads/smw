#pragma once

#include "enemy.h"

// The basic walking enemy: two-frame walk, squashed by a jump, gone in a
// puff by a spin jump, turns at walls, walks off ledges.
class Walker : public Enemy
{
public:
    Walker(Room* room, float x, float y);
};
