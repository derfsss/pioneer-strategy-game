#include "core/board.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <utility>

namespace pio {

namespace {
constexpr float kSqrt3 = 1.7320508f;
constexpr float kPi = 3.14159265f;

// Coastal paths in order round the island.
std::vector<int> coastInOrder(const Board& B) {
    std::vector<int> coast;
    for (size_t e = 0; e < B.edges.size(); ++e)
        if (B.edges[e].hexes.size() == 1) coast.push_back(static_cast<int>(e));
    auto mid = [&](int e, float& x, float& y) {
        x = (B.verts[B.edges[e].v[0]].x + B.verts[B.edges[e].v[1]].x) * 0.5f;
        y = (B.verts[B.edges[e].v[0]].y + B.verts[B.edges[e].v[1]].y) * 0.5f;
    };
    std::sort(coast.begin(), coast.end(), [&](int a, int b) {
        float ax, ay, bx, by;
        mid(a, ax, ay);
        mid(b, bx, by);
        return std::atan2(ay, ax) < std::atan2(by, bx);
    });
    return coast;
}

// A harbour on coastal path e, drawn out at sea.
void addHarbor(Board& B, int e, int kind) {
    Harbor h;
    h.kind = kind;
    h.edge = e;
    float mx = (B.verts[B.edges[e].v[0]].x + B.verts[B.edges[e].v[1]].x) * 0.5f;
    float my = (B.verts[B.edges[e].v[0]].y + B.verts[B.edges[e].v[1]].y) * 0.5f;
    const Hex& hx = B.hexes[B.edges[e].hexes[0]];
    float dx = mx - hx.x, dy = my - hx.y, len = std::sqrt(dx * dx + dy * dy);
    h.x = mx + dx / len * 0.55f;
    h.y = my + dy / len * 0.55f;
    B.harbors.push_back(h);
    for (int v : B.edges[e].v) B.verts[v].harbor = h.kind;
}

bool neighbours(HexCoord a, HexCoord b) {
    int dq = a.q - b.q, dr = a.r - b.r;
    int ds = -dq - dr;
    return std::max({std::abs(dq), std::abs(dr), std::abs(ds)}) == 1;
}
} // namespace

BoardLayout baseLayout() {
    BoardLayout L;
    for (int r = -2; r <= 2; ++r)
        for (int q = -2; q <= 2; ++q)
            if (std::abs(q + r) <= 2) L.land.push_back({q, r});
    auto addN = [&](Terrain t, int n) {
        for (int i = 0; i < n; ++i) L.terrainPool.push_back(t);
    };
    addN(Terrain::Hills, 3);
    addN(Terrain::Forest, 4);
    addN(Terrain::Pasture, 4);
    addN(Terrain::Fields, 4);
    addN(Terrain::Mountains, 3);
    addN(Terrain::Desert, 1);
    L.numberPool = {2, 3, 3, 4, 4, 5, 5, 6, 6, 8, 8, 9, 9, 10, 10, 11, 11, 12};
    L.harborPool = {kHarborAny, kHarborAny, kHarborAny, kHarborAny, 0, 1, 2, 3, 4};
    L.harborSpacing = {3, 3, 4, 3, 3, 4, 3, 3, 4};
    return L;
}

int Board::edgeBetween(int a, int b) const {
    for (int e : verts[a].edges)
        if (otherEnd(e, a) == b) return e;
    return -1;
}

Board buildTopology(const std::vector<HexCoord>& land) {
    Board B;
    std::map<std::pair<int, int>, int> vertAt;
    std::map<std::pair<int, int>, int> edgeAt;
    auto key = [](float x, float y) {
        return std::make_pair(static_cast<int>(std::lround(x * 1000)), static_cast<int>(std::lround(y * 1000)));
    };
    for (HexCoord c : land) {
        Hex h;
        h.c = c;
        h.x = kSqrt3 * (c.q + c.r * 0.5f);
        h.y = 1.5f * c.r;
        const int hi = static_cast<int>(B.hexes.size());
        for (int i = 0; i < 6; ++i) {
            float a = (-90.0f + 60.0f * i) * kPi / 180.0f;
            float vx = h.x + std::cos(a), vy = h.y + std::sin(a);
            auto k = key(vx, vy);
            auto it = vertAt.find(k);
            int vi;
            if (it == vertAt.end()) {
                vi = static_cast<int>(B.verts.size());
                Vertex v;
                v.x = vx;
                v.y = vy;
                B.verts.push_back(v);
                vertAt[k] = vi;
            } else {
                vi = it->second;
            }
            h.verts[i] = vi;
            B.verts[vi].hexes.push_back(hi);
        }
        for (int i = 0; i < 6; ++i) {
            int a = h.verts[i], b = h.verts[(i + 1) % 6];
            auto k = std::make_pair(std::min(a, b), std::max(a, b));
            auto it = edgeAt.find(k);
            int ei;
            if (it == edgeAt.end()) {
                ei = static_cast<int>(B.edges.size());
                Edge e;
                e.v[0] = a;
                e.v[1] = b;
                B.edges.push_back(e);
                edgeAt[k] = ei;
                B.verts[a].edges.push_back(ei);
                B.verts[b].edges.push_back(ei);
                B.verts[a].adj.push_back(b);
                B.verts[b].adj.push_back(a);
            } else {
                ei = it->second;
            }
            h.edges[i] = ei;
            B.edges[ei].hexes.push_back(hi);
        }
        B.hexes.push_back(h);
    }
    return B;
}

Board generateBoard(const BoardLayout& L, Rng& rng) {
    Board B = buildTopology(L.land);

    std::vector<Terrain> terr = L.terrainPool;
    rng.shuffle(terr);
    for (size_t i = 0; i < B.hexes.size() && i < terr.size(); ++i) {
        B.hexes[i].terrain = terr[i];
        if (terr[i] == Terrain::Desert && B.desertHex < 0) B.desertHex = static_cast<int>(i);
    }

    // Number tokens: random order, re-dealt until no two 6/8 are adjacent
    // (the fully random set-up described in the 2020 almanac).
    std::vector<int> producing;
    for (size_t i = 0; i < B.hexes.size(); ++i)
        if (terrainResource(B.hexes[i].terrain) >= 0) producing.push_back(static_cast<int>(i));
    std::vector<int> nums = L.numberPool;
    for (int attempt = 0; attempt < 10000; ++attempt) {
        rng.shuffle(nums);
        bool ok = true;
        if (L.separateHotNumbers) {
            for (size_t a = 0; a < producing.size() && ok; ++a)
                for (size_t b = a + 1; b < producing.size() && ok; ++b) {
                    if (a >= nums.size() || b >= nums.size()) continue;
                    bool hotA = nums[a] == 6 || nums[a] == 8, hotB = nums[b] == 6 || nums[b] == 8;
                    if (hotA && hotB && neighbours(B.hexes[producing[a]].c, B.hexes[producing[b]].c)) ok = false;
                }
        }
        if (ok) break;
    }
    for (size_t i = 0; i < producing.size() && i < nums.size(); ++i) B.hexes[producing[i]].number = nums[i];

    // Harbours on coastal paths, evenly spaced from a random start.
    std::vector<int> coast = coastInOrder(B);
    if (!coast.empty() && !L.harborPool.empty()) {
        std::vector<int> kinds = L.harborPool;
        rng.shuffle(kinds);
        int pos = rng.below(static_cast<int>(coast.size()));
        for (size_t i = 0; i < kinds.size(); ++i) {
            addHarbor(B, coast[static_cast<size_t>(pos) % coast.size()], kinds[i]);
            pos += L.harborSpacing.empty() ? 3 : L.harborSpacing[i % L.harborSpacing.size()];
        }
    }
    return B;
}

namespace {
// The number discs in their lettered order, A to R (from the 2025 rulebook's
// variable set-up example, which shows the same board lettered and numbered).
constexpr int kDiscOrder[] = {5, 2, 6, 3, 8, 10, 9, 12, 11, 4, 8, 10, 9, 4, 5, 6, 3, 11};

// Axial directions in counterclockwise order as drawn (y grows downwards):
// E, NE, NW, W, SW, SE.
constexpr int kDir[6][2] = {{1, 0}, {1, -1}, {0, -1}, {-1, 0}, {-1, 1}, {0, 1}};

// The spiral the discs follow: from corner `corner` of the outer ring,
// counterclockwise round each ring in turn, then the centre. Integer
// arithmetic only, so it is the same on every platform.
std::vector<HexCoord> spiralOrder(int radius, int corner) {
    std::vector<HexCoord> out;
    for (int k = radius; k >= 1; --k) {
        int q = kDir[corner][0] * k, r = kDir[corner][1] * k;
        for (int side = 0; side < 6; ++side)
            for (int t = 0; t < k; ++t) {
                out.push_back({q, r});
                q += kDir[(corner + 2 + side) % 6][0];
                r += kDir[(corner + 2 + side) % 6][1];
            }
    }
    out.push_back({0, 0});
    return out;
}

// The harbours printed on each of the six frame pieces (2025 rulebook, page 3).
// A piece with one harbour has it mid-side; with two, they sit either side of
// the middle (the art is too small to place them more exactly).
const std::vector<std::vector<int>> kFramePieces = {
    {kHarborAny}, {int(Res::Lumber)}, {int(Res::Wool), kHarborAny},
    {int(Res::Brick), kHarborAny}, {int(Res::Ore)}, {int(Res::Grain), kHarborAny},
};

int hexRadius(const std::vector<HexCoord>& land) {
    int R = 0;
    for (HexCoord c : land) R = std::max({R, std::abs(c.q), std::abs(c.r), std::abs(c.q + c.r)});
    return R;
}
} // namespace

Board generateBoard2025(const BoardLayout& L, Rng& rng) {
    const int R = hexRadius(L.land);
    const size_t fullHexagon = static_cast<size_t>(3 * R * (R + 1) + 1);
    if (R != 2 || L.land.size() != fullHexagon || L.numberPool.size() != std::size(kDiscOrder))
        return generateBoard(L, rng);
    Board B = buildTopology(L.land);

    // 1-2. Shuffle the frame pieces and the hexes.
    std::vector<std::vector<int>> pieces = kFramePieces;
    rng.shuffle(pieces);
    std::vector<Terrain> terr = L.terrainPool;
    rng.shuffle(terr);
    for (size_t i = 0; i < B.hexes.size() && i < terr.size(); ++i) {
        B.hexes[i].terrain = terr[i];
        if (terr[i] == Terrain::Desert && B.desertHex < 0) B.desertHex = static_cast<int>(i);
    }

    // 3. The discs, A to R, round the spiral from a random corner, skipping the desert.
    placeDiscs2025(B, rng.below(6));

    // Harbours: one frame piece per side of the island, 5 coastal paths each.
    std::vector<int> coast = coastInOrder(B);
    if (coast.size() == 30)
        for (int side = 0; side < 6; ++side) {
            const std::vector<int>& kinds = pieces[static_cast<size_t>(side)];
            if (kinds.size() == 1) addHarbor(B, coast[static_cast<size_t>(side * 5 + 2)], kinds[0]);
            else
                for (size_t k = 0; k < kinds.size(); ++k)
                    addHarbor(B, coast[static_cast<size_t>(side * 5 + 1 + 2 * static_cast<int>(k))], kinds[k]);
        }
    return B;
}

void placeDiscs2025(Board& B, int corner) {
    std::map<std::pair<int, int>, int> at;
    for (size_t i = 0; i < B.hexes.size(); ++i) at[{B.hexes[i].c.q, B.hexes[i].c.r}] = static_cast<int>(i);
    size_t disc = 0;
    for (HexCoord c : spiralOrder(hexRadius([&] {
             std::vector<HexCoord> v;
             for (const Hex& h : B.hexes) v.push_back(h.c);
             return v;
         }()), corner)) {
        auto it = at.find({c.q, c.r});
        if (it == at.end()) continue;
        Hex& h = B.hexes[static_cast<size_t>(it->second)];
        h.number = 0;
        if (terrainResource(h.terrain) < 0) continue;
        if (disc < std::size(kDiscOrder)) h.number = kDiscOrder[disc++];
    }
}

// ---------------------------------------------------------------- presets ---

namespace {
struct PresetData {
    std::uint8_t terrain[19]; // Terrain, by hex index
    std::uint8_t number[19];  // 0 = none
    int harbor[9][2];         // coastal path, kind
    int start[4][2][2];       // seat, first/second, {intersection, path}
};
#include "core/presets.inc"
} // namespace

int presetMapCount() { return static_cast<int>(std::size(kPresets)); }

Board presetBoard(int index) {
    const PresetData& P = kPresets[static_cast<size_t>(index) % std::size(kPresets)];
    Board B = buildTopology(baseLayout().land);
    for (size_t i = 0; i < B.hexes.size() && i < 19; ++i) {
        B.hexes[i].terrain = static_cast<Terrain>(P.terrain[i]);
        B.hexes[i].number = P.number[i];
        if (B.hexes[i].terrain == Terrain::Desert && B.desertHex < 0) B.desertHex = static_cast<int>(i);
    }
    for (const auto& h : P.harbor) addHarbor(B, h[0], h[1]);
    return B;
}

PresetStart presetStart(int index, int seat, int which) {
    const PresetData& P = kPresets[static_cast<size_t>(index) % std::size(kPresets)];
    PresetStart s;
    s.vertex = P.start[seat][which][0];
    s.edge = P.start[seat][which][1];
    return s;
}

} // namespace pio
