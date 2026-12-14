#include "enemy.h"

#include <cmath>
#include <utility>

#include "deadenemy.h"
#include "enums.h"
#include "impact.h"
#include "mathhelper.h"
#include "player.h"
#include "room.h"
#include "sound.h"
#include "spinsmoke.h"

namespace
{
    constexpr float GRAVITY = 0.1875f;
    constexpr float FALL_SPEED_CAP = 4.0f;
    constexpr int SQUASH_FRAMES = 30;
    constexpr int BOUNCE_IGNORE_FRAMES = 8;
    // How far off screen an enemy has to get to leave play.
    constexpr float DESPAWN_MARGIN = 64.0f;
}

Enemy::Enemy(Room* room, float x, float y) : PhysicsEntity(room)
{
    this->x = xPrevious = x;
    this->y = yPrevious = y;
}
#include<iostream>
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
    
    {
        for (auto& o : room->objects)
        {
            if (o.get() == this)
                continue;

            Enemy* other = dynamic_cast<Enemy*>(o.get());
            if (!other)
                continue;
            
            sf::FloatRect theirRect, myRect;

            getWorldBounds(myRect);
            other->getWorldBounds(theirRect);
            
            auto intersection = theirRect.findIntersection(myRect);
            if (!intersection.has_value())
                continue;

            bool differentDirections = hspd > 0 != other->hspd > 0;
            direction = -direction;
            if (differentDirections)
                other->direction = -other->direction;
        }
    }

    animate();
}

void Enemy::walk()
{
    hspd = direction * traits.walkSpeed;
    fall();

    if (traits.turnAtWalls && isAtWall())
        direction = -direction;
    else if (traits.turnAtLedges && isOnFloor() && !groundAhead())
        direction = -direction;
}

void Enemy::fall()
{
    vspd = std::min(vspd + GRAVITY, FALL_SPEED_CAP);
    move();
}

int Enemy::hopFrames(float speed)
{
    int frames = 0;
    float rise = -speed;
    float height = 0.0f;
    do
    {
        rise = std::min(rise + GRAVITY, FALL_SPEED_CAP);
        height -= rise;
        ++frames;
    } while (height > 0.0f && frames < 600);
    return frames;
}

bool Enemy::touching(const Player& player) const
{
    sf::FloatRect me, them;
    return getWorldBounds(me) && player.getWorldBounds(them) && me.findIntersection(them);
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
    if (!touching(player))
        return;

    if (traits.slideKills && player.sliding)
    {
        player.slideKill(*this);
        Impact::on(room, *this);
        knockOut(player.x > x ? -1 : 1);
        return;
    }

    if (!player.isStomping(*this))
    {
        if (traits.hurtsOnTouch)
            player.hurt();
        return;
    }

    const bool spin = player.spinJumping;
    switch ((spin) ? traits.spinStomp : traits.stomp)
    {
    case StompReaction::Defeat:
        player.bounceOffEnemy(spin);
        player.stompReward(*this, spin ? Combo::Sounds::None : Combo::Sounds::FromFirst);
        if (spin)
            onSpinKilled();
        else
        {
            Impact::underfoot(room, player);
            onStomped();
        }
        break;
    case StompReaction::Bounce:
        player.bounceOffEnemy(spin);
        Impact::underfoot(room, player);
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
    SpinSmoke::burst(room, x, y - sprite.height / 2.0f);
    remove();
}

void Enemy::knockOut(int knockDirection)
{
    if (!alive())
        return;
    sprite.frame = 0.0f;
    DeadEnemy* dead = room->create<DeadEnemy>(room, std::move(sprite), x, y, knockDirection);
    dead->depth = depth;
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

void Enemy::setPalette(const Palette* palette, int row)
{
    sprite.palette = palette;
    sprite.paletteRow = row;
}

void Enemy::draw(sf::RenderTarget& target, float interp)
{
    if (removed)
        return;
    const float xx = MathHelper::pixelLerp(xPrevious, x, interp);
    const float yy = MathHelper::pixelLerp(yPrevious, y, interp);
    sprite.draw(target, xx, yy + 1.0f);
}
