#include "blueblock.h"

#include "room.h"
#include "shard.h"
#include "solid.h"
#include "sound.h"
#include "spinsmoke.h"

namespace
{
    constexpr float SIZE = 16.0f;
    // Once picked up it lasts this long, flashing at this many frames a tick.
    constexpr int LIFETIME_FRAMES = 600;
    constexpr float FLASH_SPEED = 0.6f;
}

BlueBlock::BlueBlock(Room* room, float x, float y) : Holdable(room, x, y)
{
    traits.constantSpeed = true;
    traits.moveWhileStanding = false;
    traits.pressToGrab = true;
    // It's part of the level until it's picked up.
    traits.despawnsOffscreen = false;
    fixed = true;

    collider = sf::FloatRect({ -SIZE / 2.0f, -SIZE }, { SIZE, SIZE });
    sprite.load("sprites/blue_block");
    sprite.setOrigin(SIZE / 2.0f, SIZE);
    // A block lines up with the other blocks, not a pixel into the ground.
    drawDrop = 0.0f;

    block = room->create<Solid>(room);
    block->x = block->xPrevious = x - SIZE / 2.0f;
    block->y = block->yPrevious = y - SIZE;
    block->width = block->height = SIZE;
}

void BlueBlock::grab(Player& player)
{
    Holdable::grab(player);
    if (!block)
        return;

    // Out of the level and into the game: no longer solid, and now it can be
    // kicked, picked up just by holding run, and left behind.
    room->queueFree(block);
    block->collidable = false;
    block = nullptr;
    fixed = false;
    traits.kickable = true;
    traits.pressToGrab = false;
    traits.despawnsOffscreen = true;
    framesLeft = LIFETIME_FRAMES;
}

void BlueBlock::behave()
{
    if (block || --framesLeft > 0)
        return;
    room->create<SpinSmoke>(room, x, y - SIZE / 2.0f);
    remove();
}

void BlueBlock::animate()
{
    if (block)
        sprite.frame = 0.0f;
    else
        sprite.frame += FLASH_SPEED;
}

void BlueBlock::hitWall()
{
    Sound::play("sounds/break.wav");
    Shard::burst(room, x, y - SIZE / 2.0f);
    remove();
}
