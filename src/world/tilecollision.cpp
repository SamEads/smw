#include "tilecollision.h"

#include <cmath>
#include <map>
#include <utility>
#include <vector>

#include "project.h"
#include "room.h"
#include "solid.h"
#include "tilemaplayer.h"
#include "tiles.h"

namespace
{
    constexpr float EPSILON = 0.001f;

    struct Segment
    {
        sf::Vector2f from, to; // from.x < to.x
        bool used = false;
    };

    // Point key for joining segments: quarter-pixel precision.
    std::pair<long, long> keyOf(sf::Vector2f point)
    {
        return { std::lround(point.x * 4.0f), std::lround(point.y * 4.0f) };
    }

    float cross(sf::Vector2f a, sf::Vector2f b)
    {
        return a.x * b.y - a.y * b.x;
    }

    // A one-way line, oriented with the tile. Returns false if, after the
    // orientation, the side you'd stand on no longer faces up.
    bool orientedFloor(sf::Vector2f from, sf::Vector2f to, std::uint32_t value, float size, Segment& out)
    {
        sf::Vector2f mid = (from + to) * 0.5f;
        sf::Vector2f standSide = mid + sf::Vector2f(0.0f, -1.0f); // above the line, unoriented

        sf::Vector2f a = Tile::transform(from, value, size);
        sf::Vector2f b = Tile::transform(to, value, size);
        sf::Vector2f probe = Tile::transform(standSide, value, size);
        if (std::abs(b.x - a.x) < EPSILON)
            return false;
        if (a.x > b.x)
            std::swap(a, b);

        float lineY = a.y + (b.y - a.y) * ((probe.x - a.x) / (b.x - a.x));
        if (probe.y >= lineY)
            return false; // standing side faces down or sideways
        out.from = a;
        out.to = b;
        return true;
    }

    // The part of a size x size tile below the line through a and b (a.x < b.x),
    // as a convex polygon in tile-local coordinates (Sutherland-Hodgman clip).
    std::vector<sf::Vector2f> belowLine(sf::Vector2f a, sf::Vector2f b, float size)
    {
        if (a.x > b.x)
            std::swap(a, b);
        auto inside = [&](sf::Vector2f p) { return cross(b - a, p - a) >= -EPSILON; };
        auto intersect = [&](sf::Vector2f p, sf::Vector2f q)
        {
            float dp = cross(b - a, p - a);
            float dq = cross(b - a, q - a);
            float t = dp / (dp - dq);
            return p + (q - p) * t;
        };

        const std::vector<sf::Vector2f> square = { { 0, 0 }, { size, 0 }, { size, size }, { 0, size } };
        std::vector<sf::Vector2f> result;
        for (size_t i = 0; i < square.size(); ++i)
        {
            sf::Vector2f current = square[i];
            sf::Vector2f next = square[(i + 1) % square.size()];
            bool currentIn = inside(current);
            bool nextIn = inside(next);
            if (currentIn)
                result.push_back(current);
            if (currentIn != nextIn)
                result.push_back(intersect(current, next));
        }

        // Drop near-duplicate points (where the line passes through a corner).
        std::vector<sf::Vector2f> cleaned;
        for (const auto& point : result)
        {
            if (cleaned.empty() || std::abs(point.x - cleaned.back().x) > EPSILON ||
                std::abs(point.y - cleaned.back().y) > EPSILON)
                cleaned.push_back(point);
        }
        if (cleaned.size() > 1 && std::abs(cleaned.front().x - cleaned.back().x) <= EPSILON &&
            std::abs(cleaned.front().y - cleaned.back().y) <= EPSILON)
            cleaned.pop_back();
        return cleaned;
    }

    void addRectangles(Room& room, const TilemapLayer& layer, const std::vector<char>& solid, int& added)
    {
        const float size = static_cast<float>(layer.tileSize);
        struct Open { int column, width, row, height; };
        std::map<std::pair<int, int>, Open> open; // (column, width) -> rectangle still growing down

        auto close = [&](const Open& rect)
        {
            Solid* block = room.create<Solid>(&room);
            block->x = rect.column * size;
            block->y = rect.row * size;
            block->width = rect.width * size;
            block->height = rect.height * size;
            block->shape = CollisionShape::Rectangle;
            ++added;
        };

        for (int row = 0; row <= layer.rows; ++row)
        {
            std::map<std::pair<int, int>, Open> next;
            int column = 0;
            while (row < layer.rows && column < layer.columns)
            {
                if (!solid[static_cast<size_t>(row) * layer.columns + column])
                {
                    ++column;
                    continue;
                }
                int start = column;
                while (column < layer.columns && solid[static_cast<size_t>(row) * layer.columns + column])
                    ++column;
                std::pair<int, int> key(start, column - start);
                auto found = open.find(key);
                if (found != open.end())
                {
                    Open grown = found->second;
                    ++grown.height;
                    next[key] = grown;
                    open.erase(found);
                }
                else
                {
                    next[key] = { start, column - start, row, 1 };
                }
            }
            for (const auto& [key, rect] : open)
                close(rect);
            open = std::move(next);
        }
    }

    void addPolylines(Room& room, std::vector<Segment>& segments, int& added)
    {
        std::multimap<std::pair<long, long>, size_t> byStart;
        std::multimap<std::pair<long, long>, size_t> byEnd;
        for (size_t i = 0; i < segments.size(); ++i)
        {
            byStart.emplace(keyOf(segments[i].from), i);
            byEnd.emplace(keyOf(segments[i].to), i);
        }
        auto take = [&](std::multimap<std::pair<long, long>, size_t>& index, sf::Vector2f at) -> Segment*
        {
            auto range = index.equal_range(keyOf(at));
            for (auto it = range.first; it != range.second; ++it)
            {
                if (!segments[it->second].used)
                {
                    segments[it->second].used = true;
                    return &segments[it->second];
                }
            }
            return nullptr;
        };

        for (auto& seed : segments)
        {
            if (seed.used)
                continue;
            seed.used = true;
            std::vector<sf::Vector2f> points = { seed.from, seed.to };
            while (Segment* next = take(byStart, points.back()))
                points.push_back(next->to);
            while (Segment* previous = take(byEnd, points.front()))
                points.insert(points.begin(), previous->from);

            // Merge runs of collinear points (long flat floors become one edge).
            std::vector<sf::Vector2f> merged;
            for (const auto& point : points)
            {
                if (merged.size() >= 2 &&
                    std::abs(cross(merged.back() - merged[merged.size() - 2], point - merged.back())) < EPSILON)
                    merged.back() = point;
                else
                    merged.push_back(point);
            }

            Solid* line = room.create<Solid>(&room);
            line->shape = CollisionShape::Polyline;
            line->points = merged;
            line->x = merged.front().x;
            line->y = merged.front().y;
            ++added;
        }
    }
}

int buildTileCollision(Room& room, const TilemapLayer& layer, const TilesetInfo& tileset)
{
    const float size = static_cast<float>(layer.tileSize);
    std::vector<char> solid(static_cast<size_t>(layer.columns) * layer.rows, 0);
    std::vector<Segment> floors;
    int added = 0;

    for (int row = 0; row < layer.rows; ++row)
    {
        for (int column = 0; column < layer.columns; ++column)
        {
            std::uint32_t value = layer.at(column, row);
            if (Tile::isEmpty(value))
                continue;
            const TileBehavior& behavior = tileset.behavior(Tile::index(value));
            const sf::Vector2f origin(column * size, row * size);

            switch (behavior.kind)
            {
            case TileBehavior::Kind::None:
                break;

            case TileBehavior::Kind::Solid:
                solid[static_cast<size_t>(row) * layer.columns + column] = 1;
                break;

            case TileBehavior::Kind::Semisolid:
            {
                Segment segment;
                if (orientedFloor({ 0, 0 }, { size, 0 }, value, size, segment))
                    floors.push_back({ origin + segment.from, origin + segment.to });
                break;
            }

            case TileBehavior::Kind::Surface:
                if (!behavior.solid && !behavior.ceiling)
                {
                    Segment segment;
                    if (orientedFloor(behavior.from, behavior.to, value, size, segment))
                        floors.push_back({ origin + segment.from, origin + segment.to });
                }
                else
                {
                    // Above the line is below it with the tile turned over.
                    const auto turned = [&](sf::Vector2f point)
                    {
                        return behavior.ceiling ? sf::Vector2f(point.x, size - point.y) : point;
                    };
                    std::vector<sf::Vector2f> polygon = belowLine(turned(behavior.from), turned(behavior.to), size);
                    if (polygon.size() < 3)
                        break;
                    for (auto& point : polygon)
                        point = turned(point);
                    Solid* piece = room.create<Solid>(&room);
                    piece->shape = CollisionShape::Polygon;
                    for (const auto& point : polygon)
                        piece->points.push_back(origin + Tile::transform(point, value, size));
                    piece->x = piece->points.front().x;
                    piece->y = piece->points.front().y;
                    ++added;
                }
                break;
            }
        }
    }

    addRectangles(room, layer, solid, added);
    addPolylines(room, floors, added);
    return added;
}
