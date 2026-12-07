#include "deadenemy.h"

#include <algorithm>
#include <utility>

#include "mathhelper.h"
#include "room.h"

namespace
{
    constexpr float KNOCK_SPEED = 1.0f;
    constexpr float HOP_SPEED = -2.0f;
    constexpr float GRAVITY = 0.2f;
    constexpr float FALL_SPEED_CAP = 4.0f;
}

DeadEnemy::DeadEnemy(Room* room, Sprite&& source, float x, float y, int direction) : GameObject(room),
    sprite(std::move(source))
{
    // Flip it about its middle, so it turns over where it stands: (x, y)
    // becomes the middle of the sprite instead of its origin.
    const sf::Vector2f origin = sprite.getOrigin();
    const sf::Vector2f middle{ sprite.width / 2.0f, sprite.height / 2.0f };
    this->x = xPrevious = x + (sprite.flipX ? -1.0f : 1.0f) * (middle.x - origin.x);
    this->y = yPrevious = y + (middle.y - origin.y);
    sprite.setOrigin(middle.x, middle.y);
    sprite.flipY = true;

    hspd = direction * KNOCK_SPEED;
    vspd = HOP_SPEED;
}

void DeadEnemy::step()
{
    vspd = std::min(vspd, FALL_SPEED_CAP) + GRAVITY;
    x += hspd;
    y += vspd;
    if (y - sprite.height / 2.0f > room->height)
        room->queueFree(this);
}

void DeadEnemy::draw(sf::RenderTarget& target, float interp)
{
    const float xx = MathHelper::pixelLerp(xPrevious, x, interp);
    const float yy = MathHelper::pixelLerp(yPrevious, y, interp);
    sprite.draw(target, xx, yy + 1.0f);
}
