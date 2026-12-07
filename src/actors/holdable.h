#pragma once

#include "physicsentity.h"
#include "sprite.h"

class Player;

// How a kind of holdable behaves (the flags of SMWplus's obj_holdableparent).
// A type sets these in its constructor.
struct HoldableTraits
{
    bool kickable = false;          // walking into it while it's at rest kicks it away
    bool catchWhileMoving = true;   // can be grabbed while it's still moving
    bool constantSpeed = false;     // once kicked or thrown it keeps going instead of slowing down
    bool moveWhileStanding = true;  // thrown at full speed even by a player standing still
    bool hurtsEnemies = true;       // knocks out the enemies it hits while moving or held
    bool isEnemy = false;           // an enemy itself: another holdable can knock it out
    bool despawnsOffscreen = true;  // leaves play when far off screen (Room::despawn)
    bool pressToGrab = false;       // picked up by pressing the run button, not just having it held
    bool launchesOffSlopes = true;  // run up a slope that ends or levels off, it flies on instead of hugging the ground
    float thrownSpeed = 3.0f;       // px/frame when thrown
    float kickSpeed = 3.0f;         // px/frame when kicked
    float stillThrowSpeed = 0.7f;   // px/frame when set down
    float decel = 0.05f;            // px/frame lost per frame on the ground
    float gravity = 0.2f;           // falling
    float gravityUp = 0.2f;         // rising
    float holdDistance = 12.0f;     // how far in front of the player it's carried (half its sprite + 4)
};

// Something the player can pick up with the run button, carry, and throw,
// drop or kick: the port of SMWplus's obj_holdableparent. The player's side
// of it (grabbing, carrying, letting go) is in Player.
class Holdable : public PhysicsEntity
{
public:
    Holdable(Room* room, float x, float y);

    void step() override;
    void draw(sf::RenderTarget& target, float interp) override;
    ObjectCategory getCategory() const override { return ObjectCategory::ITEM; }

    // Draws it in a row of a palette (see render/palette.h): how an object's
    // colour field reaches its sprite. Whatever it turns into keeps both.
    void setPalette(const Palette* palette, int row);
    const Palette* palette() const { return sprite.palette; }
    int paletteRow() const { return sprite.paletteRow; }

    HoldableTraits traits;
    bool held = false;
    // Kicked or thrown and still going, as opposed to resting, falling or
    // sliding to a stop.
    bool moving = false;
    // Frames left in which the player can't touch, grab or kick it: after it's
    // made, let go, kicked or stomped.
    static constexpr int COOLDOWN_FRAMES = 10;
    int cooldown = COOLDOWN_FRAMES;
    // Enemies knocked out in a row since it was last held.
    int combo = 0;
    // Who holds it, or held it last.
    Player* holder = nullptr;

    bool inPlay() const { return !removed; }
    bool canBeGrabbed() const;
    bool canBeKicked() const;

    // The player's side of holding it.
    virtual void grab(Player& player);
    // Each frame it's held: where it is, and how far back it's drawn.
    void carry(float toX, float toY, int atDepth);
    // Let go where it is. `fromX`: a spot on the way there known to be clear
    // (inside the holder); it's moved out from there, so it's never left
    // inside a wall or under a slope.
    void release(float fromX);
    void kick(int direction);

    // Flipped over and knocked out of the level; `direction` is -1 or 1.
    void knockOut(int direction);

protected:
    // Each frame, after it has moved or (held) been left where it was put.
    virtual void behave() {}
    // Ran into a wall while kicked or thrown (and has turned around).
    virtual void hitWall() {}
    virtual void touchPlayer(Player& player) {}
    virtual void animate() {}
    void remove();
    // The depth it's drawn at when nobody's carrying it.
    int restingDepth() const { return held ? restDepth : depth; }

    Sprite sprite;
    // Drawn this far to the side of where it is (a shell shaking).
    float drawNudge = 0.0f;
    // Drawn this far below where it is: most things sit a pixel into the ground.
    float drawDrop = 1.0f;
    // Stays exactly where it is while nobody holds it: no gravity, no moving.
    bool fixed = false;

private:
    void physics();
    void leaveSlope(float xBefore, float yBefore);
    void hitEnemies();
    void rewardCombo(const GameObject& victim);

    bool removed = false;
    int restDepth = 0;
    // How steeply it climbed the slope under it over the last two frames:
    // pixels up per pixel across, 0 when it wasn't running up one.
    float rise = 0.0f;
    float riseBefore = 0.0f;
};
