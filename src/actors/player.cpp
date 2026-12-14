#include "player.h"
#include "combo.h"
#include "holdable.h"
#include "impact.h"
#include "points.h"
#include "room.h"
#include "keys.h"
#include "sound.h"
#include "skidsmoke.h"
#include "mathhelper.h"
#include "palette.h"

#include <algorithm>
#include <cmath>
#include <string>

#define FIX (1.0f / 60.0f) *
#define ACCEL (1.0f / 3600.0f) *

constexpr float WALK_SPEED                  = 1.25f;
constexpr float RUN_SPEED                   = 2.25f;
constexpr float P_METER_RUN_SPEED           = 3.0f;

constexpr float WALK_ACCEL                  = 0.09375f;
constexpr float RUN_ACCEL                   = 0.09375f;
constexpr float STOP_DECEL                  = 0.0625f;
constexpr float WALK_DECEL                  = 0.15625f;
constexpr float RUN_DECEL                   = 0.3125f;
constexpr float WALK_ACCEL_SLIPPERY         = 0.03125f;
constexpr float RUN_ACCEL_SLIPPERY          = 0.09375f;
constexpr float STOP_DECEL_SLIPPERY         = 0.005f;
constexpr float WALK_DECEL_SLIPPERY         = 0.015625f;
constexpr float RUN_DECEL_SLIPPERY          = 0.15625f;


constexpr float P_METER_MAX                 = 112;
constexpr float P_METER_START_SPEED         = 2.1875f;

constexpr float FALL_SPEED_CAP              = 4.0f;
constexpr float JUMP_SPEED                  = 5.0f;
constexpr float SPIN_JUMP_SPEED             = 4.625f;
constexpr float JUMP_SPEED_INCREASE         = 0.15625f;
constexpr float GRAVITY                     = 0.375f;
constexpr float GRAVITY_JUMP                = 0.1875f;

constexpr float SPIN_JUMP_SPEED_INCREASE    = FIX 8.617875;

constexpr float SLOPE_GRADUAL_LIMIT         = 20.0f * M_PI / 180.0f;
constexpr float SLOPE_NORMAL_LIMIT          = 30.0f * M_PI / 180.0f;
constexpr float SLOPE_STEEP_LIMIT           = 55.0f * M_PI / 180.0f;

// carrying things (ported from SMWplus)
constexpr float MIN_THROW_SPEED             = 2.6f;
constexpr float TOSS_UP_SPEED               = 7.0f;
constexpr float TOSS_UP_LIFT                = 2.0f;
constexpr float HOLD_HEIGHT                 = 1.0f;  // how far above the feet it's carried
constexpr float HOLD_TURN_DISTANCE          = 4.0f;  // how far to the side it is while turning around
constexpr int HOLD_TURN_FRAMES              = 8;
constexpr int HOLD_TURN_SWAP_FRAME          = 4;     // frames left when it passes to the other side
constexpr int HOLD_SKID_FRAMES              = 10;
constexpr int HELD_DEPTH_BEHIND             = 1;     // carried at the side, it's drawn behind the player...
constexpr int HELD_DEPTH_IN_FRONT           = -1;    // ...and in front while turning around
constexpr int KICK_POINTS                   = 200;   // kicking a shell away
constexpr int KICK_POSE_FRAMES              = 9;
constexpr int PICK_UP_POSE_FRAMES           = 10;

Player::Player(Room *room, const Game& game) : PhysicsEntity(room)
{
    setCharacter(game.playerCharacter);
    x = 48;
    y = 48;

    collider = sf::FloatRect({ -4.0f, -14.0f }, { 8.0f, 14.0f });
}

void Player::travel(const Travel& leg)
{
    travelLeg = leg;
    travelFrames = leg.frames;
    hspd = vspd = 0.0f;
    p_meter = 0.0f;
    direction = 0;
    jumping = spinJumping = jumpingWithFullPMeter = false;
    ducking = lookingUp = sliding = false;
    kicking = pickingUp = false;
    if (leg.facing != 0)
        facingDirection = leg.facing;
    sprite.play(leg.animation);
    sprite.frame = 0.0f;
    sprite.flipX = facingDirection < 0;
    if (leg.fade == Travel::Fade::In)
        room->fade = 1.0f;
}

void Player::stepTravel()
{
    // How long the screen takes to go dark, or come back.
    constexpr int FADE_FRAMES = 8;
    constexpr float WALK_ANIMATION = 0.15f;

    x += travelLeg.dx;
    y += travelLeg.dy;
    if (travelLeg.dx != 0.0f)
        sprite.frame += WALK_ANIMATION;
    --travelFrames;

    const int elapsed = travelLeg.frames - travelFrames;
    if (travelLeg.fade == Travel::Fade::Out)
        room->fade = MathHelper::clamp(1.0f - travelFrames / static_cast<float>(FADE_FRAMES), 0.0f, 1.0f);
    else if (travelLeg.fade == Travel::Fade::In)
        room->fade = MathHelper::clamp(1.0f - elapsed / static_cast<float>(FADE_FRAMES), 0.0f, 1.0f);

    if (travelFrames > 0)
        return;
    if (!travelLeg.then.empty() && room->game)
        room->game->pendingWarp = travelLeg.then;
    else
        room->fade = 0.0f;
    travelLeg.visible = {};
}

void Player::step()
{
    if (travelling())
    {
        stepTravel();
        return;
    }

    // Enemies step before the player; by now they've all checked this frame.
    jumpedOnEnemyThisFrame = false;
    if (flashCounter > 0.0f)
        flashCounter -= 1.0f;
    if (poseTimer > 0 && --poseTimer == 0)
    {
        kicking = false;
        pickingUp = false;
    }

    if (Keys::pressed(sf::Keyboard::Scancode::LShift))
    {
        setCharacter(character == PlayerCharacter::MARIO ?
            PlayerCharacter::LUIGI : PlayerCharacter::MARIO);
    }

    handleDirection();
    handleHoldTurning();
	handleSlopes();
	handlePMeter();
	handleWalking();
	handleStopping();
	handleDucking();
	handleLookingUp();
	handleJumping();
	handleSliding();
	handleFalling();
	// handleFireballs();
	
	//  # elif _entering_pipe():
	//  	# _handle_entering_pipe()
	//  # elif _exiting_pipe():
	//  	# _handle_exiting_pipe()
	//  # elif gameplay_state == GameplayState.DYING:
	//  	# _handle_dying(delta)
	
    kickHoldables();
	handleAnimation();
    handleSkidSmoke();
	
    bool wasAtWall = isAtWall();

	move();

    // left barrier
	if (x < 8)
    {
		x = 8;
		hspd = 0;
        setAtWall();
        walkingAgainstWall = true;
    }
	
    walkingAgainstWall = (isAtWall() || wasAtWall) && direction != 0;
}

void Player::postStep()
{
    if (travelling())
        return;
    if (!held && runButtonHeld())
        pickUp();
    if (!held)
        return;
    carryHeld();
    if (!runButtonHeld())
        releaseHeld();
}

void Player::carryOverFrom(const Player& other)
{
    // (Whatever the other player was carrying stays behind in its room.)
    PhysicsEntity::carryOverFrom(other);
    direction = other.direction;
    facingDirection = other.facingDirection;
    p_meter = other.p_meter;
    jumping = other.jumping;
    spinJumping = other.spinJumping;
    jumpingWithFullPMeter = other.jumpingWithFullPMeter;
    ducking = other.ducking;
    lookingUp = other.lookingUp;
    sliding = other.sliding;
    doSlideAnimation = other.doSlideAnimation;
    walkingAgainstWall = other.walkingAgainstWall;
    inAirFromDiagonalPipe = other.inAirFromDiagonalPipe;
    jumpedOnEnemyThisFrame = other.jumpedOnEnemyThisFrame;
    consecutiveBounces = other.consecutiveBounces;
    stompChain = other.stompChain;
    slideChain = other.slideChain;
    shouldKeepJumpState = other.shouldKeepJumpState;
    canJump = other.canJump;
    flashCounter = other.flashCounter;
    smokeTimer = other.smokeTimer;
    scuttleTimer = other.scuttleTimer;
    altScuttleTimer = other.altScuttleTimer;
    leaveGroundSpeed = other.leaveGroundSpeed;
}

void Player::setCharacter(PlayerCharacter newCharacter)
{
    character = newCharacter;
    if (room->game)
        room->game->playerCharacter = newCharacter;

    const char* characterName = character == PlayerCharacter::MARIO ? "mario" : "luigi";
    sprite.load(std::string("sprites/") + characterName + "_small");
    sprite.play("idle");
    sprite.setOrigin(16.0f, 32.0f);
    // Fire and star colours: sprites/palettes/<name>_small.png, row 1 fire,
    // rows 2-9 star. Set sprite.paletteRow to use them.
    sprite.palette = &Palette::get(std::string("sprites/palettes/") + characterName + "_small.png");
}

void Player::draw(sf::RenderTarget &target, float interp)
{
    float xx = MathHelper::pixelLerp(xPrevious, x, interp);
    float yy = MathHelper::pixelLerp(yPrevious, y, interp);
    // Flicker while invincible after a hit.
    if (invincible() && static_cast<int>(flashCounter) / 2 % 2 == 0)
        return;

    // Part-way into a pipe: only what's outside the mouth shows.
    const sf::FloatRect& visible = travelLeg.visible;
    if (visible.size.x > 0.0f && visible.size.y > 0.0f)
    {
        const sf::View view = target.getView();
        const sf::Vector2f size(target.getSize());
        const sf::Vector2f a(target.mapCoordsToPixel(visible.position, view));
        const sf::Vector2f b(target.mapCoordsToPixel(visible.position + visible.size, view));
        const float left = MathHelper::clamp(a.x / size.x, 0.0f, 1.0f), right = MathHelper::clamp(b.x / size.x, 0.0f, 1.0f);
        const float top = MathHelper::clamp(a.y / size.y, 0.0f, 1.0f), bottom = MathHelper::clamp(b.y / size.y, 0.0f, 1.0f);
        if (right <= left || bottom <= top)
            return;
        sf::View clipped = view;
        clipped.setScissor({ { left, top }, { right - left, bottom - top } });
        target.setView(clipped);
        sprite.draw(target, xx, yy + 1.0f);
        target.setView(view);
        return;
    }
    sprite.draw(target, xx, yy + 1.0f);
}

void Player::bounceOffEnemy(bool spin)
{
    // SMW's speeds: a spin kill barely slows the fall; a stomp bounces, more
    // with the jump button held.
    constexpr float SPIN_BOUNCE = -0.5f;
    constexpr float STOMP_BOUNCE = -3.0f;
    constexpr float STOMP_BOUNCE_HELD = -5.5f;

    const bool jumpHeld = Keys::held(sf::Keyboard::Scancode::X) || Keys::held(sf::Keyboard::Scancode::C);
    vspd = spin ? SPIN_BOUNCE : (jumpHeld ? STOMP_BOUNCE_HELD : STOMP_BOUNCE);
    jumping = true;
    jumpedOnEnemyThisFrame = true;
    ++consecutiveBounces;
}

void Player::stompReward(const GameObject& victim, Combo::Sounds sounds)
{
    ++stompChain;
    Combo::reward(room, victim, stompChain, sounds);
}

void Player::slideKill(const GameObject& victim)
{
    ++slideChain;
    Combo::reward(room, victim, slideChain, Combo::Sounds::FromSecond);
}

void Player::hurt()
{
    constexpr float INVINCIBLE_FRAMES = 120.0f;
    if (invincible())
        return;
    flashCounter = INVINCIBLE_FRAMES;
    Sound::play("sounds/pipe-power-down.wav");
}

bool Player::isStomping(const PhysicsEntity& target) const
{
    // A stomp counts if the feet were at most this far below the target's
    // top on the previous frame.
    constexpr float STOMP_TOLERANCE = 8.0f;

    // From above: falling (relative to the target) with the feet near its top
    // last frame. Something else touched in the same frame as a stomp is
    // stomped too.
    const float topBefore = target.yPrevious + target.collider.position.y;
    return jumpedOnEnemyThisFrame || (vspd > target.vspd && yPrevious <= topBefore + STOMP_TOLERANCE);
}

float Player::throwSpeed() const
{
    // To the nearest half pixel, halves rounding to even.
    const float speed = std::nearbyint((RUN_SPEED + std::fabs(hspd) / 2.0f) * 2.0f) / 2.0f;
    return std::max(speed, MIN_THROW_SPEED);
}

void Player::stopHolding(const Holdable* item)
{
    if (held == item)
        held = nullptr;
}

void Player::showKick()
{
    kicking = true;
    poseTimer = KICK_POSE_FRAMES;
}

void Player::onCeilingHit()
{
    Sound::play("sounds/bump.wav");
}

bool Player::isPMeterFull()
{
    return p_meter >= P_METER_MAX;
}

void Player::handleDirection()
{
    if (Keys::held(sf::Keyboard::Scancode::Left) && Keys::held(sf::Keyboard::Scancode::Right))
        direction = 1;
    else
    {
        direction = 0;
        if (Keys::held(sf::Keyboard::Scancode::Left))
            direction = -1;
        if (Keys::held(sf::Keyboard::Scancode::Right))
            direction = 1;
    }
    const int facedBefore = facingDirection;
    if (direction != 0 && !duckingOnFloor())
    {
        facingDirection = direction;
    }
    // turning around with something in hand swings it across the front
    if (held && facingDirection != facedBefore)
    {
        holdTurnTimer = HOLD_TURN_FRAMES;
        holdSide = facedBefore;
    }
    sprite.flipX = facingDirection < 0;
}

void Player::handleHoldTurning()
{
    // skidding, it's held out in front until the skid is over
    if (isOnFloor() && isHoldingBackwards() && fabsf(hspd) > 0.1f)
    {
        holdTurnTimer = HOLD_SKID_FRAMES;
        holdSide = 0;
    }
    if (holdTurnTimer > 0)
    {
        pickingUp = false;
        if (--holdTurnTimer == HOLD_TURN_SWAP_FRAME)
            holdSide = -holdSide;
    }
}

// Walking into something kickable that's at rest kicks it away. With the run
// button held it's picked up instead (see pickUp), unless the hands are full.
void Player::kickHoldables()
{
    if (runButtonHeld() && !held)
        return;

    if (sliding)
        return;

    sf::FloatRect reach;
    getWorldBounds(reach);
    const float lead = 1.0f + fabsf(hspd);
    reach.position.x -= lead;
    reach.size.x += lead * 2.0f;
    reach.size.y += 1.0f;
    for (GameObject* object : room->queryObjects(reach, ObjectCategory::ITEM))
    {
        Holdable* item = dynamic_cast<Holdable*>(object);
        if (!item || !item->canBeKicked())
            continue;
        item->kick(facingDirection);
        if (item->traits.constantSpeed)
        {
            kicking = true;
            Points::award(room, *this, KICK_POINTS);
        }
        poseTimer = KICK_POSE_FRAMES;
        Sound::play("sounds/kick1.wav");
        Impact::on(room, *item);
    }
}

void Player::pickUp()
{
    sf::FloatRect reach;
    getWorldBounds(reach);
    reach.position.x -= 1.0f;
    reach.size.x += 2.0f;
    reach.size.y += 2.0f;
    for (GameObject* object : room->queryObjects(reach, ObjectCategory::ITEM))
    {
        Holdable* item = dynamic_cast<Holdable*>(object);
        if (!item || !item->canBeGrabbed())
            continue;
        if (item->traits.pressToGrab && !Keys::pressed(sf::Keyboard::Scancode::Z))
            continue;
        item->grab(*this);
        held = item;
        pickingUp = true;
        poseTimer = PICK_UP_POSE_FRAMES;
        return;
    }
}

void Player::carryHeld()
{
    float side = static_cast<float>(facingDirection);
    float distance = held->traits.holdDistance;
    int depthOffset = HELD_DEPTH_BEHIND;
    if (spinJumping)
    {
        // grabbed mid-spin, it changes sides as the player turns
        side = static_cast<int>(sprite.frame) % 4 < 2 ? 1.0f : -1.0f;
    }
    else if (holdTurnTimer > 0)
    {
        side = static_cast<float>(holdSide);
        distance = HOLD_TURN_DISTANCE;
        depthOffset = HELD_DEPTH_IN_FRONT;
    }
    held->carry(x + side * distance, y - HOLD_HEIGHT, depth + depthOffset);
}

// The run button is up: what was in hand is thrown ahead, tossed up (up
// held) or set down (down held).
void Player::releaseHeld()
{
    Holdable& item = *held;
    held = nullptr;

    const bool up = Keys::held(sf::Keyboard::Scancode::Up);
    const bool down = Keys::held(sf::Keyboard::Scancode::Down);
    const bool steering = up || Keys::held(sf::Keyboard::Scancode::Left) || Keys::held(sf::Keyboard::Scancode::Right);

    // It leaves from inside the player: flush with the edge of the player's
    // box on the side it's carried at, which is never inside a wall.
    const int outward = item.x > x ? 1 : item.x < x ? -1 : facingDirection;
    const auto edge = [outward](const sf::FloatRect& box)
    {
        return outward > 0 ? box.position.x + box.size.x : box.position.x;
    };
    item.release(x + edge(collider) - edge(item.collider));

    // anything but setting it down (or, in the air, dropping it) gets the kick
    if (!down)
    {
        if (item.traits.isEnemy || item.traits.moveWhileStanding || steering)
        {
            kicking = true;
            Sound::play("sounds/kick1.wav");
            Impact::on(room, item);
        }
        poseTimer = KICK_POSE_FRAMES;
    }

    if (up)
    {
        item.vspd = -TOSS_UP_SPEED;
        item.y -= TOSS_UP_LIFT;
    }

    const float ahead = static_cast<float>(facingDirection);
    if (down)
    {
        // set down: it keeps the player's speed, or gets a nudge from a standstill
        item.hspd = hspd != 0.0f ? hspd : ahead * item.traits.stillThrowSpeed;
    }
    else if (up)
    {
        item.hspd = hspd / 2.0f;
    }
    else if (!item.traits.moveWhileStanding && hspd == 0.0f)
    {
        item.hspd = ahead * item.traits.stillThrowSpeed;
        kicking = true;
    }
    else
    {
        item.hspd = ahead * item.traits.thrownSpeed;
        item.moving = true;
    }
}

void Player::handleSlopes()
{
    if (!isOnFloor() || !isOnSlopeSurface)
    {
        onSlopeType = SlopeType::NONE;
        return;
    }

    float angle = fabsf(slopeAngle);
    bool slopesDownRight = slopeAngle > 0.0f;
    if (angle < 8.0f * M_PI / 180.0f)
        onSlopeType = SlopeType::NONE;
    else if (angle < SLOPE_GRADUAL_LIMIT)
        onSlopeType = slopesDownRight ? SlopeType::GRADUAL_RIGHT : SlopeType::GRADUAL_LEFT;
    else if (angle < SLOPE_NORMAL_LIMIT)
        onSlopeType = slopesDownRight ? SlopeType::NORMAL_RIGHT : SlopeType::NORMAL_LEFT;
    else if (angle < SLOPE_STEEP_LIMIT)
        onSlopeType = slopesDownRight ? SlopeType::STEEP_RIGHT : SlopeType::STEEP_LEFT;
    else
        onSlopeType = slopesDownRight ? SlopeType::VERY_STEEP_RIGHT : SlopeType::VERY_STEEP_LEFT;
}

void Player::handlePMeter()
{
    if (fabsf(hspd) >= P_METER_START_SPEED)
    {
        if (isOnFloor() && runButtonHeld())
        {
            p_meter += 2;
        }
        else if (!jumpingWithFullPMeter)
        {
            p_meter -= 1;
        }
    }
    else
    {
        p_meter -= 1;
    }
    p_meter = MathHelper::clamp(p_meter, 0, P_METER_MAX);
}

void Player::handleWalking()
{
    float maxSpd = getMaxSpeed();
    float accel = getBaseAccel();
    float decel = getBaseDecel();
    float forceDecel = (isSlipperyLevel()) ? STOP_DECEL_SLIPPERY : STOP_DECEL;

    if (!isOnFloor() && direction == 0)
        return;

    if (isOnSlope() && (sliding || !isHoldingBackwards()))
    {
        if (sliding)
        {
            maxSpd = fabsf(maxSpd) * getSlopeDirection();
        }
        if (fabsf(hspd) >= fabsf(maxSpd))
        {
            decelerate(forceDecel);
        }
        else
        {
            accelerate(accel, maxSpd);
        }
        return;
    }

    if (duckingOnFloor() || direction == 0)
    {
        decelerate(forceDecel);
        return;
    }

    if ((fabsf(hspd) < fabsf(maxSpd)) && isHoldingForwards())
    {
        accelerate(accel, maxSpd);
        return;
    }

    if (isHoldingBackwards())
    {
        decelerate(decel);
        return;
    }

    if ((fabsf(hspd) > fabsf(maxSpd)) && (isOnFloor() || isHoldingForwards()))
    {
        decelerate(forceDecel);
        return;
    }
}

void Player::handleStopping()
{
    if (isAtWall())
    {
        // todo...
        hspd = 0.0f;
    }
}

void Player::handleDucking()
{
    if (!isOnFloor())
		return;
	if (spinJumping || sliding || isOnSlope())
    {
		ducking = false;
		return;
    }
		
	// TODO: steal swim

	ducking = Keys::held(sf::Keyboard::Scancode::Down);
}

void Player::handleLookingUp()
{
    if (!isOnFloor())
    {
        lookingUp = false;
        return;
    }
    bool touchHoriz = Keys::held(sf::Keyboard::Scancode::Left) || Keys::held(sf::Keyboard::Scancode::Right);
    bool lookUpButton = Keys::held(sf::Keyboard::Scancode::Up);
    lookingUp = !touchHoriz && lookUpButton;
}

void Player::handleJumping()
{
    if (character == PlayerCharacter::LUIGI)
    {
        if (!spinJumping && !isOnFloor() &&
            !jumpingWithFullPMeter && !sliding && !ducking)
        {
            if (!Sound::isPlaying("sounds/scuttle.wav"))
            {
                Sound::play("sounds/scuttle.wav", MathHelper::randomFloat(0.9f, 1.0f), MathHelper::choose(0.9, 1.0, 1.1));
            }
        }
    }

    if (isOnFloor())
    {
		consecutiveBounces = 0;
		stompChain = 0;
		inAirFromDiagonalPipe = false;
    }

    if (!isOnFloor() || !canJump)
    {
		return;
    }

	if (!shouldKeepJumpState)
    {
        if (spinJumping)
        {
            facingDirection = MathHelper::choose(-1, 1);
        }
		jumping = false;
		spinJumping = false;
		jumpingWithFullPMeter = false;
    }
	shouldKeepJumpState = false;
	
	if (!Keys::pressed(sf::Keyboard::Scancode::X) && !Keys::pressed(sf::Keyboard::Scancode::C))
		return;
		
	jumping = true;
	if (isPMeterFull())
    {
		jumpingWithFullPMeter = true;
		// running_jump_animation_timer.start()
    }
	
    // with something in hand the spin button is a normal jump
	if (Keys::pressed(sf::Keyboard::Scancode::C) && !ducking && !held)
    {
		spinJumping = true;
        Sound::play("sounds/spin.wav");
		// AudioManager.play_sfx(AudioManager.SoundEffect.SPIN_JUMP);
    }
	else
    {
        Sound::play("sounds/jump.wav");
		// AudioManager.play_sfx(AudioManager.SoundEffect.JUMP);
    }

    if (!spinJumping && std::fabs(hspd) >= P_METER_START_SPEED)
    {
        altScuttleTimer = std::floor(std::fabs(hspd) * 4.0f);
        leaveGroundSpeed = hspd;
    }
		
	vspd = getJumpSpeed();
}

void Player::handleSliding()
{
    bool onVerySteepSlope = onSlopeType == SlopeType::VERY_STEEP_LEFT ||
        onSlopeType == SlopeType::VERY_STEEP_RIGHT;

    if (direction != 0 || jumping || (sliding && hspd == 0.0f) ||
        (!onVerySteepSlope && !doSlideAnimation))
    {
        sliding = false;
    }

    if (onVerySteepSlope)
    {
        if (!sliding)
            doSlideAnimation = false;
        if (Keys::held(sf::Keyboard::Scancode::Down))
            doSlideAnimation = true;
        sliding = true;
    }
    else if (isOnSlope() && direction == 0 && !held &&
        (Keys::held(sf::Keyboard::Scancode::Down) || sliding))
    {
        sliding = true;
        doSlideAnimation = true;
    }

    if (sliding)
        ducking = false;
    else
        slideChain = 0;
}

void Player::handleFalling()
{
	float gravity = GRAVITY;
	if (Keys::held(sf::Keyboard::Scancode::X) || Keys::held(sf::Keyboard::Scancode::C))
		gravity = GRAVITY_JUMP;
	vspd = MathHelper::min(vspd, FALL_SPEED_CAP);
	vspd += gravity;
}

void Player::handleAnimation()
{
    if (kicking)
    {
        sprite.play("kick");
        return;
    }
	if (ducking)
    {
		sprite.play(held ? "crouch_hold" : "crouch");
		return;
    }
    if (sliding && doSlideAnimation)
    {
		sprite.play("slide");
		return;
    }
    if (held && !spinJumping)
    {
        if (pickingUp)
        {
            sprite.play("crouch_hold");
            return;
        }
        // turning around: facing the screen, arms out
        if (holdTurnTimer > 0)
        {
            sprite.play("skid_hold");
            return;
        }
    }
    if (isOnFloor() || altScuttleTimer > 0)
		handleFloorAnimations();
	else
		handleAirAnimations();
}

void Player::handleSkidSmoke()
{
    if (smokeTimer++ == 4)
    {
        smokeTimer = 0;
        if (isSlipperyLevel() || !isOnFloor()) return;
        if (!isHoldingBackwards() && !((ducking || sliding) && fabsf(hspd) > 0.2f)) return;
        auto particle = room->create<SkidSmoke>(room);
        particle->x = x + (-direction * 6);
        particle->y = y;
    }
}

void Player::handleFloorAnimations()
{
    if (hspd == 0 && direction == 0 && isOnFloor())
    {
		if (lookingUp)
			sprite.play(held ? "idle_up_hold" : "idle_up");
        else
        {
			sprite.play(held ? "idle_hold" : "idle");
        }
		return;
    }

	if (isHoldingBackwards() && isOnFloor() && !held)
    {
		sprite.play("skid");
		return;
    }
	
    float legibleAngle = fabsf(slopeAngle) / M_PI * 180.0f;
    if (held)
    {
        sprite.play("walk_hold");
    }
	else if (!isPMeterFull() || (isWalkingUpSlope() && legibleAngle >= 40.0f))
    {
		sprite.play("walk");
    }
	else
    {
		sprite.play("run");
    }

    float mult = (isPMeterFull()) ? 0.2f : 0.15f;
    if (altScuttleTimer > 0)
    {
        sprite.frame += MathHelper::max(0.125f, MathHelper::max(std::fabs(hspd), std::fabs(leaveGroundSpeed)) * mult);
    }
    else if (walkingAgainstWall)
    {
        sprite.frame += 0.125f;
    }
    else
    {
        sprite.frame += MathHelper::max(0.125f, fabsf(hspd) * mult);
    }

    if (altScuttleTimer > 0.0f) altScuttleTimer--;
}

void Player::handleAirAnimations()
{
    if (spinJumping)
    {
        sprite.play("spin");
        sprite.frame += 0.5f;
        return;
    }
    if (held)
    {
        // the first walking frame stands in where there's no jumping one
        if (sprite.has("jump_hold"))
            sprite.play("jump_hold");
        else
        {
            sprite.play("walk_hold");
            sprite.frame = 0.0f;
        }
        return;
    }
    // bouncing off an enemy doesn't start the jump pose again: still falling
    if (consecutiveBounces > 0)
    {
        sprite.play("fall");
        sprite.frame += 0.375f;
        return;
    }
    if (jumping)
    {
        if (jumpingWithFullPMeter)
        {
            sprite.play("jump_run");
        }
        else if (vspd < 0.0f)
        {
            sprite.play("jump");
            sprite.frame += 0.375f;
        }
        else
        {
            sprite.play("fall");
            sprite.frame += 0.375f;
        }
        return;
    }
    sprite.play("fall");
    sprite.frame += 0.375f;
}

bool Player::isSlipperyLevel()
{
    return false;
}

bool Player::isOnSlope()
{
    return onSlopeType != SlopeType::NONE;
}

bool Player::isWalkingUpSlope()
{
    int slopeDir = getSlopeDirection();
    if (slopeDir == 0 || direction == 0) return false;
    return getSlopeDirection() != direction;
}

bool Player::duckingOnFloor()
{
    return ducking && isOnFloor();
}

bool Player::runButtonHeld()
{
    return Keys::held(sf::Keyboard::Scancode::Z);
}

float Player::getMaxSpeed()
{
	if (sliding)
		return getSlopeSlideSpeed();
	if (direction == 0)
		return getSlopeAutoWalkSpeed();

	float baseMaxSpeed = 0.0f;
	if (isPMeterFull())
    {
		baseMaxSpeed = P_METER_RUN_SPEED;
    }
	else if (runButtonHeld())
    {
		baseMaxSpeed = RUN_SPEED;
    }
	else
    {
		baseMaxSpeed = WALK_SPEED;
    }
		
	return float(direction) * fabsf(baseMaxSpeed + getSlopeMaxSpeedModifier());
}

float Player::getBaseAccel()
{
    if (isSlipperyLevel())
        return (runButtonHeld()) ? RUN_ACCEL_SLIPPERY : WALK_ACCEL_SLIPPERY;
    return (runButtonHeld()) ? RUN_ACCEL : WALK_ACCEL;
}

float Player::getBaseDecel()
{
    if (isSlipperyLevel())
        return (runButtonHeld()) ? RUN_DECEL_SLIPPERY : WALK_DECEL_SLIPPERY;
    return (runButtonHeld()) ? RUN_DECEL : WALK_DECEL;
}

float Player::getJumpSpeed()
{
	float base_speed = JUMP_SPEED;
	float speed_incr = JUMP_SPEED_INCREASE;
	if (spinJumping)
    {
		base_speed = SPIN_JUMP_SPEED;
		speed_incr = SPIN_JUMP_SPEED_INCREASE;
    }
	return -(base_speed + speed_incr * int(fabsf(hspd) * 2.0f));
}

int Player::getSlopeDirection()
{
    switch (onSlopeType)
    {
    case SlopeType::GRADUAL_LEFT:
    case SlopeType::NORMAL_LEFT:
    case SlopeType::STEEP_LEFT:
    case SlopeType::VERY_STEEP_LEFT:
        return -1;
    case SlopeType::GRADUAL_RIGHT:
    case SlopeType::NORMAL_RIGHT:
    case SlopeType::STEEP_RIGHT:
    case SlopeType::VERY_STEEP_RIGHT:
        return 1;
    default:
        return 0;
    }
}

float Player::getSlopeSlideSpeed()
{
    switch (onSlopeType)
    {
    case SlopeType::GRADUAL_LEFT:
    case SlopeType::GRADUAL_RIGHT: return FIX 150.0f * getSlopeDirection();
    case SlopeType::NORMAL_LEFT:
    case SlopeType::NORMAL_RIGHT: return FIX 165.0f * getSlopeDirection();
    case SlopeType::STEEP_LEFT:
    case SlopeType::STEEP_RIGHT: return FIX 180.0f * getSlopeDirection();
    case SlopeType::VERY_STEEP_LEFT:
    case SlopeType::VERY_STEEP_RIGHT: return FIX 120.0f * getSlopeDirection();
    default: return 0.0f;
    }
}

float Player::getSlopeAutoWalkSpeed()
{
    switch (onSlopeType)
    {
    case SlopeType::STEEP_LEFT: return FIX -60.0f;
    case SlopeType::STEEP_RIGHT: return FIX 60.0f;
    case SlopeType::VERY_STEEP_LEFT: return FIX -120.0f;
    case SlopeType::VERY_STEEP_RIGHT: return FIX 120.0f;
    default: return 0.0f;
    }
}

float Player::getSlopeMaxSpeedModifier()
{
    int movingDirection = (hspd > 0.0f ? 1 : hspd < 0.0f ? -1 : 0) * getSlopeDirection();
    switch (onSlopeType)
    {
    case SlopeType::NORMAL_LEFT:
    case SlopeType::NORMAL_RIGHT:
        if (movingDirection == -1) return FIX -15.0f;
        return isPMeterFull() || runButtonHeld() ? 0.0f : FIX 7.5f;
    case SlopeType::STEEP_LEFT:
    case SlopeType::STEEP_RIGHT:
        if (movingDirection == -1) return isPMeterFull() ? FIX -30.0f :
            runButtonHeld() ? FIX -30.0f : FIX -15.0f;
        return isPMeterFull() || runButtonHeld() ? 0.0f : FIX 60.0f;
    case SlopeType::VERY_STEEP_LEFT:
    case SlopeType::VERY_STEEP_RIGHT:
        if (movingDirection == -1) return isPMeterFull() ? FIX -195.0f :
            runButtonHeld() ? FIX -165.0f : FIX -135.0f;
        return isPMeterFull() || runButtonHeld() ? 0.0f : FIX 60.0f;
    default:
        return 0.0f;
    }
}

float Player::getSlopeSlideAccel()
{
    switch (onSlopeType)
    {
    case SlopeType::GRADUAL_LEFT:
    case SlopeType::GRADUAL_RIGHT: return ACCEL 112.5f;
    case SlopeType::NORMAL_LEFT:
    case SlopeType::NORMAL_RIGHT: return ACCEL 225.0f;
    case SlopeType::STEEP_LEFT:
    case SlopeType::STEEP_RIGHT: return ACCEL 337.5f;
    case SlopeType::VERY_STEEP_LEFT:
    case SlopeType::VERY_STEEP_RIGHT: return ACCEL 562.5f;
    default: return 0.0f;
    }
}

float Player::getSlopeSlipperyAccel()
{
    int movingDirection = (hspd > 0.0f ? 1 : hspd < 0.0f ? -1 : 0) * getSlopeDirection();
    switch (onSlopeType)
    {
    case SlopeType::GRADUAL_LEFT:
    case SlopeType::NORMAL_LEFT: return movingDirection == -1 ? ACCEL -56.25f : ACCEL 28.125f;
    case SlopeType::GRADUAL_RIGHT:
    case SlopeType::NORMAL_RIGHT: return movingDirection == -1 ? ACCEL 56.25f : ACCEL -28.125f;
    case SlopeType::STEEP_LEFT: return ACCEL 112.5f;
    case SlopeType::STEEP_RIGHT: return movingDirection == -1 ? ACCEL 112.5f : ACCEL -28.125f;
    case SlopeType::VERY_STEEP_LEFT: return ACCEL -450.0f;
    case SlopeType::VERY_STEEP_RIGHT: return ACCEL 450.0f;
    default: return 0.0f;
    }
}

float Player::getSlopeAutoWalkAccelModifier()
{
    float autoWalkSpeed = getSlopeAutoWalkSpeed();
    bool aboveAutoWalkSpeed = hspd == 0.0f ||
        ((hspd > 0.0f) == (autoWalkSpeed > 0.0f) && fabsf(hspd) >= fabsf(autoWalkSpeed));
    switch (onSlopeType)
    {
    case SlopeType::NORMAL_LEFT:
    case SlopeType::NORMAL_RIGHT: return aboveAutoWalkSpeed ? ACCEL -56.25f : ACCEL 112.5f;
    case SlopeType::STEEP_LEFT:
    case SlopeType::STEEP_RIGHT: return aboveAutoWalkSpeed ? ACCEL -168.75f : ACCEL 225.0f;
    case SlopeType::VERY_STEEP_LEFT:
    case SlopeType::VERY_STEEP_RIGHT: return aboveAutoWalkSpeed ? ACCEL -450.0f : ACCEL 675.0f;
    default: return 0.0f;
    }
}

float Player::getSlopeAccelModifier()
{
    int movingDirection = (hspd > 0.0f ? 1 : hspd < 0.0f ? -1 : 0) * getSlopeDirection();
    if (isSlipperyLevel())
    {
        switch (onSlopeType)
        {
        case SlopeType::NORMAL_LEFT:
        case SlopeType::NORMAL_RIGHT: return movingDirection == -1 ?
            (runButtonHeld() ? ACCEL 56.25f : 0.0f) : (runButtonHeld() ? 0.0f : ACCEL 225.0f);
        case SlopeType::STEEP_LEFT:
        case SlopeType::STEEP_RIGHT: return movingDirection == -1 ?
            (runButtonHeld() ? ACCEL -112.5f : 0.0f) : (runButtonHeld() ? 0.0f : ACCEL 225.0f);
        case SlopeType::VERY_STEEP_LEFT:
        case SlopeType::VERY_STEEP_RIGHT: return movingDirection == -1 ?
            (runButtonHeld() ? ACCEL -1012.5f : ACCEL -787.5f) :
            (runButtonHeld() ? ACCEL 562.5f : ACCEL 787.5f);
        default: break;
        }
    }
    switch (onSlopeType)
    {
    case SlopeType::NORMAL_LEFT:
    case SlopeType::NORMAL_RIGHT: return movingDirection == -1 ? ACCEL -56.25f : 0.0f;
    case SlopeType::STEEP_LEFT:
    case SlopeType::STEEP_RIGHT: return movingDirection == -1 ? ACCEL -112.5f : 0.0f;
    case SlopeType::VERY_STEEP_LEFT:
    case SlopeType::VERY_STEEP_RIGHT: return movingDirection == -1 ? ACCEL -1012.5f : ACCEL 562.5f;
    default: return 0.0f;
    }
}

float Player::getSlopeDecelModifier()
{
    int movingDirection = (hspd > 0.0f ? 1 : hspd < 0.0f ? -1 : 0) * getSlopeDirection();
    if (isSlipperyLevel())
    {
        switch (onSlopeType)
        {
        case SlopeType::NORMAL_LEFT:
        case SlopeType::NORMAL_RIGHT: return movingDirection == -1 ? ACCEL 56.25f :
            (runButtonHeld() ? ACCEL -56.25f : 0.0f);
        case SlopeType::STEEP_LEFT:
        case SlopeType::STEEP_RIGHT: return movingDirection == -1 ?
            (runButtonHeld() ? ACCEL 112.5f : ACCEL 618.75f) :
            (runButtonHeld() ? ACCEL -112.5f : 0.0f);
        case SlopeType::VERY_STEEP_LEFT:
        case SlopeType::VERY_STEEP_RIGHT: return movingDirection == -1 ?
            (runButtonHeld() ? ACCEL 112.5f : ACCEL 618.75f) :
            (runButtonHeld() ? ACCEL -1237.5f : ACCEL -731.25f);
        default: break;
        }
    }
    switch (onSlopeType)
    {
    case SlopeType::NORMAL_LEFT:
    case SlopeType::NORMAL_RIGHT: return movingDirection == -1 ?
        (runButtonHeld() ? ACCEL 112.5f : ACCEL 56.25f) :
        (runButtonHeld() ? ACCEL -112.5f : ACCEL -56.25f);
    case SlopeType::STEEP_LEFT:
    case SlopeType::STEEP_RIGHT: return movingDirection == -1 ?
        (runButtonHeld() ? ACCEL 225.0f : ACCEL 112.5f) :
        (runButtonHeld() ? ACCEL -225.0f : ACCEL -112.5f);
    case SlopeType::VERY_STEEP_LEFT:
    case SlopeType::VERY_STEEP_RIGHT: return movingDirection == -1 ?
        (runButtonHeld() ? ACCEL 225.0f : ACCEL 112.5f) :
        (runButtonHeld() ? ACCEL -2475.0f : ACCEL -1237.5f);
    default: return 0.0f;
    }
}

bool Player::isHoldingBackwards()
{
    if (direction == 0) return false;
    return (float(direction) * hspd) < 0.0f;
}

bool Player::isHoldingForwards()
{
    if (direction == 0) return false;
    return direction * hspd >= 0.0f;
}

void Player::accelerate(float baseAccel, float maxSpeed)
{
    float finalAccel = 0.0f;
    if (sliding && isOnSlope())
    {
        finalAccel = getSlopeSlideAccel();
    }
    else if (isSlipperyLevel() && isOnSlope() && direction == 0)
    {
        finalAccel = getSlopeSlipperyAccel();
    }
    else if (direction == 0)
    {
        finalAccel = baseAccel + getSlopeAutoWalkAccelModifier();
    }
    else
    {
        finalAccel = baseAccel + getSlopeAccelModifier();
    }
    hspd = MathHelper::moveToward(hspd, maxSpeed, fabsf(finalAccel));
}

void Player::decelerate(float baseDecel)
{
    float finalDecel = baseDecel + getSlopeDecelModifier();
	hspd = MathHelper::moveToward(hspd, 0, fabsf(finalDecel));
}
