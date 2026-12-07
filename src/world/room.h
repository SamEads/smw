#pragma once

#include <SFML/Graphics.hpp>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "tilemaplayer.h"
#include "solid.h"
#include "gameobject.h"
#include "game.h"

class Player;

// A place in the level where an object (an enemy) comes into play, like
// SMW's sprite load table. The object only exists while its spawn point is
// in play: it's created when the point scrolls near the screen, and deleted
// again when it wanders far off screen (the point then waits to be scrolled
// out of range and back in). Removed any other way (defeated, fell in a
// pit), the point is dead and never spawns again.
struct SpawnPoint
{
    enum class State
    {
        Waiting,
        InPlay,
        Dead
    };

    float x = 0.0f, y = 0.0f;
    // Builds a fresh object at the spawn point, in its original form.
    std::function<GameObject*(Room&)> create;
    State state = State::Waiting;
    // Whether the point has been out of range since its object left play, so
    // the next one doesn't appear in plain view.
    bool armed = true;
    GameObject* object = nullptr;
};

class Room
{
public:
    explicit Room(Game* game = nullptr);

public:
    std::vector<std::unique_ptr<GameObject>> objects;
    std::vector<SpawnPoint> spawns;

    float camX = 0, camY = 0;
    float prevCamX = 0, prevCamY = 0;
    int width = 0, height = 0;

    Player* player = nullptr;

    bool stepping = false;
    // The level's time limit in seconds (0: none) and what's left of it.
    int timeLimit = 300;
    int levelTime = 300;
    // Song name from project.json; empty for silence.
    std::string music;

    sf::Color bgColor;
    // How dark the view is, 0 to 1 (going through a pipe or door).
    float fade = 0.0f;
    Game* game;
    float qblockAnimationFrame = 0.0f;

public:
    void step();
    // Time is running out: the music switches to its hurry version.
    bool hurried() const { return timeLimit > 0 && levelTime < 100; }
    void draw(sf::RenderTarget& target, float interp);
    sf::Vector2f getRenderCamera(float interp) const;
    sf::View getCameraView(float interp) const;
    // Hot reload: takes over the player's position and motion, the camera and
    // the timer from the room this one replaces, so editing a level doesn't
    // send you back to the start.
    void carryOverFrom(const Room& previous);
    // The player came here from `previous` through a pipe or door: the clock
    // keeps running from where it was, whatever this area's own time says.
    void continueFrom(const Room& previous);
    // Puts the camera where it rests for the player's position, at once (no
    // scrolling there): for arriving somewhere new.
    void snapCamera();
    std::vector<const Solid*> queryCollisions(const sf::FloatRect& area) const;
    std::vector<GameObject*> queryObjects(const sf::FloatRect& area,
        const GameObject* ignore = nullptr) const;
    std::vector<GameObject*> queryObjects(const sf::FloatRect& area,
        ObjectCategory category, const GameObject* ignore = nullptr) const;
    void addObject(std::unique_ptr<GameObject> gameObject);
    // Deletes the object at the end of the step. If it's in play for a spawn
    // point, that point is dead (see despawn() and handOff() for the others).
    void queueFree(GameObject* gameObject);
    // The object left the screen: delete it, and let its spawn point (if it
    // has one) wait to spawn a fresh one later.
    void despawn(GameObject* gameObject);
    // `to` replaces `from` (a stomped koopa becoming a shell): the spawn point
    // follows `to`, so removing `from` no longer kills it.
    void handOff(GameObject* from, GameObject* to);
    // Creates the object for spawn point `index` now, if it's waiting.
    GameObject* spawnNow(size_t index);
    template<typename T, typename... Args>
    T* create(Args&&... args)
    {
        std::unique_ptr<T> obj = std::make_unique<T>(std::forward<Args>(args)...);
        T* ptr = obj.get();
        addObject(std::move(obj));
        return ptr;
    }

private:
    void updateSpawns();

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