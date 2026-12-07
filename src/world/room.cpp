#include <algorithm>
#include <cmath>
#include "room.h"
#include "enums.h"
#include "mathhelper.h"
#include "textures.h"
#include "player.h"
#include "font.h"
#include "assets.h"

Room::Room(Game* game) : game(game)
{
    timerDecrementer = 45;
}

std::vector<const Solid*> Room::queryCollisions(const sf::FloatRect& area) const
{
    std::vector<const Solid*> results;
    for (const auto& o : objects)
    {
        const Solid* solid = dynamic_cast<const Solid*>(o.get());
        if (!solid)
            continue;

        sf::FloatRect bounds;
        if (solid->getWorldBounds(bounds) && bounds.findIntersection(area).has_value())
            results.push_back(solid);
    }
    return results;
}

std::vector<GameObject*> Room::queryObjects(const sf::FloatRect& area,
    const GameObject* ignore) const
{
    std::vector<GameObject*> results;
    for (const auto& object : objects)
    {
        if (object.get() == ignore)
            continue;

        sf::FloatRect bounds;
        if (object->getWorldBounds(bounds) && bounds.findIntersection(area).has_value())
            results.push_back(object.get());
    }
    return results;
}

std::vector<GameObject*> Room::queryObjects(const sf::FloatRect& area,
    ObjectCategory category, const GameObject* ignore) const
{
    std::vector<GameObject*> results;
    for (const auto& object : objects)
    {
        if (object.get() == ignore || object->getCategory() != category)
            continue;

        sf::FloatRect bounds;
        if (object->getWorldBounds(bounds) && bounds.findIntersection(area).has_value())
            results.push_back(object.get());
    }
    return results;
}

namespace
{
    // Mario's resting offset from the screen center, on the side away from where he's heading.
    constexpr int CAMERA_FOLLOW_OFFSET = 14;
    // How far past center (the other way) Mario must get before the camera switches sides.
    constexpr int CAMERA_SIDE_SWITCH = 40;
    // How fast the camera swings Mario back to the resting offset, in px/tick.
    constexpr int CAMERA_CATCH_UP = 2;
    // How quickly the swing's on-screen velocity changes, in px/tick per tick.
    constexpr int CAMERA_SWING_EASE = 1;
}

void Room::carryOverFrom(const Room& previous)
{
    // Keep the clock running unless the time limit itself was edited.
    if (previous.timeLimit == timeLimit)
    {
        levelTime = previous.levelTime;
        timerDecrementer = previous.timerDecrementer;
    }
    qblockAnimationFrame = previous.qblockAnimationFrame;

    if (player && previous.player)
        player->carryOverFrom(*previous.player);

    camX = previous.camX;
    camY = previous.camY;
    prevCamX = previous.prevCamX;
    prevCamY = previous.prevCamY;
    internalCamY = previous.internalCamY;
    camSide = previous.camSide;
    camLead = previous.camLead;
    prevCamLead = previous.prevCamLead;
    camSwinging = previous.camSwinging;
    camSwingVelocity = previous.camSwingVelocity;
    destinationY = previous.destinationY;
    followingDown = previous.followingDown;
}

void Room::continueFrom(const Room& previous)
{
    timeLimit = previous.timeLimit;
    levelTime = previous.levelTime;
    timerDecrementer = previous.timerDecrementer;
    qblockAnimationFrame = previous.qblockAnimationFrame;
}

void Room::snapCamera()
{
    if (!player)
        return;
    // Where the camera sits once it has followed the player down to a floor.
    internalCamY = player->y - 32.0f;
    destinationY = internalCamY;
    followingDown = false;
    camSwinging = false;
    prevCamLead = camLead;
    camX = MathHelper::clamp(std::floor(player->x) - camLead - std::floor(GAME_WIDTH / 2.0f), 0, width - GAME_WIDTH);
    camY = std::floor(MathHelper::clamp(internalCamY - std::floor(GAME_HEIGHT / 2.0f), 0, height - GAME_HEIGHT));
    prevCamX = camX;
    prevCamY = camY;
}

void Room::step()
{
    prevCamX = camX;
    prevCamY = camY;
    // While the player is on their way through a pipe or door, everything
    // else waits: the clock, the enemies, the blocks.
    const bool waiting = player && player->travelling();
    if (!waiting)
    {
        qblockAnimationFrame += 0.125f;
        if (qblockAnimationFrame >= 4.0f)
            qblockAnimationFrame -= 4.0f;

        if (timeLimit > 0 && --timerDecrementer == 0)
        {
            timerDecrementer = 45;
            if (levelTime > 0)
                levelTime--;
        }
        updateSpawns();
    }
    for (auto& o : objects)
    {
        o->xPrevious = o->x;
        o->yPrevious = o->y;
    }
    stepping = true;
    if (waiting)
    {
        player->step();
    }
    else
    {
        for (auto& o : objects)
        {
            o->step();
        }
        for (auto& o : objects)
        {
            o->postStep();
        }
    }
    stepping = false;
    for (auto& o : queuedAdd)
    {
        objects.push_back(std::move(o));
    }
    queuedAdd.clear();
    for (auto& o : queuedFree)
    {
        if (o->spawnId >= 0)
        {
            SpawnPoint& spawn = spawns[static_cast<size_t>(o->spawnId)];
            spawn.state = SpawnPoint::State::Dead;
            spawn.object = nullptr;
            o->spawnId = -1;
        }
        auto find = std::find_if(objects.begin(), objects.end(), [&o](const auto& check)
        {
            return check.get() == o; 
        });
        if (find != objects.end())
        {
            objects.erase(find);
        }
    }
    queuedFree.clear();

    // ---- Horizontal camera (SMW style), in whole pixels.
    // Mario keeps CAMERA_FOLLOW_OFFSET px behind center on the side he's heading
    // away from. Moving back the other way, the camera holds still until he's
    // CAMERA_SIDE_SWITCH px past center, then swings him over to the other
    // side at up to CAMERA_CATCH_UP px/tick, easing into the swing from his
    // current on-screen velocity. Standing still while carried (hspd 0), the
    // camera moves with him.
    prevCamLead = camLead;
    int playerPixel = (int)std::floor(player->x);
    int playerPixelMoved = playerPixel - (int)std::floor(player->xPrevious);
    // Mario's offset if the camera didn't move this tick.
    int lead = player->hspd == 0.0f ? camLead : camLead + playerPixelMoved;

    if (lead < -CAMERA_SIDE_SWITCH)
        camSide = -1;
    else if (lead > CAMERA_SIDE_SWITCH)
        camSide = 1;

    // Past the resting offset on the side the camera has to pull him back from.
    int target = -camSide * CAMERA_FOLLOW_OFFSET;
    bool pastTarget = camSide == 1 ? lead > target : lead < target;
    if (pastTarget)
    {
        if (!camSwinging)
        {
            camSwinging = true;
            camSwingVelocity = lead - camLead;
        }
        int towardTarget = -camSide;
        int fullSpeed = towardTarget * CAMERA_CATCH_UP;
        if (camSwingVelocity < fullSpeed)
            camSwingVelocity = std::min(fullSpeed, camSwingVelocity + CAMERA_SWING_EASE);
        else if (camSwingVelocity > fullSpeed)
            camSwingVelocity = std::max(fullSpeed, camSwingVelocity - CAMERA_SWING_EASE);

        camLead += camSwingVelocity;
        camLead = camSide == 1 ? std::max(target, camLead) : std::min(target, camLead);
    }
    else
    {
        camSwinging = false;
        camLead = lead;
    }

    if ((player->isOnFloor() && player->vspd == 0.0f) ||
        (player->jumping && player->isPMeterFull()))
    {
        destinationY = player->y;
    }

    if (destinationY < internalCamY && player->y <= internalCamY)
    {
        if (internalCamY > destinationY + 4.0f)
            internalCamY -= 4.0f;
        else
            internalCamY = destinationY;
    }
    if (player->y > internalCamY + 32.0f && !followingDown)
    {
        if (player->vspd >= 0.0f)
            followingDown = true;
    }

    if (followingDown)
    {
        destinationY = internalCamY;

        if (player->vspd < 0.0f)
        {
            followingDown = false;
        }
        else
        {
            internalCamY = player->y - 32.0f;
        }
    }

    camX = MathHelper::clamp((float)(playerPixel - camLead) - std::floorf(GAME_WIDTH / 2.0f), 0, width - GAME_WIDTH);
    camY = std::floor(MathHelper::clamp(internalCamY - std::floorf(GAME_HEIGHT / 2.0f), 0, height - GAME_HEIGHT));
}

sf::Vector2f Room::getRenderCamera(float interp) const
{
    float x = MathHelper::pixelLerp(prevCamX, camX, interp);
    if (player)
    {
        // Mario's drawn position minus his (interpolated) offset: between ticks
        // his on-screen x moves monotonically from one whole pixel to the next.
        float playerX = MathHelper::pixelLerp(player->xPrevious, player->x, interp);
        float lead = MathHelper::pixelLerp((float)prevCamLead, (float)camLead, interp);
        x = MathHelper::clamp(playerX - lead - std::floorf(GAME_WIDTH / 2.0f), 0, width - GAME_WIDTH);
    }
    return { x, MathHelper::pixelLerp(prevCamY, camY, interp) };
}

sf::View Room::getCameraView(float interp) const
{
    sf::Vector2f cam = getRenderCamera(interp);
    sf::View view(sf::FloatRect{ { 0, 0 }, { (float)GAME_WIDTH, (float)GAME_HEIGHT } });
    view.setCenter({ cam.x + (GAME_WIDTH / 2.0f), cam.y + (GAME_HEIGHT / 2.0f) });
    return view;
}

void Room::draw(sf::RenderTarget &target, float interp)
{
    sf::RectangleShape rs({ GAME_WIDTH, GAME_HEIGHT });
    rs.setFillColor(bgColor);
    target.draw(rs);

    target.setView(getCameraView(interp));

    std::vector<GameObject*> sorted;
    for (auto& o : objects)
    {
        sorted.push_back(o.get());
    }
    // Back to front. At the same depth things draw in the order they were
    // made, except the player, who goes in front of everything else there
    // (enemies, blocks); anything meant to cover the player sits at a lower
    // depth, like a shell swung across the front.
    const GameObject* front = player;
    std::stable_sort(sorted.begin(), sorted.end(), [front](const GameObject* a, const GameObject* b)
    {
        if (a->depth != b->depth)
            return a->depth > b->depth;
        return a != front && b == front;
    });
    for (auto& obj : sorted)
    {
        obj->draw(target, interp);
    }

    /*
    for (const auto& collision : collisions)
    {
        if (collision.shape == CollisionShape::Rectangle || collision.points.size() < 2)
            continue;

        size_t edgeCount = collision.shape == CollisionShape::Polygon ?
            collision.points.size() : collision.points.size() - 1;
        sf::VertexArray lines(sf::PrimitiveType::Lines, edgeCount * 2);
        for (size_t index = 0; index < edgeCount; ++index)
        {
            lines[index * 2].position = collision.points[index];
            lines[index * 2 + 1].position = collision.points[(index + 1) % collision.points.size()];
            lines[index * 2].color = sf::Color::Red;
            lines[index * 2 + 1].color = sf::Color::Red;
        }
        target.draw(lines);
    }
    */

    sf::View hudView(sf::FloatRect{ { 0, 0 }, { (float)GAME_WIDTH, (float)GAME_HEIGHT } });
    target.setView(hudView);

    if (fade > 0.0f)
    {
        sf::RectangleShape dark({ GAME_WIDTH, GAME_HEIGHT });
        dark.setFillColor(sf::Color(0, 0, 0, static_cast<std::uint8_t>(MathHelper::clamp(fade, 0.0f, 1.0f) * 255.0f)));
        target.draw(dark);
    }

    // sf::Sprite hudtemp(Textures::get("sprites/hudtemp.png"));
    // hudtemp.setColor({ 255, 255, 255, 100 });
    // hudtemp.setPosition({ 16, 9 });
    // target.draw(hudtemp);

    sf::Sprite reserveSpr(Textures::get("sprites/hud/reserve.png"));
    const char* characterHud = game && game->playerCharacter == PlayerCharacter::MARIO ?
        "sprites/hud/mario.png" : "sprites/hud/luigi.png";
    sf::Sprite characterSpr(Textures::get(characterHud));
    sf::Sprite timeSpr(Textures::get("sprites/hud/time.png"));
    sf::Sprite coinsSpr(Textures::get("sprites/hud/coins.png"));
    sf::Sprite tapePtsSprite(Textures::get("sprites/hud/tape_points.png"));
    const Game::CharacterData* characterData = game ?
        &game->dataFor(game->playerCharacter) : nullptr;

    float yAnchor = std::floorf(GAME_HEIGHT / 28.0f);
    if (GAME_HEIGHT < 200)
    {
        yAnchor = std::floorf(GAME_HEIGHT / 48.0f);
    }

    reserveSpr.setPosition({ (GAME_WIDTH / 2) - 14, yAnchor });
    target.draw(reserveSpr);

    float leftWeight = std::floorf(GAME_WIDTH / 4.0f) - 48;
    characterSpr.setPosition({ leftWeight, yAnchor + 5 });
    target.draw(characterSpr);
    Font::SMALL.draw("x", target, leftWeight + 8, yAnchor + 14);
    Font::SMALL.draw(std::to_string(characterData ? characterData->lives : 5), target, leftWeight + 32, yAnchor + 14,
        sf::Color::White, Font::Alignment::RIGHT);

    float tapeWeight = std::floorf(GAME_WIDTH / 2.0f) - std::floorf(GAME_WIDTH / 6.0f) + 6;
    if (GAME_WIDTH < 256)
    {
        tapeWeight = std::floorf(GAME_WIDTH / 2.0f) - std::floorf(GAME_WIDTH / 5.7f);
    }
    tapePtsSprite.setPosition({ tapeWeight - 20, yAnchor + 14 });
    Font::SMALL.draw("x", target, tapeWeight + 8 - 20, yAnchor + 14);
    target.draw(tapePtsSprite);
    Font::POINTS.draw(std::to_string(characterData ? characterData->tapeScore : 0), target, tapeWeight + 20, yAnchor + 5,
        sf::Color::White, Font::Alignment::RIGHT);
    
    float timerWeight = std::floorf(GAME_WIDTH / 2.0f) + std::floorf(GAME_WIDTH / 5.0f) - 25;
    if (GAME_WIDTH < 256)
    {
        float timerSpriteSize = timeSpr.getTexture().getSize().x;
        float szHalfTimer = timerSpriteSize / 2.0f;
        timerWeight = std::floorf(GAME_WIDTH / 2.0f) + std::floorf(GAME_WIDTH / 5.7f) - szHalfTimer;
    }
    if (timeLimit > 0)
    {
        timeSpr.setPosition({ timerWeight, yAnchor + 6 });
        target.draw(timeSpr);
        Font::SMALL.draw(std::to_string(levelTime), target, timerWeight + 24, yAnchor + 14, { 252, 220, 114 },
            Font::Alignment::RIGHT);
    }

    float coinsWeight = GAME_WIDTH - (GAME_WIDTH / 4.0f) + 48;
    coinsSpr.setPosition({ coinsWeight - 40, yAnchor + 6 });
    Font::SMALL.draw("x", target, coinsWeight - 32, yAnchor + 6);
    target.draw(coinsSpr);
    Font::SMALL.draw(std::to_string(characterData ? characterData->coins : 0), target, coinsWeight, yAnchor + 6,
        sf::Color::White, Font::Alignment::RIGHT);

    // Score
    Font::SMALL.draw(std::to_string(characterData ? characterData->score : 0), target,
        coinsWeight, yAnchor + 14, sf::Color::White, Font::Alignment::RIGHT);

    // Font::SMALL.draw(std::to_string((int)width) + "," + std::to_string((int)height), target, GAME_WIDTH - 4, 4,  sf::Color::White, Font::Alignment::RIGHT);
    // Font::SMALL.draw(std::to_string((int)player->x) + "," + std::to_string((int)player->y), target, 4, 4);
}

void Room::addObject(std::unique_ptr<GameObject> gameObject)
{
    gameObject->xPrevious = gameObject->x;
    gameObject->yPrevious = gameObject->y;
    if (stepping)
    {
        queuedAdd.push_back(std::move(gameObject));
    }
    else
    {
        objects.push_back(std::move(gameObject));
    }
}

void Room::queueFree(GameObject* gameObject)
{
    if (std::find(queuedFree.begin(), queuedFree.end(), gameObject) == queuedFree.end())
        queuedFree.push_back(gameObject);
}

namespace
{
    // How far past the screen edge a spawn point brings its object into play.
    constexpr float SPAWN_MARGIN = 32.0f;
}

void Room::updateSpawns()
{
    for (size_t i = 0; i < spawns.size(); ++i)
    {
        SpawnPoint& spawn = spawns[i];
        if (spawn.state != SpawnPoint::State::Waiting)
            continue;
        const bool inRange = spawn.x >= camX - SPAWN_MARGIN && spawn.x <= camX + GAME_WIDTH + SPAWN_MARGIN;
        if (!inRange)
            spawn.armed = true;
        else if (spawn.armed)
            spawnNow(i);
    }
}

GameObject* Room::spawnNow(size_t index)
{
    SpawnPoint& spawn = spawns.at(index);
    if (spawn.state != SpawnPoint::State::Waiting)
        return spawn.object;
    GameObject* object = spawn.create(*this);
    if (!object)
        return nullptr;
    object->spawnId = static_cast<int>(index);
    spawn.state = SpawnPoint::State::InPlay;
    spawn.object = object;
    return object;
}

void Room::despawn(GameObject* gameObject)
{
    if (gameObject->spawnId >= 0)
    {
        SpawnPoint& spawn = spawns[static_cast<size_t>(gameObject->spawnId)];
        spawn.state = SpawnPoint::State::Waiting;
        spawn.armed = false;
        spawn.object = nullptr;
        gameObject->spawnId = -1;
    }
    queueFree(gameObject);
}

void Room::handOff(GameObject* from, GameObject* to)
{
    to->spawnId = from->spawnId;
    from->spawnId = -1;
    if (to->spawnId >= 0)
        spawns[static_cast<size_t>(to->spawnId)].object = to;
}
