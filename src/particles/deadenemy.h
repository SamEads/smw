#pragma once

#include "gameobject.h"
#include "sprite.h"

// What's left of something knocked out by a shell: its sprite, upside down,
// hops up and drops out of the level through everything (SMWplus's
// obj_deadenemy).
class DeadEnemy : public GameObject
{
public:
    // Takes over the sprite as it looked at (x, y). `direction` (-1 or 1) is
    // the way it's knocked.
    DeadEnemy(Room* room, Sprite&& sprite, float x, float y, int direction);

    void step() override;
    void draw(sf::RenderTarget& target, float interp) override;
    ObjectCategory getCategory() const override { return ObjectCategory::EFFECT; }

private:
    Sprite sprite;
    float hspd = 0.0f;
    float vspd = 0.0f;
};
