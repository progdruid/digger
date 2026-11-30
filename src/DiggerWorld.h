#pragma once
#include <common.hpp>
#include <memory>
#include <vector>

#include "BeMesh.h"
#include "include-glm.h"

// convex planar polygon, vertices in winding order.
using DiggerPolygon = std::vector<glm::vec3>;

// result struct. a polygon split by a plane.
struct DiggerPolygonCut {
    DiggerPolygon Back;
    DiggerPolygon Front;
};

// axis-aligned bounding box.
struct DiggerBounds {
    glm::vec3 Min;
    glm::vec3 Max;
};

// a plane: dot(Normal, p) = Offset.
struct DiggerPlane {
    glm::vec3 Normal;
    float Offset;
};

// surface triangle.
struct DiggerTriangle {
    glm::vec3 Pos0;
    glm::vec3 Pos1;
    glm::vec3 Pos2;
};

// convex digging shape.
// planes face outward (inside then means behind all planes).
// polygons face inward, since they become the walls of the cavity.
struct DiggerBrush {
    std::vector<DiggerPlane> Planes;
    std::vector<DiggerPolygon> Polygons;
    DiggerBounds Bounds;
};

// air = cell fully dug out, nothing left in it.
enum class DiggerCellState { Solid, Air };

// the contents of one grid cell
struct DiggerCell {
    DiggerCellState State;
    std::vector<DiggerTriangle> Triangles;
};

// one grid vertex. indicates whether that point is inside rock.
// NextIsRock buffers the new state so that all corner states can be simultaneously swapped.
struct DiggerCorner {
    bool IsRock;
    bool NextIsRock;
};

struct DiggerWorldSettings {
    glm::ivec3 Dimensions; // cell count along each axis
    float CellWorldSize;   // cell edge length in world units
};

class DiggerWorld {
    hide
    static constexpr float Eps = 1e-5f;           // tolerance for floating point comparisons
    static constexpr float CellShift = Eps * 2.f; // tiny grid offset, so geometry on a cell boundary lands into one cell

    // 3d grid of cells and their corners, as flat arrays
    std::vector<DiggerCell> _cells;
    std::vector<DiggerCorner> _corners;
    DiggerWorldSettings _settings;
    DiggerBrush _defaultBrush; // centred at the origin, then copied and moved to the dig position on each dig

    expose explicit DiggerWorld(DiggerWorldSettings settings);
    hide   auto Init () -> void;
    expose ~DiggerWorld();

    expose
    // removes the rock inside the brush placed at worldPos.
    auto Dig(glm::vec3 worldPos) -> void;
    // gathers the triangles of all cells into one mesh.
    auto GetMeshData() -> std::shared_ptr<BeMeshData>;
    
    hide
    // grid access by integer coordinates.
    auto GetCell (const glm::ivec3& p) -> DiggerCell&;
    auto GetCorner (const glm::ivec3& p) -> DiggerCorner&;

    // geometry helpers.
    static auto TestInsideBrush (const DiggerBrush& brush, const glm::vec3 localPoint) -> bool;
    // appends the polygon as triangles to the list, skipping degenerate ones.
    static auto FanTriangulate (std::vector<DiggerTriangle>& triangles, const DiggerPolygon& polygon) -> void;
    // splits a polygon in two by a plane. vertices on the plane go into both halves.
    static auto CutPolygon (const DiggerPolygon& polygon, const DiggerPlane& plane) -> DiggerPolygonCut;
    // cuts every polygon by the plane. polygons lying in the plane are kept whole.
    static auto SplitPolygons (const std::vector<DiggerPolygon>& polygons, const DiggerPlane& plane) -> std::vector<DiggerPolygon>;
    // test if a line segment pesses through triangle's plane
    static auto TestSegmentTriangle (const glm::vec3& start, const glm::vec3& end, const DiggerTriangle& triangle, const DiggerPlane& plane) -> bool;
    static auto GetPolygonCenter (const DiggerPolygon& polygon) -> glm::vec3;
    static auto GetPlaneSignedDistance(const DiggerPlane& plane, const glm::vec3& pos) -> float;
    static auto TestBoundsOverlap (const DiggerBounds& a, const DiggerBounds b) -> bool;
    static auto ComputeBounds(const DiggerPolygon& polygon) -> DiggerBounds;
    static auto MakeSphereBrush(float radius, uint32_t rings, uint32_t segments) -> DiggerBrush;
};
