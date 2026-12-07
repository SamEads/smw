#pragma once

#include "enemy.h"

class Shell;

// A koopa without its shell (SMWplus's obj_beachkoopa, the green one). It
// walks like any enemy and a jump squashes it, but an empty shell lying in
// its way is an invitation: it hops in, and comes out a Koopa (see Shell).
//
// Stomped out of its shell (see Koopa) it slides off on its back and lies
// there dazed for a while. Until it's back on its feet, touching it kicks it
// away for good.
class BeachKoopa : public Enemy
{
public:
    BeachKoopa(Room* room, float x, float y);

    // Out of its shell on its back, sliding at `speed` px/frame (signed).
    void knockLoose(float speed);
    bool dazed() const { return state == State::Dazed; }

protected:
    void walk() override;
    void touchPlayer(Player& player) override;
    void animate() override;

private:
    enum class State { Walking, Dazed };

    void slide();
    void seekShell();
    void hopIn();
    // An empty shell at rest that reaches into the strip from `near` to `far`
    // px ahead of its middle, at body height.
    Shell* emptyShellAhead(float near, float far) const;

    State state = State::Walking;
    // In the air on its way into a shell, at this many px/frame sideways.
    bool hopping = false;
    float hopSpeed = 0.0f;
    // Frames left lying still before it gets up; counts once it has stopped.
    int dazedFrames = 0;
    int smokeTimer = 0;
};
