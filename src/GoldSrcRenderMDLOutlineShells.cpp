#include "GoldSrcRenderMDLOutlineShells.h"
#include "GoldSrcRenderVectorUtil.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <map>
#include <tuple>

namespace GoldSrcRender
{
constexpr std::size_t TriangleSize = 3;

//How far a shell's faces are from those they copy at most, center to center, as a share of the diagonal of the model's
//bounds.
constexpr float MaxShellDistance = 0.02f;
//The share of a shell's area that must be in triangles that copy those of other meshes.
constexpr double MinShellCoverage = 0.95;
//The faces of a shell point against those they copy: the largest cosine between their normals.
constexpr float MaxShellFaceCosine = -0.7f;
//A shell copies its triangles, so the one behind a face has at least this share of its area. This keeps details in front
//of a wall from standing for the wall.
constexpr float MinCopiedAreaShare = 0.25f;
//The volume a shell encloses at least, as a share of its area to the power of 1.5 (a sphere has 0.094). Less is a flat
//mesh, whose volume only has the sign of its rounding errors.
constexpr double MinShellVolume = 1e-3;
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
    //None does without a texture. A header without skin references has no table, whatever family count it stores.
    if (FindMDLDrawnTexture(model, skinref) < 0)
        return false;

    for (std::uint32_t skin = 0; skin < model.skinFamilyCount; ++skin)
    {
        const auto texture = ResolveMDLTexture(model, skin, skinref);

        if (texture >= 0 && !outlineTextures[static_cast<std::size_t>(texture)])
            return false;
    }

    return true;
}

//Whether the triangles enclose a negative volume. It is taken from their centroid, as the volume of an open mesh depends
//on the origin: that of a flat mesh is then zero.
static bool PointsInwards(const std::vector<ShellTriangle>& triangles)
{
    double x    = 0;
    double y    = 0;
    double z    = 0;
    double area = 0;

    for (const auto& triangle : triangles)
    {
        x += double(triangle.center.x) * triangle.area;
        y += double(triangle.center.y) * triangle.area;
        z += double(triangle.center.z) * triangle.area;
        area += triangle.area;
    }

    constexpr double ConeVolumeDivisor = 3;

    const Vector3 centroid{static_cast<float>(x / area), static_cast<float>(y / area), static_cast<float>(z / area)};
    double        volume = 0;

    for (const auto& triangle : triangles)
        volume += double(Dot(Difference(triangle.center, centroid), triangle.normal)) * triangle.area / ConeVolumeDivisor;

    return volume < -MinShellVolume * area * std::sqrt(area);
}

//Where a mesh belongs: its submodel and bodypart, by index in the model, and whether the bodypart has only that
//submodel, so that every body value shows it.
struct MeshOwner
{
    std::size_t submodel{};
    std::size_t bodyPart{};
    bool        bAlwaysShown{};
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
                owners[mesh] = {i, part, bodyPart.submodelCount == 1};
        }
    }

    return owners;
}

//Finds the triangles of a model by their centers: a grid of cells as wide as the search radius. geometry and owners
//must outlive it.
class CShellTriangleGrid
{
public:
    CShellTriangleGrid(const ShellGeometry& geometry, const std::vector<MeshOwner>& owners) :
        m_Owners(owners), m_Radius(geometry.diagonal * MaxShellDistance), m_MinOffset(geometry.diagonal * MinShellOffset)
    {
        for (std::size_t mesh = 0; mesh < geometry.meshes.size(); ++mesh)
        {
            for (const auto& triangle : geometry.meshes[mesh])
                m_Cells[CellOf(triangle.center)].push_back({&triangle, mesh});
        }
    }

    //Whether face, of mesh, lies closely outside of a triangle that it can copy (see IsCopiedBy), of another mesh that
    //is shown whenever mesh is.
    bool HasCopiedTriangle(const ShellTriangle& face, std::size_t mesh) const
    {
        const auto [x, y, z] = CellOf(face.center);

        for (auto i = x - 1; i <= x + 1; ++i)
        {
            for (auto j = y - 1; j <= y + 1; ++j)
            {
                for (auto k = z - 1; k <= z + 1; ++k)
                {
                    const auto cell = m_Cells.find({i, j, k});

                    if (cell != m_Cells.end() && HasCopiedTriangle(cell->second, face, mesh))
                        return true;
                }
            }
        }

        return false;
    }

private:
    using Cell = std::tuple<std::int64_t, std::int64_t, std::int64_t>;

    struct Entry
    {
        const ShellTriangle* pTriangle{};
        std::size_t          mesh{};
    };

    Cell CellOf(const Vector3& point) const
    {
        const auto Quantize = [this](float value) {
            return static_cast<std::int64_t>(std::floor(value / m_Radius));
        };

        return {Quantize(point.x), Quantize(point.y), Quantize(point.z)};
    }

    //Whether other is another mesh that every body value showing mesh shows.
    bool IsShownWith(std::size_t other, std::size_t mesh) const
    {
        const bool bSameSubmodel = m_Owners[other].submodel == m_Owners[mesh].submodel;

        return other != mesh && (bSameSubmodel || m_Owners[other].bAlwaysShown);
    }

    bool IsCopiedBy(const ShellTriangle& triangle, const ShellTriangle& face) const
    {
        const auto offset = Difference(face.center, triangle.center);

        const bool bNear     = Length(offset) <= m_Radius;
        const bool bOpposite = Dot(face.normal, triangle.normal) <= MaxShellFaceCosine;
        const bool bOutside  = Dot(offset, triangle.normal) >= m_MinOffset;
        const bool bSized    = triangle.area >= face.area * MinCopiedAreaShare;

        return bNear && bOpposite && bOutside && bSized;
    }

    bool HasCopiedTriangle(const std::vector<Entry>& entries, const ShellTriangle& face, std::size_t mesh) const
    {
        return std::any_of(entries.begin(), entries.end(), [&](const Entry& entry) {
            return IsShownWith(entry.mesh, mesh) && IsCopiedBy(*entry.pTriangle, face);
        });
    }

    const std::vector<MeshOwner>&      m_Owners;
    float                              m_Radius;
    float                              m_MinOffset;
    std::map<Cell, std::vector<Entry>> m_Cells;
};

//Whether nearly all of the area of mesh is in triangles that copy those of other meshes.
static bool CopiesOtherMeshes(std::size_t mesh, const ShellGeometry& geometry, const CShellTriangleGrid& grid)
{
    double area   = 0;
    double copied = 0;

    for (const auto& triangle : geometry.meshes[mesh])
    {
        area += triangle.area;

        if (grid.HasCopiedTriangle(triangle, mesh))
            copied += triangle.area;
    }

    return copied >= area * MinShellCoverage;
}

//The meshes of candidates that point inwards and copy other meshes. The grid is built once, and only when
//a mesh points inwards.
static std::vector<std::uint32_t> SelectOutlineShells(const MDLModel& model, const ShellGeometry& geometry, const std::vector<std::uint32_t>& candidates)
{
    std::vector<std::uint32_t> inward;

    std::copy_if(candidates.begin(), candidates.end(), std::back_inserter(inward), [&](std::uint32_t mesh) {
        return !geometry.meshes[mesh].empty() && PointsInwards(geometry.meshes[mesh]);
    });

    std::vector<std::uint32_t> shells;

    if (!inward.empty())
    {
        const auto               owners = FindMeshOwners(model);
        const CShellTriangleGrid grid(geometry, owners);

        std::copy_if(inward.begin(), inward.end(), std::back_inserter(shells), [&](std::uint32_t mesh) {
            return CopiesOtherMeshes(mesh, geometry, grid);
        });
    }

    return shells;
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

        //A finite diagonal bounds every position, so the grid's cells are finite too.
        if (geometry.diagonal > 0 && std::isfinite(geometry.diagonal))
            shells = SelectOutlineShells(model, geometry, candidates);
    }

    return shells;
}
} // namespace GoldSrcRender
