#pragma once

#include "gameobject.h"
#include "sprite.h"

// The spark where something gets kicked or knocked out (SMWplus's
// effect_create(spr_impact, ...)). (x, y) is its middle.
class Impact : public GameObject
{
public:
    Impact(Room* room, float x, float y);

    void step() override;
    void draw(sf::RenderTarget& target, float interp) override;
    ObjectCategory getCategory() const override { return ObjectCategory::EFFECT; }

    // One on the middle of `object`.
    static void on(Room* room, const GameObject& object);
    // One where `stomper` (whose y is its feet) came down on something.
    static void underfoot(Room* room, const GameObject& stomper);

private:
    Sprite sprite;
    int timer = 0;
};
