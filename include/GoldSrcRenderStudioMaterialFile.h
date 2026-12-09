#if !defined(GOLDSRC_RENDER_STUDIO_MATERIAL_FILE_H)
#    define GOLDSRC_RENDER_STUDIO_MATERIAL_FILE_H

#    ifdef _WIN32
#        pragma once
#    endif

#    include "GoldSrcRenderMDLTypes.h"

#    include <array>
#    include <cstdint>
#    include <string>
#    include <vector>

//Reading of a studio model's material file, "<model>_external.txt" beside "<model>.mdl": entity blocks as in a GoldSrc
//entity lump, whose classnames say what they set on the model:
//  studio_texture           a texture's flags, replacement and normal, parallax and specular images, replace scale and
//                           base specular (see StudioMaterial);
//  studio_efx               the model flags;
//  studio_celshade_control  the model's shading parameters (see StudioShadingOverrides);
//  studio_bone              a bone's flags;
//  studio_sequence          a sequence's flags;
//  studio_lowerbody_control the scale and offsets of a player model's first person lower body.
//Reading is in two steps. ParseStudioMaterialFile reads the text alone into records. ApplyStudioMaterialFile then
//resolves the texture and bone records against an MDL asset; sequences and the lower body, which belong to animation and
//first person play, are left to the caller, which resolves sequences with ResolveStudioMaterialRecord. Loading the images
//is left to the caller too (see ListStudioMaterialImagePaths).
namespace GoldSrcRender
{
//The material file of "<model>.mdl" is "<model>" followed by this suffix.
constexpr const char* StudioMaterialFileSuffix = "_external.txt";

//The images of a studio_texture entity, keyed replacetexture, normaltexture, parallaxtexture and speculartexture.
enum class StudioMaterialImage : std::uint32_t
{
    Replace,
    Normal,
    Parallax,
    Specular,
    Count
};

constexpr std::uint32_t StudioMaterialImageCount = static_cast<std::uint32_t>(StudioMaterialImage::Count);

//The most values a key of a material file has (see StudioShadingKey).
constexpr std::uint32_t StudioMaterialMaxValues = 4;

//The key of a shading parameter in a studio_celshade_control entity, which is also its cvar's name after "r_studio_",
//how many numbers its value has, and whether they are a 0-255 color, which reading normalizes.
struct StudioShadingKey
{
    const char*        szKey;
    StudioShadingParam param;
    std::uint32_t      valueCount;
    bool               bColor;
};

constexpr std::uint32_t StudioShadingParamCount = static_cast<std::uint32_t>(StudioShadingParam::Count);

//Every shading parameter's key, in StudioShadingParam order.
inline constexpr std::array<StudioShadingKey, StudioShadingParamCount> StudioShadingKeys = {{
    {"celshade_specular", StudioShadingParam::CelshadeSpecular, 4, false},
    {"celshade_midpoint", StudioShadingParam::CelshadeMidpoint, 1, false},
    {"celshade_softness", StudioShadingParam::CelshadeSoftness, 1, false},
    {"celshade_shadow_color", StudioShadingParam::CelshadeShadowColor, 3, true},
    {"celshade_head_offset", StudioShadingParam::CelshadeHeadOffset, 3, false},
    {"celshade_lightdir_adjust", StudioShadingParam::CelshadeLightdirAdjust, 2, false},
    {"outline_size", StudioShadingParam::OutlineSize, 1, false},
    {"outline_dark", StudioShadingParam::OutlineDark, 1, false},
    {"rimlight_power", StudioShadingParam::RimlightPower, 1, false},
    {"rimlight_smooth", StudioShadingParam::RimlightSmooth, 1, false},
    {"rimlight_smooth2", StudioShadingParam::RimlightSmooth2, 2, false},
    {"rimlight_color", StudioShadingParam::RimlightColor, 3, true},
    {"rimdark_power", StudioShadingParam::RimdarkPower, 1, false},
    {"rimdark_smooth", StudioShadingParam::RimdarkSmooth, 1, false},
    {"rimdark_smooth2", StudioShadingParam::RimdarkSmooth2, 2, false},
    {"rimdark_color", StudioShadingParam::RimdarkColor, 3, true},
    {"hair_specular_exp", StudioShadingParam::HairSpecularExp, 1, false},
    {"hair_specular_intensity", StudioShadingParam::HairSpecularIntensity, 3, false},
    {"hair_specular_noise", StudioShadingParam::HairSpecularNoise, 4, false},
    {"hair_specular_exp2", StudioShadingParam::HairSpecularExp2, 1, false},
    {"hair_specular_intensity2", StudioShadingParam::HairSpecularIntensity2, 3, false},
    {"hair_specular_noise2", StudioShadingParam::HairSpecularNoise2, 4, false},
    {"hair_specular_smooth", StudioShadingParam::HairSpecularSmooth, 2, false},
    {"hair_shadow_offset", StudioShadingParam::HairShadowOffset, 2, false},
}};

//What a diagnostic of a material file reports. The first four are syntax errors, after which the file sets nothing,
//as GoldSrc then ignores the whole file; the others leave out one key or entity.
enum class StudioMaterialIssue : std::uint32_t
{
    //value is a token found where an entity should start.
    UnexpectedToken,
    //The file ends inside an entity.
    MissingClosingBrace,
    //key is a key whose entity closes before its value.
    MissingValue,
    //An entity has no classname; it is skipped and reading goes on.
    MissingClassname,
    //A studio_texture entity has no basetexture.
    MissingBaseTexture,
    //key of an entity of classname has value, which does not parse.
    InvalidValue,
    //A studio_texture entity names textures of a model without any.
    NoTextures,
    //An entity of classname names value, which is not a record of the model.
    UnknownName,
    //An entity of classname numbers record value, which the model does not have.
    UnknownIndex
};

struct StudioMaterialDiagnostic
{
    StudioMaterialIssue issue{};
    std::string         classname;
    std::string         key;
    std::string         value;
};

//A studio_texture entity: the texture it names ("*" names every texture), the flags it sets or, after a '-', clears, in
//the order they apply, the images it names (empty for none), and its replace scale and base specular when it sets them.
//A replace scale of one number scales both axes.
struct StudioMaterialTextureRecord
{
    std::string                                       baseTexture;
    std::vector<std::string>                          flags;
    std::array<std::string, StudioMaterialImageCount> images;
    bool                                              bReplaceScale{};
    Vector2                                           replaceScale;
    bool                                              bBaseSpecular{};
    Vector2                                           baseSpecular;
};

//A studio_bone or studio_sequence entity: the record it names, by its "name" key when it has one, otherwise by its
//"index" key, and the flag its "flags" key sets or clears (empty for none).
struct StudioMaterialRecordFlags
{
    std::string name;
    std::string index;
    std::string flags;
};

//What the studio_lowerbody_control entities set, each value only when its flag is set. A value that does not parse is
//reported and keeps the earlier one, where GoldSrc's loader sets a scale of zero or keeps the earlier offsets.
struct StudioMaterialLowerBody
{
    bool    bScale{};
    float   scale{};
    bool    bOrigin{};
    Vector3 origin;
    bool    bDuckOrigin{};
    Vector3 duckOrigin;
};

//The records of a material file, each list in file order. modelFlags holds the flag each studio_efx entity sets or
//clears; shading and lowerBody hold what all their entities set, later entities replacing earlier values.
struct StudioMaterialFile
{
    std::vector<StudioMaterialTextureRecord> textures;
    std::vector<std::string>                 modelFlags;
    StudioShadingOverrides                   shading;
    std::vector<StudioMaterialRecordFlags>   bones;
    std::vector<StudioMaterialRecordFlags>   sequences;
    StudioMaterialLowerBody                  lowerBody;
    std::vector<StudioMaterialDiagnostic>    diagnostics;
};

//An image a studio_texture entity names for a texture: its value as the file writes it, whether the texture is
//mipmapped, which the texture's flags decide (no MDLTextureNoMips) as they stand after the entity's flags, and its place
//among every image request of the file, counted from zero in the order GoldSrc's loader loads them: entity by entity,
//for each texture the entity names in texture order, its replace, normal, parallax and specular images. A caller that
//caches images by path loads them in this order to keep the mipmapping of the request GoldSrc loads first.
struct StudioMaterialFileImage
{
    std::string   value;
    bool          bMipmap{};
    std::uint32_t order{};
};

//What a material file sets for one texture of the texture header: its flags, starting from the file's; for each image,
//every request of the entities naming it, in file order, of which the last one that loads is used, as GoldSrc keeps
//the earlier image when a later one fails to load; and the rest as the last entity naming it sets them (see
//StudioMaterial).
struct StudioMaterialFileTexture
{
    std::uint32_t                                                              textureIndex{};
    std::uint32_t                                                              flags{};
    std::array<std::vector<StudioMaterialFileImage>, StudioMaterialImageCount> images;
    Vector2                                                                    replaceScale;
    bool                                                                       bBaseSpecular{};
    Vector2                                                                    baseSpecular;
};

//What a material file sets on a model: the textures it names, in texture order, the model flags it adds to the main
//file's (see MDLAssetView::extraModelFlags; it cannot clear them), the flags of every bone of the main file, starting
//from the file's, and the shading parameters.
struct StudioMaterialFileModel
{
    std::vector<StudioMaterialFileTexture> textures;
    std::uint32_t                          extraModelFlags{};
    StudioShadingOverrides                 shading;
    std::vector<std::uint32_t>             boneFlags;
    std::vector<StudioMaterialDiagnostic>  diagnostics;
};

//The flags a material file names, by the names of GoldSrc's headers: STUDIO_NF_* for textures, FMODEL_* and EF_* for
//the model, STUDIO_BF_* for bones and STUDIO_SF_* for sequences.
enum class StudioMaterialFlagKind : std::uint32_t
{
    Texture,
    Model,
    Bone,
    Sequence
};

//Reads exactly count numbers, separated by spaces, from szText into pValues; colors are 0-255 channels, clamped and
//normalized. False, leaving pValues unchanged, for another count or more than StudioMaterialMaxValues.
bool ParseStudioMaterialValues(const char* szText, std::uint32_t count, bool bColor, float* pValues);

//Sets parameter param of params from the values its key reads (see StudioShadingKey).
void SetStudioShadingParam(StudioShadingParams& params, StudioShadingParam param, const float* pValues);

//Writes parameter param of params into pValues, as many values as its key reads (see StudioShadingKey): the inverse of
//SetStudioShadingParam.
void GetStudioShadingParam(const StudioShadingParams& params, StudioShadingParam param, float* pValues);

//Sets in flags the flag of kind that value names, or clears it when value is that name after a '-'. Names are case
//sensitive; other values leave flags unchanged.
void ApplyStudioMaterialFlag(StudioMaterialFlagKind kind, const std::string& value, std::uint32_t& flags);

//Reads the text of a material file into file, as GoldSrc reads entity lumps: quoted or bare tokens, "//" comments,
//entities between braces. A key given twice keeps its last value, except "flags" of studio_texture, which keeps every
//value, the last one first. A syntax error is InvalidData and leaves only its diagnostic in file.
ErrorCode ParseStudioMaterialFile(const char* szText, StudioMaterialFile& file);

//The record of names that an entity of szClassname names (see StudioMaterialRecordFlags): -1 when it names none, or
//names one that is not there, which adds an UnknownName or UnknownIndex diagnostic. Names are case sensitive.
std::int32_t ResolveStudioMaterialRecord(const StudioMaterialRecordFlags& record, const char* szClassname, const std::vector<std::string>& names, std::vector<StudioMaterialDiagnostic>& diagnostics);

//Resolves the texture, model, bone and shading records of file against the files of an MDL asset, which are fully
//validated first; the asset's bindings, materials and flags are not read. Textures and bones are matched by their
//names, case sensitive. A base_specular that does not parse is reported once per entity, where GoldSrc's loader reports
//it once per texture the entity names. A result with values that are not finite, which GoldSrc's renderer rejects, is
//InvalidData and leaves only the diagnostics in model.
ErrorCode ApplyStudioMaterialFile(const StudioMaterialFile& file, const MDLAssetView& asset, StudioMaterialFileModel& model);

//The paths of an image a material file names, in the order GoldSrc tries them: the value itself when it starts with
//"models" and a path separator, in any case, then the value under "gfx/". A value without extension gets ".tga".
std::vector<std::string> ListStudioMaterialImagePaths(const std::string& value);
} // namespace GoldSrcRender

#endif
