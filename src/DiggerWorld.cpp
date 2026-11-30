#include "DiggerWorld.h"
#include <array>
#include <cmath>
#include <limits>
#include <include-libassert.h>

#include "BeMeshPrimitives.h"


DiggerWorld::DiggerWorld(DiggerWorldSettings settings) 
: _settings(settings) {
    Init();
}

auto DiggerWorld::Init() -> void {
    const auto cellCount = _settings.Dimensions.x * _settings.Dimensions.y * _settings.Dimensions.z;
    const auto cornerCount = (_settings.Dimensions.x + 1) * (_settings.Dimensions.y + 1) * (_settings.Dimensions.z + 1);
    _cells.resize(cellCount, { .State = DiggerCellState::Solid });
    _corners.resize(cornerCount, { .IsRock = true, .NextIsRock = true });
    
    _defaultBrush = MakeSphereBrush(0.5f, 6, 12);
}



DiggerWorld::~DiggerWorld() {}


// outline:
//  1. move a copy of the brush to worldPos.
//  2. for each non-air cell the brush overlaps:
//     a. mark corners inside the brush as air (in NextIsRock).
//     b. if all 8 corners are inside, the cell becomes air.
//     c. otherwise, clip the brush faces to the cell, then split the brush faces and the
//        cell's old triangles by each other's planes, so no fragment crosses another.
//     d. keep old fragments outside the brush (surviving surface) and brush fragments
//        inside rock (the new cavity walls).
//  3. commit NextIsRock into IsRock for all corners.
auto DiggerWorld::Dig(glm::vec3 worldPos) -> void {
    // step 1.
    auto brush = _defaultBrush;
    brush.Bounds.Min += worldPos;
    brush.Bounds.Max += worldPos;
    for (auto& poly : brush.Polygons)
    for (auto& point : poly) {
        point += worldPos;
    }
    for (auto & plane : brush.Planes) {
        plane.Offset += glm::dot(plane.Normal, worldPos);
    }
    
    // step 2. range of cells that are overlapped by the brush bounds.
    // everything is shifted by CellShift to handle the geometry that is on the edge of cells correctly.
    const glm::ivec3 lo = glm::clamp(
        glm::ivec3(glm::floor((brush.Bounds.Min + CellShift) / _settings.CellWorldSize)), 
        glm::ivec3(0), 
        _settings.Dimensions - 1
    ); 
    const glm::ivec3 hi = glm::clamp(
        glm::ivec3(glm::floor((brush.Bounds.Max + CellShift) / _settings.CellWorldSize)), 
        glm::ivec3(0), 
        _settings.Dimensions - 1
    ); 
    
    for (int x = lo.x; x <= hi.x; ++x)
    for (int y = lo.y; y <= hi.y; ++y)
    for (int z = lo.z; z <= hi.z; ++z) {
        glm::ivec3 gridPos(x, y, z);
        auto& cell = GetCell(gridPos);
        if (cell.State == DiggerCellState::Air) { continue;}
        
        // step 2a. test the cell's 8 corners against the brush.
        const auto min = glm::vec3(gridPos) * _settings.CellWorldSize - CellShift;
        const auto max = min + _settings.CellWorldSize;
        static constexpr std::array<glm::ivec3, 8> corners {{
            {0, 0, 0},{0, 0, 1},
            {1, 0, 0},{1, 0, 1},
            {0, 1, 0},{0, 1, 1},
            {1, 1, 0},{1, 1, 1}
        }};
        bool isCellInside = true;
        for (const auto & corner : corners) {
            const bool isCornerInside = TestInsideBrush(brush, min + glm::vec3(corner) * _settings.CellWorldSize);
            isCellInside &= isCornerInside;
            if (isCornerInside) {
                GetCorner(gridPos + corner).NextIsRock = false;
            }
        } 
        
        // step 2b.
        if (isCellInside) {
            cell.Triangles.clear();
            cell.State = DiggerCellState::Air;
            continue;
        }
        
        // step 2c. clip the brush faces to the cell box and keep the inside part of each.
        // also prepare for later
        std::vector<std::vector<DiggerPolygon>> newLists;
        std::vector<DiggerPlane> newPlanes;
        std::vector<DiggerBounds> newBounds;
        for (size_t i = 0; i < brush.Polygons.size(); ++i) {
            DiggerPolygon res = brush.Polygons[i];
            res = CutPolygon(res, DiggerPlane{ .Normal = {-1.0f, 0.0f, 0.0f}, .Offset =-min.x }).Back; if (res.size() < 3) { continue; }
            res = CutPolygon(res, DiggerPlane{ .Normal = {+1.0f, 0.0f, 0.0f}, .Offset = max.x }).Back; if (res.size() < 3) { continue; }
            res = CutPolygon(res, DiggerPlane{ .Normal = { 0.0f,-1.0f, 0.0f}, .Offset =-min.y }).Back; if (res.size() < 3) { continue; }
            res = CutPolygon(res, DiggerPlane{ .Normal = { 0.0f,+1.0f, 0.0f}, .Offset = max.y }).Back; if (res.size() < 3) { continue; }
            res = CutPolygon(res, DiggerPlane{ .Normal = { 0.0f, 0.0f,-1.0f}, .Offset =-min.z }).Back; if (res.size() < 3) { continue; }
            res = CutPolygon(res, DiggerPlane{ .Normal = { 0.0f, 0.0f,+1.0f}, .Offset = max.z }).Back; if (res.size() < 3) { continue; }
            newBounds.push_back(ComputeBounds(res));
            newPlanes.push_back(brush.Planes[i]);
            newLists.push_back({ res });
        }

        // prepare the cell's old existing triangles the same way
        std::vector<std::vector<DiggerPolygon>> oldLists;
        std::vector<DiggerPlane> oldPlanes;
        std::vector<DiggerBounds> oldBounds;
        for (const auto& triangle : cell.Triangles) {
            const DiggerPolygon polygon { triangle.Pos0, triangle.Pos1, triangle.Pos2 };
            const glm::vec3 normal = glm::normalize(glm::cross(triangle.Pos1 - triangle.Pos0, triangle.Pos2 - triangle.Pos0));
            oldBounds.push_back(ComputeBounds(polygon));
            oldPlanes.push_back({ .Normal = normal, .Offset = glm::dot(normal, triangle.Pos0) });
            oldLists.push_back({ polygon });
        }

        // split each other.
        // pairs with non-overlapping bounds are skipped.
        for (size_t p = 0; p < newLists.size(); ++p)
        for (size_t t = 0; t < oldLists.size(); ++t) {
            if (!TestBoundsOverlap(newBounds[p], oldBounds[t])) {
                continue;
            }
            newLists[p] = SplitPolygons(newLists[p], oldPlanes[t]);
            oldLists[t] = SplitPolygons(oldLists[t], newPlanes[p]);
        }

        // step 2d. fragments no longer cross each other, so testing a single point 
        // (the centre) is enough to classify a whole fragment.
        std::vector<DiggerTriangle> triangles;
        // old surface survives only outside the brush.
        for (const auto& list : oldLists)
        for (const auto& polygon : list) {
            if (!TestInsideBrush(brush, GetPolygonCenter(polygon))) {
                FanTriangulate(triangles, polygon);
            }
        }
        // brush fragments are kept only if they're inside the rock.
        // raycast to the nearest corner and count how many triangle intersection
        // count and corner state decides if its rock/air
        for (const auto& list : newLists)
        for (const auto& polygon : list) {
            const glm::vec3 center = GetPolygonCenter(polygon);
            const glm::ivec3 nearestCorner = glm::ivec3(glm::round(center / _settings.CellWorldSize));
            const glm::vec3 cornerPos = glm::vec3(nearestCorner) * _settings.CellWorldSize - CellShift;

            uint32_t crossingCount = 0;
            for (size_t t = 0; t < cell.Triangles.size(); ++t) {
                if (TestSegmentTriangle(center, cornerPos, cell.Triangles[t], oldPlanes[t])) {
                    crossingCount++;
                }
            }

            const bool isCornerRock = GetCorner(nearestCorner).IsRock;
            const bool isRock = isCornerRock != (crossingCount % 2 == 1);
            if (isRock) {
                FanTriangulate(triangles, polygon);
            }
        }
        cell.Triangles = std::move(triangles);
    }

    // step 3. commit the new corner states.
    for (int x = 0; x < _settings.Dimensions.x + 1; ++x)
    for (int y = 0; y < _settings.Dimensions.y + 1; ++y)
    for (int z = 0; z < _settings.Dimensions.z + 1; ++z) {
        glm::ivec3 gridPos(x, y, z);
        auto & corner = GetCorner(gridPos);
        corner.IsRock = corner.NextIsRock;
    }
    
}

auto DiggerWorld::GetMeshData() -> std::shared_ptr<BeMeshData> {
    const auto meshData = std::make_shared<BeMeshData>();
    for (int x = 0; x < _settings.Dimensions.x; ++x) 
    for (int y = 0; y < _settings.Dimensions.y; ++y)
    for (int z = 0; z < _settings.Dimensions.z; ++z) {
        glm::ivec3 gridPos(x, y, z);
        const auto& cell = GetCell(gridPos);
        for (const auto & triangle : cell.Triangles) {
            glm::vec3 normal = glm::normalize(glm::cross(triangle.Pos1 - triangle.Pos0, triangle.Pos2 - triangle.Pos0));
            const size_t baseVertexCount = meshData->Vertices.size();
            meshData->Vertices.emplace_back(triangle.Pos0, normal);
            meshData->Vertices.emplace_back(triangle.Pos1, normal);
            meshData->Vertices.emplace_back(triangle.Pos2, normal);
            meshData->Indices.push_back(baseVertexCount);
            meshData->Indices.push_back(baseVertexCount + 1);
            meshData->Indices.push_back(baseVertexCount + 2);
        }
    }
    meshData->Submeshes.push_back(BeSubmesh { 
        .IndexCount = static_cast<uint32_t>(meshData->Indices.size()), 
        .StartIndexLocation = 0,
        .BaseVertexLocation = 0,
    });
    return meshData;
}

auto DiggerWorld::GetCell(const glm::ivec3& p) -> DiggerCell& {
    return _cells[p.x + p.y * _settings.Dimensions.x + p.z * _settings.Dimensions.x * _settings.Dimensions.y];
}
auto DiggerWorld::GetCorner(const glm::ivec3& p) -> DiggerCorner& {
    return _corners[p.x + p.y * (_settings.Dimensions.x + 1) + p.z * (_settings.Dimensions.x + 1) * (_settings.Dimensions.y + 1)];
}


auto DiggerWorld::TestInsideBrush(const DiggerBrush& brush, const glm::vec3 localPoint) -> bool {
    size_t insideCount = 0;
    for (const auto& plane : brush.Planes) {
        if (glm::dot(plane.Normal, localPoint) - plane.Offset < 0) {
            insideCount++;
        }
    }
    return insideCount == brush.Planes.size();
}

auto DiggerWorld::FanTriangulate(std::vector<DiggerTriangle>& triangles, const DiggerPolygon& polygon) -> void {
    be_assert(polygon.size() >= 3);
    const auto& pivot = polygon[0];
    for (size_t i = 1; i < polygon.size() - 1; ++i) {
        const float crossLength = glm::length(glm::cross(polygon[i] - pivot, polygon[i + 1] - pivot));
        if (crossLength < Eps * Eps) {
            continue;
        }
        triangles.emplace_back(pivot, polygon[i], polygon[i + 1]);
    }
}

auto DiggerWorld::SplitPolygons(const std::vector<DiggerPolygon>& polygons, const DiggerPlane& plane) -> std::vector<DiggerPolygon> {
    std::vector<DiggerPolygon> result;
    result.reserve(polygons.size() + 1);
    for (const auto& polygon : polygons) {
        bool isCoplanar = true;
        for (const auto& point : polygon) {
            isCoplanar &= std::abs(GetPlaneSignedDistance(plane, point)) <= Eps;
        }
        if (isCoplanar) {
            result.push_back(polygon);
            continue;
        }

        auto cut = CutPolygon(polygon, plane);
        if (cut.Front.size() >= 3) {
            result.push_back(std::move(cut.Front));
        }
        if (cut.Back.size() >= 3) {
            result.push_back(std::move(cut.Back));
        }
    }
    return result;
}

auto DiggerWorld::TestSegmentTriangle(const glm::vec3& start, const glm::vec3& end, const DiggerTriangle& triangle, const DiggerPlane& plane) -> bool {
    const float startDist = GetPlaneSignedDistance(plane, start);
    const float endDist = GetPlaneSignedDistance(plane, end);
    if ((startDist >= 0.f) == (endDist >= 0.f)) {
        return false;
    }

    const glm::vec3 hitPoint = start + (end - start) * (startDist / (startDist - endDist));
    const std::array<glm::vec3, 3> points { triangle.Pos0, triangle.Pos1, triangle.Pos2 };
    for (size_t i = 0; i < 3; ++i) {
        const glm::vec3& edgeStart = points[i];
        const glm::vec3 edge = points[(i + 1) % 3] - edgeStart;
        if (glm::dot(glm::cross(edge, hitPoint - edgeStart), plane.Normal) < 0.f) {
            return false;
        }
    }
    return true;
}

auto DiggerWorld::GetPolygonCenter(const DiggerPolygon& polygon) -> glm::vec3 {
    glm::vec3 center(0.f);
    for (const auto& point : polygon) {
        center += point;
    }
    return center / static_cast<float>(polygon.size());
}

auto DiggerWorld::CutPolygon(const DiggerPolygon& polygon, const DiggerPlane& plane) -> DiggerPolygonCut {
    DiggerPolygonCut cut;
    
    for (size_t current = 0; current < polygon.size(); ++current) {
        const size_t next = (current + 1) % polygon.size();
        const auto currentDist = GetPlaneSignedDistance(plane, polygon[current]);
        const auto nextDist = GetPlaneSignedDistance(plane, polygon[next]);
        
        if (currentDist <= Eps) {
            cut.Back.push_back(polygon[current]);
        }
        if (currentDist >= -Eps) {
            cut.Front.push_back(polygon[current]);
        }
        
        if ((currentDist < -Eps && nextDist > Eps) || (currentDist > Eps && nextDist < -Eps)) {
            const float t = currentDist / (currentDist - nextDist);
            const glm::vec3 p = polygon[current] + (polygon[next] - polygon[current]) * t;
            cut.Back.push_back(p);
            cut.Front.push_back(p);
        }
    }
    
    return cut;
}

auto DiggerWorld::GetPlaneSignedDistance(const DiggerPlane& plane, const glm::vec3& pos) -> float {
    return glm::dot(plane.Normal, pos) - plane.Offset;
}

auto DiggerWorld::TestBoundsOverlap(const DiggerBounds& a, const DiggerBounds b) -> bool {
    return a.Min.x <= b.Max.x && b.Min.x <= a.Max.x &&
           a.Min.y <= b.Max.y && b.Min.y <= a.Max.y &&
           a.Min.z <= b.Max.z && b.Min.z <= a.Max.z;
}

auto DiggerWorld::ComputeBounds(const DiggerPolygon& polygon) -> DiggerBounds {
    DiggerBounds bounds {
        .Min = glm::vec3(std::numeric_limits<float>::max()),
        .Max = glm::vec3(std::numeric_limits<float>::lowest()),
    };
    for (const auto & point : polygon) {
        bounds.Min = glm::min(bounds.Min, point);
        bounds.Max = glm::max(bounds.Max, point);
    } 
    return bounds;
}

auto DiggerWorld::MakeSphereBrush(float radius, uint32_t rings, uint32_t segments) -> DiggerBrush {
    const auto mesh = BeMeshPrimitives::Sphere(rings, segments);
    const float scale = radius * 2.f;

    DiggerBrush brush;
    brush.Bounds.Min = glm::vec3(std::numeric_limits<float>::max());
    brush.Bounds.Max = glm::vec3(std::numeric_limits<float>::lowest());
    for (const auto& vertex : mesh->Vertices) {
        const glm::vec3 p = vertex.Position * scale;
        brush.Bounds.Min = glm::min(brush.Bounds.Min, p);
        brush.Bounds.Max = glm::max(brush.Bounds.Max, p);
    }

    for (size_t i = 0; i + 2 < mesh->Indices.size(); i += 3) {
        const glm::vec3 a = mesh->Vertices[mesh->Indices[i + 0]].Position * scale;
        const glm::vec3 b = mesh->Vertices[mesh->Indices[i + 1]].Position * scale;
        const glm::vec3 c = mesh->Vertices[mesh->Indices[i + 2]].Position * scale;

        const glm::vec3 cross = glm::cross(b - a, c - a);
        const float crossLength = glm::length(cross);
        if (crossLength < Eps) {
            continue;
        }

        glm::vec3 normal = cross / crossLength;
        // planes must face outward, polygons inward.
        const bool facesOut = glm::dot(normal, a) > 0.f;
        if (!facesOut) {
            normal = -normal;
        }
        brush.Planes.push_back({ .Normal = normal, .Offset = glm::dot(normal, a) });

        if (facesOut) {
            brush.Polygons.push_back({ a, c, b });
        }
        else {
            brush.Polygons.push_back({ a, b, c });
        }
    }

    return brush;
}



