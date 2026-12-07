#include "koopa.h"

#include "beachkoopa.h"
#include "room.h"
#include "shell.h"

namespace
{
    constexpr float WALK_SPEED = 0.5f;
    constexpr float WALK_ANIMATION = 0.1f;
    constexpr int TURN_FRAMES = 5;
    // How fast the koopa slides off, out the back, when stomped out of its shell.
    constexpr float KNOCKED_LOOSE_SPEED = 3.0f;
}

Koopa::Koopa(Room* room, float x, float y) : Enemy(room, x, y)
{
    traits.stomp = StompReaction::Defeat;
    traits.spinStomp = StompReaction::Defeat;
    traits.walkSpeed = WALK_SPEED;

    collider = sf::FloatRect({ -5.0f, -16.0f }, { 10.0f, 16.0f });
    sprite.load("sprites/koopa");
    sprite.play("walk");
    sprite.setOrigin(8.0f, 32.0f);
}

void Koopa::onStomped()
{
    Shell* shell = room->create<Shell>(room, x, y);
    shell->depth = depth;
    shell->setPalette(palette(), paletteRow());
    room->handOff(this, shell);

    BeachKoopa* koopa = room->create<BeachKoopa>(room, x, y);
    koopa->depth = depth;
    koopa->setPalette(palette(), paletteRow());
    koopa->knockLoose(-direction * KNOCKED_LOOSE_SPEED);
    remove();
}

void Koopa::knockOut(int knockDirection)
{
    if (!alive())
        return;
    sprite.load("sprites/shell_green");
    sprite.play("spin");
    sprite.setOrigin(8.0f, 16.0f);
    Enemy::knockOut(knockDirection);
}

void Koopa::animate()
{
    if (facedBefore != 0 && direction != facedBefore)
        turnFrames = TURN_FRAMES;
    facedBefore = direction;

    sprite.flipX = direction < 0;
    if (turnFrames > 0)
    {
        --turnFrames;
        sprite.play("turn");
        sprite.frame = 0.0f;
        return;
    }
    sprite.play("walk");
    sprite.frame += WALK_ANIMATION;
}
