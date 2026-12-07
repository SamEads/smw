#pragma once

#include "gameobject.h"

#include <SFML/Graphics.hpp>

#include <cstdint>
#include <string>
#include <vector>

struct TilesetInfo;

// One tile layer of a level: a grid of tile values (see tiles.h) drawn from
// one tileset in one theme.
class TilemapLayer : public GameObject
{
public:
    TilemapLayer(Room* room, const TilesetInfo& tileset, const std::string& theme,
        int columns, int rows, std::vector<std::uint32_t> tiles, int tileSize);

public:
    const std::string tilesetName;
    const std::string theme;
    const int columns;
    const int rows;
    const int tileSize;

    std::uint32_t at(int column, int row) const;
    void draw(sf::RenderTarget& target, float interp) override;

private:
    struct Chunk
    {
        sf::FloatRect bounds;
        sf::VertexArray vertices{ sf::PrimitiveType::Triangles };
    };

    std::vector<std::uint32_t> tiles;
    std::string texturePath;
    std::vector<Chunk> chunks;

    void build(int tilesetColumns);
};
