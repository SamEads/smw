#include "physicsentity.h"
#include "room.h"
#include "solid.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr float COLLISION_EPSILON = 0.01f;
    constexpr float ONE_WAY_TOLERANCE = 5.0f;

    bool edgeHeightAtX(const sf::Vector2f& first, const sf::Vector2f& second, float x, float& y)
    {
        float dx = second.x - first.x;
        if (std::abs(dx) < COLLISION_EPSILON || x < std::min(first.x, second.x) ||
            x > std::max(first.x, second.x))
            return false;

        y = first.y + (second.y - first.y) * ((x - first.x) / dx);
        return true;
    }

    size_t edgeCount(const Solid& collision)
    {
        return collision.shape == CollisionShape::Polygon ? collision.points.size() :
            collision.points.size() - 1;
    }

    // Even-odd point-in-polygon test.
    bool pointInPolygon(const std::vector<sf::Vector2f>& points, sf::Vector2f point)
    {
        bool inside = false;
        for (size_t i = 0, j = points.size() - 1; i < points.size(); j = i++)
        {
            const auto& a = points[i];
            const auto& b = points[j];
            if ((a.y > point.y) != (b.y > point.y) &&
                point.x < (b.x - a.x) * (point.y - a.y) / (b.y - a.y) + a.x)
                inside = !inside;
        }
        return inside;
    }

    // Whether edge `index` of `solid` can be stood on. Every polyline edge is a
    // one-way floor. A polygon edge is a floor only if the solid is below it:
    // otherwise its underside (e.g. the base of a hill resting on the ground)
    // competes with the real surface and wins when the feet are level with it.
    bool isFloorEdge(const Solid& solid, size_t index)
    {
        if (solid.shape != CollisionShape::Polygon)
            return true;
        const auto& first = solid.points[index];
        const auto& second = solid.points[(index + 1) % solid.points.size()];
        sf::Vector2f mid = (first + second) * 0.5f;
        return pointInPolygon(solid.points, { mid.x, mid.y + 0.5f });
    }

    // Whether edge `index` of a polygon is an underside the head can bonk.
    bool isCeilingEdge(const Solid& solid, size_t index)
    {
        if (solid.shape != CollisionShape::Polygon)
            return false;
        const auto& first = solid.points[index];
        const auto& second = solid.points[(index + 1) % solid.points.size()];
        sf::Vector2f mid = (first + second) * 0.5f;
        return pointInPolygon(solid.points, { mid.x, mid.y - 0.5f });
    }

    // Slopes are followed by the middle of the collider. So when its leading
    // side gets to where a slope ends, its feet (or head) are still where the
    // slope was `reach` back from there: half its width, plus this tick's
    // step, which hasn't been followed up or down yet. This is how far short
    // of the slope's end that leaves them, for a slope of this steepness.
    float slopeSlack(float steepness, float reach)
    {
        return steepness > 0.0f ? reach * steepness + 1.0f : 0.0f;
    }

    // How steep polygon edge `index` is (rise over run); 0 if it's flat or upright.
    float steepnessOf(const Solid& solid, size_t index)
    {
        const auto& a = solid.points[index % solid.points.size()];
        const auto& b = solid.points[(index + 1) % solid.points.size()];
        const float dx = std::abs(b.x - a.x);
        const float dy = std::abs(b.y - a.y);
        return dx < COLLISION_EPSILON || dy < COLLISION_EPSILON ? 0.0f : dy / dx;
    }

    // Whether the vertical edge `index` of a polygon is a wall for something
    // spanning top..bottom. The end of it that meets a slope isn't, or every
    // slope would end in a wall.
    bool solidVerticalEdge(const Solid& solid, size_t index, float top, float bottom, float reach)
    {
        const size_t count = solid.points.size();
        const auto& first = solid.points[index];
        const auto& second = solid.points[(index + 1) % count];
        const float atFirst = slopeSlack(steepnessOf(solid, index + count - 1), reach);
        const float atSecond = slopeSlack(steepnessOf(solid, index + 1), reach);
        const bool firstOnTop = first.y < second.y;
        const float edgeTop = std::min(first.y, second.y) + (firstOnTop ? atFirst : atSecond);
        const float edgeBottom = std::max(first.y, second.y) - (firstOnTop ? atSecond : atFirst);
        return bottom > edgeTop && top < edgeBottom;
    }

    // How steep the sloped underside that ends at this point is, or 0 if none
    // does: the bottom corner of a block that carries a ceiling on from there.
    float ceilingSlopeEndingAt(const Room& room, sf::Vector2f corner)
    {
        const auto at = [&](const sf::Vector2f& point)
        {
            return std::abs(point.x - corner.x) < COLLISION_EPSILON && std::abs(point.y - corner.y) < COLLISION_EPSILON;
        };
        for (const auto& o : room.objects)
        {
            const Solid* solid = dynamic_cast<const Solid*>(o.get());
            if (!solid || !solid->collidable || solid->shape != CollisionShape::Polygon)
                continue;
            for (size_t index = 0; index < solid->points.size(); ++index)
            {
                const auto& first = solid->points[index];
                const auto& second = solid->points[(index + 1) % solid->points.size()];
                if ((at(first) || at(second)) && steepnessOf(*solid, index) > 0.0f && isCeilingEdge(*solid, index))
                    return steepnessOf(*solid, index);
            }
        }
        return 0.0f;
    }

    // Whether something whose head is at `top` is no further up past a
    // block's bottom corner than coming in under the sloped ceiling that ends
    // there leaves it.
    bool headUnderCorner(const Room& room, sf::Vector2f corner, float top, float reach)
    {
        return top >= corner.y - slopeSlack(ceilingSlopeEndingAt(room, corner), reach);
    }

    bool isInternalFace(const Room& room, const Solid& self, float faceX, bool neighborOnLeft,
        float spanTop, float spanBottom)
    {
        for (const auto& o : room.objects)
        {
            const Solid* other = dynamic_cast<const Solid*>(o.get());
            if (!other || other == &self || !other->collidable ||
                other->shape != CollisionShape::Rectangle || other->height <= 2.0f)
                continue;

            float edge = neighborOnLeft ? other->x + other->width : other->x;
            if (std::abs(edge - faceX) < COLLISION_EPSILON &&
                other->y <= spanTop + COLLISION_EPSILON &&
                other->y + other->height >= spanBottom - COLLISION_EPSILON)
                return true;
        }
        return false;
    }
}

PhysicsEntity::PhysicsEntity(Room *room) : GameObject(room)
{
}

void PhysicsEntity::carryOverFrom(const PhysicsEntity& other)
{
    x = other.x;
    y = other.y;
    xPrevious = other.xPrevious;
    yPrevious = other.yPrevious;
    hspd = other.hspd;
    vspd = other.vspd;
    grav = other.grav;
    collider = other.collider;
    isOnSlopeSurface = other.isOnSlopeSurface;
    slopeAngle = other.slopeAngle;
    groundVelocity = other.groundVelocity;
    atWall = other.atWall;
    onFloor = other.onFloor;
    previousFloor = other.previousFloor;
}

bool PhysicsEntity::getWorldBounds(sf::FloatRect& bounds) const
{
    bounds = collider;
    bounds.position += { x, y };
    return true;
}

bool PhysicsEntity::isAtWall() const { return atWall; }

bool PhysicsEntity::isOnFloor() const { return onFloor; }

bool PhysicsEntity::wasOnFloor() const { return previousFloor; }

void PhysicsEntity::setAtWall() { atWall = true; }

void PhysicsEntity::move()
{
    float previousX = x;
    float previousY = y;
    slopeAngle = 0.0f;
    previousFloor = onFloor;
    onFloor = false;
    atWall = false;
    isOnSlopeSurface = false;
    groundVelocity = { 0.0f, 0.0f };

    // X COLLISIONS
    x += hspd;
    for (auto& o : room->objects)
    {
        Solid* solidPtr = dynamic_cast<Solid*>(o.get());
        if (!solidPtr || !solidPtr->collidable) continue;
        Solid& c = *solidPtr;
        if (c.shape != CollisionShape::Rectangle)
        {
            if (c.shape == CollisionShape::Polygon)
            {
                float previousLeft = previousX + collider.position.x;
                float previousRight = previousLeft + collider.size.x;
                float currentLeft = x + collider.position.x;
                float currentRight = currentLeft + collider.size.x;
                float top = y + collider.position.y;
                float bottom = top + collider.size.y;

                for (size_t index = 0; index < edgeCount(c); ++index)
                {
                    const auto& first = c.points[index];
                    const auto& second = c.points[(index + 1) % c.points.size()];
                    // Vertical edges only; a zero-length edge (duplicate vertex)
                    // would otherwise act as an invisible wall at that point.
                    if (std::abs(second.x - first.x) >= COLLISION_EPSILON ||
                        std::abs(second.y - first.y) < COLLISION_EPSILON ||
                        !solidVerticalEdge(c, index, top, bottom, collider.size.x * 0.5f + std::abs(hspd)))
                        continue;

                    if (hspd > 0.0f && previousRight <= first.x && currentRight > first.x)
                    {
                        x = first.x - collider.position.x - collider.size.x;
                        hspd = 0.0f;
                        setAtWall();
                        c.onHit(HitSide::Left, this);
                    }
                    else if (hspd < 0.0f && previousLeft >= first.x && currentLeft < first.x)
                    {
                        x = first.x - collider.position.x;
                        hspd = 0.0f;
                        setAtWall();
                        c.onHit(HitSide::Right, this);
                    }
                }
            }
            continue;
        }

        if (c.height <= 2.0f || hspd == 0.0f)
            continue;

        float previousLeft = previousX + collider.position.x;
        float previousRight = previousLeft + collider.size.x;
        float currentLeft = x + collider.position.x;
        float currentRight = currentLeft + collider.size.x;
        float previousTop = previousY + collider.position.y;
        float previousBottom = previousTop + collider.size.y;
        float currentTop = y + vspd + collider.position.y;
        float currentBottom = currentTop + collider.size.y;

        if (hspd > 0.0f && previousRight <= c.x && currentRight > c.x)
        {
            float contactTime = (c.x - previousRight) / (currentRight - previousRight);
            float contactTop = previousTop + (currentTop - previousTop) * contactTime;
            float contactBottom = previousBottom + (currentBottom - previousBottom) * contactTime;
            bool approachingTop = contactTop < c.y && contactBottom <= c.y + ONE_WAY_TOLERANCE;

            if (contactBottom > c.y && contactTop < c.y + c.height && !approachingTop &&
                !isInternalFace(*room, c, c.x, true,
                    std::max(contactTop, c.y), std::min(contactBottom, c.y + c.height)) &&
                !headUnderCorner(*room, { c.x, c.y + c.height }, previousTop, collider.size.x * 0.5f + std::abs(hspd)))
            {
                x = c.x - collider.position.x - collider.size.x;
                hspd = 0.0f;
                setAtWall();
                c.onHit(HitSide::Left, this);
            }
        }
        else if (hspd < 0.0f && previousLeft >= c.x + c.width && currentLeft < c.x + c.width)
        {
            float contactTime = (c.x + c.width - previousLeft) / (currentLeft - previousLeft);
            float contactTop = previousTop + (currentTop - previousTop) * contactTime;
            float contactBottom = previousBottom + (currentBottom - previousBottom) * contactTime;
            bool approachingTop = contactTop < c.y && contactBottom <= c.y + ONE_WAY_TOLERANCE;

            if (contactBottom > c.y && contactTop < c.y + c.height && !approachingTop &&
                !isInternalFace(*room, c, c.x + c.width, false,
                    std::max(contactTop, c.y), std::min(contactBottom, c.y + c.height)) &&
                !headUnderCorner(*room, { c.x + c.width, c.y + c.height }, previousTop,
                    collider.size.x * 0.5f + std::abs(hspd)))
            {
                x = c.x + c.width - collider.position.x;
                hspd = 0.0f;
                setAtWall();
                c.onHit(HitSide::Right, this);
            }
        }
    }

    // Y COLLISIONS
    y += vspd;
    for (auto& o : room->objects)
    {
        Solid* solidPtr = dynamic_cast<Solid*>(o.get());
        if (!solidPtr || !solidPtr->collidable) continue;
        Solid& c = *solidPtr;
        if (c.shape != CollisionShape::Rectangle)
        {
            if (c.points.size() >= 2)
            {
                float colliderCenterX = collider.position.x + collider.size.x * 0.5f;
                float colliderBottom = collider.position.y + collider.size.y;

                float centerX = x + colliderCenterX;
                float previousCenterX = previousX + colliderCenterX;

                float currentBottom = y + colliderBottom;
                float previousBottom = previousY + colliderBottom;
                
                float currentTop = y + collider.position.y;
                float previousTop = previousY + collider.position.y;
                
                float currentFloor = 0.0f;
                float currentFloorGradient = 0.0f; // |dy/dx| of the edge currentFloor is on
                float previousFloor = 0.0f;
                bool hasCurrentFloor = false;
                bool hasPreviousFloor = false;
                float currentCeiling = 0.0f;
                // The same underside carried on to over where it was before:
                // tiles each bring their own piece, so "before" is usually
                // under the neighbouring one.
                float previousCeiling = 0.0f;
                bool hasCurrentCeiling = false;

                for (size_t index = 0; index < edgeCount(c); ++index)
                {
                    const auto& first = c.points[index];
                    const auto& second = c.points[(index + 1) % c.points.size()];
                    bool floorEdge = isFloorEdge(c, index);
                    bool ceilingEdge = isCeilingEdge(c, index);
                    float candidate = 0.0f;
                    if (edgeHeightAtX(first, second, centerX, candidate))
                    {
                        if (floorEdge && (!hasCurrentFloor || std::abs(candidate - previousBottom) <
                            std::abs(currentFloor - previousBottom)))
                        {
                            currentFloor = candidate;
                            currentFloorGradient = std::abs((second.y - first.y) / (second.x - first.x));
                            hasCurrentFloor = true;
                        }
                        if (ceilingEdge && (!hasCurrentCeiling || std::abs(candidate - previousTop) <
                            std::abs(currentCeiling - previousTop)))
                        {
                            currentCeiling = candidate;
                            previousCeiling = first.y +
                                (second.y - first.y) * ((previousCenterX - first.x) / (second.x - first.x));
                            hasCurrentCeiling = true;
                        }
                    }
                    if (edgeHeightAtX(first, second, previousCenterX, candidate))
                    {
                        if (floorEdge && (!hasPreviousFloor ||
                            std::abs(candidate - previousBottom) < std::abs(previousFloor - previousBottom)))
                        {
                            previousFloor = candidate;
                            hasPreviousFloor = true;
                        }
                    }
                }

                // Standing on this surface last tick: lets the feet follow it
                // downhill instead of leaving it for a tick. The reach grows with
                // how steep the slope under the new position is, so fast movement
                // down a very steep slope (2px drop per 1px across) stays glued,
                // while a real drop-off (vertical edge, flat below) still only
                // catches within ONE_WAY_TOLERANCE.
                bool wasOnSurface = hasPreviousFloor && std::abs(previousBottom - previousFloor) <= 1.0f;
                float downhillReach = ONE_WAY_TOLERANCE +
                    std::abs(centerX - previousCenterX) * currentFloorGradient;

                bool canCatchDownhill =
                    wasOnSurface && hasCurrentFloor &&
                    currentFloor >= previousFloor &&
                    currentFloor - previousFloor <= downhillReach;

                // Feet up to ONE_WAY_TOLERANCE below the surface still count as
                // on top of it: the step-up that lets you walk onto a slope from
                // flat ground (for polylines and polygons alike).
                if (vspd >= 0.0f && hasCurrentFloor &&
                    previousBottom <= (hasPreviousFloor ? previousFloor : currentFloor) + ONE_WAY_TOLERANCE &&
                    (currentBottom >= currentFloor || canCatchDownhill))
                {
                    y = currentFloor - collider.position.y - collider.size.y;
                    vspd = 0.0f;
                    onFloor = true;
                    c.onHit(HitSide::Above, this);
                    for (size_t index = 0; index < edgeCount(c); ++index)
                    {
                        const auto& first = c.points[index];
                        const auto& second = c.points[(index + 1) % c.points.size()];
                        float edgeY = 0.0f;
                        if (isFloorEdge(c, index) && edgeHeightAtX(first, second, centerX, edgeY) &&
                            std::abs(edgeY - currentFloor) < COLLISION_EPSILON)
                        {
                            slopeAngle = std::atan2(second.y - first.y, second.x - first.x);
                            if (slopeAngle > M_PI * 0.5f)
                                slopeAngle -= M_PI;
                            else if (slopeAngle < -M_PI * 0.5f)
                                slopeAngle += M_PI;
                            isOnSlopeSurface = std::abs(slopeAngle) > COLLISION_EPSILON;
                            break;
                        }
                    }
                }
                // Head above an underside it was under (or barely into) before:
                // from jumping up into it, or from moving along under one that
                // comes down.
                else if (c.shape == CollisionShape::Polygon && hasCurrentCeiling &&
                    currentTop < currentCeiling - COLLISION_EPSILON &&
                    previousTop >= previousCeiling - ONE_WAY_TOLERANCE)
                {
                    if (this->previousFloor && vspd >= 0.0f)
                    {
                        // On the ground there's no room to be pushed down
                        // into: where the ceiling comes down to head height
                        // is as far as it goes.
                        x = previousX;
                        hspd = 0.0f;
                        setAtWall();
                    }
                    else
                    {
                        y = currentCeiling - collider.position.y;
                        if (vspd < 0.0f)
                        {
                            vspd = 0.0f;
                            onCeilingHit();
                            c.onHit(HitSide::Below, this);
                        }
                    }
                }
            }
            continue;
        }

        bool oneWay = c.height <= 2.0f;
        float colHeight = oneWay ? 5.0f : c.height;
        sf::FloatRect wall(
            { c.x, c.y },
            { c.width, colHeight }
        );

        sf::FloatRect playerRect = collider;
        if (oneWay)
        {
            playerRect.position.y += playerRect.size.y - 5;
            playerRect.size.y = 5;
        }
        playerRect.position += { x, y };

        auto hit = wall.findIntersection(playerRect);

        if (hit.has_value())
        {
            if (oneWay)
            {
                if (vspd >= 0.0f)
                {
                    y -= hit->size.y;
                    onFloor = true;
                    c.onHit(HitSide::Above, this);
                }
                if (vspd >= 0.0f)
                    vspd = 0.0f;
                continue;
            }
            const float top = y + collider.position.y;
            const float reach = collider.size.x * 0.5f + std::abs(x - previousX);
            if (top + collider.size.y > c.y + c.height &&
                (headUnderCorner(*room, { c.x, c.y + c.height }, top, reach) ||
                    headUnderCorner(*room, { c.x + c.width, c.y + c.height }, top, reach)))
            {
                // Only its head is in the underside (it came in under a sloped
                // ceiling that ends at this block): down and out.
                y += hit->size.y;
                if (vspd < 0.0f)
                {
                    vspd = 0.0f;
                    onCeilingHit();
                    c.onHit(HitSide::Below, this);
                }
            }
            else if (vspd > 0.0f)
            {
                // falling
                y -= hit->size.y;
                onFloor = true;
                vspd = 0.0f;
                c.onHit(HitSide::Above, this);
            }
            else if (vspd < 0.0f &&
                previousY + collider.position.y >= c.y + c.height &&
                y + collider.position.y < c.y + c.height)
            {
                // Pass through the top, but collide with the underside.
                y += hit->size.y;
                vspd = 0.0f;
                onCeilingHit();
                c.onHit(HitSide::Below, this);
            }
        }
    }

    if (!onFloor && previousFloor && vspd >= 0.0f)
    {
        float centerX = x + collider.position.x + collider.size.x * 0.5f;
        float feetY = y + collider.position.y + collider.size.y;
        float supportY = 0.0f;
        float supportDistance = 0.0f;
        bool foundSupport = false;
        Solid* supportSolid = nullptr;

        for (auto& o : room->objects)
        {
            Solid* c = dynamic_cast<Solid*>(o.get());
            if (!c || !c->collidable) continue;

            if (c->shape == CollisionShape::Rectangle)
            {
                if (c->width <= 0.0f || centerX < c->x || centerX > c->x + c->width)
                    continue;

                float distance = std::abs(feetY - c->y);
                if (!foundSupport || distance < supportDistance)
                {
                    foundSupport = true;
                    supportDistance = distance;
                    supportY = c->y;
                    supportSolid = c;
                }
                continue;
            }

            for (size_t index = 0; index < edgeCount(*c); ++index)
            {
                float candidateY = 0.0f;
                const auto& first = c->points[index];
                const auto& second = c->points[(index + 1) % c->points.size()];
                if (!isFloorEdge(*c, index) || !edgeHeightAtX(first, second, centerX, candidateY))
                    continue;

                float distance = std::abs(feetY - candidateY);
                if (!foundSupport || distance < supportDistance)
                {
                    foundSupport = true;
                    supportDistance = distance;
                    supportY = candidateY;
                    supportSolid = c;
                }
            }
        }

        if (foundSupport && supportDistance <= ONE_WAY_TOLERANCE)
        {
            y = supportY - collider.position.y - collider.size.y;
            vspd = 0.0f;
            onFloor = true;
            if (supportSolid) supportSolid->onHit(HitSide::Above, this);
        }
    }
}