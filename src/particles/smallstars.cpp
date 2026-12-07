#include "smallstars.h"

#include <cmath>

#include "room.h"

namespace
{
    // They go out a step a tick this far, wider than tall, then hang there
    // a moment before they vanish.
    constexpr int REACH = 15;
    constexpr int LINGER_FRAMES = 5;
    constexpr float SPREAD_X = 1.5f;
    constexpr float SPREAD_Y = 1.0f;
    // In front of the player.
    constexpr int DEPTH = -6;
}

SmallStars::SmallStars(Room* room, float x, float y) : GameObject(room)
{
    this->x = xPrevious = x;
    this->y = yPrevious = y;
    depth = DEPTH;
    sprite.load("sprites/star_small");
    sprite.setOrigin(std::floor(sprite.width / 2.0f), std::floor(sprite.height / 2.0f));
}

void SmallStars::step()
{
    if (distance < REACH)
        ++distance;
    else if (++lingered > LINGER_FRAMES)
        room->queueFree(this);
}

void SmallStars::draw(sf::RenderTarget& target, float interp)
{
    const float across = std::floor(distance * SPREAD_X);
    const float up = std::floor(distance * SPREAD_Y);
    const float xx = std::floor(x);
    const float yy = std::floor(y);
    sprite.draw(target, xx + across, yy + up);
    sprite.draw(target, xx + across, yy - up);
    sprite.draw(target, xx - across, yy + up);
    sprite.draw(target, xx - across, yy - up);
}
