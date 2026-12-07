#pragma once

#include "combo.h"
#include "physicsentity.h"
#include "sprite.h"
#include "slopes.h"
#include "game.h"
#include "playercharacter.h"

class Holdable;
class Warp;

class Player : public PhysicsEntity
{
public:
    Player(Room* room, const Game& game);
    void setCharacter(PlayerCharacter newCharacter);
    // Hot reload: takes over the other player's whole movement state.
    void carryOverFrom(const Player& other);

private:
    void handleDirection();
	void handleSlopes();
	void handlePMeter();
	void handleWalking();
	void handleStopping();
	void handleDucking();
	void handleLookingUp();
	void handleJumping();
	void handleSliding();
	void handleFalling();
    void handleAnimation();
    void handleSkidSmoke();
    void handleFloorAnimations();
    void handleAirAnimations();

private:
    // Carrying things (see Holdable).
    void handleHoldTurning();
    void kickHoldables();
    void pickUp();
    void carryHeld();
    void releaseHeld();

private:
    bool isSlipperyLevel();
    bool duckingOnFloor();
    bool isHoldingBackwards();
    bool isHoldingForwards();
    bool runButtonHeld();
    float getMaxSpeed();
    float getBaseAccel();
    float getBaseDecel();
    float getJumpSpeed();

private:
    bool isOnSlope();
    bool isWalkingUpSlope();
    int getSlopeDirection();
    float getSlopeSlideSpeed();
    float getSlopeAutoWalkSpeed();
    float getSlopeMaxSpeedModifier();
    float getSlopeSlideAccel();
    float getSlopeSlipperyAccel();
    float getSlopeAutoWalkAccelModifier();
    float getSlopeAccelModifier();
    float getSlopeDecelModifier();

private:
    void accelerate(float baseAccel, float maxSpeed);
    void decelerate(float baseDecel);

public:
    // One leg of a trip through a pipe or door (see world/warp.h): going in,
    // or coming out the other end. The player moves steadily for a number of
    // frames, with no control and no collision, while the rest of the room
    // waits.
    struct Travel
    {
        enum class Fade { None, Out, In };

        float dx = 0.0f, dy = 0.0f; // px per frame
        int frames = 0;
        // The part of the world the player shows in (the pipe hides the
        // rest). No size: everywhere.
        sf::FloatRect visible;
        const char* animation = "pipe";
        // Which way to face; 0 = as they are.
        int facing = 0;
        // Going in: where the pipe or door leads (its `to`). The game takes it from there.
        std::string then;
        // The screen goes dark at the end of the way in, and back at the start of the way out.
        Fade fade = Fade::None;
    };
    void travel(const Travel& leg);
    bool travelling() const { return travelFrames > 0; }
    // The pipe or door the player last used. Having come out of it, it won't
    // take them back in until they've let go of its direction.
    const Warp* arrivedAt = nullptr;

    PlayerCharacter character = PlayerCharacter::MARIO;

    // current moving direction
    int direction = 0;

    // current facing direction (only updates when a direction is prsesed)
    int facingDirection = 1;

    // p meter (used to track the state of max running speed)
    float p_meter = 0.0f;

    // whether player is currently jumping
    // different from just being in the air. animation purposes
    bool jumping = false;

    // whether mario is currently spin jumping
    // in addition to jumping. so is only true when jumping is true
    bool spinJumping = false;

    // whether the jump was started with a full p meter
    // this is to make sure it always shows the flying animation for the whole duration of the jump
    // even when the p meter counts down during the jump
    // same as sipn jumping, this is true when jumping is true
    bool jumpingWithFullPMeter = false;

    // whether player is currently ducking
    bool ducking = false;

    // whether player is currently looking up
    bool lookingUp = false;

    // the type of slope the player is currently on
    SlopeType onSlopeType = SlopeType::NONE;

    // whether the player is currently sliding from pressing DOWN on a slope
    bool sliding = false;

    // whether the sliding animation should play when the player is sliding
    // this is needed because very steep slopes force the player to b e sliding
    // but this does not play the sliding animation
    bool doSlideAnimation = false;

    // when the player walks against the wall & vel = 0 it still makes him walk about like a dipshit
    bool walkingAgainstWall = false;

    // whether the player is in the air after shitting out of a diagonal pipe
    // this stays true even after gameplay_state is no longer SHOOTING_FROM_DIAGONAL_PIPE
    // until the player hits the ground
    bool inAirFromDiagonalPipe = false;

    // whether the player has jumped on an enemy in the current frame
    // used to prevent jumps falsely counting as damage and also so the player doesnt
    // hit multiple enemies
    bool jumpedOnEnemyThisFrame = false;

    // number of enemies the player has jumped on without touching the ground
    int consecutiveBounces = 0;

    // number of those that scored (knocked something out or stopped it)
    int stompChain = 0;

    // number of enemies knocked out in the slide the player is in
    int slideChain = 0;

    // whether the player should keep their jump state (including whether theyre spin jumping)
    // for one more frame even after hitting the ground
    // this is needed at least in the most straightforward way, to make block interaction work
    // eg not losing the spin jump state when he spin breaks a turn block
    bool shouldKeepJumpState = false;

    // is mario allowed to jump
    bool canJump = true;

    // used for timing the flashing animation when the player goes owieee:
    // frames of invincibility left after being hurt
    float flashCounter = 0.0f;

    int smokeTimer = 0;
    int scuttleTimer = 0;

    int altScuttleTimer = 0;
    float leaveGroundSpeed = 0.0f;

    // what the player is carrying, if anything. picked up by touching it with
    // the run button held, let go by releasing the button
    Holdable* held = nullptr;

    // showing the kick pose (after kicking or throwing something)
    bool kicking = false;

    // bending down for something just picked up
    bool pickingUp = false;

    // frames until the kick and pick-up poses end (they share it)
    int poseTimer = 0;

    // frames left of turning around with something in hand: the player faces
    // the screen and the item swings across the front, from holdSide (-1 or 1)
    // to the other side. while skidding it stays in the middle (holdSide 0)
    int holdTurnTimer = 0;
    int holdSide = 0;

	Sprite sprite;

public:
    void step() override;
    // After everything has moved: picks up, carries and lets go of the held item.
    void postStep() override;
    void draw(sf::RenderTarget& target, float interp) override;
    ObjectCategory getCategory() const override { return ObjectCategory::PLAYER; }

public:
    bool isPMeterFull();
    // Landed on an enemy: bounce up (higher with jump held).
    void bounceOffEnemy(bool spin);
    // ...and that knocked it out or stopped it: one more in the row of stomps
    // since last on the ground.
    void stompReward(const GameObject& victim, Combo::Sounds sounds);
    // Slid into an enemy and knocked it out: one more in this slide's row.
    void slideKill(const GameObject& victim);
    // Touched something harmful. Ignored while still flashing from the last hit.
    void hurt();
    bool invincible() const { return flashCounter > 0.0f; }
    // Whether touching `target` now counts as landing on it from above.
    bool isStomping(const PhysicsEntity& target) const;
    // How fast something thrown now goes: faster the faster the player is moving.
    float throwSpeed() const;
    // `item` is leaving play: stop carrying it, if it's the one in hand.
    void stopHolding(const Holdable* item);
    // Kicked something: strike the kick pose for a moment.
    void showKick();

protected:
    void onCeilingHit() override;

private:
    void stepTravel();

    Travel travelLeg;
    int travelFrames = 0; // left of travelLeg
};