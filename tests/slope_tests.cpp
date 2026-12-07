// Slope and semisolid physics tests.
//
// Each test builds a small synthetic room (flat ground plus one shape), drives
// the real Player with simulated keys, and checks foot contact every tick:
// the player must never leave the floor, float above it, or sink into it.
//
// Slope classes follow SMW, as rise over a 64px run: gradual (14deg), normal
// (26.6deg), steep (45deg) and very steep (63.4deg, not climbable).

#include <SFML/Window/Keyboard.hpp>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <vector>

#include "game.h"
#include "keys.h"
#include "player.h"
#include "room.h"
#include "solid.h"

#include "harness.h"
#include "test_room.h"

using namespace test;

namespace
{
    constexpr float SLOPE_RUN = 64.0f;
    constexpr float HILL_X = 1500.0f;
    constexpr float HILL_TOP_WIDTH = 48.0f;

    struct SlopeClass
    {
        float rise;
        const char* name;
    };

    const SlopeClass WALKABLE_SLOPES[] = {
        { 16.0f, "gradual" }, { 32.0f, "normal" }, { 64.0f, "steep" }
    };
    const SlopeClass VERY_STEEP = { 128.0f, "very steep" };

    const CollisionShape SHAPES[] = { CollisionShape::Polyline, CollisionShape::Polygon };

    const char* shapeName(CollisionShape shape)
    {
        return shape == CollisionShape::Polyline ? "polyline" : "polygon";
    }

    // Up a slope, across a flat top, down the other side. As a polygon the
    // shape closes along its base, which rests on the ground. With topWidth 0
    // the peak vertex appears twice, like a double-placed point in Tiled.
    std::vector<sf::Vector2f> hill(float rise, float topWidth)
    {
        return { { HILL_X, GROUND }, { HILL_X + SLOPE_RUN, GROUND - rise },
                 { HILL_X + SLOPE_RUN + topWidth, GROUND - rise },
                 { HILL_X + 2 * SLOPE_RUN + topWidth, GROUND } };
    }

    // Per-tick contact quality while the player is over the shape.
    struct Contact
    {
        int samples = 0;
        int airborne = 0;
        float worstFloat = 0.0f; // feet above the surface
        float worstSink = 0.0f;  // feet below the surface
        int firstBadTick = -1;

        void sample(const TestRoom& world, int tick)
        {
            ++samples;
            float gap = world.surfaceAt(world.centerX()) - world.feet();
            bool bad = !world.player->isOnFloor() || std::abs(gap) > TOLERANCE;
            if (!world.player->isOnFloor())
                ++airborne;
            worstFloat = std::max(worstFloat, gap);
            worstSink = std::max(worstSink, -gap);
            if (bad && firstBadTick < 0)
                firstBadTick = tick;
        }

        bool clean() const { return samples > 0 && airborne == 0 && worstFloat <= TOLERANCE && worstSink <= TOLERANCE; }
    };

    // Runs across a hill from flat ground and reports contact while over it.
    // Starts far enough away that holding run reaches P-speed first.
    Contact traverse(CollisionShape shape, float rise, float topWidth, int direction, bool run, bool& crossed)
    {
        TestRoom world;
        world.addShape(shape, hill(rise, topWidth));
        const float hillEnd = HILL_X + 2 * SLOPE_RUN + topWidth;
        world.place(direction > 0 ? 200.0f : 3000.0f, GROUND);

        Key dirKey = direction > 0 ? Key::Right : Key::Left;
        Contact contact;
        for (int tick = 0; tick < 1500; ++tick)
        {
            if (run)
                world.step({ dirKey, Key::Z });
            else
                world.step({ dirKey });

            float x = world.centerX();
            if (x > HILL_X - 40.0f && x < hillEnd + 40.0f)
                contact.sample(world, tick);
            if ((direction > 0 && x > hillEnd + 60.0f) || (direction < 0 && x < HILL_X - 60.0f))
                break;
        }
        crossed = direction > 0 ? world.centerX() > hillEnd : world.centerX() < HILL_X;
        return contact;
    }

    void reportContact(const Contact& contact, const char* what)
    {
        check(contact.clean(),
            "%s: %d/%d ticks airborne, floated %.2fpx, sank %.2fpx (first bad tick %d)",
            what, contact.airborne, contact.samples, contact.worstFloat, contact.worstSink, contact.firstBadTick);
    }

    // ------------------------------------------------------------------ tests

    // Walking and running (to P-speed) up, across and down every walkable
    // slope class, both directions, as a semisolid polyline and as a solid
    // polygon resting on the ground.
    void testHillsStayGrounded()
    {
        for (CollisionShape shape : SHAPES)
            for (const SlopeClass& slope : WALKABLE_SLOPES)
                for (int direction : { 1, -1 })
                    for (bool run : { false, true })
                    {
                        char what[128];
                        std::snprintf(what, sizeof(what), "%s %s hill, %s %s", shapeName(shape), slope.name,
                            run ? "running" : "walking", direction > 0 ? "right" : "left");
                        bool crossed = false;
                        Contact contact = traverse(shape, slope.rise, HILL_TOP_WIDTH, direction, run, crossed);
                        reportContact(contact, what);
                        check(crossed, "%s: never made it over the hill", what);
                    }
    }

    // Up and straight back down with no flat top, at P-speed.
    void testSharpPeaksStayGrounded()
    {
        for (CollisionShape shape : SHAPES)
            for (const SlopeClass& slope : WALKABLE_SLOPES)
                for (int direction : { 1, -1 })
                {
                    char what[128];
                    std::snprintf(what, sizeof(what), "%s %s peak, running %s", shapeName(shape), slope.name,
                        direction > 0 ? "right" : "left");
                    bool crossed = false;
                    Contact contact = traverse(shape, slope.rise, 0.0f, direction, true, crossed);
                    reportContact(contact, what);
                    check(crossed, "%s: never made it over the peak", what);
                }
    }

    // Very steep slopes can't be climbed (as in SMW), but pushing against one
    // must never sink the player into it or lift them off the ground.
    void testVerySteepNotClimbable()
    {
        for (CollisionShape shape : SHAPES)
            for (int direction : { 1, -1 })
            {
                char what[128];
                std::snprintf(what, sizeof(what), "%s very steep hill, running %s", shapeName(shape),
                    direction > 0 ? "right" : "left");
                bool crossed = false;
                Contact contact = traverse(shape, VERY_STEEP.rise, HILL_TOP_WIDTH, direction, true, crossed);
                reportContact(contact, what);
                check(!crossed, "%s: climbed a very steep slope", what);
            }
    }

    // Running (and sliding) down steep and very steep slopes from a plateau:
    // the drop per tick is largest here, so this is where feet would come
    // unstuck first.
    void testSteepDescentStaysGrounded()
    {
        const SlopeClass descents[] = { WALKABLE_SLOPES[2], VERY_STEEP };
        for (CollisionShape shape : SHAPES)
            for (const SlopeClass& slope : descents)
                for (int mode = 0; mode < 3; ++mode)
                {
                    TestRoom world;
                    const float edge = HILL_X, bottom = HILL_X + SLOPE_RUN;
                    std::vector<sf::Vector2f> plateau = {
                        { 600.0f, GROUND - slope.rise }, { edge, GROUND - slope.rise }, { bottom, GROUND } };
                    if (shape == CollisionShape::Polygon)
                        plateau.insert(plateau.begin(), { 600.0f, GROUND });
                    world.addShape(shape, plateau);
                    world.place(620.0f, GROUND - slope.rise);

                    Contact contact;
                    for (int tick = 0; tick < 1000 && world.centerX() < bottom + 8.0f; ++tick)
                    {
                        bool onSlope = world.centerX() > edge;
                        if (mode == 0)
                            world.step({ Key::Right });
                        else if (mode == 1 || !onSlope)
                            world.step({ Key::Right, Key::Z });
                        else
                            world.step({ Key::Down }); // slide, as in SMW
                        if (world.centerX() > edge - 20.0f)
                            contact.sample(world, tick);
                    }

                    char what[128];
                    std::snprintf(what, sizeof(what), "%s %s descent, %s", shapeName(shape), slope.name,
                        mode == 0 ? "walking" : mode == 1 ? "running" : "running, then sliding");
                    reportContact(contact, what);
                    check(world.centerX() >= bottom, "%s: never reached the bottom", what);
                }
    }

    // Falling onto any point of any slope lands exactly on the surface.
    void testLandingOnSlopes()
    {
        const SlopeClass all[] = { WALKABLE_SLOPES[0], WALKABLE_SLOPES[1], WALKABLE_SLOPES[2], VERY_STEEP };
        for (CollisionShape shape : SHAPES)
            for (const SlopeClass& slope : all)
                for (float offset = 2.0f; offset < SLOPE_RUN; offset += 3.3f)
                {
                    TestRoom world;
                    world.addShape(shape, hill(slope.rise, HILL_TOP_WIDTH));
                    float x = HILL_X + offset;
                    world.place(x, world.surfaceAt(x) - 80.0f);

                    bool landed = false;
                    for (int tick = 0; tick < 120 && !landed; ++tick)
                    {
                        world.step({});
                        landed = world.player->isOnFloor();
                    }
                    float gap = world.surfaceAt(world.centerX()) - world.feet();
                    check(landed && std::abs(gap) <= TOLERANCE,
                        "%s %s slope, dropped at +%.1fpx: landed %d, feet %.2fpx off the surface",
                        shapeName(shape), slope.name, offset, landed, gap);
                }
    }

    // Jumping up into a floating semisolid line from below passes straight
    // through: until the player first stands on something, the path must be
    // identical to the same jump with no line there.
    void testSemisolidJumpThrough()
    {
        const std::vector<sf::Vector2f> line = { { 1500.0f, 360.0f }, { 1564.0f, 296.0f } };
        int landedOnLine = 0, passedAbove = 0;
        for (float startX = 1480.0f; startX < 1560.0f; startX += 7.0f)
            for (int direction : { -1, 0, 1 })
            {
                auto keysFor = [direction](int tick) -> std::vector<Key>
                {
                    if (direction > 0) return { Key::X, Key::Right };
                    if (direction < 0) return { Key::X, Key::Left };
                    return { Key::X };
                };

                TestRoom control;
                TestRoom world;
                world.addShape(CollisionShape::Polyline, line, false);
                control.place(startX, GROUND);
                world.place(startX, GROUND);
                control.step({});
                world.step({});

                for (int tick = 0; tick < 90; ++tick)
                {
                    control.step(keysFor(tick));
                    world.step(keysFor(tick));
                    if (world.player->isOnFloor())
                    {
                        bool onLine = world.feet() < GROUND - 1.0f;
                        if (onLine)
                        {
                            ++landedOnLine;
                            bool found = false;
                            float surface = heightOn(line, world.centerX(), found);
                            check(found && std::abs(surface - world.feet()) <= TOLERANCE,
                                "jump from x %.0f dir %d: landed on the line %.2fpx off its surface",
                                startX, direction, surface - world.feet());
                        }
                        break;
                    }
                    check(world.player->y == control.player->y && world.player->x == control.player->x,
                        "jump from x %.0f dir %d tick %d: the semisolid line changed the jump while airborne "
                        "(y %.2f vs %.2f without it)", startX, direction, tick, world.player->y, control.player->y);

                    bool found = false;
                    float surface = heightOn(line, world.centerX(), found);
                    if (found && world.feet() < surface - 1.0f)
                        ++passedAbove;
                }
            }
        check(landedOnLine > 0, "no jump ever landed on the semisolid line");
        check(passedAbove > 0, "no jump ever got above the semisolid line");
    }

    // A solid polygon is solid from below too: jumping into its underside
    // bonks the head instead of passing through or popping on top.
    void testPolygonUndersideBlocksJump()
    {
        // Floating hill-shaped block, flat underside at y=340.
        const float underside = 340.0f;
        const std::vector<sf::Vector2f> block = { { 1500.0f, underside }, { 1564.0f, 300.0f },
            { 1612.0f, 300.0f }, { 1676.0f, underside } };
        for (float startX = 1520.0f; startX < 1660.0f; startX += 13.0f)
        {
            TestRoom world;
            world.addShape(CollisionShape::Polygon, block, false);
            world.place(startX, GROUND);
            world.step({});

            bool bonked = false;
            for (int tick = 0; tick < 90; ++tick)
            {
                world.step({ Key::X });
                check(world.top() >= underside - TOLERANCE,
                    "jump under polygon at x %.0f tick %d: head went through the underside (top %.2f)",
                    startX, tick, world.top());
                if (std::abs(world.top() - underside) <= TOLERANCE)
                    bonked = true;
                if (world.player->isOnFloor() && tick > 0)
                    break;
            }
            check(bonked, "jump under polygon at x %.0f: never bonked its underside", startX);
            check(world.feet() == GROUND, "jump under polygon at x %.0f: ended at feet %.2f instead of the ground",
                startX, world.feet());
        }
    }

    // The step-up tolerance must not let the player climb a polygon wall.
    void testPolygonWallNotSteppedOnto()
    {
        TestRoom world;
        // 16px-tall solid box on the ground.
        world.addShape(CollisionShape::Polygon, { { 1500.0f, GROUND }, { 1500.0f, GROUND - 16.0f },
            { 1532.0f, GROUND - 16.0f }, { 1532.0f, GROUND } }, false);
        world.place(1400.0f, GROUND);
        for (int tick = 0; tick < 200; ++tick)
            world.step({ Key::Right, Key::Z });

        float right = world.player->x + world.player->collider.position.x + world.player->collider.size.x;
        check(right <= 1500.0f + TOLERANCE, "walked into a polygon wall (right edge %.2f)", right);
        check(world.feet() == GROUND, "stepped up onto a 16px polygon wall (feet %.2f)", world.feet());
    }

    // A sloped ceiling the way tiles build it: one solid piece per tile, each
    // from its tile's top down to the line, with flat solid tiles carrying on
    // from the low end. `drop` is how far it comes down per 16px tile.
    struct SlopedCeiling
    {
        static constexpr float LEFT = 1500.0f;
        static constexpr float TOP = 300.0f;
        static constexpr float FLAT = 64.0f;
        float drop;
        int tiles;

        float low() const { return TOP + drop * tiles; }
        float right() const { return LEFT + 16.0f * tiles + FLAT; }

        void build(TestRoom& world) const
        {
            for (int tile = 0; tile < tiles; ++tile)
            {
                // Its row: the one the line is in (a 45-degree ceiling steps down a row per tile).
                const float x = LEFT + 16.0f * tile;
                const float from = TOP + drop * tile;
                const float rowTop = TOP + std::floor(drop * tile / 16.0f) * 16.0f;
                std::vector<sf::Vector2f> piece = { { x, rowTop }, { x + 16.0f, rowTop }, { x + 16.0f, from + drop } };
                if (from > rowTop)
                    piece.push_back({ x, from });
                world.addShape(CollisionShape::Polygon, piece, false);
            }
            const float rowTop = low() - 16.0f;
            world.addRect(LEFT + 16.0f * tiles, rowTop, FLAT, 16.0f);
            // Walls at either end, so nothing gets round and over the top.
            world.addRect(LEFT - 16.0f, TOP - 200.0f, 16.0f, 200.0f);
            world.addRect(right(), TOP - 200.0f, 16.0f, low() - TOP + 200.0f);
        }

        // The underside over x; false where there's none.
        bool at(float x, float& y) const
        {
            if (x < LEFT || x > right())
                return false;
            y = std::min(TOP + (x - LEFT) * drop / 16.0f, low());
            return true;
        }
    };

    // Jumping up into a sloped ceiling made of tiles, on the move: the head
    // follows the underside from tile to tile (and on under the flat tiles
    // after it) without going through it or being stopped dead sideways.
    void testCeilingSlopeTiles()
    {
        for (const SlopedCeiling ceiling : { SlopedCeiling{ 4.0f, 4 }, SlopedCeiling{ 16.0f, 3 } })
        {
            // Headroom for a jump that reaches it from anywhere underneath.
            const float floor = ceiling.low() + 34.0f;
            for (int direction : { 1, -1 })
            {
                for (float speed : { 1.25f, 3.0f })
                {
                    int bonks = 0;
                    for (float startX = SlopedCeiling::LEFT - 30.0f; startX < ceiling.right() + 30.0f; startX += 3.7f)
                    {
                        TestRoom world;
                        ceiling.build(world);
                        world.addRect(1300.0f, floor, 500.0f, 16.0f);
                        world.place(startX, floor);
                        world.step({});
                        world.player->hspd = direction * speed;

                        const std::vector<Key> keys = { direction > 0 ? Key::Right : Key::Left, Key::Z, Key::X };
                        bool through = false;
                        bool stopped = false;
                        float worst = 0.0f;
                        for (int tick = 0; tick < 60; ++tick)
                        {
                            const float rising = world.player->vspd;
                            world.step(keys);
                            float underside = 0.0f;
                            if (!ceiling.at(world.centerX(), underside))
                                continue;
                            if (world.top() < underside - 0.5f)
                            {
                                through = true;
                                worst = std::max(worst, underside - world.top());
                            }
                            if (!world.player->isOnFloor() && world.player->hspd == 0.0f)
                                stopped = true;
                            if (rising < 0.0f && world.player->vspd >= 0.0f && std::abs(world.top() - underside) < 1.0f)
                                ++bonks;
                        }
                        check(!through, "ceiling dropping %g a tile, going %d at %g from x %.1f: head went %.2f through it",
                            ceiling.drop, direction, speed, startX, worst);
                        check(!stopped, "ceiling dropping %g a tile, going %d at %g from x %.1f: stopped dead in the air",
                            ceiling.drop, direction, speed, startX);
                    }
                    check(bonks > 10, "ceiling dropping %g a tile, going %d at %g: only %d jumps reached it", ceiling.drop,
                        direction, speed, bonks);
                }
            }
        }

        // On the ground there's nowhere to be pushed down to: where the
        // ceiling comes down to head height is as far as walking goes.
        {
            const SlopedCeiling ceiling{ 4.0f, 4 };
            TestRoom world;
            ceiling.build(world);
            const float floor = SlopedCeiling::TOP + 10.0f - world.player->collider.position.y; // head meets it 40px in
            world.addRect(1300.0f, floor, 500.0f, 16.0f);
            world.place(SlopedCeiling::LEFT + 6.0f, floor);
            float deepest = 0.0f;
            bool sank = false;
            for (int tick = 0; tick < 150; ++tick)
            {
                world.step({ Key::Right, Key::Z });
                float underside = 0.0f;
                if (ceiling.at(world.centerX(), underside))
                    deepest = std::max(deepest, underside - world.top());
                sank = sank || world.feet() > floor + TOLERANCE;
            }
            check(std::abs(world.centerX() - (SlopedCeiling::LEFT + 40.0f)) <= 2.0f,
                "walking under a ceiling that comes down to head height stops there (x %.2f, wanted %.0f)", world.centerX(),
                SlopedCeiling::LEFT + 40.0f);
            check(deepest <= 0.5f && !sank, "without going into the ceiling (%.2f) or the floor (feet %.2f)", deepest,
                world.feet());
        }
    }
}

std::vector<TestCase> test::slopeTests()
{
    return {
        { "slope_hills_stay_grounded", testHillsStayGrounded },
        { "slope_sharp_peaks_stay_grounded", testSharpPeaksStayGrounded },
        { "slope_very_steep_not_climbable", testVerySteepNotClimbable },
        { "slope_steep_descent_stays_grounded", testSteepDescentStaysGrounded },
        { "slope_landing_exact", testLandingOnSlopes },
        { "semisolid_jump_through", testSemisolidJumpThrough },
        { "polygon_underside_blocks_jump", testPolygonUndersideBlocksJump },
        { "polygon_wall_not_stepped_onto", testPolygonWallNotSteppedOnto },
        { "ceiling_slope_tiles", testCeilingSlopeTiles },
    };
}
