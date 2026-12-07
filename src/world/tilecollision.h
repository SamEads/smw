#pragma once

class Room;
class TilemapLayer;
struct TilesetInfo;

// Adds the collision a tile layer's tile behaviors describe to the room, as
// Solids the physics already handles:
//   - solid tiles, merged into as few rectangles as possible;
//   - semisolid tops and one-way surfaces, chained into polylines wherever
//     neighbouring tiles' lines meet;
//   - solid surfaces (solid below a slope line), one polygon per tile.
// Each tile's orientation (mirror / flip / rotate) applies to its collision.
// A one-way line that ends up not facing upward (e.g. rotated onto its side)
// can't be stood on, so it produces nothing.
// Returns the number of Solids added.
int buildTileCollision(Room& room, const TilemapLayer& layer, const TilesetInfo& tileset);
