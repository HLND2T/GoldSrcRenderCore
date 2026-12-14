#pragma once

#include "GoldSrcRenderMDL.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace GoldSrcRender
{
//Smoothing groups points by position bone and by coordinates in that bone truncated to 1 / MDLSmoothingGridScale.
constexpr float MDLSmoothingGridScale = 1000.0f;

//The texture size of a mesh that draws no texture: its texel coordinates are used unscaled.
constexpr Vector2 MDLUnscaledTextureSize{1, 1};

//Directions and positions in the model's default pose.
struct MDLFrameVertex
{
    Vector3      position;
    Vector3      normal;
    Vector3      smoothNormal;
    Vector3      tangent;
    float        handedness{1}; //multiplies cross(normal, tangent) to give the bitangent
    Vector2      texcoord;
    Vector2      texelTexcoord;
    std::uint8_t positionBone{};
    std::uint8_t normalBone{};
};

struct MDLBindPose
{
    std::vector<MDLFrameVertex> vertices;
    std::uint32_t               zeroLengthNormals{};
};

//One index per source corner, in mesh order and GoldSrc winding. A point may split at a tangent seam.
struct MDLSubmodelFrames
{
    std::vector<MDLFrameVertex> vertices;
    std::vector<std::uint32_t>  indices;
};

enum class MDLFrameStatus : std::uint32_t
{
    Success,
    InvalidData,
    PositionOutOfRange,
    TooManyVertices
};

//Both the source and its reconstruction from a float bind position must fit the smoothing grid.
bool IsMDLPositionQuantizable(const Vector3& position);

//Rotate a model-space direction back to its normal bone. Translation never affects directions.
Vector3 MDLDirectionInBone(const MDLBone& bone, const Vector3& direction);

//Builds one point per source vertex. Smoothing spans all meshes and submodels before any seams split.
MDLFrameStatus BuildMDLBindPose(const MDLModel& model, const MDLSkeleton& skeleton, MDLBindPose& pose);

//meshTextureSizes has one positive size per mesh in this submodel; MDLUnscaledTextureSize keeps texel coordinates.
//previousVertices counts the vertices already emitted for earlier submodels, including their seams.
MDLFrameStatus BuildMDLSubmodelFrames(
    const MDLModel&             model,
    const MDLSubmodel&          submodel,
    const MDLBindPose&          pose,
    const std::vector<Vector2>& meshTextureSizes,
    std::size_t                 previousVertices,
    MDLSubmodelFrames&          frames);
} // namespace GoldSrcRender
