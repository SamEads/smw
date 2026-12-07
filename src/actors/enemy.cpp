#include "enemy.h"

#include <cmath>

#include "enums.h"
#include "mathhelper.h"
#include "player.h"
#include "room.h"
#include "sound.h"

namespace
{
    constexpr float GRAVITY = 0.375f;
    constexpr float FALL_SPEED_CAP = 4.0f;
    constexpr int SQUASH_FRAMES = 30;
    constexpr int BOUNCE_IGNORE_FRAMES = 8;
    // How far off screen an enemy has to get to leave play.
    constexpr float DESPAWN_MARGIN = 64.0f;
    // A stomp counts if the player's feet were at most this far below the
    // enemy's top on the previous frame.
    constexpr float STOMP_TOLERANCE = 8.0f;
}

Enemy::Enemy(Room* room, float x, float y) : PhysicsEntity(room)
{
    this->x = xPrevious = x;
    this->y = yPrevious = y;
}

void Enemy::step()
{
    if (removed)
        return;
    if (squashFrames > 0)
    {
        if (--squashFrames == 0)
            remove();
        return;
    }
    if (direction == 0)
        direction = room->player && room->player->x < x ? -1 : 1;

    walk();
    if (y > room->height + 32.0f)
    {
        remove();
        return;
    }
    if (traits.despawnsOffscreen && (x < room->camX - DESPAWN_MARGIN || x > room->camX + GAME_WIDTH + DESPAWN_MARGIN))
    {
        removed = true;
        room->despawn(this);
        return;
    }
    if (ignorePlayerFrames > 0)
        --ignorePlayerFrames;
    else if (room->player)
        touchPlayer(*room->player);
    animate();
}

void Enemy::walk()
{
    hspd = direction * traits.walkSpeed;
    vspd = std::min(vspd + GRAVITY, FALL_SPEED_CAP);
    move();

    if (traits.turnAtWalls && isAtWall())
        direction = -direction;
    else if (traits.turnAtLedges && isOnFloor() && !groundAhead())
        direction = -direction;
}

// Whether there's something to stand on just past the enemy's leading foot.
bool Enemy::groundAhead() const
{
    const float footX = x + (direction > 0 ? collider.position.x + collider.size.x : collider.position.x);
    const sf::FloatRect probe({ footX + direction * 1.0f - 0.5f, y + 0.5f }, { 1.0f, 3.0f });
    for (const Solid* solid : room->queryCollisions(probe))
        if (solid != nullptr)
            return true;
    return false;
}

void Enemy::touchPlayer(Player& player)
{
    sf::FloatRect me, them;
    if (!getWorldBounds(me) || !player.getWorldBounds(them) || !me.findIntersection(them))
        return;

    // From above: falling (relative to us) with the feet near our top last
    // frame. A second enemy touched in the same frame as a stomp is stomped too.
    const float myTopBefore = yPrevious + collider.position.y;
    const bool fromAbove = player.jumpedOnEnemyThisFrame ||
        (player.vspd > vspd && player.yPrevious <= myTopBefore + STOMP_TOLERANCE);
    if (!fromAbove)
    {
        if (traits.hurtsOnTouch)
            player.hurt();
        return;
    }

    const bool spin = player.spinJumping;
    switch (spin ? traits.spinStomp : traits.stomp)
    {
    case StompReaction::Defeat:
        player.bounceOffEnemy(spin);
        if (spin)
            onSpinKilled();
        else
            onStomped();
        break;
    case StompReaction::Bounce:
        player.bounceOffEnemy(spin);
        Sound::play("sounds/spin-recoil.wav");
        ignorePlayerFrames = BOUNCE_IGNORE_FRAMES;
        break;
    case StompReaction::Hurt:
        player.hurt();
        break;
    }
}

void Enemy::onStomped()
{
    squashFrames = SQUASH_FRAMES;
    hspd = vspd = 0.0f;
    sprite.play("squash");
    sprite.frame = 0.0f;
}

void Enemy::onSpinKilled()
{
    Sound::play("sounds/spin-stomp.wav");
    // TODO: a smoke puff here once it's animated.
    remove();
}

void Enemy::animate()
{
    sprite.frame += 0.125f;
    sprite.flipX = direction < 0;
}

void Enemy::remove()
{
    removed = true;
    room->queueFree(this);
}

void Enemy::draw(sf::RenderTarget& target, float interp)
{
    if (removed)
        return;
    const float xx = MathHelper::pixelLerp(xPrevious, x, interp);
    const float yy = MathHelper::pixelLerp(yPrevious, y, interp);
    sprite.draw(target, xx, yy + 1.0f);
}
