#if !defined(GOLDSRC_RENDER_BSP_TYPES_H)
#    define GOLDSRC_RENDER_BSP_TYPES_H

#    ifdef _WIN32
#        pragma once
#    endif

#    include "GoldSrcRenderBaseTypes.h"

//The BSP asset view of IGoldSrcRenderBridge::CreateBSPAsset and its bindings (see GoldSrcRenderBaseTypes.h for the
//rules every view follows).
namespace GoldSrcRender
{
//Lump table of a BSP30 file. BlueShift, the layout of the bshift game directory, swaps the table entries of the
//entities and the planes. SvEngine uses the GoldSrc lump table with wider bounds for face texture coordinates.
enum class BSPLayout : std::uint32_t
{
    GoldSrc,
    BlueShift,
    SvEngine
};

//A detail texture of a miptex slot, as a map's maps/<name>_detail.txt lists them: the slot's surfaces drawn with
//lightmaps multiply their color by twice the detail texture, sampled at their texture coordinates times
//(scaleS, scaleT), as GoldSrc's DT_SetRenderState does. Both scales are finite and above 0.
struct DetailTextureBinding
{
    std::uint32_t slot{};
    AssetId       texture{};
    float         scaleS{1};
    float         scaleT{1};
};

//A BSP30 file as read from disk, before the engine loader changes it in place, and the lump table layout its game
//uses. The whole file is checked at creation; the receiver reads geometry, lightmaps, visibility and miptex names
//from it and ignores embedded miptex pixels. Each binding's slot is a miptex index in the texture lump and names a
//texture asset; slots are distinct. Detail texture slots are miptex indices too, distinct among the detail
//bindings; a detail texture of an unbound slot is never drawn.
//An unbound slot is a missing texture: "sky" miptexes are sky, the others draw the receiver's missing texture.
struct BSPAssetView
{
    const char*                 szIdentifier{};
    const std::uint8_t*         pFile{};
    std::uint32_t               fileBytes{};
    BSPLayout                   layout{BSPLayout::GoldSrc};
    const TextureBinding*       pTextures{};
    std::uint32_t               textureCount{};
    const DetailTextureBinding* pDetailTextures{};
    std::uint32_t               detailTextureCount{};
};

//How the animated textures of a brush entity pick their frames (see SelectBSPTextureFrame), by the effects Sven Co-op's
//R_TextureAnimation reads from the entity:
//- Timed shows every frame in turn at the scene time, as GoldSrc does;
//- Frozen shows the base frame of the state's sequence, as EF_NOANIMTEXTURES does: the face's own texture, or the
//  first alternate frame in the alternate state; faces whose base tiles at random keep the frame they pick;
//- Stepped shows the frame some steps after the face's own texture in its sequence, wrapping around and without the
//  alternate state, as EF_FRAMEANIMTEXTURES does with the entity's frame; random tiling faces step from their own
//  texture too.
enum class BSPTextureAnimationMode : std::uint32_t
{
    Timed,
    Frozen,
    Stepped
};

//The frames the animated textures of a brush entity show: bAlternate selects the alternate frames of the Timed and
//Frozen modes, as GoldSrc's R_TextureAnimation does for entities whose frame is not 0, such as a pressed
//func_button; steps counts the frames the Stepped mode moves.
struct BSPTextureAnimationState
{
    BSPTextureAnimationMode mode{BSPTextureAnimationMode::Timed};
    bool                    bAlternate{};
    std::uint32_t           steps{};
};

static_assert(IsABIStable<DetailTextureBinding> && IsABIStable<BSPAssetView> && IsABIStable<BSPTextureAnimationState>);
} // namespace GoldSrcRender

#endif
