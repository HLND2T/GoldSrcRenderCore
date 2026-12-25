#pragma once

#include "GoldSrcRenderMDL.h"

#include <cstdint>
#include <vector>

namespace GoldSrcRender
{
//The meshes of model, by index in MDLModel::meshes and ascending, that are outline shells: copies of other meshes
//pushed out and turned inside out, which show as an outline where back face culling leaves their far side visible
//around the mesh they copy. Such a mesh
//- draws only textures of one color, opaque ones, in every skin family (outlineTextures, by index in
//  MDLModel::textures);
//- encloses a negative volume in the default pose, so its faces point inwards;
//- lies closely outside of other meshes, whose faces point against its own, with nearly all of its area. Submodels the
//  bodypart never shows together do not count.
//The last tells it from the inside of a sky, a cabin or a mouth.
std::vector<std::uint32_t> FindMDLOutlineShells(const MDLModel& model, const MDLSkeleton& skeleton, const std::vector<bool>& outlineTextures);
} // namespace GoldSrcRender
