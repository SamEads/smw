#pragma once

#include "qblock.h"

// A QBlock that orbits its spawn point in a circle, purely to exercise
// Solid::resolveMovement()'s carry/push behavior on a moving solid
class SineQBlock : public QBlock
{
public:
    SineQBlock(Room* room, float x, float y);

    void postStep() override;
    // The block where it starts, and the circle it travels.
    void drawInEditor(sf::RenderTarget& target) override;

private:
    float originX, originY;
    float angle = 0.0f;
};
