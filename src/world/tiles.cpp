#include "tiles.h"

namespace Tile
{
    sf::Vector2f transform(sf::Vector2f point, std::uint32_t value, float size)
    {
        if (value & ROTATE)
            point = { size - point.y, point.x }; // 90 degrees clockwise (y points down)
        if (value & MIRROR)
            point.x = size - point.x;
        if (value & FLIP)
            point.y = size - point.y;
        return point;
    }

    sf::Vector2f inverseTransform(sf::Vector2f point, std::uint32_t value, float size)
    {
        if (value & FLIP)
            point.y = size - point.y;
        if (value & MIRROR)
            point.x = size - point.x;
        if (value & ROTATE)
            point = { point.y, size - point.x }; // 90 degrees counter-clockwise
        return point;
    }
}
