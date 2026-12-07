#include "squirrel.h"

#include "mathhelper.h"

namespace
{
    constexpr float WALK_SPEED = 0.5f;
    constexpr float FERAL_SPEED = 1.0f;
    constexpr float WALK_ANIMATION = 0.125f;
    constexpr float SMOKE_ANIMATION = 0.1f;
    // How far above its feet the smoke sits.
    constexpr float SMOKE_HEIGHT = 20.0f;
}

Squirrel::Squirrel(Room* room, float x, float y) : Enemy(room, x, y)
{
    collider = sf::FloatRect({ -6.0f, -12.0f }, { 12.0f, 12.0f });
    smoke.load("sprites/smoke_small");
    smoke.setOrigin(4.0f, 4.0f);
    setFeral(false);
}

void Squirrel::setFeral(bool value)
{
    feral = value;
    traits.walkSpeed = feral ? FERAL_SPEED : WALK_SPEED;
    sprite.load(feral ? "sprites/squirrel_feral" : "sprites/squirrel");
    sprite.play("walk");
    sprite.setOrigin(8.0f, 16.0f);
}

void Squirrel::animate()
{
    sprite.frame += feral ? 2.0f * WALK_ANIMATION : WALK_ANIMATION;
    sprite.flipX = direction < 0;
    smoke.frame += SMOKE_ANIMATION;
}

void Squirrel::draw(sf::RenderTarget& target, float interp)
{
    Enemy::draw(target, interp);
    // Steam off the head of a feral one, while it's on its feet.
    if (feral && alive())
    {
        const float xx = MathHelper::pixelLerp(xPrevious, x, interp);
        const float yy = MathHelper::pixelLerp(yPrevious, y, interp);
        smoke.draw(target, xx, yy - SMOKE_HEIGHT);
    }
}
