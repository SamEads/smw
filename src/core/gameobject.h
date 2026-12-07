#pragma once

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/RenderTarget.hpp>

#include "collisioncomponent.h"
#include "enums.h"

class Room;

class GameObject
{
public:
    GameObject() = default;
    GameObject(Room* room);
    // Objects are owned and deleted as GameObjects.
    virtual ~GameObject() = default;

public:
    Room* room;
    float x, y;
    float xPrevious, yPrevious;
    int depth = 0;
    // Index into room->spawns of the level spawn point this object is in play
    // for, or -1 for objects that aren't (made during play, or not managed).
    int spawnId = -1;

public:
    virtual void step() {}
    virtual void postStep() {}
    virtual void draw(sf::RenderTarget& target, float interp) {}
    virtual bool getWorldBounds(sf::FloatRect& bounds) const { return false; }
    virtual ObjectCategory getCategory() const { return ObjectCategory::WORLD; }
};