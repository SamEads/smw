#pragma once

#include "gameobject.h"
#include "sprite.h"

// Four little stars flying apart from (x, y), one to each corner
// (SMWplus's obj_smallstars).
class SmallStars : public GameObject
{
public:
    SmallStars(Room* room, float x, float y);

    void step() override;
    void draw(sf::RenderTarget& target, float interp) override;
    ObjectCategory getCategory() const override { return ObjectCategory::EFFECT; }

private:
    Sprite sprite;
    // How far out they are, and how long they've hung at full reach.
    int distance = 0;
    int lingered = 0;
};
