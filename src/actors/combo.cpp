#include "combo.h"

#include <string>

#include "points.h"
#include "sound.h"

int Combo::pointsFor(int count)
{
    constexpr int POINTS[SCORED] = { 200, 400, 800, 1000, 2000, 4000, 8000 };
    return count >= 1 && count <= SCORED ? POINTS[count - 1] : 0;
}

void Combo::reward(Room* room, const GameObject& victim, int count, Sounds sounds)
{
    if (count > SCORED)
    {
        Points::extraLife(room, victim);
        return;
    }
    if (count < 1)
        return;
    if (sounds != Sounds::None)
        Sound::play("sounds/kick" + std::to_string(count - 1 + static_cast<int>(sounds)) + ".wav");
    Points::award(room, victim, pointsFor(count));
}
