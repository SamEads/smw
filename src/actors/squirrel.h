#pragma once

#include "enemy.h"

// A squirrel: walks along, and a jump on it squashes it. A feral one has red
// eyes and a head of steam, and runs twice as fast.
class Squirrel : public Enemy
{
public:
    Squirrel(Room* room, float x, float y);

    void setFeral(bool value);
    bool isFeral() const { return feral; }

    void draw(sf::RenderTarget& target, float interp) override;

protected:
    void animate() override;

private:
    bool feral = false;
    Sprite smoke;
};
