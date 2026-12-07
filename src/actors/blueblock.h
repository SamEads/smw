#pragma once

#include "holdable.h"

class Solid;

// The blue block you pick up (SMWplus's obj_bluebrick, SMW's grab block).
// It sits in the level as a solid block until someone standing by it or on
// it presses the run button. From then on it's just something to carry:
// it flashes, breaks against the first wall it's thrown or kicked into,
// knocks out the enemies in its way, and after a while goes up in smoke.
class BlueBlock : public Holdable
{
public:
    // (x, y): the middle of its bottom edge.
    BlueBlock(Room* room, float x, float y);

    void grab(Player& player) override;
    // Still the solid block it starts as.
    bool solid() const { return block != nullptr; }

protected:
    void behave() override;
    void animate() override;
    void hitWall() override;

private:
    // What makes it solid until it's first picked up.
    Solid* block = nullptr;
    // Frames it has left once it's been picked up.
    int framesLeft = 0;
};
