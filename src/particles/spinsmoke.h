#pragma once

#include "gameobject.h"
#include "sprite.h"

// The puff left where a spin jump destroys something (SMWplus's obj_smoke).
// (x, y) is its middle.
class SpinSmoke : public GameObject
{
public:
    SpinSmoke(Room* room, float x, float y);

    void step() override;
    void draw(sf::RenderTarget& target, float interp) override;
    ObjectCategory getCategory() const override { return ObjectCategory::EFFECT; }

    // The whole effect of a spin jump destroying something around (x, y):
    // the puff and the stars flying out of it.
    static void burst(Room* room, float x, float y);

private:
    Sprite sprite;
};
