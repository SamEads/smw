#include "warp.h"

#include <cmath>

#include "keys.h"
#include "player.h"
#include "room.h"
#include "sound.h"

namespace
{
    constexpr float PIPE_SIZE = 32.0f;
    constexpr float DOOR_WIDTH = 16.0f;
    constexpr float DOOR_HEIGHT = 32.0f;
    // How far the player is carried into a pipe (and back out of one), at
    // TRAVEL_SPEED px a frame: far enough to be out of sight.
    constexpr float PIPE_DEPTH_UPRIGHT = 32.0f;
    constexpr float PIPE_DEPTH_SIDEWAYS = 24.0f;
    constexpr float TRAVEL_SPEED = 1.0f;
    // A door: the player just stands there this long, going in and coming out.
    constexpr int DOOR_FRAMES_IN = 16;
    constexpr int DOOR_FRAMES_OUT = 8;
    // The player's middle has to be this close to the middle of an upright
    // pipe (or of a door) to go in.
    constexpr float PIPE_REACH = 8.0f;
    constexpr float DOOR_REACH = 6.0f;
    // Half the player's width and their height, as far as pipes care.
    constexpr float PLAYER_HALF_WIDTH = 4.0f;
    constexpr float PLAYER_HEIGHT = 14.0f;
    // "Everything on this side of the mouth", as a rectangle.
    constexpr float FAR = 100000.0f;

    sf::Keyboard::Scancode keyFor(Warp::Kind kind)
    {
        switch (kind)
        {
        case Warp::Kind::PipeDown: return sf::Keyboard::Scancode::Down;
        case Warp::Kind::PipeLeft: return sf::Keyboard::Scancode::Left;
        case Warp::Kind::PipeRight: return sf::Keyboard::Scancode::Right;
        default: return sf::Keyboard::Scancode::Up;
        }
    }
}

Warp::Warp(Room* room, float x, float y, Kind kind) : GameObject(room), kind(kind)
{
    this->x = xPrevious = x;
    this->y = yPrevious = y;
}

void Warp::parse(const std::string& to, std::string& area, std::string& entrance)
{
    const size_t colon = to.find(':');
    area = to.substr(0, colon);
    entrance = colon == std::string::npos ? "" : to.substr(colon + 1);
}

sf::FloatRect Warp::zone() const
{
    if (kind == Kind::Door)
        return { { x, y }, { DOOR_WIDTH, DOOR_HEIGHT } };
    return { { x, y }, { PIPE_SIZE, PIPE_SIZE } };
}

bool Warp::inReach(const Player& player) const
{
    const float middle = x + (kind == Kind::Door ? DOOR_WIDTH : PIPE_SIZE) / 2.0f;
    const float bottom = y + (kind == Kind::Door ? DOOR_HEIGHT : PIPE_SIZE);
    switch (kind)
    {
    case Kind::PipeDown:
        // Standing on top of it.
        return player.isOnFloor() && std::fabs(player.y - y) <= 1.0f && std::fabs(player.x - middle) <= PIPE_REACH;
    case Kind::PipeUp:
    {
        // Head at the mouth, from a jump or just by being tall enough.
        const float head = player.y - PLAYER_HEIGHT;
        return head >= bottom - 1.0f && head <= bottom + 3.0f && std::fabs(player.x - middle) <= PIPE_REACH;
    }
    case Kind::PipeRight:
    {
        // On the ground, up against the mouth (the pipe's left end).
        const float front = player.x + PLAYER_HALF_WIDTH;
        return player.isOnFloor() && std::fabs(player.y - bottom) <= 1.0f && front >= x - 2.0f && front <= x + 1.0f;
    }
    case Kind::PipeLeft:
    {
        const float front = player.x - PLAYER_HALF_WIDTH;
        return player.isOnFloor() && std::fabs(player.y - bottom) <= 1.0f && front <= x + PIPE_SIZE + 2.0f && front >= x + PIPE_SIZE - 1.0f;
    }
    case Kind::Door:
        return player.isOnFloor() && std::fabs(player.y - bottom) <= 1.0f && std::fabs(player.x - middle) <= DOOR_REACH;
    }
    return false;
}

void Warp::step()
{
    Player* player = room->player;
    if (!player || player->travelling())
        return;

    // Having just come out of this one, the player isn't taken straight back
    // in for still holding its direction.
    const bool keyHeld = Keys::held(keyFor(kind));
    if (player->arrivedAt == this)
    {
        if (!keyHeld)
            player->arrivedAt = nullptr;
        return;
    }
    // (Whatever the player carries can't come along yet, so neither can they.)
    if (to.empty() || !keyHeld || player->held || !inReach(*player))
        return;

    Player::Travel leg;
    leg.then = to;
    leg.fade = Player::Travel::Fade::Out;
    // (Remembered so they can be brought back out here if the trip falls through.)
    player->arrivedAt = this;
    switch (kind)
    {
    case Kind::PipeDown:
        leg.dy = TRAVEL_SPEED;
        leg.frames = static_cast<int>(PIPE_DEPTH_UPRIGHT / TRAVEL_SPEED);
        // (The player is drawn a pixel into the ground they stand on.)
        leg.visible = { { -FAR, -FAR }, { 2.0f * FAR, FAR + y + 1.0f } };
        break;
    case Kind::PipeUp:
        leg.dy = -TRAVEL_SPEED;
        leg.frames = static_cast<int>(PIPE_DEPTH_UPRIGHT / TRAVEL_SPEED);
        leg.visible = { { -FAR, y + PIPE_SIZE }, { 2.0f * FAR, FAR } };
        break;
    case Kind::PipeRight:
        leg.dx = TRAVEL_SPEED;
        leg.frames = static_cast<int>(PIPE_DEPTH_SIDEWAYS / TRAVEL_SPEED);
        leg.visible = { { -FAR, -FAR }, { FAR + x, 2.0f * FAR } };
        leg.animation = "walk";
        break;
    case Kind::PipeLeft:
        leg.dx = -TRAVEL_SPEED;
        leg.frames = static_cast<int>(PIPE_DEPTH_SIDEWAYS / TRAVEL_SPEED);
        leg.visible = { { x + PIPE_SIZE, -FAR }, { FAR, 2.0f * FAR } };
        leg.animation = "walk";
        break;
    case Kind::Door:
        leg.frames = DOOR_FRAMES_IN;
        leg.animation = "idle_up";
        break;
    }
    Sound::play(kind == Kind::Door ? "sounds/door.wav" : "sounds/pipe-power-down.wav");
    player->travel(leg);
}

void Warp::receive(Player& player)
{
    // The way in, backwards: start out of sight inside the mouth and come out.
    Player::Travel leg;
    leg.fade = Player::Travel::Fade::In;
    float startX = x + PIPE_SIZE / 2.0f;
    float startY = y;
    switch (kind)
    {
    case Kind::PipeDown:
        startY = y + PIPE_DEPTH_UPRIGHT;
        leg.dy = -TRAVEL_SPEED;
        leg.frames = static_cast<int>(PIPE_DEPTH_UPRIGHT / TRAVEL_SPEED);
        leg.visible = { { -FAR, -FAR }, { 2.0f * FAR, FAR + y + 1.0f } };
        break;
    case Kind::PipeUp:
        // (A pixel up, for the pixel the player is drawn into the ground.)
        startY = y + PIPE_SIZE - 1.0f;
        leg.dy = TRAVEL_SPEED;
        leg.frames = static_cast<int>(PIPE_DEPTH_UPRIGHT / TRAVEL_SPEED);
        leg.visible = { { -FAR, y + PIPE_SIZE }, { 2.0f * FAR, FAR } };
        break;
    case Kind::PipeRight:
        // (Out of the left end, walking left.)
        startX = x + PIPE_DEPTH_SIDEWAYS / 2.0f;
        startY = y + PIPE_SIZE;
        leg.dx = -TRAVEL_SPEED;
        leg.frames = static_cast<int>(PIPE_DEPTH_SIDEWAYS / TRAVEL_SPEED);
        leg.visible = { { -FAR, -FAR }, { FAR + x, 2.0f * FAR } };
        leg.animation = "walk";
        leg.facing = -1;
        break;
    case Kind::PipeLeft:
        startX = x + PIPE_SIZE - PIPE_DEPTH_SIDEWAYS / 2.0f;
        startY = y + PIPE_SIZE;
        leg.dx = TRAVEL_SPEED;
        leg.frames = static_cast<int>(PIPE_DEPTH_SIDEWAYS / TRAVEL_SPEED);
        leg.visible = { { x + PIPE_SIZE, -FAR }, { FAR, 2.0f * FAR } };
        leg.animation = "walk";
        leg.facing = 1;
        break;
    case Kind::Door:
        startX = x + DOOR_WIDTH / 2.0f;
        startY = y + DOOR_HEIGHT;
        leg.frames = DOOR_FRAMES_OUT;
        leg.animation = "idle";
        break;
    }
    player.x = player.xPrevious = startX;
    player.y = player.yPrevious = startY;
    player.arrivedAt = this;
    if (kind != Kind::Door)
        Sound::play("sounds/pipe-power-down.wav");
    player.travel(leg);
}
