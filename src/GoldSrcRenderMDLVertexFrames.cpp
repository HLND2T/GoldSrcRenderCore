#include "GoldSrcRenderMDLVertexFrames.h"
#include "GoldSrcRenderAssetUtil.h"
#include "GoldSrcRenderMatrixUtil.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <tuple>

namespace GoldSrcRender
{
constexpr std::size_t TriangleSize = 3;

//The smoothing rules of GoldSrc renderers that smooth studio normals. A renderer that keeps its own copy of these rules
//for models without a default pose must use the same thresholds.
//Shorter edges, and triangles with less than this double area, add nothing.
constexpr float MinEdgeOrDoubleArea = 0.0001f;
//A shorter weighted sum means opposite faces cancelled.
constexpr float MinAverage = 0.001f;
//Faces at least this far from the original normal (cosine) keep the hard edge.
constexpr float SmoothCutoff = 0.5f;

//Shorter normals and projected tangents have no direction.
constexpr float MinDirection = 1e-6f;

static Vector3 Difference(const Vector3& a, const Vector3& b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

static void Add(Vector3& sum, const Vector3& v)
{
    sum.x += v.x;
    sum.y += v.y;
    sum.z += v.z;
}

static Vector3 Scale(const Vector3& v, float factor)
{
    return {v.x * factor, v.y * factor, v.z * factor};
}

static Vector3 Divide(const Vector3& v, float divisor)
{
    return {v.x / divisor, v.y / divisor, v.z / divisor};
}

static float Dot(const Vector3& a, const Vector3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static Vector3 Cross(const Vector3& a, const Vector3& b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

static float Length(const Vector3& v)
{
    return std::sqrt(Dot(v, v));
}

static bool IsFinite(const Vector3& v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

static Vector3 UnitVector(const Vector3& v)
{
    const float scale = std::max({std::abs(v.x), std::abs(v.y), std::abs(v.z)});
    if (scale == 0)
        return {};

    const auto scaled = Divide(v, scale);
    return Divide(scaled, Length(scaled));
}

static Vector3 Transform(const Matrix4& matrix, const Vector3& v, double w)
{
    const auto Row = [&](std::uint32_t row) {
        double sum = w * MatrixElement(matrix, row, MDLMatrixTranslationColumn);
        sum += double(MatrixElement(matrix, row, 0)) * v.x;
        sum += double(MatrixElement(matrix, row, 1)) * v.y;
        sum += double(MatrixElement(matrix, row, 2)) * v.z;
        return static_cast<float>(sum);
    };
    return {Row(0), Row(1), Row(2)};
}

Vector3 MDLDirectionInBone(const MDLBone& bone, const Vector3& direction)
{
    return Transform(bone.inverseBindMatrix, direction, 0);
}

bool IsMDLPositionQuantizable(const Vector3& position)
{
    constexpr float Limit = static_cast<float>(std::numeric_limits<std::int64_t>::max());
    return std::abs(position.x) * MDLSmoothingGridScale < Limit &&
        std::abs(position.y) * MDLSmoothingGridScale < Limit &&
        std::abs(position.z) * MDLSmoothingGridScale < Limit;
}

//Grouping uses local coordinates so changing the default pose never joins points from different bones
//or moves a point across a grid boundary. All vector arithmetic within the group uses model coordinates.
using PointKey = std::tuple<std::uint8_t, std::int64_t, std::int64_t, std::int64_t>;

static PointKey LocalPointKey(const MDLVertex& point)
{
    const auto Quantize = [](float x) {
        return static_cast<std::int64_t>(x * MDLSmoothingGridScale);
    };
    return {point.positionBone, Quantize(point.position.x), Quantize(point.position.y), Quantize(point.position.z)};
}

struct NormalSum
{
    Vector3     weighted;
    Vector3     negativeEdges;
    std::size_t edges{};
};

//Divide each component directly. Multiplication by a rounded reciprocal can change the result
//of the cancellation test for a narrow corner.
static void AccumulateCorner(NormalSum& sum, const Vector3& face, float doubleArea, const Vector3& a, const Vector3& b)
{
    const float lengthA = Length(a);
    const float lengthB = Length(b);
    if (lengthA < MinEdgeOrDoubleArea || lengthB < MinEdgeOrDoubleArea)
        return;

    const auto  u     = Divide(a, lengthA);
    const auto  v     = Divide(b, lengthB);
    const float angle = std::acos(std::clamp(Dot(u, v), -1.0f, 1.0f));
    Add(sum.weighted, Scale(face, angle * doubleArea));
    sum.negativeEdges = Difference(Difference(sum.negativeEdges, u), v);
    sum.edges += 2;
}

static void AccumulateTriangle(
    const std::array<Vector3, TriangleSize>&    points,
    const std::array<NormalSum*, TriangleSize>& sums)
{
    const auto  area      = Cross(Difference(points[1], points[0]), Difference(points[2], points[0]));
    const float magnitude = Length(area);
    if (magnitude < MinEdgeOrDoubleArea)
        return;

    const auto face = Divide(area, magnitude);
    for (std::size_t i = 0; i < TriangleSize; ++i)
    {
        const auto u = Difference(points[(i + 1) % TriangleSize], points[i]);
        const auto v = Difference(points[(i + 2) % TriangleSize], points[i]);
        AccumulateCorner(*sums[i], face, magnitude, u, v);
    }
}

static Vector3 SmoothDirection(const NormalSum& sum, const Vector3& original)
{
    if (!sum.edges)
        return UnitVector(original);

    const float length = Length(sum.weighted);
    if (length < MinAverage)
    {
        const auto  mean   = Divide(sum.negativeEdges, static_cast<float>(sum.edges));
        const float extent = Length(mean);
        return extent > MinAverage ? Divide(mean, extent) : Vector3{};
    }

    const auto  average    = Divide(sum.weighted, length);
    const float similarity = Dot(average, original);
    if (similarity < SmoothCutoff)
        return UnitVector(original);

    const float blend     = std::min(1.0f, (similarity - SmoothCutoff) / (1 - SmoothCutoff));
    auto        direction = original;
    Add(direction, Scale(Difference(average, original), blend));
    return UnitVector(direction);
}

static MDLFrameStatus AppendBindPoint(const MDLVertex& point, const MDLSkeleton& skeleton, MDLBindPose& pose)
{
    if (point.positionBone >= skeleton.bones.size() || point.normalBone >= skeleton.bones.size())
        return MDLFrameStatus::InvalidData;

    const auto&    bone = skeleton.bones[point.positionBone];
    MDLFrameVertex vertex;
    vertex.position = Transform(bone.bindMatrix, point.position, 1);
    vertex.normal   = Transform(skeleton.bones[point.normalBone].bindMatrix, point.normal, 0);
    if (!IsFinite(vertex.position) || !IsFinite(vertex.normal))
        return MDLFrameStatus::InvalidData;

    //Check the rounded position with the same operation order as an inverse bind on the stored float.
    const auto restored = Transform(bone.inverseBindMatrix, vertex.position, 1);
    if (!IsMDLPositionQuantizable(point.position) || !IsMDLPositionQuantizable(restored))
        return MDLFrameStatus::PositionOutOfRange;

    if (Length(vertex.normal) < MinDirection)
    {
        vertex.normal = {0, 0, 1};
        ++pose.zeroLengthNormals;
    }
    vertex.texelTexcoord = point.texcoord;
    vertex.positionBone  = point.positionBone;
    vertex.normalBone    = point.normalBone;
    pose.vertices.push_back(vertex);
    return MDLFrameStatus::Success;
}

MDLFrameStatus BuildMDLBindPose(const MDLModel& model, const MDLSkeleton& skeleton, MDLBindPose& pose)
{
    pose = {};
    if (model.indices.size() % TriangleSize || model.vertices.size() > MaxVertices)
        return MDLFrameStatus::InvalidData;

    MDLBindPose                   result;
    std::map<PointKey, NormalSum> sums;
    std::vector<NormalSum*>       groups;
    result.vertices.reserve(model.vertices.size());
    groups.reserve(model.vertices.size());
    for (const auto& point : model.vertices)
    {
        const auto status = AppendBindPoint(point, skeleton, result);
        if (status != MDLFrameStatus::Success)
            return status;
        groups.push_back(&sums[LocalPointKey(point)]);
    }

    for (std::size_t i = 0; i < model.indices.size(); i += TriangleSize)
    {
        std::array<Vector3, TriangleSize>    positions;
        std::array<NormalSum*, TriangleSize> corners;
        for (std::size_t j = 0; j < TriangleSize; ++j)
        {
            const auto index = model.indices[i + TriangleSize - 1 - j];
            if (index >= groups.size())
                return MDLFrameStatus::InvalidData;
            positions[j] = result.vertices[index].position;
            corners[j]   = groups[index];
        }
        AccumulateTriangle(positions, corners);
    }

    for (std::size_t i = 0; i < groups.size(); ++i)
    {
        auto& vertex = result.vertices[i];
        //Keep the original normal length until after the hard edge comparison.
        vertex.smoothNormal = SmoothDirection(*groups[i], vertex.normal);
        vertex.normal       = UnitVector(vertex.normal);
        if (!IsFinite(vertex.smoothNormal) || !IsFinite(vertex.normal))
            return MDLFrameStatus::InvalidData;
    }
    pose = std::move(result);
    return MDLFrameStatus::Success;
}

//Each corner has its own derivative until all directions at a seam are known.
struct FrameCorner
{
    MDLFrameVertex vertex;
    std::size_t    offset{};
};

using Triangle = std::array<FrameCorner, TriangleSize>;

static Vector3 Project(const Vector3& tangent, const Vector3& normal)
{
    return Difference(tangent, Scale(normal, Dot(normal, tangent)));
}

//Take derivatives in counterclockwise order. Only the sign of the determinant affects the unit direction.
static void SetTriangleDirections(Triangle& corners)
{
    const auto&  a           = corners[0].vertex;
    const auto&  b           = corners[2].vertex;
    const auto&  c           = corners[1].vertex;
    const auto   u           = Difference(b.position, a.position);
    const auto   v           = Difference(c.position, a.position);
    const float  du          = b.texcoord.x - a.texcoord.x;
    const float  dv          = b.texcoord.y - a.texcoord.y;
    const float  eu          = c.texcoord.x - a.texcoord.x;
    const float  ev          = c.texcoord.y - a.texcoord.y;
    const double determinant = double(du) * ev - double(dv) * eu;
    if (determinant == 0)
        return;

    const float sign    = determinant < 0 ? -1.0f : 1.0f;
    const auto  tangent = Scale(UnitVector(Difference(Scale(u, ev), Scale(v, dv))), sign);
    auto        normals = a.normal;
    Add(normals, b.normal);
    Add(normals, c.normal);
    const float handedness = Dot(Cross(u, v), normals) < 0 ? -sign : sign;
    for (auto& corner : corners)
    {
        auto& vertex         = corner.vertex;
        vertex.handedness    = handedness;
        const auto direction = Project(tangent, vertex.normal);
        if (Length(direction) > MinDirection)
            vertex.tangent = UnitVector(direction);
    }
}

static auto SeamKey(const MDLFrameVertex& v)
{
    return std::tie(v.positionBone, v.normalBone, v.position.x, v.position.y, v.position.z,
                    v.normal.x, v.normal.y, v.normal.z, v.smoothNormal.x, v.smoothNormal.y, v.smoothNormal.z,
                    v.texelTexcoord.x, v.texelTexcoord.y, v.texcoord.x, v.texcoord.y, v.handedness);
}

static bool CornerLess(const FrameCorner& a, const FrameCorner& b)
{
    const auto left  = SeamKey(a.vertex);
    const auto right = SeamKey(b.vertex);
    if (left != right)
        return left < right;

    const auto& u = a.vertex.tangent;
    const auto& v = b.vertex.tangent;
    return std::tie(u.x, u.y, u.z) < std::tie(v.x, v.y, v.z);
}

//The directions lie in a plane and span at most a right angle. Testing both ends of the arc
//keeps every pair compatible without a quadratic scan of triangles at high-valence points.
struct TangentArc
{
    Vector3       first;
    Vector3       last;
    std::uint32_t index{};

    bool TryInclude(const Vector3& direction, const Vector3& normal)
    {
        if (Dot(first, direction) < 0 || Dot(last, direction) < 0)
            return false;

        if (Dot(first, first) == 0)
            first = last = direction;
        else if (Dot(Cross(first, direction), normal) < 0)
            first = direction;
        else if (Dot(Cross(last, direction), normal) > 0)
            last = direction;

        return true;
    }
};

static void FinishTangent(MDLFrameVertex& vertex)
{
    const auto& n       = vertex.normal;
    auto        tangent = Project(vertex.tangent, n);
    if (Length(tangent) < MinDirection)
    {
        const auto axis = std::abs(n.x) < std::abs(n.y) ? Vector3{1, 0, 0} : Vector3{0, 1, 0};
        tangent         = Cross(axis, n);
    }
    vertex.tangent = UnitVector(tangent);
}

static MDLFrameStatus GroupCorners(std::vector<FrameCorner>& corners, std::size_t budget, MDLSubmodelFrames& result)
{
    std::sort(corners.begin(), corners.end(), CornerLess);
    result.indices.resize(corners.size());
    std::vector<TangentArc> arcs;
    const MDLFrameVertex*   pPrevious = nullptr;
    for (const auto& corner : corners)
    {
        const auto& point = corner.vertex;
        if (!pPrevious || SeamKey(*pPrevious) != SeamKey(point))
            arcs.clear();
        pPrevious = &point;

        auto& index = result.indices[corner.offset];
        auto  arc   = arcs.begin();
        while (arc != arcs.end() && !arc->TryInclude(point.tangent, point.normal))
            ++arc;
        if (arc == arcs.end())
        {
            if (result.vertices.size() >= budget)
                return MDLFrameStatus::TooManyVertices;

            index = static_cast<std::uint32_t>(result.vertices.size());
            arcs.push_back({point.tangent, point.tangent, index});
            result.vertices.push_back(point);
        }
        else
        {
            index = arc->index;
            Add(result.vertices[index].tangent, point.tangent);
        }
    }

    for (auto& vertex : result.vertices)
        FinishTangent(vertex);

    return MDLFrameStatus::Success;
}

static bool AppendMeshCorners(
    const MDLModel&           model,
    const MDLMesh&            mesh,
    const MDLBindPose&        pose,
    const Vector2&            size,
    std::vector<FrameCorner>& corners)
{
    if (!(size.x > 0 && size.y > 0) || mesh.indexCount % TriangleSize ||
        mesh.firstIndex > model.indices.size() || mesh.indexCount > model.indices.size() - mesh.firstIndex)
        return false;

    for (std::size_t i = 0; i < mesh.indexCount; i += TriangleSize)
    {
        Triangle triangle;
        for (std::size_t j = 0; j < TriangleSize; ++j)
        {
            const auto source = model.indices[mesh.firstIndex + i + j];
            if (source >= pose.vertices.size())
                return false;
            auto& point    = triangle[j].vertex;
            point          = pose.vertices[source];
            point.texcoord = {point.texelTexcoord.x / size.x, point.texelTexcoord.y / size.y};
            if (!std::isfinite(point.texcoord.x) || !std::isfinite(point.texcoord.y))
                return false;
            triangle[j].offset = corners.size() + j;
        }
        SetTriangleDirections(triangle);
        corners.insert(corners.end(), triangle.begin(), triangle.end());
    }
    return true;
}

MDLFrameStatus BuildMDLSubmodelFrames(
    const MDLModel&             model,
    const MDLSubmodel&          submodel,
    const MDLBindPose&          pose,
    const std::vector<Vector2>& meshTextureSizes,
    std::size_t                 previousVertices,
    MDLSubmodelFrames&          frames)
{
    frames = {};
    if (previousVertices > MaxVertices)
        return MDLFrameStatus::TooManyVertices;
    if (pose.vertices.size() != model.vertices.size() || meshTextureSizes.size() != submodel.meshCount ||
        submodel.firstMesh > model.meshes.size() || submodel.meshCount > model.meshes.size() - submodel.firstMesh)
        return MDLFrameStatus::InvalidData;

    std::vector<FrameCorner> corners;
    for (std::size_t i = 0; i < submodel.meshCount; ++i)
    {
        const auto& mesh = model.meshes[submodel.firstMesh + i];
        if (!AppendMeshCorners(model, mesh, pose, meshTextureSizes[i], corners))
            return MDLFrameStatus::InvalidData;
    }

    MDLSubmodelFrames result;
    const auto        status = GroupCorners(corners, MaxVertices - previousVertices, result);
    if (status == MDLFrameStatus::Success)
        frames = std::move(result);
    return status;
}
} // namespace GoldSrcRender
