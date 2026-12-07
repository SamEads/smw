#pragma once

#include <SFML/System/Vector2.hpp>

#include <cstdint>

// A tile as stored in a level file: 0 is empty, otherwise the low bits hold
// (tile index + 1) and the high bits hold GameMaker-style orientation flags.
// The flags are applied in this order: rotate, then mirror, then flip. All 8
// orientations of a square tile can be expressed.
namespace Tile
{
    constexpr std::uint32_t INDEX_MASK = 0x0FFFFFFFu;
    constexpr std::uint32_t MIRROR = 0x10000000u; // flip horizontally
    constexpr std::uint32_t FLIP = 0x20000000u;   // flip vertically
    constexpr std::uint32_t ROTATE = 0x40000000u; // rotate 90 degrees clockwise
    constexpr std::uint32_t ORIENTATION_MASK = MIRROR | FLIP | ROTATE;

    inline bool isEmpty(std::uint32_t value) { return (value & INDEX_MASK) == 0; }
    // Index into the tileset, or -1 for an empty tile.
    inline int index(std::uint32_t value) { return static_cast<int>(value & INDEX_MASK) - 1; }
    inline std::uint32_t make(int index, std::uint32_t orientation = 0)
    {
        return (static_cast<std::uint32_t>(index + 1) & INDEX_MASK) | (orientation & ORIENTATION_MASK);
    }

    // Where a point in the source tile (tile-local, 0..size) ends up once the
    // tile's orientation is applied.
    sf::Vector2f transform(sf::Vector2f point, std::uint32_t value, float size);
    // The inverse: which source point a point of the placed tile comes from.
    sf::Vector2f inverseTransform(sf::Vector2f point, std::uint32_t value, float size);
}
