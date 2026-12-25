#if !defined(GOLDSRC_RENDER_MDL_H)
#    define GOLDSRC_RENDER_MDL_H

#    ifdef _WIN32
#        pragma once
#    endif

#    include "GoldSrcRenderMDLTypes.h"

#    include <array>
#    include <cstdint>
#    include <string>
#    include <vector>

//Backend-neutral reading of GoldSrc studio model (MDL version 10) files: structural validation of what receivers draw,
//the geometry of every submodel and the texture header. Everything is derived from the asset's bytes; no engine state
//is read.
namespace GoldSrcRender
{
//GoldSrc's model limits (studio.h), independent of the engine's smaller remap cache.
constexpr std::uint32_t MDLMaxTextures = 100;
//The larger submodel count accommodates SvEngine models.
constexpr std::uint32_t MDLMaxBodyParts = 32;
constexpr std::uint32_t MDLMaxSubmodels = 128;
constexpr std::uint32_t MDLMaxMeshes    = 256;
constexpr std::uint32_t MDLMaxBones     = 128;

//Studio texture flags (mstudiotexture_t::flags): GoldSrc's, then this renderer's extensions, which material files set
//(see StudioMaterial). MDLTextureRendererFlags holds every flag the renderer reads.
constexpr std::uint32_t MDLTextureFlatShade     = 0x0001;
constexpr std::uint32_t MDLTextureChrome        = 0x0002;
constexpr std::uint32_t MDLTextureFullbright    = 0x0004;
constexpr std::uint32_t MDLTextureNoMips        = 0x0008;
constexpr std::uint32_t MDLTextureAlpha         = 0x0010;
constexpr std::uint32_t MDLTextureAdditive      = 0x0020;
constexpr std::uint32_t MDLTextureMasked        = 0x0040;
constexpr std::uint32_t MDLTextureCelshade      = 0x1000;
constexpr std::uint32_t MDLTextureCelshadeFace  = 0x2000;
constexpr std::uint32_t MDLTextureCelshadeHair  = 0x4000;
constexpr std::uint32_t MDLTextureHasOutline    = 0x8000;
constexpr std::uint32_t MDLTextureDoubleFace    = 0x10000;
constexpr std::uint32_t MDLTextureNoOutline     = 0x40000;
constexpr std::uint32_t MDLTextureRendererFlags = 0x7FFFF;

//Flags a texture keeps when every texture is drawn white (StudioShadingState::bFullbrightWhite): flat shading is
//dropped. The cel shading flags of every kind.
constexpr std::uint32_t MDLTextureFullbrightWhiteFlags = MDLTextureRendererFlags & ~MDLTextureFlatShade;
constexpr std::uint32_t MDLTextureCelshadeFlags        = MDLTextureCelshade | MDLTextureCelshadeFace | MDLTextureCelshadeHair;

//GoldSrc model flag (studiohdr_t::flags) of the models drawn with outlines, which a material file may set.
constexpr std::uint32_t MDLModelOutline = 0x1000;

//Bone flag (mstudiobone_t::flags) of the bones of a player model's first person lower body, which a material file sets
//(see MDLAssetView::pBoneFlags).
constexpr std::uint32_t MDLBoneLowerBody = 0x10;

//Sequence flag (mstudioseqdesc_t::flags) of the sequences that hide a player model's first person lower body, which a
//material file sets.
constexpr std::uint32_t MDLSequenceHideLowerBody = 0x0002;

//The palette that follows the pixels of every texture: 256 RGB colors of a byte per channel.
constexpr std::uint32_t MDLPaletteColors     = 256;
constexpr std::uint32_t MDLPaletteColorBytes = 3;
constexpr std::uint32_t MDLPaletteBytes      = MDLPaletteColors * MDLPaletteColorBytes;

//A mesh of a submodel: indexCount indices of MDLModel::indices from firstIndex, three per triangle, and its texture
//reference into a skin family (see ResolveMDLTexture). The meshes of a submodel are those of its file record, in file
//order and none left out, so a mesh's index in its submodel is its index in the file. An outline shell (see BuildMDLModel)
//has bOutlineShell set and no triangles.
struct MDLMesh
{
    std::uint32_t firstIndex{};
    std::uint32_t indexCount{};
    std::int32_t  skinref{};
    bool          bOutlineShell{};
};

//The meshes of one submodel: a range of MDLModel::meshes.
struct MDLSubmodel
{
    std::string   name;
    std::uint32_t firstMesh{};
    std::uint32_t meshCount{};
};

//The submodels of one bodypart: a range of MDLModel::submodels, in file order. GoldSrc picks the submodel of a body
//value as (body / base) % submodelCount, which needs a non-zero base and submodel count; base is as the file stores it,
//unchecked.
struct MDLBodyPart
{
    std::string   name;
    std::int32_t  base{};
    std::uint32_t firstSubmodel{};
    std::uint32_t submodelCount{};
};

//One point of a triangle command, in the coordinates of its bones: every point has its own vertex. texcoord is in
//texels of the texture the mesh draws, as the file stores it.
struct MDLVertex
{
    Vector3      position;
    Vector3      normal;
    Vector2      texcoord;
    std::uint8_t positionBone{};
    std::uint8_t normalBone{};
};

struct MDLTexture
{
    std::string   name;
    std::uint32_t flags{};
    std::uint32_t width{};
    std::uint32_t height{};
};

//Shared studio geometry and texture slots. Producers preserve GoldSrc triangle winding and mesh order. Vertices
//may be shared if all attributes agree, including the independent position and normal bone indices and texel UV.
struct MDLModel
{
    //The model flags of the main file and the asset's extra ones; the flags of each bone, the asset's or the file's.
    std::uint32_t              flags{};
    std::uint32_t              boneCount{};
    std::vector<std::uint32_t> boneFlags;

    std::vector<MDLBodyPart>   bodyParts;
    std::vector<MDLSubmodel>   submodels;
    std::vector<MDLMesh>       meshes;
    std::vector<MDLVertex>     vertices;
    std::vector<std::uint32_t> indices;

    //The texture header: its textures and skinFamilyCount families of skinRefCount texture indices each, empty when the
    //header has no skin table.
    std::vector<MDLTexture>   textures;
    std::uint32_t             skinRefCount{};
    std::uint32_t             skinFamilyCount{};
    std::vector<std::int16_t> skinRefs;
};

//Static CPU data owned within one module. Both bindings and materials address model.textures by slot, independent
//of the skin family. The caller owns the resources named by AssetId. No source bytes, pose or instance overrides.
struct StudioRenderAsset
{
    MDLModel                    model;
    std::vector<TextureBinding> textureBindings;
    std::vector<StudioMaterial> materials;
    StudioShadingOverrides      shading;
};

//Textures of a texture whose name starts with "Packed_": up to four images side by side, named by "_D<n>", "_N<n>",
//"_P<n>" and "_S<n>" parts after the prefix (the diffuse, normal, parallax and specular images, n a digit), each image
//a 1 / count wide column of the texture. An image the name does not give is -1.
struct MDLPackedTexture
{
    std::int32_t  diffuse{-1};
    std::int32_t  normal{-1};
    std::int32_t  parallax{-1};
    std::int32_t  specular{-1};
    std::uint32_t count{};
};

//The palette entries GoldSrc's studio renderer remaps to a player's colors in a texture (see ResolveMDLRemapTexture):
//the top color gives its hue to entries low to mid, and the bottom color to entries mid + 1 to high, unless high is 0.
//The entries keep their brightness and saturation, as PaletteHueReplace replaces only the hue. The values are as the
//name writes them and may lie outside the palette: callers check them before indexing it, as GoldSrc does not.
struct MDLRemapTexture
{
    std::int32_t low{};
    std::int32_t mid{};
    std::int32_t high{};
};

//A bone of the main file, in its default pose: position and rotation are mstudiobone_t::value[0..2] and value[3..5],
//the values every animation of the bone adds its deltas to; the rotation is in radians, as the file stores it, about x,
//y and z, which GoldSrc's AngleQuaternion turns into the rotation Rz(z) * Ry(y) * Rx(x). flags are the asset's or the
//file's (see MDLModel::boneFlags).
//bindMatrix takes the bone's coordinates, those of the vertices and normals bound to it (see MDLVertex), into model
//coordinates in the default pose: the bind matrix of its parent times its own rotation and translation, as GoldSrc's
//StudioSetupBones chains bones without animation or controllers. inverseBindMatrix is its inverse. Both are rigid.
struct MDLBone
{
    std::string   name;
    std::int32_t  parent{-1};
    std::uint32_t flags{};
    Vector3       position;
    Vector3       rotation;
    Matrix4       bindMatrix;
    Matrix4       inverseBindMatrix;
};

//The bones of the main file, in file order: a bone's index is its index in the file and the bone index of MDLVertex.
//Every parent comes before its children.
struct MDLSkeleton
{
    std::vector<MDLBone> bones;
};

//The version of the skeleton signature SerializeMDLSkeletonSignature writes.
constexpr std::uint32_t MDLSkeletonSignatureVersion = 1;

//The records of an MDL asset that other files name, as its files store them: the model flags and the name and flags of
//every bone of the main file, and the textures of the texture header.
struct MDLNamedRecords
{
    std::uint32_t              flags{};
    std::vector<std::string>   boneNames;
    std::vector<std::uint32_t> boneFlags;
    std::vector<MDLTexture>    textures;
};

//The pixels of a texture of the texture header: width * height palette indices, row by row from the top row, as the
//file stores them, then the palette that follows them, MDLPaletteColors RGB colors. Index 255 is transparent only in a
//texture with MDLTextureMasked; GoldSrc's other textures draw it with its palette color.
struct MDLTextureImage
{
    std::uint32_t                             width{};
    std::uint32_t                             height{};
    std::vector<std::uint8_t>                 indices;
    std::array<std::uint8_t, MDLPaletteBytes> palette{};
};

//Checks what receivers read of a studio model file and what GoldSrc's loader reads of it, after UtilAssetsIntegrity's
//checks: the header (identifier, version, a length equal to the file size), the bones, the bodyparts with their
//submodels, meshes and triangle commands (every vertex, normal and bone index), the textures with their pixels and
//palettes and the skin families. Everything but the pixels lies before the texture data, the part GoldSrc keeps.
//Sequences, animations, hitboxes and bone controllers are left to the caller, which animates the model.
ErrorCode ValidateMDLFile(const std::uint8_t* pFile, std::uint32_t fileBytes);

//Checks a T.mdl file, of which only the texture header is read: the header, the textures and the skin families.
ErrorCode ValidateMDLTextureFile(const std::uint8_t* pFile, std::uint32_t fileBytes);

//Every shading parameter is finite.
bool ValidStudioShadingParams(const StudioShadingParams& params);

//Checks the files of an asset, its bindings and materials against the texture header, its bone flags against the bones
//and its shading overrides (see MDLAssetView). The bound and material textures themselves are not checked.
ErrorCode ValidateMDLAssetFiles(const MDLAssetView& asset);

//Checks that bodyPart and subModel name a submodel of the asset's file, that boneCount is the bone count of the file and
//that the slots of the texture overrides are textures of the texture header. Every read is bounded, so a recorded asset
//from elsewhere is checked safely.
ErrorCode ValidateMDLSubmodelReference(const MDLAssetView& asset, std::uint32_t bodyPart, std::uint32_t subModel, std::uint32_t boneCount, const TextureBinding* pTextureOverrides, std::uint32_t textureOverrideCount);

//Selection limits shared by all studio sources. The Client keeps only this structure after publishing a file.
struct MDLRecordingMetadata
{
    std::uint32_t              boneCount{};
    std::uint32_t              textureCount{};
    std::vector<std::uint32_t> bodySubmodels;
};
//Requires validated files or a fully built model, respectively. Counts refer to texture slots, not bindings.
MDLRecordingMetadata ReadMDLRecordingMetadata(const MDLAssetView& asset);
MDLRecordingMetadata GetStudioRecordingMetadata(const MDLModel& model);

//Same selection checks as ValidateMDLSubmodelReference without requiring the original files.
ErrorCode ValidateStudioSubmodelReference(const MDLRecordingMetadata& metadata, std::uint32_t bodyPart, std::uint32_t subModel, std::uint32_t boneCount, const TextureBinding* pTextureOverrides, std::uint32_t textureOverrideCount);

//Builds every submodel of an MDL asset; the asset is fully validated first. The triangles of outline shells are left out:
//copies of other meshes, pushed out and turned inside out, that some models draw an outline with. They keep all light
//from the mesh they wrap in a path tracer, and double the outline a renderer draws itself. A shell is a mesh of one
//opaque color in every skin family whose faces point inwards and lie closely outside of other meshes. A model without a
//default pose (see BuildMDLSkeleton) keeps all its triangles. Only the files decide, not the materials of the asset, so
//that every reader of a model leaves out the same meshes.
ErrorCode BuildMDLModel(const MDLAssetView& asset, MDLModel& model);

//Builds the model and copies its static bindings, materials and shading. Same acceptance as BuildMDLModel.
ErrorCode BuildStudioRenderAsset(const MDLAssetView& asset, StudioRenderAsset& render);

//Index in MDLModel::textures of the texture a mesh with skinref draws in skin family skin, as GoldSrc's
//StudioDrawPoints picks it: the first family when the model has no family skin. -1 when the model has no skin table or
//the reference or its texture is out of range, which a T.mdl with fewer references than the model's meshes produces:
//such meshes are not drawn.
std::int32_t ResolveMDLTexture(const MDLModel& model, std::uint32_t skin, std::int32_t skinref);

//The texture a mesh with skinref shows: that of the first skin family, else of the first family that draws it. -1 when
//no family does.
std::int32_t FindMDLDrawnTexture(const MDLModel& model, std::int32_t skinref);

//The packed images a texture name gives (see MDLPackedTexture); none for other names.
MDLPackedTexture ParseMDLPackedTextureName(const std::string& name);

//Whether a texture named name is remapped to a player's colors, as GoldSrc's studio renderer picks such textures, and
//the entries it remaps (see MDLRemapTexture), in remap; remap is unchanged otherwise. Names compare in any case:
//- "DM_Base.bmp" remaps entries 160 to 191 and 192 to 223;
//- a name of 22 characters starting with "Remap", "Remap?_LLL_MMM_HHH.bmp", remaps low LLL, mid MMM and high HHH;
//- a name of 18 characters starting with "Remapc", "Remapc_LLL_MMM.bmp", remaps low LLL and mid MMM, and high is 0.
//Each number is read from its three characters: an optional '-', then digits up to the first other character. Other
//characters of the name are not checked. The name ends at its first null character, as a texture's name does.
bool ResolveMDLRemapTexture(const std::string& name, MDLRemapTexture& remap);

//Builds the skeleton of an MDL asset in its default pose; the asset is fully validated first. Beyond ValidateMDLFile,
//which GoldSrc's loader matches, the skeleton requires what chaining the bones needs: every parent before its child,
//which rules out cycles, finite default values and finite bind matrices. A file failing these is InvalidData and builds
//nothing.
ErrorCode BuildMDLSkeleton(const MDLAssetView& asset, MDLSkeleton& skeleton);

//The bytes that identify a skeleton's structure and default pose, for a hash to compare skeletons by. Little endian,
//version MDLSkeletonSignatureVersion:
//  uint32 version, uint32 bone count, then for each bone in file order:
//  uint32 name length, the name's bytes as the file stores them (no terminator), int32 parent,
//  the IEEE 754 bits of position x, y, z and rotation x, y, z as uint32.
//Bone flags and the bind matrices, which follow from the rest, are not part of it.
std::vector<std::uint8_t> SerializeMDLSkeletonSignature(const MDLSkeleton& skeleton);

//Reads the pixels and palette of texture texture of the texture header of an MDL asset; the asset is fully validated
//first, and a texture out of range is InvalidData.
ErrorCode ReadMDLTextureImage(const MDLAssetView& asset, std::uint32_t texture, MDLTextureImage& image);

//Reads the named records of an MDL asset's files, which are fully validated first; the asset's flags are not read.
ErrorCode ReadMDLNamedRecords(const MDLAssetView& asset, MDLNamedRecords& records);
} // namespace GoldSrcRender

#endif
