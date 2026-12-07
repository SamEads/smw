#pragma once

#include "enemy.h"

// A Koopa (SMWplus's obj_koopa), green unless its "color" field says
// otherwise: walks along and off ledges. A jump
// knocks it out of its shell: the shell stays where it was and the koopa
// slides off as a dazed BeachKoopa, to come back for it later.
class Koopa : public Enemy
{
public:
    Koopa(Room* room, float x, float y);

    // Knocked out, it's the shell that goes flying.
    void knockOut(int knockDirection) override;

protected:
    void onStomped() override;
    void animate() override;

private:
    // Frames left of showing the turn-around frame, and the way it faced
    // last frame (0 before its first).
    int turnFrames = 0;
    int facedBefore = 0;
};
