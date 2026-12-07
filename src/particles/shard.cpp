#include "shard.h"

#include "mathhelper.h"
#include "room.h"

namespace
{
    constexpr float GRAVITY = 0.2f;
    constexpr float ANIMATION_SPEED = 0.125f;
    // In front of everything.
    constexpr int DEPTH = -100;
    // They start this far out from the middle; the upper two fly higher.
    constexpr float SPREAD = 4.0f;
    constexpr float SIDEWAYS_SPEED = 1.0f;
    constexpr float UPPER_SPEED = 4.0f;
    constexpr float LOWER_SPEED = 2.0f;
}

Shard::Shard(Room* room, float x, float y, float hspd, float vspd) : GameObject(room), hspd(hspd), vspd(vspd)
{
    this->x = xPrevious = x;
    this->y = yPrevious = y;
    depth = DEPTH;
    sprite.load("sprites/shard");
    sprite.setOrigin(sprite.width / 2.0f, sprite.height / 2.0f);
}

void Shard::step()
{
    vspd += GRAVITY;
    x += hspd;
    y += vspd;
    sprite.frame += ANIMATION_SPEED;
    if (y - sprite.height > room->height)
        room->queueFree(this);
}

void Shard::draw(sf::RenderTarget& target, float interp)
{
    const float xx = MathHelper::pixelLerp(xPrevious, x, interp);
    const float yy = MathHelper::pixelLerp(yPrevious, y, interp);
    sprite.draw(target, xx, yy);
}

void Shard::burst(Room* room, float x, float y)
{
    for (float side : { -1.0f, 1.0f })
    {
        room->create<Shard>(room, x + side * SPREAD, y - SPREAD, side * SIDEWAYS_SPEED, -UPPER_SPEED);
        room->create<Shard>(room, x + side * SPREAD, y + SPREAD, side * SIDEWAYS_SPEED, -LOWER_SPEED);
    }
}
