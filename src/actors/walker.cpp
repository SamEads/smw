#include "walker.h"

Walker::Walker(Room* room, float x, float y) : Enemy(room, x, y)
{
    traits.stomp = StompReaction::Defeat;
    traits.spinStomp = StompReaction::Defeat;
    traits.walkSpeed = 0.5f;

    collider = sf::FloatRect({ -6.0f, -13.0f }, { 12.0f, 13.0f });
    sprite.load("sprites/walker");
    sprite.play("walk");
    sprite.setOrigin(8.0f, 16.0f);
}
