#pragma once

#include "holdable.h"

// A koopa shell (SMWplus's obj_shell): walking into it kicks it, the run
// button picks it up, and once it's sliding it knocks out enemies, bounces
// off walls and hurts the player from the side. A jump on a sliding shell
// stops it; a spin jump destroys it.
//
// A beach koopa that finds one empty hops in (see BeachKoopa), and after a
// moment's shaking walks off as a Koopa. Kicked away before that, it stays
// in there, eyes poking out, until the shell has been at rest for a while.
class Shell : public Holdable
{
public:
    Shell(Room* room, float x, float y);

    bool occupied() const { return occupant != Occupant::None; }
    // A beach koopa got in.
    void takeIn();

protected:
    void behave() override;
    void touchPlayer(Player& player) override;
    void animate() override;

private:
    enum class Occupant
    {
        None,
        Settling, // just in: out again as a Koopa in a moment
        Inside,   // carried off in it: waits for the shell to lie still a while
        Waking    // about to come out
    };

    void tendOccupant();
    void becomeKoopa();

    Occupant occupant = Occupant::None;
    // Frames left of the occupant's current state.
    int occupantFrames = 0;
    // Frames an occupant has been showing its eyes, for the blink.
    int eyeFrames = 0;
};
