#include <cmath>
#include "skidsmoke.h"
#include "room.h"

SkidSmoke::SkidSmoke(Room* room) : GameObject(room)
{
    sprite.load("sprites/smoke_small");
    sprite.setOrigin(4, 4);
    // In front of whoever kicked it up (the player draws last at its own depth).
    depth = -6;
}

void SkidSmoke::step()
{
    sprite.frame += 0.2f;
    if (sprite.frame >= sprite.getFrameCount())
    {
        room->queueFree(this);
    }
    y -= 0.2f;
}

void SkidSmoke::draw(sf::RenderTarget& target, float interp)
{
    sprite.draw(target, std::floor(x), std::floor(y));
}