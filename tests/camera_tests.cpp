// Camera feel tests: Mario's on-screen position while running and turning.
//
// Frames are sampled the way the game draws them with interpolation on: four
// sub-tick alphas per tick (a 240Hz display over the 60Hz simulation), Mario
// at pixelLerp(previous, current) minus the render camera.

#include <cmath>
#include <cstdlib>
#include <vector>

#include "mathhelper.h"

#include "harness.h"
#include "test_room.h"

using namespace test;

namespace
{
    constexpr int SUBFRAMES = 4;

    int screenX(const TestRoom& world, float alpha)
    {
        float playerX = MathHelper::pixelLerp(world.player->xPrevious, world.player->x, alpha);
        return static_cast<int>(playerX - world.room.getRenderCamera(alpha).x);
    }

    void sampleTick(const TestRoom& world, std::vector<int>& frames)
    {
        for (int k = 0; k < SUBFRAMES; ++k)
            frames.push_back(screenX(world, static_cast<float>(k) / SUBFRAMES));
    }

    // A wobble is a 1px step immediately undone within a few frames
    // (e.g. 112 113 112 113): Mario visibly shuffling in place on screen.
    int countWobbles(const std::vector<int>& frames, int& firstAt)
    {
        int wobbles = 0;
        firstAt = -1;
        for (size_t i = 1; i < frames.size(); ++i)
        {
            int step = frames[i] - frames[i - 1];
            if (std::abs(step) != 1)
                continue;
            for (size_t j = i + 1; j < frames.size() && j <= i + SUBFRAMES; ++j)
            {
                int next = frames[j] - frames[j - 1];
                if (next == 0)
                    continue;
                if (next == -step)
                {
                    ++wobbles;
                    if (firstAt < 0)
                        firstAt = static_cast<int>(i);
                }
                break;
            }
        }
        return wobbles;
    }

    int largestStep(const std::vector<int>& frames)
    {
        int largest = 0;
        for (size_t i = 1; i < frames.size(); ++i)
            largest = std::max(largest, std::abs(frames[i] - frames[i - 1]));
        return largest;
    }

    void reportFrames(const char* what, const std::vector<int>& frames)
    {
        int firstAt = -1;
        int wobbles = countWobbles(frames, firstAt);
        if (!check(wobbles == 0, "%s: Mario wobbles back and forth on screen %d times", what, wobbles))
        {
            std::printf("      first at frame %d (tick %d):", firstAt, firstAt / SUBFRAMES);
            for (int j = std::max(0, firstAt - 6); j < std::min<int>(frames.size(), firstAt + 6); ++j)
                std::printf(" %d", frames[j]);
            std::printf("\n");
        }
        // Even mid-swing, Mario never jumps more than his own top speed per sampled frame.
        int largest = largestStep(frames);
        check(largest <= 3, "%s: Mario jumped %dpx on screen between two frames", what, largest);
    }

    // Run one way until the camera settles, then turn around and keep going
    // through the camera's swing to the other side.
    void testTurnaroundIsSmooth()
    {
        for (bool run : { false, true })
            for (int direction : { 1, -1 })
            {
                TestRoom world;
                world.room.width = 6000;
                world.place(3000.0f, GROUND);
                Key forward = direction > 0 ? Key::Right : Key::Left;
                Key back = direction > 0 ? Key::Left : Key::Right;

                std::vector<int> frames;
                for (int tick = 0; tick < 700; ++tick)
                {
                    Key held = tick < 400 ? forward : back;
                    if (run)
                        world.step({ held, Key::Z });
                    else
                        world.step({ held });
                    if (tick >= 380)
                        sampleTick(world, frames);
                }

                char what[96];
                std::snprintf(what, sizeof(what), "%s turnaround starting %s", run ? "running" : "walking",
                    direction > 0 ? "right" : "left");
                reportFrames(what, frames);
            }
    }

    // Turning back and forth, including mid-swing, never makes Mario wobble.
    void testRepeatedTurnsAreSmooth()
    {
        for (bool run : { false, true })
            for (int period : { 12, 30, 70 })
            {
                TestRoom world;
                world.place(3000.0f, GROUND);
                std::vector<int> frames;
                for (int tick = 0; tick < 600; ++tick)
                {
                    Key held = (tick / period) % 2 == 0 ? Key::Right : Key::Left;
                    if (run)
                        world.step({ held, Key::Z });
                    else
                        world.step({ held });
                    if (tick >= 100)
                        sampleTick(world, frames);
                }
                char what[96];
                std::snprintf(what, sizeof(what), "%s, turning every %d ticks", run ? "running" : "walking", period);
                reportFrames(what, frames);
            }
    }

    // Holding a direction, the camera settles with Mario 14px behind center
    // on the side he's coming from, and keeps him exactly there.
    void testSettledOffset()
    {
        for (int direction : { 1, -1 })
        {
            TestRoom world;
            world.place(3000.0f, GROUND);
            std::vector<int> settled;
            for (int tick = 0; tick < 300; ++tick)
            {
                world.step({ direction > 0 ? Key::Right : Key::Left, Key::Z });
                if (tick >= 200)
                    sampleTick(world, settled);
            }
            int expected = GAME_WIDTH / 2 - 14 * direction;
            bool steady = true;
            for (int x : settled)
                steady = steady && x == expected;
            check(steady, "running %s: Mario not held at screen x %d once settled (last %d)",
                direction > 0 ? "right" : "left", expected, settled.back());
        }
    }
}

std::vector<TestCase> test::cameraTests()
{
    return {
        { "camera_turnaround_smooth", testTurnaroundIsSmooth },
        { "camera_repeated_turns_smooth", testRepeatedTurnsAreSmooth },
        { "camera_settled_offset", testSettledOffset },
    };
}
