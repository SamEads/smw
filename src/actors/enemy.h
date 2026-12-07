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
    bool slideKills = true;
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

    // Draws it in a row of a palette (see render/palette.h): how an object's
    // colour field reaches its sprite. Whatever it turns into keeps both.
    void setPalette(const Palette* palette, int row);
    const Palette* palette() const { return sprite.palette; }
    int paletteRow() const { return sprite.paletteRow; }

    EnemyTraits traits;
    // -1 left, 1 right; 0 until its first step, when it turns toward the player.
    // (Coming into play and leaving it is the room's job: see SpawnPoint.)
    int direction = 0;
    // Frames left showing the squashed frame before it disappears; 0 = alive.
    int squashFrames = 0;

    bool alive() const { return squashFrames == 0 && !removed; }
    // Hit by a shell: flipped over and knocked out of the level, `knockDirection`
    // (-1 or 1) the way it goes.
    virtual void knockOut(int knockDirection);
    // Contact with the player does nothing for the next `frames` frames.
    void ignorePlayer(int frames) { ignorePlayerFrames = frames; }

protected:
    // Defaults: squash shows the "squash" animation for a moment; spin kill
    // removes it at once in a puff of smoke.
    // An enemy that turns into another one (a koopa into a shell) creates the
    // replacement, calls room->handOff(this, replacement) so the spawn point
    // follows it, then remove()s itself.
    virtual void onStomped();
    virtual void onSpinKilled();
    virtual void animate();
    // Its moving for the frame: by default, walking the way it faces.
    virtual void walk();
    // What touching the player does: by default what the traits say (beaten
    // from above, hurts otherwise).
    virtual void touchPlayer(Player& player);

    // Gravity, then the move.
    void fall();
    // How many frames of fall() a hop takes to come back down to where it
    // left the ground at `speed` px/frame.
    static int hopFrames(float speed);
    bool touching(const Player& player) const;
    void remove();

    Sprite sprite;
    bool removed = false;
    // Contact with the player is ignored for this many more frames (after a
    // safe bounce, while the player rises back out of the enemy).
    int ignorePlayerFrames = 0;

private:
    bool groundAhead() const;
};
