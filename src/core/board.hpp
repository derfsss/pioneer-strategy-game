// Board topology and generation. The topology (hexes, intersections, paths
// and their adjacency) is built from a list of land hex coordinates, so other
// layouts (larger islands, sea hexes, scenarios) only need a new description.
#pragma once
#include <cstdint>
#include <vector>

#include "core/rng.hpp"
#include "core/types.hpp"

namespace pio {

struct HexCoord {
    int q, r; // axial coordinates, pointy-top hexes
};

// What a layout puts on the board. The generator shuffles the pools.
struct BoardLayout {
    std::vector<HexCoord> land;
    std::vector<Terrain> terrainPool;   // one per land hex
    std::vector<int> numberPool;        // one per producing hex
    std::vector<int> harborPool;        // harbour kinds (0..4, kHarborAny)
    std::vector<int> harborSpacing;     // coastal-path gaps between harbours
    bool separateHotNumbers = true;     // no two 6/8 tokens next to each other
};

BoardLayout baseLayout();

struct Hex {
    HexCoord c;
    float x = 0, y = 0;           // centre, in hex-radius units
    Terrain terrain = Terrain::Desert;
    int number = 0;               // 0 = no token
    int verts[6]{};               // corner intersections, clockwise from top
    int edges[6]{};               // edge i joins verts[i] and verts[(i+1)%6]
};

struct Vertex {
    float x = 0, y = 0;
    std::vector<int> hexes;
    std::vector<int> edges;
    std::vector<int> adj;          // neighbouring intersections
    int harbor = -1;               // harbour kind, or -1
};

struct Edge {
    int v[2]{};
    std::vector<int> hexes;
};

struct Harbor {
    int kind = kHarborAny;
    int edge = -1;
    float x = 0, y = 0;            // where to draw it (out at sea)
};

struct Board {
    std::vector<Hex> hexes;
    std::vector<Vertex> verts;
    std::vector<Edge> edges;
    std::vector<Harbor> harbors;
    int desertHex = -1;

    int otherEnd(int e, int v) const { return edges[e].v[0] == v ? edges[e].v[1] : edges[e].v[0]; }
    int edgeBetween(int a, int b) const;
};

// Builds the topology only (terrain left as desert, no numbers or harbours).
Board buildTopology(const std::vector<HexCoord>& land);

// Builds a full random board from a layout: the set-up Pioneer used up to
// save version 3 (numbers shuffled until no 6 and 8 touch, harbours evenly
// spaced). Kept so older saves replay exactly.
Board generateBoard(const BoardLayout& layout, Rng& rng);

// The 2025 variable set-up: hexes shuffled; the number discs laid in their
// lettered order (A-R) round a spiral from a random corner, counterclockwise,
// skipping the desert; the six harbour frame pieces shuffled round the coast.
// Layouts other than a full hexagon fall back to generateBoard().
Board generateBoard2025(const BoardLayout& layout, Rng& rng);
// Step 3 of it: the discs A-R from outer-ring corner `corner` (0..5 = E, NE,
// NW, W, SW, SE), counterclockwise, skipping the desert. Exposed for tests.
void placeDiscs2025(Board& board, int corner);

// Pioneer's own preset maps for the base island: fixed boards (not copies of
// any printed map), each with starting settlements and roads for four seats.
struct PresetStart {
    int vertex = -1, edge = -1;
};
int presetMapCount();
Board presetBoard(int index);
// which: 0 = first settlement, 1 = second (the one that collects resources).
PresetStart presetStart(int index, int seat, int which);

} // namespace pio
