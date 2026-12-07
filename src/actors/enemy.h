#pragma once

#include "physicsentity.h"
#include "sprite.h"

class Player;

// What landing on an enemy from above does, like SMW's per-sprite flags.
enum class StompReaction
{
    Defeat, // the enemy is beaten (squashed by a jump, gone in a puff by a spin)
    Bounce, // the player bounces off; the enemy is unharmed
    Hurt    // the player gets hurt (spikes)
};

// The behaviors every enemy picks from. An enemy type sets these in its
// constructor and adds whatever is special about it (sprite, animation,
// attacks) on top.
struct EnemyTraits
{
    StompReaction stomp = StompReaction::Defeat;     // a normal jump landing on it
    StompReaction spinStomp = StompReaction::Defeat; // a spin jump landing on it
    bool hurtsOnTouch = true;                        // any other contact hurts the player
    bool turnAtWalls = true;
    bool turnAtLedges = false;                       // stays on its platform
    bool despawnsOffscreen = true;                   // leaves play when far off screen (Room::despawn)
    float walkSpeed = 0.5f;                          // pixels per frame
};

class Enemy : public PhysicsEntity
{
public:
    Enemy(Room* room, float x, float y);

    void step() override;
    void draw(sf::RenderTarget& target, float interp) override;
    ObjectCategory getCategory() const override { return ObjectCategory::ENEMY; }

    EnemyTraits traits;
    // -1 left, 1 right; 0 until its first step, when it turns toward the player.
    // (Coming into play and leaving it is the room's job: see SpawnPoint.)
    int direction = 0;
    // Frames left showing the squashed frame before it disappears; 0 = alive.
    int squashFrames = 0;

    bool alive() const { return squashFrames == 0 && !removed; }

private:
    // After a safe bounce, contact is ignored briefly while the player rises
    // back out of the enemy.
    int ignorePlayerFrames = 0;

public:

protected:
    // Defaults: squash shows the "squash" animation for a moment; spin kill
    // removes it at once (a smoke puff goes here once there's art for it).
    // An enemy that turns into another one (a koopa into a shell) creates the
    // replacement, calls room->handOff(this, replacement) so the spawn point
    // follows it, then remove()s itself.
    virtual void onStomped();
    virtual void onSpinKilled();
    virtual void animate();

    Sprite sprite;
    bool removed = false;

private:
    void walk();
    void touchPlayer(Player& player);
    bool groundAhead() const;
    void remove();
};
