#include "holdable.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "combo.h"
#include "deadenemy.h"
#include "enemy.h"
#include "enums.h"
#include "impact.h"
#include "mathhelper.h"
#include "player.h"
#include "points.h"
#include "room.h"
#include "sound.h"

namespace
{
    constexpr float FALL_SPEED_CAP = 4.0f;
    // How far off screen it has to get to leave play.
    constexpr float DESPAWN_MARGIN = 64.0f;
    // How far off screen it can still be heard hitting a wall.
    constexpr float HEARING_MARGIN = 16.0f;
    // Landing at rest bounces it back up at half its speed, unless that
    // comes to no more than this (a little more on a slope).
    constexpr float BOUNCE_CUTOFF = 1.0f;
    constexpr float BOUNCE_CUTOFF_SLOPE = 1.5f;
    // Knocking something out with it still in hand.
    constexpr int HELD_HIT_POINTS = 1000;
    // Running up a slope at least this steep (pixels up per pixel across),
    // it takes off where the ground bends away from its path by this much.
    constexpr float LAUNCH_RISE = 0.2f;
    constexpr float LAUNCH_BEND = 0.25f;
}

Holdable::Holdable(Room* room, float x, float y) : PhysicsEntity(room)
{
    this->x = xPrevious = x;
    this->y = yPrevious = y;
}

void Holdable::step()
{
    if (removed)
        return;
    if (cooldown > 0)
        --cooldown;

    if (held)
    {
        // The holder puts it in place once everything has moved (Player::postStep).
        combo = 0;
        behave();
        if (removed)
            return;
    }
    else
    {
        if (!fixed)
            physics();
        behave();
        if (removed)
            return;

        if (y > room->height + 32.0f)
        {
            remove();
            return;
        }
        if (traits.despawnsOffscreen &&
            (x < room->camX - DESPAWN_MARGIN || x > room->camX + GAME_WIDTH + DESPAWN_MARGIN))
        {
            removed = true;
            room->despawn(this);
            return;
        }
    }

    hitEnemies();
    if (!removed && room->player)
        touchPlayer(*room->player);
    if (!removed)
        animate();
}

void Holdable::physics()
{
    const float travel = hspd;
    const float xBefore = x;
    const float yBefore = y;
    vspd = std::min(vspd + (vspd > 0.0f ? traits.gravity : traits.gravityUp), FALL_SPEED_CAP);
    const float fallSpeed = vspd;
    move();
    if (traits.launchesOffSlopes && fallSpeed > 0.0f)
        leaveSlope(xBefore, yBefore);
    else
        rise = riseBefore = 0.0f;

    // Walls turn it around.
    if (isAtWall())
    {
        hspd = -travel;
        if (moving)
        {
            hitWall();
            if (removed)
                return;
        }
        const bool heard = x > room->camX - HEARING_MARGIN && x < room->camX + GAME_WIDTH + HEARING_MARGIN &&
            y > room->camY - HEARING_MARGIN && y < room->camY + GAME_HEIGHT + HEARING_MARGIN;
        if (moving && heard)
            Sound::play("sounds/bump.wav");
    }

    // At rest it's bouncy: dropped or thrown up, each landing sends it back
    // up at half the speed and halves its sideways speed, until the bounce is
    // too small to bother with. Then the ground slows it down (as it does
    // anything that isn't the kind that keeps going).
    const float bounce = fallSpeed / 2.0f;
    if (isOnFloor() && !moving && bounce > (isOnSlopeSurface ? BOUNCE_CUTOFF_SLOPE : BOUNCE_CUTOFF))
    {
        vspd = -bounce;
        hspd /= 2.0f;
    }
    else if (isOnFloor() && (!traits.constantSpeed || !moving))
        hspd = MathHelper::moveToward(hspd, 0.0f, traits.decel);
    if (moving && hspd == 0.0f && vspd == 0.0f)
        moving = false;
}

// Having just moved along the ground from there. Up a slope that then drops
// away or levels off, it doesn't follow the ground round the corner: it
// carries on the way it was going, and gravity takes it from there.
void Holdable::leaveSlope(float xBefore, float yBefore)
{
    const float run = std::abs(x - xBefore);
    const bool ran = wasOnFloor() && !isAtWall() && run > 0.01f;
    const float risen = ran && isOnFloor() ? (yBefore - y) / run : 0.0f;

    // The frame that crosses a corner mixes both sides of it, so go by the
    // steeper of the last two.
    const float climb = std::max(rise, riseBefore);
    if (ran && climb > LAUNCH_RISE && (!isOnFloor() || risen < climb - LAUNCH_BEND))
    {
        // Take the step again, going up instead of along the ground.
        x = xBefore;
        y = yBefore;
        vspd = -climb * run;
        move();
        rise = riseBefore = 0.0f;
        return;
    }
    riseBefore = rise;
    rise = isOnSlopeSurface ? risen : 0.0f;
}

void Holdable::hitEnemies()
{
    if (!traits.hurtsEnemies || !(held || hspd != 0.0f || vspd != 0.0f))
        return;

    sf::FloatRect bounds;
    getWorldBounds(bounds);
    for (GameObject* object : room->queryObjects(bounds, this))
    {
        Enemy* enemy = dynamic_cast<Enemy*>(object);
        Holdable* other = enemy ? nullptr : dynamic_cast<Holdable*>(object);
        if (enemy ? !enemy->alive() : !(other && other->traits.isEnemy && !other->removed && other->cooldown == 0))
            continue;

        // Two shells coming at each other take each other out.
        const bool hitsBack = other && traits.isEnemy && cooldown == 0 && other->traits.hurtsEnemies &&
            (other->held || other->hspd != 0.0f || other->vspd != 0.0f);
        const int away = object->x < x ? -1 : 1;
        Impact::on(room, *object);
        const bool inHand = held;
        if (inHand)
        {
            Sound::play("sounds/kick1.wav");
            Points::award(room, *object, HELD_HIT_POINTS);
        }
        else
            rewardCombo(*object);
        if (enemy)
            enemy->knockOut(away);
        else
            other->knockOut(away);

        // Hitting something with it in hand costs the player the item too.
        if (inHand)
        {
            knockOut(-away);
            return;
        }
        if (hitsBack)
        {
            knockOut(-away);
            return;
        }
    }
}

void Holdable::rewardCombo(const GameObject& victim)
{
    ++combo;
    Combo::reward(room, victim, combo, Combo::Sounds::FromSecond);
}

bool Holdable::canBeGrabbed() const
{
    return !removed && !held && cooldown == 0 && (traits.catchWhileMoving || !moving);
}

bool Holdable::canBeKicked() const
{
    return !removed && !held && traits.kickable && cooldown == 0 && !moving;
}

void Holdable::grab(Player& player)
{
    held = true;
    holder = &player;
    restDepth = depth;
}

void Holdable::carry(float toX, float toY, int atDepth)
{
    x = toX;
    y = toY;
    depth = atDepth;
    hspd = vspd = 0.0f;
    moving = false;
    rise = riseBefore = 0.0f;
}

void Holdable::release(float fromX)
{
    held = false;
    depth = restDepth;
    cooldown = COOLDOWN_FRAMES;

    // Walk it out from the clear spot a pixel at a time, with its usual
    // collision: it stops at a wall and steps up onto a slope on the way.
    float left = x - fromX;
    x = fromX;
    while (left != 0.0f)
    {
        const float stride = MathHelper::clamp(left, -1.0f, 1.0f);
        hspd = stride;
        vspd = 0.0f;
        move();
        if (isAtWall())
            break;
        left -= stride;
    }
    hspd = vspd = 0.0f;
}

void Holdable::kick(int direction)
{
    cooldown = COOLDOWN_FRAMES;
    hspd = direction * traits.kickSpeed;
    moving = true;
}

void Holdable::knockOut(int direction)
{
    if (removed)
        return;
    sprite.frame = 0.0f;
    DeadEnemy* dead = room->create<DeadEnemy>(room, std::move(sprite), x, y, direction);
    dead->depth = restingDepth();
    remove();
}

void Holdable::remove()
{
    if (removed)
        return;
    removed = true;
    if (held && holder)
        holder->stopHolding(this);
    held = false;
    room->queueFree(this);
}

void Holdable::setPalette(const Palette* palette, int row)
{
    sprite.palette = palette;
    sprite.paletteRow = row;
}

void Holdable::draw(sf::RenderTarget& target, float interp)
{
    if (removed)
        return;
    const float xx = MathHelper::pixelLerp(xPrevious, x, interp);
    const float yy = MathHelper::pixelLerp(yPrevious, y, interp);
    sprite.draw(target, xx + drawNudge, yy + drawDrop);
}
