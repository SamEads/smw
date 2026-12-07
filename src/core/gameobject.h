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
    // How the level editor shows it, where it's placed: the same as the game
    // unless overridden, to add what only an editor needs to see (a path it
    // will travel, an area it covers) or to show something the game doesn't
    // draw at all. Called on an object that has just been made and never
    // stepped, so it has to be drawable straight from its constructor.
    virtual void drawInEditor(sf::RenderTarget& target) { draw(target, 1.0f); }
    virtual bool getWorldBounds(sf::FloatRect& bounds) const { return false; }
    virtual ObjectCategory getCategory() const { return ObjectCategory::WORLD; }
};