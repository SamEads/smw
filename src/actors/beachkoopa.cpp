#include "beachkoopa.h"

#include <algorithm>
#include <cmath>

#include "enums.h"
#include "impact.h"
#include "mathhelper.h"
#include "player.h"
#include "points.h"
#include "room.h"
#include "shell.h"
#include "skidsmoke.h"
#include "sound.h"

namespace
{
    constexpr float WALK_SPEED = 0.5f;
    // Walk animation frames per px walked.
    constexpr float WALK_ANIMATION = 1.0f / 6.0f;

    // It goes for a shell this far ahead of its middle (a couple of px short of touching it)
    constexpr float SHELL_SIGHT_NEAR = 5.0f;
    constexpr float SHELL_SIGHT_FAR = 8.0f;
    constexpr float HOP_SPEED = 2.0f;
    // The lowest part of its body doesn't count for finding a shell.
    constexpr float FEET_HEIGHT = 4.0f;

    // On its back it loses this much speed a frame along the ground, stops
    // for good below STOP_SPEED, and gets up this long after.
    constexpr float SLIDE_FRICTION = 0.07f;
    constexpr float STOP_SPEED = 0.2f;
    constexpr int DAZED_FRAMES = 100;
    constexpr float DAZED_ANIMATION = 0.125f;
    // Kicking one away while it's on its back.
    constexpr int KICK_POINTS = 200;
    // Sliding kicks up a puff of smoke this often.
    constexpr int SMOKE_INTERVAL = 10;
}

BeachKoopa::BeachKoopa(Room* room, float x, float y) : Enemy(room, x, y)
{
    traits.stomp = StompReaction::Defeat;
    traits.spinStomp = StompReaction::Defeat;
    traits.walkSpeed = WALK_SPEED;

    collider = sf::FloatRect({ -6.0f, -12.0f }, { 12.0f, 12.0f });
    sprite.load("sprites/beach_koopa");
    sprite.play("walk");
    sprite.setOrigin(8.0f, 16.0f);
}

void BeachKoopa::knockLoose(float speed)
{
    state = State::Dazed;
    dazedFrames = DAZED_FRAMES;
    hspd = speed;
    direction = speed < 0.0f ? -1 : 1;
    sprite.play("stunned");
    sprite.frame = 0.0f;
}

void BeachKoopa::walk()
{
    if (state == State::Dazed)
    {
        slide();
        return;
    }
    if (hopping)
    {
        hopIn();
        return;
    }
    Enemy::walk();
    seekShell();
}

void BeachKoopa::slide()
{
    // Walls stop it; it doesn't turn around.
    fall();
    if (isOnFloor())
        hspd = MathHelper::moveToward(hspd, 0.0f, SLIDE_FRICTION);
    if (std::fabs(hspd) < STOP_SPEED)
        hspd = 0.0f;

    if (hspd != 0.0f)
    {
        if (isOnFloor() && ++smokeTimer >= SMOKE_INTERVAL)
        {
            smokeTimer = 0;
            SkidSmoke* smoke = room->create<SkidSmoke>(room);
            smoke->x = x;
            smoke->y = y;
        }
        return;
    }

    // Lying still: after a while it hops back up and comes for the player.
    if (--dazedFrames > 0)
        return;
    state = State::Walking;
    vspd = -HOP_SPEED;
    direction = room->player && room->player->x < x ? -1 : 1;
    sprite.play("walk");
    sprite.frame = 0.0f;
}

void BeachKoopa::seekShell()
{
    if (!isOnFloor())
        return;
    const Shell* shell = emptyShellAhead(SHELL_SIGHT_NEAR, SHELL_SIGHT_FAR);
    if (!shell)
        return;
    const float pace = traits.walkSpeed;
    hopping = true;
    vspd = -HOP_SPEED;
    hopSpeed = MathHelper::clamp((shell->x - x) / static_cast<float>(hopFrames(HOP_SPEED)), -pace, pace);
}

void BeachKoopa::hopIn()
{
    hspd = hopSpeed;
    fall();
    if (!isOnFloor())
        return;

    hopping = false;
    if (Shell* shell = emptyShellAhead(0.0f, SHELL_SIGHT_FAR))
    {
        shell->takeIn();
        remove();
    }
}

Shell* BeachKoopa::emptyShellAhead(float near, float far) const
{
    const float from = x + direction * near;
    const float to = x + direction * far;
    const sf::FloatRect strip({ std::min(from, to), y + collider.position.y },
        { std::max(std::fabs(to - from), 1.0f), collider.size.y - FEET_HEIGHT });
    for (GameObject* object : room->queryObjects(strip, ObjectCategory::ITEM))
    {
        Shell* shell = dynamic_cast<Shell*>(object);
        if (shell && shell->inPlay() && !shell->held && !shell->moving && !shell->occupied() && shell->isOnFloor())
            return shell;
    }
    return nullptr;
}

void BeachKoopa::touchPlayer(Player& player)
{
    if (state != State::Dazed)
    {
        Enemy::touchPlayer(player);
        return;
    }
    if (!touching(player))
        return;

    // On its back it's helpless: any touch kicks it away (or, sliding, it's
    // one more in the slide's row).
    if (player.sliding)
        player.slideKill(*this);
    else
    {
        player.showKick();
        Sound::play("sounds/kick1.wav");
        Points::award(room, *this, KICK_POINTS);
    }
    Impact::on(room, *this);
    knockOut(player.x > x ? -1 : 1);
}

void BeachKoopa::animate()
{
    sprite.flipX = direction < 0;
    if (state == State::Walking)
        sprite.frame += traits.walkSpeed * WALK_ANIMATION;
    else if (hspd != 0.0f && isOnFloor())
        sprite.frame = 0.0f;
    else
        sprite.frame += DAZED_ANIMATION;
}
