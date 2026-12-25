#include "GoldSrcRenderMDLOutlineShells.h"
#include "GoldSrcRenderVectorUtil.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <tuple>

namespace GoldSrcRender
{
constexpr std::size_t TriangleSize = 3;

//How far a shell's faces are from those they copy at most, center to center, as a share of the diagonal of the model's
//bounds.
constexpr float MaxShellDistance = 0.02f;
//The share of a shell's area that must lie outside of other meshes.
constexpr double MinShellCoverage = 0.95;
//The faces of a shell point against those they copy: the largest cosine between their normals.
constexpr float MaxShellFaceCosine = -0.7f;
//A face in the plane of the opposite one, by this share of the diagonal, is its back side instead of a shell's.
constexpr float MinShellOffset = 1e-5f;

//A triangle in the default pose: its corners, center, unit normal on the side GoldSrc draws and area.
struct ShellTriangle
{
    std::array<Vector3, TriangleSize> corners;
    Vector3                           center;
    Vector3                           normal;
    float                             area{};
};

//The meshes of a model in the default pose, by index in MDLModel::meshes, and the diagonal of its bounds. Triangles
//without area are left out.
struct ShellGeometry
{
    std::vector<std::vector<ShellTriangle>> meshes;
    float                                   diagonal{};
};

struct Bounds
{
    Vector3 mins;
    Vector3 maxs;
    bool    bEmpty{true};

    void Add(const Vector3& point)
    {
        if (bEmpty)
        {
            mins = maxs = point;
            bEmpty      = false;
        }

        mins = {std::min(mins.x, point.x), std::min(mins.y, point.y), std::min(mins.z, point.z)};
        maxs = {std::max(maxs.x, point.x), std::max(maxs.y, point.y), std::max(maxs.z, point.z)};
    }

    Vector3 Center() const
    {
        return {(mins.x + maxs.x) / 2, (mins.y + maxs.y) / 2, (mins.z + maxs.z) / 2};
    }
};

//GoldSrc draws the clockwise side of its triangles, so the normal is that of the turned triangle.
static ShellTriangle MakeShellTriangle(const Vector3& a, const Vector3& b, const Vector3& c)
{
    const auto  cross      = Cross(Difference(c, a), Difference(b, a));
    const float doubleArea = Length(cross);

    ShellTriangle triangle;
    triangle.corners = {a, c, b};
    triangle.center  = {(a.x + b.x + c.x) / TriangleSize, (a.y + b.y + c.y) / TriangleSize, (a.z + b.z + c.z) / TriangleSize};
    triangle.area    = doubleArea / 2;

    if (doubleArea > 0)
        triangle.normal = {cross.x / doubleArea, cross.y / doubleArea, cross.z / doubleArea};

    return triangle;
}

static ShellGeometry MakeShellGeometry(const MDLModel& model, const MDLSkeleton& skeleton)
{
    std::vector<Vector3> positions;
    positions.reserve(model.vertices.size());

    for (const auto& vertex : model.vertices)
        positions.push_back(Transform(skeleton.bones[vertex.positionBone].bindMatrix, vertex.position, 1));

    ShellGeometry geometry;
    Bounds        bounds;

    for (const auto& mesh : model.meshes)
    {
        std::vector<ShellTriangle> triangles;

        for (auto i = mesh.firstIndex; i < mesh.firstIndex + mesh.indexCount; i += TriangleSize)
        {
            const auto triangle = MakeShellTriangle(positions[model.indices[i]], positions[model.indices[i + 1]], positions[model.indices[i + 2]]);

            //Not a number fails the comparison too.
            if (triangle.area > 0)
            {
                triangles.push_back(triangle);

                for (const auto& corner : triangle.corners)
                    bounds.Add(corner);
            }
        }

        geometry.meshes.push_back(std::move(triangles));
    }

    geometry.diagonal = Length(Difference(bounds.maxs, bounds.mins));

    return geometry;
}

//Whether every skin family that draws a texture for skinref draws one of outlineTextures, and at least one does.
static bool DrawsOnlyOutlineTextures(const MDLModel& model, std::int32_t skinref, const std::vector<bool>& outlineTextures)
{
    bool bDrawn = false;

    for (std::uint32_t skin = 0; skin < std::max(model.skinFamilyCount, 1u); ++skin)
    {
        const auto texture = ResolveMDLTexture(model, skin, skinref);

        if (texture >= 0)
        {
            if (!outlineTextures[static_cast<std::size_t>(texture)])
                return false;

            bDrawn = true;
        }
    }

    return bDrawn;
}

//Whether the volume the triangles enclose is negative. It is taken from the center of their bounds, as the volume of an
//open mesh depends on the origin.
static bool PointsInwards(const std::vector<ShellTriangle>& triangles)
{
    Bounds bounds;

    for (const auto& triangle : triangles)
    {
        for (const auto& corner : triangle.corners)
            bounds.Add(corner);
    }

    const auto origin = bounds.Center();
    double     volume = 0;

    for (const auto& triangle : triangles)
        volume += double(Dot(Difference(triangle.center, origin), triangle.normal)) * triangle.area;

    return volume < 0;
}

//Finds triangles by their centers: a grid of cells as wide as the search radius.
class CShellTriangleGrid
{
public:
    explicit CShellTriangleGrid(float radius) :
        m_Radius(radius) {}

    void Add(const ShellTriangle& triangle)
    {
        m_Cells[CellOf(triangle.center)].push_back(&triangle);
    }

    //Whether a triangle within the radius of face points against it and has it on its outside, by at least minOffset.
    bool HasTriangleBehind(const ShellTriangle& face, float minOffset) const
    {
        const auto [x, y, z] = CellOf(face.center);

        for (auto i = x - 1; i <= x + 1; ++i)
        {
            for (auto j = y - 1; j <= y + 1; ++j)
            {
                for (auto k = z - 1; k <= z + 1; ++k)
                {
                    const auto cell = m_Cells.find({i, j, k});

                    if (cell != m_Cells.end() && HasTriangleBehind(cell->second, face, minOffset))
                        return true;
                }
            }
        }

        return false;
    }

private:
    using Cell = std::tuple<std::int64_t, std::int64_t, std::int64_t>;

    Cell CellOf(const Vector3& point) const
    {
        const auto Quantize = [this](float value) {
            return static_cast<std::int64_t>(std::floor(value / m_Radius));
        };

        return {Quantize(point.x), Quantize(point.y), Quantize(point.z)};
    }

    bool HasTriangleBehind(const std::vector<const ShellTriangle*>& triangles, const ShellTriangle& face, float minOffset) const
    {
        return std::any_of(triangles.begin(), triangles.end(), [&](const ShellTriangle* pTriangle) {
            const auto offset = Difference(face.center, pTriangle->center);

            const bool bNear     = Length(offset) <= m_Radius;
            const bool bOpposite = Dot(face.normal, pTriangle->normal) <= MaxShellFaceCosine;
            const bool bOutside  = Dot(offset, pTriangle->normal) >= minOffset;

            return bNear && bOpposite && bOutside;
        });
    }

    float                                             m_Radius;
    std::map<Cell, std::vector<const ShellTriangle*>> m_Cells;
};

//The submodel and bodypart of a mesh, by index in the model.
struct MeshOwner
{
    std::size_t submodel{};
    std::size_t bodyPart{};
};

static std::vector<MeshOwner> FindMeshOwners(const MDLModel& model)
{
    std::vector<MeshOwner> owners(model.meshes.size());

    for (std::size_t part = 0; part < model.bodyParts.size(); ++part)
    {
        const auto& bodyPart = model.bodyParts[part];

        for (auto i = bodyPart.firstSubmodel; i < bodyPart.firstSubmodel + bodyPart.submodelCount; ++i)
        {
            const auto& submodel = model.submodels[i];

            for (auto mesh = submodel.firstMesh; mesh < submodel.firstMesh + submodel.meshCount; ++mesh)
                owners[mesh] = {i, part};
        }
    }

    return owners;
}

//Whether nearly all of the area of mesh lies closely outside of other meshes that can be drawn with it.
static bool WrapsOtherMeshes(std::size_t mesh, const ShellGeometry& geometry, const std::vector<MeshOwner>& owners)
{
    CShellTriangleGrid grid(geometry.diagonal * MaxShellDistance);

    for (std::size_t other = 0; other < geometry.meshes.size(); ++other)
    {
        const bool bSameBodyPart = owners[other].bodyPart == owners[mesh].bodyPart;
        const bool bSameSubmodel = owners[other].submodel == owners[mesh].submodel;
        const bool bShownWith    = !bSameBodyPart || bSameSubmodel;

        if (other != mesh && bShownWith)
        {
            for (const auto& triangle : geometry.meshes[other])
                grid.Add(triangle);
        }
    }

    double area    = 0;
    double covered = 0;

    for (const auto& triangle : geometry.meshes[mesh])
    {
        area += triangle.area;

        if (grid.HasTriangleBehind(triangle, geometry.diagonal * MinShellOffset))
            covered += triangle.area;
    }

    return covered >= area * MinShellCoverage;
}

std::vector<std::uint32_t> FindMDLOutlineShells(const MDLModel& model, const MDLSkeleton& skeleton, const std::vector<bool>& outlineTextures)
{
    std::vector<std::uint32_t> candidates;

    for (std::uint32_t i = 0; i < model.meshes.size(); ++i)
    {
        const auto& mesh = model.meshes[i];

        if (mesh.indexCount && DrawsOnlyOutlineTextures(model, mesh.skinref, outlineTextures))
            candidates.push_back(i);
    }

    std::vector<std::uint32_t> shells;

    if (!candidates.empty())
    {
        const auto geometry = MakeShellGeometry(model, skeleton);
        const auto owners   = FindMeshOwners(model);

        //A finite diagonal bounds every position, so the grid's cells are finite too.
        const bool bSized = geometry.diagonal > 0 && std::isfinite(geometry.diagonal);

        for (const auto mesh : candidates)
        {
            const auto& triangles = geometry.meshes[mesh];

            if (bSized && !triangles.empty() && PointsInwards(triangles) && WrapsOtherMeshes(mesh, geometry, owners))
                shells.push_back(mesh);
        }
    }

    return shells;
}
} // namespace GoldSrcRender
