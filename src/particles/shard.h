#pragma once

#include "gameobject.h"
#include "sprite.h"

// One of the four pieces something breaks into (SMWplus's obj_shards): it
// flies up and out, then drops out of the level.
class Shard : public GameObject
{
public:
    Shard(Room* room, float x, float y, float hspd, float vspd);

    void step() override;
    void draw(sf::RenderTarget& target, float interp) override;
    ObjectCategory getCategory() const override { return ObjectCategory::EFFECT; }

    // The four of them, flying apart from around (x, y).
    static void burst(Room* room, float x, float y);

private:
    Sprite sprite;
    float hspd = 0.0f;
    float vspd = 0.0f;
};
