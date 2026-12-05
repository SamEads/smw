#pragma once

// A small synthetic room for physics/camera tests: flat ground, optional
// shapes, the real Player, and per-room simulated keyboard input.

#include <SFML/Window/Keyboard.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

#include "game.h"
#include "keys.h"
#include "player.h"
#include "room.h"
#include "solid.h"

namespace test
{
    using Key = sf::Keyboard::Scancode;

    constexpr float GROUND = 400.0f;
    constexpr float TOLERANCE = 0.01f;

    // Topmost height of a polyline chain at x, if x is within it.
    inline float heightOn(const std::vector<sf::Vector2f>& chain, float x, bool& found)
    {
        found = false;
        float best = 0.0f;
        for (size_t i = 0; i + 1 < chain.size(); ++i)
        {
            const auto& a = chain[i];
            const auto& b = chain[i + 1];
            if (std::abs(b.x - a.x) < TOLERANCE || x < std::min(a.x, b.x) || x > std::max(a.x, b.x))
                continue;
            float y = a.y + (b.y - a.y) * ((x - a.x) / (b.x - a.x));
            if (!found || y < best)
                best = y;
            found = true;
        }
        return best;
    }

    // A synthetic room: flat ground at GROUND plus whatever shapes a test adds, and the player.
    struct TestRoom
    {
        Game game;
        Room room;
        Player* player = nullptr;
        std::vector<std::vector<sf::Vector2f>> walkable; // top surfaces, for measuring

        // This room's own input state. Keys is global, so two rooms stepped in
        // lockstep (a test and its control) would otherwise eat each other's
        // key presses.
        decltype(Keys::keys) keysNow{};

        TestRoom() : room(&game)
        {
            room.width = 6000;
            room.height = 1000;
            addRect(0, GROUND, 6000, 32);
            player = room.create<Player>(&room, game);
            room.player = player;
        }

        ~TestRoom()
        {
            Keys::keys.fill(false);
            Keys::keysLast.fill(false);
        }

        void addRect(float x, float y, float width, float height)
        {
            Solid* solid = room.create<Solid>(&room);
            solid->x = x;
            solid->y = y;
            solid->width = width;
            solid->height = height;
        }

        // `points` is the chain as drawn; a polygon closes it implicitly.
        void addShape(CollisionShape shape, std::vector<sf::Vector2f> points, bool measured = true)
        {
            Solid* solid = room.create<Solid>(&room);
            solid->shape = shape;
            solid->points = points;
            solid->x = points.front().x;
            solid->y = points.front().y;
            if (measured)
                walkable.push_back(points);
        }

        // The highest walkable surface at x: the ground, or a measured shape above it.
        float surfaceAt(float x) const
        {
            float surface = GROUND;
            for (const auto& chain : walkable)
            {
                bool found = false;
                float y = heightOn(chain, x, found);
                if (found)
                    surface = std::min(surface, y);
            }
            return surface;
        }

        float feet() const { return player->y + player->collider.position.y + player->collider.size.y; }
        float top() const { return player->y + player->collider.position.y; }
        float centerX() const { return player->x + player->collider.position.x + player->collider.size.x / 2.0f; }

        void place(float x, float feetY)
        {
            player->x = player->xPrevious = x;
            player->y = player->yPrevious = feetY - (player->collider.position.y + player->collider.size.y);
            player->hspd = player->vspd = 0.0f;
        }

        // One game tick with exactly these keys held (edges computed like Keys::update).
        void step(const std::vector<Key>& held)
        {
            Keys::keysLast = keysNow;
            keysNow.fill(false);
            for (Key key : held)
                keysNow[static_cast<size_t>(key)] = true;
            Keys::keys = keysNow;
            room.step();
        }
    };

}
