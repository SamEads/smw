#pragma once

#include <SFML/Graphics.hpp>
#include <memory>
#include <vector>

#include "tilemaplayer.h"
#include "solid.h"
#include "gameobject.h"
#include "game.h"

class Player;

class Room
{
public:
    explicit Room(Game* game = nullptr);

public:
    std::vector<std::unique_ptr<GameObject>> objects;

    float camX = 0, camY = 0;
    float prevCamX = 0, prevCamY = 0;
    int width = 0, height = 0;

    Player* player = nullptr;

    bool stepping = false;
    int levelTime = 0;

    sf::Color bgColor;
    Game* game;
    float qblockAnimationFrame = 0.0f;

public:
    void step();
    void draw(sf::RenderTarget& target, float interp);
    sf::Vector2f getRenderCamera(float interp) const;
    sf::View getCameraView(float interp) const;
    std::vector<const Solid*> queryCollisions(const sf::FloatRect& area) const;
    std::vector<GameObject*> queryObjects(const sf::FloatRect& area,
        const GameObject* ignore = nullptr) const;
    std::vector<GameObject*> queryObjects(const sf::FloatRect& area,
        ObjectCategory category, const GameObject* ignore = nullptr) const;
    void addObject(std::unique_ptr<GameObject> gameObject);
    void queueFree(GameObject* gameObject);
    template<typename T, typename... Args>
    T* create(Args&&... args)
    {
        std::unique_ptr<T> obj = std::make_unique<T>(std::forward<Args>(args)...);
        T* ptr = obj.get();
        addObject(std::move(obj));
        return ptr;
    }

private:
    int timerDecrementer = 0;
    float internalCamY = 0;

    // SMW-style horizontal camera, kept as Mario's whole-pixel offset from the
    // screen center (negative = left of center) instead of a float position.
    // Mario's drawn position minus this offset gives the camera, so his
    // on-screen x only ever moves in whole pixels and never jitters.
    int camSide = 1;       // 1: facing right, Mario sits left of center; -1: mirrored
    int camLead = -14;
    int prevCamLead = -14;
    // While swinging Mario toward the resting offset: his on-screen velocity
    // from the swing, eased 1px/tick toward the catch-up speed so the turn
    // never snaps his on-screen motion from one direction to the other.
    bool camSwinging = false;
    int camSwingVelocity = 0;

    // Vertical camera follow state.
    float destinationY = 0;
    bool followingDown = false;
    std::vector<GameObject*> queuedFree;
    std::vector<std::unique_ptr<GameObject>> queuedAdd;
};