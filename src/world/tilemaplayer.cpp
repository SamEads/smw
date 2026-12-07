#include "tilemaplayer.h"

#include <algorithm>

#include "project.h"
#include "textures.h"
#include "tiles.h"

namespace
{
    // Tiles per chunk side; chunks outside the view aren't drawn.
    constexpr int CHUNK_TILES = 16;
}

TilemapLayer::TilemapLayer(Room* room, const TilesetInfo& tileset, const std::string& theme,
    int columns, int rows, std::vector<std::uint32_t> tiles, int tileSize)
    : GameObject(room), tilesetName(tileset.name), theme(theme), columns(columns), rows(rows),
      tileSize(tileSize), tiles(std::move(tiles)), texturePath(tileset.texturePath(theme))
{
    x = y = xPrevious = yPrevious = 0.0f;
    build(tileset.columns);
}

std::uint32_t TilemapLayer::at(int column, int row) const
{
    if (column < 0 || row < 0 || column >= columns || row >= rows)
        return 0;
    return tiles[static_cast<size_t>(row) * columns + column];
}

void TilemapLayer::build(int tilesetColumns)
{
    const float size = static_cast<float>(tileSize);
    // Destination corners of a tile, in the order the two triangles use them.
    const sf::Vector2f corners[6] = { { 0, 0 }, { size, 0 }, { size, size }, { 0, 0 }, { size, size }, { 0, size } };

    for (int chunkRow = 0; chunkRow < rows; chunkRow += CHUNK_TILES)
    {
        for (int chunkColumn = 0; chunkColumn < columns; chunkColumn += CHUNK_TILES)
        {
            Chunk chunk;
            chunk.bounds = sf::FloatRect({ chunkColumn * size, chunkRow * size }, { CHUNK_TILES * size, CHUNK_TILES * size });

            for (int row = chunkRow; row < std::min(rows, chunkRow + CHUNK_TILES); ++row)
            {
                for (int column = chunkColumn; column < std::min(columns, chunkColumn + CHUNK_TILES); ++column)
                {
                    std::uint32_t value = at(column, row);
                    if (Tile::isEmpty(value))
                        continue;

                    int index = Tile::index(value);
                    sf::Vector2f source(static_cast<float>(index % tilesetColumns) * size,
                        static_cast<float>(index / tilesetColumns) * size);
                    sf::Vector2f origin(column * size, row * size);

                    for (const sf::Vector2f& corner : corners)
                    {
                        sf::Vertex vertex;
                        vertex.position = origin + corner;
                        // The texel that lands on this corner once the tile is oriented.
                        vertex.texCoords = source + Tile::inverseTransform(corner, value, size);
                        chunk.vertices.append(vertex);
                    }
                }
            }

            if (chunk.vertices.getVertexCount() > 0)
                chunks.push_back(std::move(chunk));
        }
    }
}

void TilemapLayer::draw(sf::RenderTarget& target, float interp)
{
    const sf::View& view = target.getView();
    sf::FloatRect visible(view.getCenter() - view.getSize() / 2.0f, view.getSize());

    sf::RenderStates states;
    states.texture = &Textures::get(texturePath);
    for (const Chunk& chunk : chunks)
    {
        if (chunk.bounds.findIntersection(visible))
            target.draw(chunk.vertices, states);
    }
}
