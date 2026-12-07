// Pixel-level render tests, plus physics checks against the same level.
//
// These load the real test level, step it one tick at a time exactly like the
// game loop does (no input), render into an offscreen GAME_WIDTH x GAME_HEIGHT
// target with the same camera view Room::draw uses, and then read the pixels
// back to check where things actually landed on screen.
//
// "Interpolation off" means drawing with interp = 1 (the state as of the tick
// that just ran); the interpolation tests additionally draw in-between frames.
//
// Usage and environment options: see main.cpp.

#include <SFML/Graphics.hpp>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include "assets.h"
#include "enums.h"
#include "game.h"
#include "level.h"
#include "mathhelper.h"
#include "palette.h"
#include "player.h"
#include "qblock.h"
#include "sineqblock.h"

#include "harness.h"

using namespace test;

namespace
{
    // ------------------------------------------------------------ pixel reads

    // Inclusive pixel bounds of everything with nonzero alpha.
    struct PixelBox
    {
        int left = 0, top = 0, right = -1, bottom = -1;

        bool empty() const { return right < left || bottom < top; }
        int width() const { return empty() ? 0 : right - left + 1; }
        int height() const { return empty() ? 0 : bottom - top + 1; }
    };

    PixelBox opaqueBounds(const sf::Image& image)
    {
        PixelBox box;
        box.left = static_cast<int>(image.getSize().x);
        box.top = static_cast<int>(image.getSize().y);
        for (unsigned y = 0; y < image.getSize().y; ++y)
        {
            for (unsigned x = 0; x < image.getSize().x; ++x)
            {
                if (image.getPixel({ x, y }).a == 0)
                    continue;
                box.left = std::min(box.left, static_cast<int>(x));
                box.top = std::min(box.top, static_cast<int>(y));
                box.right = std::max(box.right, static_cast<int>(x));
                box.bottom = std::max(box.bottom, static_cast<int>(y));
            }
        }
        return box;
    }

    std::string describe(const PixelBox& box)
    {
        if (box.empty())
            return "(empty)";
        char text[64];
        std::snprintf(text, sizeof(text), "[%d,%d %dx%d]", box.left, box.top, box.width(), box.height());
        return text;
    }

    // ------------------------------------------------------------------ world

    // The real test level, a render target, and handles to the objects the
    // tests care about.
    struct World
    {
        Game game;
        Level level;
        sf::RenderTexture target;
        Player* player = nullptr;
        SineQBlock* sine = nullptr;
        std::vector<QBlock*> staticBlocks;
        int tick = 0;

        World() :
            level(GetAssetDirectory("levels/test.json"), &game),
            target({ GAME_WIDTH, GAME_HEIGHT })
        {
            player = level.player;
            for (auto& object : level.objects)
            {
                if (auto* moving = dynamic_cast<SineQBlock*>(object.get()))
                    sine = moving;
                else if (auto* block = dynamic_cast<QBlock*>(object.get()))
                    staticBlocks.push_back(block);
            }
        }

        void step()
        {
            level.step();
            ++tick;
        }

        // Puts the player standing on the moving block, `subpixel` past the
        // block's center. In real play the player arrives at an arbitrary
        // subpixel x; that's what exposes floor() disagreeing between the
        // rider and the block. Positions are set before a tick runs, so
        // xPrevious/yPrevious get refreshed by Room::step.
        void placePlayerOnSineBlock(float subpixel = 0.0f)
        {
            player->x = sine->x + sine->width / 2.0f + subpixel;
            player->y = sine->y;
            player->xPrevious = player->x;
            player->yPrevious = player->y;
            player->hspd = 0.0f;
            player->vspd = 0.0f;
        }

        // Draws just the given objects, with the game's camera view, onto a
        // transparent target, and reads the result back.
        sf::Image renderOnly(std::initializer_list<GameObject*> objects, float interp)
        {
            target.clear(sf::Color::Transparent);
            target.setView(level.getCameraView(interp));
            for (GameObject* object : objects)
                object->draw(target, interp);
            target.display();
            return target.getTexture().copyToImage();
        }

        // Draws the full frame exactly as the game does.
        sf::Image renderFrame(float interp)
        {
            target.clear();
            level.draw(target, interp);
            target.display();
            return target.getTexture().copyToImage();
        }

        bool playerRestsOnSine() const
        {
            float feet = player->y + player->collider.position.y + player->collider.size.y;
            return feet == sine->y;
        }
    };

    bool isWholePixel(float value) { return value == std::floor(value); }

    // ------------------------------------------------------------------ tests

    constexpr int RIDE_TICKS = 420; // > one full orbit (2*pi / 0.02 ~= 314 ticks)
    constexpr int SETTLE_TICKS = 4;
    const float INTERP_SAMPLES[] = { 0.25f, 0.5f, 0.75f };

    void testPixelLerp()
    {
        check(MathHelper::lerp(2.0f, 10.0f, 0.0f) == 2.0f, "lerp(2,10,0) should be the first value");
        check(MathHelper::lerp(2.0f, 10.0f, 1.0f) == 10.0f, "lerp(2,10,1) should be the second value");
        check(MathHelper::lerp(2.0f, 10.0f, 0.5f) == 6.0f, "lerp(2,10,0.5) should be 6");

        check(MathHelper::pixelLerp(3.7f, 9.2f, 0.0f) == 3.0f, "pixelLerp alpha 0 -> floor(previous)");
        check(MathHelper::pixelLerp(3.7f, 9.2f, 1.0f) == 9.0f, "pixelLerp alpha 1 -> floor(current)");
        for (float alpha = 0.0f; alpha <= 1.0f; alpha += 0.05f)
        {
            float a = MathHelper::pixelLerp(10.2f, 13.9f, alpha);
            float b = MathHelper::pixelLerp(110.0f, 113.0f, alpha);
            check(isWholePixel(a), "pixelLerp must return whole pixels (got %f)", a);
            check(b - a == 100.0f,
                "same pixel delta must give the same offset at alpha %.2f (got %f vs %f)", alpha, a, b);
        }
    }

    void testCameraIsWholePixels()
    {
        World world;
        world.placePlayerOnSineBlock();
        for (int i = 0; i < RIDE_TICKS; ++i)
        {
            world.step();
            check(isWholePixel(world.level.camX) && isWholePixel(world.level.camY),
                "tick %d: camera state is subpixel (%f, %f)", world.tick, world.level.camX, world.level.camY);

            for (float interp : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
            {
                sf::View view = world.level.getCameraView(interp);
                sf::Vector2f topLeft = view.getCenter() - view.getSize() / 2.0f;
                check(isWholePixel(topLeft.x) && isWholePixel(topLeft.y),
                    "tick %d interp %.2f: view top-left is subpixel (%f, %f)",
                    world.tick, interp, topLeft.x, topLeft.y);
            }
        }
    }

    // Core sync check, shared by the interpolation-off and -on variants:
    // every sampled frame, the player sprite must sit at the same pixel offset
    // from the moving block, and the block must be exactly where its world
    // position minus the camera says it should be.
    void runRiderSync(const std::vector<float>& interps, float subpixel, bool dumpFrames)
    {
        World world;
        if (!check(world.sine != nullptr, "test level has no sineqblock"))
            return;

        const char* dumpDir = dumpFrames ? std::getenv("SMW_TEST_DUMP_DIR") : nullptr;
        if (dumpDir && *dumpDir)
            std::filesystem::create_directories(dumpDir);

        world.placePlayerOnSineBlock(subpixel);
        for (int i = 0; i < SETTLE_TICKS; ++i)
            world.step();
        check(world.playerRestsOnSine(), "player didn't settle onto the moving block");
        if (traceEnabled())
            std::printf("    -- player subpixel offset %.2f\n", subpixel);

        bool haveReference = false;
        int refDx = 0, refDy = 0;
        int ridingTicks = 0;

        for (int i = 0; i < RIDE_TICKS; ++i)
        {
            float previousBlockX = world.sine->x, previousBlockY = world.sine->y;
            world.step();

            bool riding = world.playerRestsOnSine();
            check(riding, "tick %d: player fell off / drifted from the moving block (feet %f, block top %f)",
                world.tick, world.player->y, world.sine->y);
            check(isWholePixel(world.sine->x) && isWholePixel(world.sine->y),
                "tick %d: moving block is at a subpixel position (%f, %f)", world.tick, world.sine->x, world.sine->y);
            check(std::abs(world.sine->x - previousBlockX) <= 1.0f && std::abs(world.sine->y - previousBlockY) <= 1.0f,
                "tick %d: moving block jumped more than 1px in one tick", world.tick);
            if (!riding)
                continue;
            ++ridingTicks;

            for (float interp : interps)
            {
                PixelBox block = opaqueBounds(world.renderOnly({ world.sine }, interp));
                PixelBox player = opaqueBounds(world.renderOnly({ world.player }, interp));

                sf::Vector2f cam = world.level.getRenderCamera(interp);
                int expectedX = static_cast<int>(MathHelper::pixelLerp(world.sine->xPrevious, world.sine->x, interp) - cam.x);
                int expectedY = static_cast<int>(MathHelper::pixelLerp(world.sine->yPrevious, world.sine->y, interp) - cam.y);

                if (traceEnabled())
                {
                    std::printf("    tick %3d interp %.2f  block (%6.1f,%6.1f) player (%6.2f,%6.2f) cam (%4.0f,%4.0f)"
                        "  blockPx %s playerPx %s\n",
                        world.tick, interp, world.sine->x, world.sine->y, world.player->x, world.player->y,
                        cam.x, cam.y, describe(block).c_str(), describe(player).c_str());
                }

                if (!check(!block.empty() && !player.empty(),
                        "tick %d interp %.2f: block or player not on screen (block %s, player %s)",
                        world.tick, interp, describe(block).c_str(), describe(player).c_str()))
                    continue;

                // A block clipped by the screen edge has a smaller box; only
                // compare positions when it's fully visible.
                bool blockFullyVisible = block.width() == 16 && block.height() == 16;
                if (blockFullyVisible)
                {
                    check(block.left == expectedX && block.top == expectedY,
                        "tick %d interp %.2f: block drawn at (%d,%d), world-minus-camera says (%d,%d)",
                        world.tick, interp, block.left, block.top, expectedX, expectedY);
                }

                int dx = player.left - block.left;
                int dy = player.bottom - block.top;
                if (!haveReference && blockFullyVisible)
                {
                    haveReference = true;
                    refDx = dx;
                    refDy = dy;
                }
                else if (haveReference && blockFullyVisible)
                {
                    check(dx == refDx && dy == refDy,
                        "tick %d interp %.2f subpixel %.2f: player/block pixel offset is (%d,%d), expected (%d,%d) -> stutter",
                        world.tick, interp, subpixel, dx, dy, refDx, refDy);
                }
            }

            if (dumpDir && *dumpDir)
            {
                char name[64];
                std::snprintf(name, sizeof(name), "tick_%04d.png", world.tick);
                (void)world.renderFrame(1.0f).saveToFile(std::filesystem::path(dumpDir) / name);
            }
        }

        check(ridingTicks == RIDE_TICKS, "player only rode %d of %d ticks", ridingTicks, RIDE_TICKS);
        check(haveReference, "never saw the block fully on screen");
    }

    const float RIDER_SUBPIXELS[] = { 0.0f, 0.25f, 0.5f, 0.75f };

    void testRiderSyncInterpolationOff()
    {
        for (float subpixel : RIDER_SUBPIXELS)
            runRiderSync({ 1.0f }, subpixel, subpixel == 0.5f);
    }

    void testRiderSyncInterpolationOn()
    {
        for (float subpixel : RIDER_SUBPIXELS)
            runRiderSync(std::vector<float>(std::begin(INTERP_SAMPLES), std::end(INTERP_SAMPLES)), subpixel, false);
    }

    // Static blocks must track the camera exactly while the camera moves
    // (here: following the player riding the moving block).
    void testStaticBlocksTrackCamera()
    {
        World world;
        world.placePlayerOnSineBlock();
        int compared = 0;
        for (int i = 0; i < RIDE_TICKS; ++i)
        {
            world.step();
            sf::Vector2f cam = world.level.getRenderCamera(1.0f);
            for (QBlock* block : world.staticBlocks)
            {
                PixelBox box = opaqueBounds(world.renderOnly({ block }, 1.0f));
                if (box.width() != 16 || box.height() != 16)
                    continue; // off screen or clipped
                ++compared;
                int expectedX = static_cast<int>(block->x - cam.x);
                int expectedY = static_cast<int>(block->y - cam.y);
                check(box.left == expectedX && box.top == expectedY,
                    "tick %d: static block at world (%.0f,%.0f) drawn at (%d,%d), expected (%d,%d)",
                    world.tick, block->x, block->y, box.left, box.top, expectedX, expectedY);
            }
        }
        check(compared > 0, "no static block was ever fully on screen");
    }

    // The full composited frame (background, tiles, HUD...) must show the
    // moving block's pixels exactly where the isolated render put them, i.e.
    // nothing in the real frame shifts it.
    void testCompositeFrameMatchesLayers()
    {
        World world;
        world.placePlayerOnSineBlock();
        for (int i = 0; i < SETTLE_TICKS; ++i)
            world.step();

        for (int i = 0; i < RIDE_TICKS; i += 1)
        {
            world.step();
            sf::Image blockOnly = world.renderOnly({ world.sine }, 1.0f);
            sf::Image playerOnly = world.renderOnly({ world.player }, 1.0f);
            sf::Image frame = world.renderFrame(1.0f);

            int mismatches = 0, compared = 0;
            for (unsigned y = 0; y < frame.getSize().y; ++y)
            {
                for (unsigned x = 0; x < frame.getSize().x; ++x)
                {
                    sf::Color blockPixel = blockOnly.getPixel({ x, y });
                    if (blockPixel.a != 255 || playerOnly.getPixel({ x, y }).a != 0)
                        continue;
                    ++compared;
                    sf::Color framePixel = frame.getPixel({ x, y });
                    if (framePixel.r != blockPixel.r || framePixel.g != blockPixel.g || framePixel.b != blockPixel.b)
                        ++mismatches;
                }
            }
            if (compared > 0)
            {
                check(mismatches == 0, "tick %d: %d of %d block pixels differ in the composited frame",
                    world.tick, mismatches, compared);
            }
        }
    }

    // ---------------------------------------------------------- physics

    // The test level has two ? blocks side by side at (256,320) and (272,320).
    // Puts the player in mid-air with the given state, refreshing the
    // previous-position fields the way a spawn would.
    void launchPlayer(World& world, float x, float y, float hspd, float vspd)
    {
        world.player->x = world.player->xPrevious = x;
        world.player->y = world.player->yPrevious = y;
        world.player->hspd = hspd;
        world.player->vspd = vspd;
    }

    // Jumping into the underside of a row of blocks while moving must bonk the
    // head and keep horizontal speed, even when the player passes under the
    // seam between two blocks. The seam is an internal face, not a wall.
    void testBlockSeamKeepsMomentum()
    {
        constexpr float SEAM = 272.0f, ROW_BOTTOM = 336.0f;
        int scenarios = 0;
        for (int direction : { 1, -1 })
        {
            for (float speed : { 1.25f, 2.25f, 3.0f })
            {
                for (float rise : { -5.0f, -4.0f, -3.0f })
                {
                    for (float headGap : { 0.25f, 1.0f, 2.5f })
                    {
                        for (float seamGap : { 0.1f, 0.5f, 1.0f, 2.0f })
                        {
                            World world;
                            // Leading edge seamGap px short of the seam, head under the row.
                            float halfWidth = world.player->collider.size.x / 2.0f;
                            float x = direction > 0 ? SEAM - halfWidth - seamGap : SEAM + halfWidth + seamGap;
                            float y = ROW_BOTTOM - world.player->collider.position.y + headGap;
                            launchPlayer(world, x, y, speed * direction, rise);
                            ++scenarios;

                            bool bonked = false;
                            for (int tick = 0; tick < 4 && !bonked; ++tick)
                            {
                                world.step();
                                float top = world.player->y + world.player->collider.position.y;
                                bonked = top == ROW_BOTTOM;
                            }
                            check(bonked,
                                "dir %d speed %.2f rise %.1f headGap %.2f seamGap %.1f: never bonked the block row",
                                direction, speed, rise, headGap, seamGap);
                            check(world.player->hspd == speed * direction,
                                "dir %d speed %.2f rise %.1f headGap %.2f seamGap %.1f: hspd %.3f after bonking "
                                "under the seam (x %.2f) -> lost momentum",
                                direction, speed, rise, headGap, seamGap, world.player->hspd, world.player->x);
                        }
                    }
                }
            }
        }
        check(scenarios > 0, "no scenarios ran");
    }

    // The row's outer faces are still walls: moving into the left side of the
    // row with the body level with the blocks must stop horizontal movement.
    void testBlockOuterFaceIsWall()
    {
        World world;
        // The left end of the level's block row, wherever it is now.
        const QBlock* first = nullptr;
        for (const QBlock* block : world.staticBlocks)
            if (!first || block->x < first->x)
                first = block;
        check(first != nullptr, "the level has no block row");
        if (!first)
            return;
        const float ROW_LEFT = first->x, ROW_TOP = first->y;
        float halfWidth = world.player->collider.size.x / 2.0f;
        // Body spans y 321..335, entirely beside the blocks; right edge 1px from the row.
        launchPlayer(world, ROW_LEFT - halfWidth - 1.0f, ROW_TOP + 15.0f, 2.0f, -0.375f);
        world.step();
        check(world.player->hspd == 0.0f, "hspd %.3f after walking into the row's outer face", world.player->hspd);
        float right = world.player->x + world.player->collider.position.x + world.player->collider.size.x;
        check(right <= ROW_LEFT, "player overlaps the row's outer face (right edge %.2f)", right);
    }

    // ---------------------------------------------------------------- palettes

    bool sameColour(sf::Color a, sf::Color b)
    {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    }

    // Draws Mario's idle frame on its own, optionally with a palette row.
    sf::Image renderMario(const Palette* palette, int row, bool flip = false)
    {
        Sprite sprite;
        sprite.load("sprites/mario_small");
        sprite.play("idle");
        sprite.setOrigin(16.0f, 32.0f);
        sprite.flipX = flip;
        sprite.palette = palette;
        sprite.paletteRow = row;

        sf::RenderTexture target({ 48, 48 });
        target.clear(sf::Color::Transparent);
        sprite.draw(target, 24.0f, 40.0f);
        target.display();
        return target.getTexture().copyToImage();
    }

    // Every colour in Mario's strips is in row 0 of his palette, so every
    // pixel can be swapped.
    void testPaletteCoversSprite()
    {
        const sf::Image palette(GetAssetDirectory("sprites/palettes/mario_small.png"));
        check(palette.getSize().x <= Palette::MAX_COLOURS, "palette is %u colours wide (max %d)",
              palette.getSize().x, Palette::MAX_COLOURS);

        int strips = 0;
        for (const auto& entry : std::filesystem::directory_iterator(GetAssetDirectory("sprites/mario_small")))
        {
            if (entry.path().extension() != ".png")
                continue;
            ++strips;
            const sf::Image strip(entry.path());
            for (unsigned y = 0; y < strip.getSize().y; ++y)
            {
                for (unsigned x = 0; x < strip.getSize().x; ++x)
                {
                    sf::Color pixel = strip.getPixel({ x, y });
                    if (pixel.a == 0)
                        continue;
                    bool found = false;
                    for (unsigned column = 0; column < palette.getSize().x && !found; ++column)
                    {
                        sf::Color entryColour = palette.getPixel({ column, 0 });
                        found = entryColour.a > 0 && entryColour.r == pixel.r && entryColour.g == pixel.g &&
                                entryColour.b == pixel.b;
                    }
                    if (!check(found, "%s: colour #%02x%02x%02x at (%u, %u) isn't in the palette's row 0",
                               entry.path().filename().string().c_str(), pixel.r, pixel.g, pixel.b, x, y))
                        return;
                }
            }
        }
        check(strips > 0, "no strips found for mario_small");
    }

    // Row N swaps exactly the colours row 0 lists, leaves empty cells alone,
    // and row 0 (or a row the palette doesn't have) draws the sprite as painted.
    void testPaletteSwapsColours()
    {
        if (!sf::Shader::isAvailable())
        {
            std::printf("    (shaders unavailable, skipped)\n");
            return;
        }

        const sf::Color CAP(0xff, 0x40, 0x70), OVERALLS(0x20, 0x30, 0x88), BLACK(0, 0, 0);
        const sf::Color GREEN(0, 255, 0), MAGENTA(255, 0, 255);

        // Row 0: Mario's real colours. Row 1: cap -> green. Row 2: overalls ->
        // magenta, and the black column left empty, so black stays black.
        const sf::Image real(GetAssetDirectory("sprites/palettes/mario_small.png"));
        sf::Image image({ real.getSize().x, 3 });
        int capColumn = -1, overallsColumn = -1, blackColumn = -1;
        for (unsigned x = 0; x < real.getSize().x; ++x)
        {
            sf::Color colour = real.getPixel({ x, 0 });
            image.setPixel({ x, 0 }, colour);
            image.setPixel({ x, 1 }, colour);
            image.setPixel({ x, 2 }, colour);
            if (sameColour(colour, CAP))
            {
                capColumn = static_cast<int>(x);
                image.setPixel({ x, 1 }, GREEN);
            }
            if (sameColour(colour, OVERALLS))
            {
                overallsColumn = static_cast<int>(x);
                image.setPixel({ x, 2 }, MAGENTA);
            }
            if (sameColour(colour, BLACK))
            {
                blackColumn = static_cast<int>(x);
                image.setPixel({ x, 2 }, sf::Color::Transparent);
            }
        }
        if (!check(capColumn >= 0 && overallsColumn >= 0 && blackColumn >= 0,
                   "Mario's palette is missing the cap, overalls or black colour"))
            return;

        const Palette palette(image);
        check(palette.rows() == 3, "palette has %d rows, expected 3", palette.rows());

        const sf::Image painted = renderMario(nullptr, 0);
        int capPixels = 0, overallsPixels = 0, blackPixels = 0;
        for (unsigned y = 0; y < painted.getSize().y; ++y)
        {
            for (unsigned x = 0; x < painted.getSize().x; ++x)
            {
                sf::Color pixel = painted.getPixel({ x, y });
                capPixels += sameColour(pixel, CAP);
                overallsPixels += sameColour(pixel, OVERALLS);
                blackPixels += sameColour(pixel, BLACK);
            }
        }
        check(capPixels > 0 && overallsPixels > 0 && blackPixels > 0,
              "idle frame has %d cap, %d overalls, %d black pixels", capPixels, overallsPixels, blackPixels);

        struct Case
        {
            const char* name;
            int row;
            bool flip;
        };
        for (const Case& c : { Case{ "row 0", 0, false }, Case{ "row 1", 1, false }, Case{ "row 1 flipped", 1, true },
                               Case{ "row 2", 2, false }, Case{ "missing row 5", 5, false } })
        {
            const sf::Image reference = c.flip ? renderMario(nullptr, 0, true) : painted;
            const sf::Image drawn = renderMario(&palette, c.row, c.flip);
            int wrong = 0;
            for (unsigned y = 0; y < drawn.getSize().y; ++y)
            {
                for (unsigned x = 0; x < drawn.getSize().x; ++x)
                {
                    sf::Color before = reference.getPixel({ x, y });
                    sf::Color expected = before;
                    if (c.row == 1 && sameColour(before, CAP))
                        expected = GREEN;
                    if (c.row == 2 && sameColour(before, OVERALLS))
                        expected = MAGENTA;
                    sf::Color after = drawn.getPixel({ x, y });
                    if (!sameColour(after, expected) && ++wrong <= 3)
                        check(false, "%s: pixel (%u, %u) is #%02x%02x%02x%02x, expected #%02x%02x%02x%02x", c.name, x, y,
                              after.r, after.g, after.b, after.a, expected.r, expected.g, expected.b, expected.a);
                }
            }
            check(wrong == 0, "%s: %d pixels wrong", c.name, wrong);
        }
    }
}

std::vector<test::TestCase> test::renderTests()
{
    return {
        { "pixel_lerp", testPixelLerp },
        { "camera_whole_pixels", testCameraIsWholePixels },
        { "rider_sync_interp_off", testRiderSyncInterpolationOff },
        { "rider_sync_interp_on", testRiderSyncInterpolationOn },
        { "static_blocks_track_camera", testStaticBlocksTrackCamera },
        { "composite_frame_matches_layers", testCompositeFrameMatchesLayers },
        { "block_seam_keeps_momentum", testBlockSeamKeepsMomentum },
        { "block_outer_face_is_wall", testBlockOuterFaceIsWall },
        { "palette_covers_sprite", testPaletteCoversSprite },
        { "palette_swaps_colours", testPaletteSwapsColours },
    };
}
