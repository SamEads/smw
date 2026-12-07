#pragma once

#include "gameobject.h"

// The number that floats up where something earned points, or the "1UP"
// where it earned a life: SMWplus's obj_score. (x, y) is the middle of its
// top edge.
class Points : public GameObject
{
public:
    // `lives` instead of `value` shows 1UP, 2UP, 3UP or 5UP.
    Points(Room* room, float x, float y, int value, int lives = 0);

    void step() override;
    void draw(sf::RenderTarget& target, float interp) override;
    ObjectCategory getCategory() const override { return ObjectCategory::EFFECT; }

    // Adds `value` to the score and shows it rising from the top of `from`.
    static void award(Room* room, const GameObject& from, int value);
    // An extra life (or 2, 3 or 5): the sound, the life, and the "1UP".
    static void extraLife(Room* room, const GameObject& from, int lives = 1);

    int value = 0;
    int lives = 0;

private:
    float startY = 0.0f;
    float vspd = -1.0f;
    int hangFrames = 0;
};
