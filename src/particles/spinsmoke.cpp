#include "spinsmoke.h"

#include <cmath>

#include "room.h"
#include "smallstars.h"

namespace
{
    // Animation frames per tick.
    constexpr float ANIMATION_SPEED = 0.25f;
    // In front of the player.
    constexpr int DEPTH = -6;
}

SpinSmoke::SpinSmoke(Room* room, float x, float y) : GameObject(room)
{
    this->x = xPrevious = x;
    this->y = yPrevious = y;
    depth = DEPTH;
    sprite.load("sprites/smoke_spin");
    sprite.setOrigin(sprite.width / 2.0f, sprite.height / 2.0f);
}

void SpinSmoke::step()
{
    sprite.frame += ANIMATION_SPEED;
    if (sprite.frame >= sprite.getFrameCount())
        room->queueFree(this);
}

void SpinSmoke::draw(sf::RenderTarget& target, float interp)
{
    if (sprite.frame < sprite.getFrameCount())
        sprite.draw(target, std::floor(x), std::floor(y));
}

void SpinSmoke::burst(Room* room, float x, float y)
{
    room->create<SpinSmoke>(room, x, y);
    room->create<SmallStars>(room, x, y);
}
