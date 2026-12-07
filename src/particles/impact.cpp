#include "impact.h"

#include <cmath>

#include "room.h"

namespace
{
    // Animation frames per tick.
    constexpr float ANIMATION_SPEED = 0.5f;
    // In front of the player and whatever got hit.
    constexpr int DEPTH = -6;
    // How far above the stomper's feet the spark of a stomp sits.
    constexpr float STOMP_HEIGHT = 8.0f;
}

Impact::Impact(Room* room, float x, float y) : GameObject(room)
{
    this->x = xPrevious = x;
    this->y = yPrevious = y;
    depth = DEPTH;
    sprite.load("sprites/impact");
    sprite.setOrigin(sprite.width / 2.0f, sprite.height / 2.0f);
}

void Impact::step()
{
    sprite.frame += ANIMATION_SPEED;
    timer ++;
    if (timer >= 8)
        room->queueFree(this);
}

void Impact::draw(sf::RenderTarget& target, float interp)
{
    sprite.draw(target, std::floor(x), std::floor(y));
}

void Impact::on(Room* room, const GameObject& object)
{
    sf::FloatRect bounds;
    if (object.getWorldBounds(bounds))
        room->create<Impact>(room, bounds.getCenter().x, bounds.getCenter().y);
    else
        room->create<Impact>(room, object.x, object.y);
}

void Impact::underfoot(Room* room, const GameObject& stomper)
{
    room->create<Impact>(room, stomper.x, stomper.y - STOMP_HEIGHT);
}
