#include "shell.h"

#include <algorithm>
#include <cmath>

#include "impact.h"
#include "koopa.h"
#include "player.h"
#include "room.h"
#include "sound.h"
#include "spinsmoke.h"

namespace
{
    constexpr float GRAVITY = 0.375f;
    constexpr float GRAVITY_RISING = 0.1875f;
    // Sliding along the ground it speeds up to its thrown speed; in the air
    // it slows down to AIR_SPEED.
    constexpr float SPEED_CHANGE = 0.2f;
    constexpr float AIR_SPEED = 3.0f;
    // Spin animation frames per px moved.
    constexpr float SPIN_RATE = 1.0f / 5.0f;

    // A beach koopa that got in comes out as a Koopa this much later...
    constexpr int SETTLE_FRAMES = 30;
    // ...unless the shell was sent sliding first: then only once it's lain
    // still for this long, and shaken for this long more.
    constexpr int INSIDE_FRAMES = 500;
    constexpr int WAKE_FRAMES = 40;
    // The eyes of an occupant at rest: open this long, shut this long.
    constexpr int EYES_OPEN_FRAMES = 100;
    constexpr int EYES_SHUT_FRAMES = 10;
    // The Koopa that comes out doesn't touch the player for this long.
    constexpr int KOOPA_GRACE_FRAMES = 3;
}

Shell::Shell(Room* room, float x, float y) : Holdable(room, x, y)
{
    traits.kickable = true;
    traits.constantSpeed = true;
    traits.catchWhileMoving = false;
    traits.isEnemy = true;
    traits.decel = 0.5f;
    traits.gravity = GRAVITY;
    traits.gravityUp = GRAVITY_RISING;

    collider = sf::FloatRect({ -6.0f, -12.0f }, { 12.0f, 12.0f });
    sprite.load("sprites/shell_green");
    sprite.play("spin");
    sprite.setOrigin(8.0f, 16.0f);
}

void Shell::takeIn()
{
    occupant = Occupant::Settling;
    occupantFrames = SETTLE_FRAMES;
    eyeFrames = 0;
}

void Shell::tendOccupant()
{
    switch (occupant)
    {
    case Occupant::None:
        break;
    case Occupant::Settling:
        if (--occupantFrames > 0)
            break;
        if (moving)
        {
            occupant = Occupant::Inside;
            occupantFrames = INSIDE_FRAMES;
        }
        else
            becomeKoopa();
        break;
    case Occupant::Inside:
        if (!moving && --occupantFrames <= 0)
        {
            occupant = Occupant::Waking;
            occupantFrames = WAKE_FRAMES;
        }
        break;
    case Occupant::Waking:
        if (!moving && --occupantFrames <= 0)
            becomeKoopa();
        break;
    }
}

void Shell::becomeKoopa()
{
    // Whoever climbed in, the koopa that walks off is the shell's colour.
    Koopa* koopa = room->create<Koopa>(room, x, y);
    koopa->depth = restingDepth();
    koopa->setPalette(palette(), paletteRow());
    koopa->direction = room->player && room->player->x > x ? 1 : -1;
    koopa->ignorePlayer(KOOPA_GRACE_FRAMES);
    room->handOff(this, koopa);
    remove();
}

void Shell::behave()
{
    tendOccupant();
    if (!inPlay())
        return;

    // Once someone has held it, it keeps pace with them: the faster they're
    // going, the faster it's thrown and the faster it slides.
    if (holder)
        traits.thrownSpeed = holder->throwSpeed();

    if (held || !moving || hspd == 0.0f)
        return;
    const float direction = hspd > 0.0f ? 1.0f : -1.0f;
    if (!isOnFloor() && std::fabs(hspd) > AIR_SPEED)
        hspd -= direction * SPEED_CHANGE;
    else if (isOnFloor() && std::fabs(hspd) < traits.thrownSpeed)
        hspd = direction * std::min(std::fabs(hspd) + SPEED_CHANGE, traits.thrownSpeed);
}

#include <iostream>
void Shell::touchPlayer(Player& player)
{
    sf::FloatRect me, them;
    if (held || cooldown > 0 || !getWorldBounds(me) || !player.getWorldBounds(them) || !me.findIntersection(them))
        return;

    if (player.sliding)
    {
        player.slideKill(*this);
        Impact::on(room, *this);
        knockOut(player.x > x ? -1 : 1);
        return;
    }

    if (!player.isStomping(*this))
    {
        // From the side or below, a sliding shell hurts (not on the way up
        // through it).
        if (moving && player.vspd >= 0.0f)
            player.hurt();
        return;
    }

    if (player.spinJumping)
    {
        player.bounceOffEnemy(true);
        player.stompReward(*this, Combo::Sounds::None);
        Sound::play("sounds/spin-stomp.wav");
        SpinSmoke::burst(room, x, y - sprite.height / 2.0f);
        remove();
    }
    else if (moving)
    {
        // A jump stops it where it is. (Landing on one that's already
        // stopped kicks it instead: see Player::kickHoldables.)
        moving = false;
        cooldown = COOLDOWN_FRAMES;
        player.bounceOffEnemy(false);
        player.stompReward(*this, Combo::Sounds::FromSecond);
        Impact::underfoot(room, player);
    }
}

void Shell::animate()
{
    // Settling in, it shakes one way; waking up, both.
    drawNudge = 0.0f;
    if (occupant == Occupant::Settling)
        drawNudge = occupantFrames % 2 == 0 ? -1.0f : 0.0f;
    else if (occupant == Occupant::Waking)
        drawNudge = occupantFrames % 2 == 0 ? 1.0f : -1.0f;

    if (moving || !occupied())
    {
        sprite.play("spin");
        if (moving)
            sprite.frame += std::fabs(hspd) * SPIN_RATE;
        else
            sprite.frame = 0.0f;
        eyeFrames = 0;
        return;
    }

    // Someone's home: eyes out and blinking, shut tight while it settles in.
    sprite.play("inhabited");
    const bool shut = eyeFrames++ % (EYES_OPEN_FRAMES + EYES_SHUT_FRAMES) >= EYES_OPEN_FRAMES;
    sprite.frame = occupant == Occupant::Settling || shut ? 1.0f : 0.0f;
}
