#pragma once
#include <common.hpp>
#include <memory>
#include <vector>

#include "BeMesh.h"
#include "include-glm.h"

using DiggerPolygon = std::vector<glm::vec3>;

struct DiggerPolygonCut {
    DiggerPolygon Back;
    DiggerPolygon Front;
};

struct DiggerBounds {
    glm::vec3 Min;
    glm::vec3 Max;
};

struct DiggerPlane {
    glm::vec3 Normal;
    float Offset;
};

struct DiggerTriangle { // maybe i dont need this, idk
    glm::vec3 Pos0;
    glm::vec3 Pos1;
    glm::vec3 Pos2;
};

struct DiggerBrush {
    std::vector<DiggerPlane> Planes;
    std::vector<DiggerPolygon> Polygons;
    DiggerBounds Bounds;
};

enum class DiggerCellState { Solid, Air };

struct DiggerCell {
    DiggerCellState State;
    std::vector<DiggerTriangle> Triangles;
};

struct DiggerCorner {
    bool IsRock;
    bool NextIsRock;
};

struct DiggerWorldSettings {
    glm::ivec3 Dimensions;
    float CellWorldSize;
};

class DiggerWorld {
    hide
    static constexpr float Eps = 1e-5f;
    static constexpr float CellShift = Eps * 2.f;
    
    // 3d grid of cells 
    std::vector<DiggerCell> _cells;
    std::vector<DiggerCorner> _corners;
    DiggerWorldSettings _settings;
    DiggerBrush _defaultBrush;
    
    expose explicit DiggerWorld(DiggerWorldSettings settings);
    hide   auto Init () -> void;
    expose ~DiggerWorld();
    
    expose
    auto Dig(glm::vec3 worldPos) -> void;
    auto GetMeshData() -> std::shared_ptr<BeMeshData>;
    
    hide
    auto GetCell (const glm::ivec3& p) -> DiggerCell&;
    auto GetCorner (const glm::ivec3& p) -> DiggerCorner&;
    static auto TestInsideBrush (const DiggerBrush& brush, const glm::vec3 localPoint) -> bool;
    static auto FanTriangulate (std::vector<DiggerTriangle>& triangles, const DiggerPolygon& polygon) -> void;
    static auto CutPolygon (const DiggerPolygon& polygon, const DiggerPlane& plane) -> DiggerPolygonCut;
    static auto SplitPolygons (const std::vector<DiggerPolygon>& polygons, const DiggerPlane& plane) -> std::vector<DiggerPolygon>;
    static auto TestSegmentTriangle (const glm::vec3& start, const glm::vec3& end, const DiggerTriangle& triangle, const DiggerPlane& plane) -> bool;
    static auto GetPolygonCenter (const DiggerPolygon& polygon) -> glm::vec3;
    static auto GetPlaneSignedDistance(const DiggerPlane& plane, const glm::vec3& pos) -> float;
    static auto TestBoundsOverlap (const DiggerBounds& a, const DiggerBounds b) -> bool;
    static auto ComputeBounds(const DiggerPolygon& polygon) -> DiggerBounds;
    static auto MakeSphereBrush(float radius, uint32_t rings, uint32_t segments) -> DiggerBrush;
};
