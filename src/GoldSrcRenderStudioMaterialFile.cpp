#include "GoldSrcRenderStudioMaterialFile.h"
#include "GoldSrcRenderMDL.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <utility>

namespace GoldSrcRender
{
//Tokens of an entity text, as GoldSrc's COM_Parse cuts them: the longest token it keeps, the longest key or classname
//its entity parser keeps, and the characters that are tokens of their own.
constexpr std::size_t EntityTokenMaxLength = 1023;
constexpr std::size_t EntityKeyMaxLength   = 255;
constexpr const char* EntitySingleTokens   = "{}()':,";
constexpr char        EntityQuote          = '"';
constexpr char        EntityOpenBrace      = '{';
constexpr char        EntityCloseBrace     = '}';
constexpr char        EntityCommentChar    = '/';
constexpr char        EntityLineEnd        = '\n';
constexpr char        EntitySpace          = ' ';

//A flag that a material file clears is named after this character.
constexpr char StudioMaterialClearFlag = '-';

//GoldSrc's Q_atoi reads hexadecimal numbers after this prefix, and a character's code after a quote.
constexpr const char*  HexadecimalPrefix     = "0x";
constexpr std::size_t  HexadecimalPrefixSize = 2;
constexpr char         CharacterCodePrefix   = '\'';
constexpr std::int32_t DecimalBase           = 10;
constexpr std::int32_t HexadecimalBase       = 16;

//A color channel of a material file, 0-255 as GoldSrc writes colors.
constexpr float StudioColorChannelMax = 255;

//The directories of material images (see ListStudioMaterialImagePaths).
constexpr const char* StudioMaterialModelsDirectory = "models";
constexpr const char* StudioMaterialGfxDirectory    = "gfx/";
constexpr const char* StudioMaterialDefaultExt      = ".tga";

//The classnames and keys of a material file.
constexpr const char* EntityClassnameKey           = "classname";
constexpr const char* StudioTextureClassname       = "studio_texture";
constexpr const char* StudioEfxClassname           = "studio_efx";
constexpr const char* StudioCelshadeClassname      = "studio_celshade_control";
constexpr const char* StudioBoneClassname          = "studio_bone";
constexpr const char* StudioSequenceClassname      = "studio_sequence";
constexpr const char* StudioLowerBodyClassname     = "studio_lowerbody_control";
constexpr const char* StudioBaseTextureKey         = "basetexture";
constexpr const char* StudioFlagsKey               = "flags";
constexpr const char* StudioReplaceScaleKey        = "replacescale";
constexpr const char* StudioBaseSpecularKey        = "base_specular";
constexpr const char* StudioRecordNameKey          = "name";
constexpr const char* StudioRecordIndexKey         = "index";
constexpr const char* StudioLowerBodyScaleKey      = "model_scale";
constexpr const char* StudioLowerBodyOriginKey     = "model_origin";
constexpr const char* StudioLowerBodyDuckOriginKey = "duck_model_origin";
constexpr const char* StudioTextureEveryName       = "*";

//The keys of the images of a studio_texture entity, in StudioMaterialImage order.
constexpr std::array<const char*, StudioMaterialImageCount> StudioImageKeys = {"replacetexture", "normaltexture", "parallaxtexture", "speculartexture"};

//The numbers of a base specular, a replace scale (one for both axes, or one for each), a lower body scale and a lower
//body origin.
constexpr int           StudioUniformScaleValues    = 1;
constexpr int           StudioAxisScaleValues       = 2;
constexpr std::uint32_t StudioBaseSpecularValues    = 2;
constexpr std::uint32_t StudioLowerBodyScaleValues  = 1;
constexpr std::uint32_t StudioLowerBodyOriginValues = 3;

//A flag a material file names, by the name of GoldSrc's header.
struct StudioMaterialFlagName
{
    const char*   szName;
    std::uint32_t flag;
};

static const StudioMaterialFlagName s_TextureFlags[] = {
    {"STUDIO_NF_FLATSHADE", MDLTextureFlatShade},
    {"STUDIO_NF_CHROME", MDLTextureChrome},
    {"STUDIO_NF_FULLBRIGHT", MDLTextureFullbright},
    {"STUDIO_NF_NOMIPS", MDLTextureNoMips},
    {"STUDIO_NF_ALPHA", MDLTextureAlpha},
    {"STUDIO_NF_ADDITIVE", MDLTextureAdditive},
    {"STUDIO_NF_MASKED", MDLTextureMasked},
    {"STUDIO_NF_CELSHADE", MDLTextureCelshade},
    {"STUDIO_NF_CELSHADE_FACE", MDLTextureCelshadeFace},
    {"STUDIO_NF_CELSHADE_HAIR", MDLTextureCelshadeHair},
    {"STUDIO_NF_HASOUTLINE", MDLTextureHasOutline},
    {"STUDIO_NF_DOUBLE_FACE", MDLTextureDoubleFace},
    {"STUDIO_NF_NOOUTLINE", MDLTextureNoOutline},
};

//GoldSrc's model flags (studiohdr_t::flags), FMODEL_* and the EF_* names of the same bits.
static const StudioMaterialFlagName s_ModelFlags[] = {
    {"FMODEL_ROCKET", 0x1},
    {"FMODEL_GRENADE", 0x2},
    {"FMODEL_GIB", 0x4},
    {"FMODEL_ROTATE", 0x8},
    {"FMODEL_TRACER", 0x10},
    {"FMODEL_ZOMGIB", 0x20},
    {"FMODEL_TRACER2", 0x40},
    {"FMODEL_TRACER3", 0x80},
    {"FMODEL_DYNAMIC_LIGHT", 0x100},
    {"FMODEL_TRACE_HITBOX", 0x200},
    {"FMODEL_FORCESKYLIGHT", 0x400},
    {"FMODEL_OUTLINE", MDLModelOutline},
    {"FMODEL_NOBLOOM", 0x2000},
    {"FMODEL_NOSHADOW", 0x4000},
    {"EF_ROCKET", 0x1},
    {"EF_GRENADE", 0x2},
    {"EF_GIB", 0x4},
    {"EF_ROTATE", 0x8},
    {"EF_TRACER", 0x10},
    {"EF_ZOMGIB", 0x20},
    {"EF_TRACER2", 0x40},
    {"EF_TRACER3", 0x80},
    {"EF_NOSHADELIGHT", 0x100},
    {"EF_HITBOXCOLLISIONS", 0x200},
    {"EF_FORCESKYLIGHT", 0x400},
    {"EF_OUTLINE", MDLModelOutline},
};

static const StudioMaterialFlagName s_BoneFlags[] = {
    {"STUDIO_BF_LOWERBODY", MDLBoneLowerBody},
};

static const StudioMaterialFlagName s_SequenceFlags[] = {
    {"STUDIO_SF_HIDE_LOWERBODY", MDLSequenceHideLowerBody},
};

template <std::size_t Count>
static void ApplyFlagName(const StudioMaterialFlagName (&names)[Count], const std::string& value, std::uint32_t& flags)
{
    const bool bClear = !value.empty() && value.front() == StudioMaterialClearFlag;
    const auto name   = bClear ? value.substr(1) : value;

    for (const auto& flagName : names)
    {
        if (name != flagName.szName)
            continue;

        if (bClear)
            flags &= ~flagName.flag;
        else
            flags |= flagName.flag;
    }
}

void ApplyStudioMaterialFlag(StudioMaterialFlagKind kind, const std::string& value, std::uint32_t& flags)
{
    switch (kind)
    {
        case StudioMaterialFlagKind::Texture: ApplyFlagName(s_TextureFlags, value, flags); break;
        case StudioMaterialFlagKind::Model: ApplyFlagName(s_ModelFlags, value, flags); break;
        case StudioMaterialFlagKind::Bone: ApplyFlagName(s_BoneFlags, value, flags); break;
        case StudioMaterialFlagKind::Sequence: ApplyFlagName(s_SequenceFlags, value, flags); break;
        default: break;
    }
}

bool ParseStudioMaterialValues(const char* szText, std::uint32_t count, bool bColor, float* pValues)
{
    std::array<float, StudioMaterialMaxValues> parsed{};

    if (!szText || count > StudioMaterialMaxValues)
        return false;

    //Exactly count numbers: GoldSrc's sscanf reads up to four, and any other count fails.
    if (std::sscanf(szText, "%f %f %f %f", &parsed[0], &parsed[1], &parsed[2], &parsed[3]) != static_cast<int>(count))
        return false;

    for (std::uint32_t i = 0; i < count; ++i)
        pValues[i] = bColor ? std::clamp(parsed[i], 0.0f, StudioColorChannelMax) / StudioColorChannelMax : parsed[i];

    return true;
}

void SetStudioShadingParam(StudioShadingParams& params, StudioShadingParam param, const float* v)
{
    using Param = StudioShadingParam;

    switch (param)
    {
        case Param::CelshadeSpecular: std::copy_n(v, params.celshadeSpecular.size(), params.celshadeSpecular.begin()); break;
        case Param::CelshadeMidpoint: params.celshadeMidpoint = v[0]; break;
        case Param::CelshadeSoftness: params.celshadeSoftness = v[0]; break;
        case Param::CelshadeShadowColor: params.celshadeShadowColor = {v[0], v[1], v[2]}; break;
        case Param::CelshadeHeadOffset: params.celshadeHeadOffset = {v[0], v[1], v[2]}; break;
        case Param::CelshadeLightdirAdjust: params.celshadeLightdirAdjust = {v[0], v[1]}; break;
        case Param::OutlineSize: params.outlineSize = v[0]; break;
        case Param::OutlineDark: params.outlineDark = v[0]; break;
        case Param::RimlightPower: params.rimlightPower = v[0]; break;
        case Param::RimlightSmooth: params.rimlightSmooth = v[0]; break;
        case Param::RimlightSmooth2: params.rimlightSmooth2 = {v[0], v[1]}; break;
        case Param::RimlightColor: params.rimlightColor = {v[0], v[1], v[2]}; break;
        case Param::RimdarkPower: params.rimdarkPower = v[0]; break;
        case Param::RimdarkSmooth: params.rimdarkSmooth = v[0]; break;
        case Param::RimdarkSmooth2: params.rimdarkSmooth2 = {v[0], v[1]}; break;
        case Param::RimdarkColor: params.rimdarkColor = {v[0], v[1], v[2]}; break;
        case Param::HairSpecularExp: params.hairSpecularExp = v[0]; break;
        case Param::HairSpecularIntensity: params.hairSpecularIntensity = {v[0], v[1], v[2]}; break;
        case Param::HairSpecularNoise: std::copy_n(v, params.hairSpecularNoise.size(), params.hairSpecularNoise.begin()); break;
        case Param::HairSpecularExp2: params.hairSpecularExp2 = v[0]; break;
        case Param::HairSpecularIntensity2: params.hairSpecularIntensity2 = {v[0], v[1], v[2]}; break;
        case Param::HairSpecularNoise2: std::copy_n(v, params.hairSpecularNoise2.size(), params.hairSpecularNoise2.begin()); break;
        case Param::HairSpecularSmooth: params.hairSpecularSmooth = {v[0], v[1]}; break;
        case Param::HairShadowOffset: params.hairShadowOffset = {v[0], v[1]}; break;
        default: break;
    }
}

//The tokens of an entity text, read one at a time as GoldSrc's COM_Parse reads them.
class CEntityTokenizer
{
public:
    explicit CEntityTokenizer(const char* szText) :
        m_pNext(szText)
    {
    }

    //Reads the next token into m_Token; false, with an empty token, at the end of the text.
    bool Next()
    {
        m_Token.clear();

        if (!SkipSpaceAndComments())
            return false;

        const auto c = *m_pNext;

        if (c == EntityQuote)
        {
            ReadQuoted();
        }
        else if (IsSingleToken(c))
        {
            m_Token.push_back(c);
            ++m_pNext;
        }
        else
        {
            ReadWord();
        }

        return true;
    }

    //The first character of the token, which the entity parser compares braces with; zero for an empty token.
    char First() const
    {
        return m_Token.empty() ? '\0' : m_Token.front();
    }

    const std::string& Token() const
    {
        return m_Token;
    }

private:
    static bool IsSpace(char c)
    {
        //Bytes above 0x7f are not spaces.
        return static_cast<unsigned char>(c) <= static_cast<unsigned char>(EntitySpace);
    }

    static bool IsSingleToken(char c)
    {
        return c && std::strchr(EntitySingleTokens, c);
    }

    //Skips spaces and comments to the next token; false at the end of the text.
    bool SkipSpaceAndComments()
    {
        for (;;)
        {
            while (*m_pNext && IsSpace(*m_pNext))
                ++m_pNext;

            if (!*m_pNext)
                return false;

            const bool bComment = m_pNext[0] == EntityCommentChar && m_pNext[1] == EntityCommentChar;

            if (!bComment)
                return true;

            while (*m_pNext && *m_pNext != EntityLineEnd)
                ++m_pNext;
        }
    }

    //A quoted token ends at its closing quote, at the end of the text or, past the longest token, one character later,
    //which is dropped. The text after an unclosed quote ends the token: GoldSrc reads past the text there.
    void ReadQuoted()
    {
        ++m_pNext;

        for (;;)
        {
            const auto c = *m_pNext;

            if (!c)
                return;

            ++m_pNext;

            if (c == EntityQuote || m_Token.size() >= EntityTokenMaxLength)
                return;

            m_Token.push_back(c);
        }
    }

    //A bare token ends before a space, a single character token or past the longest token.
    void ReadWord()
    {
        do
        {
            m_Token.push_back(*m_pNext);
            ++m_pNext;
        } while (*m_pNext && !IsSpace(*m_pNext) && !IsSingleToken(*m_pNext) && m_Token.size() < EntityTokenMaxLength);
    }

    const char* m_pNext;
    std::string m_Token;
};

//An entity of a material file: its classname and keys, in file order.
struct StudioMaterialEntity
{
    std::string                                      classname;
    std::vector<std::pair<std::string, std::string>> keys;
};

//The value of key, the last one the entity gives; null when it has none.
static const std::string* FindEntityValue(const StudioMaterialEntity& entity, const char* szKey)
{
    const auto pair = std::find_if(entity.keys.rbegin(), entity.keys.rend(), [szKey](const auto& keyValue) { return keyValue.first == szKey; });

    return pair == entity.keys.rend() ? nullptr : &pair->second;
}

//The value of key, empty when the entity has none.
static std::string GetEntityValue(const StudioMaterialEntity& entity, const char* szKey)
{
    const auto pValue = FindEntityValue(entity, szKey);

    return pValue ? *pValue : std::string();
}

static std::string TruncateEntityKey(const std::string& key)
{
    return key.substr(0, EntityKeyMaxLength);
}

//The classname of the entity whose first token tokens has read: the value of its first "classname" key, before which
//every key and value is skipped; false when the entity closes or the text ends first. tokens is a copy, so reading the
//entity starts again from its first key.
static bool FindEntityClassname(CEntityTokenizer tokens, std::string& classname)
{
    bool bToken = tokens.Next();

    while (bToken && tokens.First() != EntityCloseBrace)
    {
        const auto key = TruncateEntityKey(tokens.Token());

        bToken = tokens.Next();

        if (key == EntityClassnameKey)
        {
            classname = tokens.Token();
            return true;
        }

        if (!bToken)
            return false;

        bToken = tokens.Next();
    }

    return false;
}

//Reads the entity after its opening brace, as GoldSrc's entity parser does: an entity without classname is skipped to
//its closing brace. False, with the diagnostic in diagnostics, on a syntax error.
static bool ReadEntity(CEntityTokenizer& tokens, std::vector<StudioMaterialEntity>& entities, std::vector<StudioMaterialDiagnostic>& diagnostics)
{
    std::string classname;

    if (!FindEntityClassname(tokens, classname))
    {
        diagnostics.push_back({StudioMaterialIssue::MissingClassname, {}, {}, {}});

        while (tokens.Next() && tokens.First() != EntityCloseBrace)
        {
        }

        return true;
    }

    StudioMaterialEntity entity;
    entity.classname = classname;
    entity.keys.emplace_back(EntityClassnameKey, classname);

    //GoldSrc keeps at most a key's length of the classname to compare values with.
    const auto keptClassname = TruncateEntityKey(classname);

    for (;;)
    {
        const bool bKey = tokens.Next();

        if (tokens.First() == EntityCloseBrace)
            break;

        if (!bKey)
        {
            diagnostics.push_back({StudioMaterialIssue::MissingClosingBrace, classname, {}, {}});
            return false;
        }

        //Spaces that end a key are dropped.
        auto key = TruncateEntityKey(tokens.Token());
        key.erase(key.find_last_not_of(EntitySpace) + 1);

        const bool bValue = tokens.Next();

        if (!bValue)
        {
            diagnostics.push_back({StudioMaterialIssue::MissingClosingBrace, classname, key, {}});
            return false;
        }

        if (tokens.First() == EntityCloseBrace)
        {
            diagnostics.push_back({StudioMaterialIssue::MissingValue, classname, key, {}});
            return false;
        }

        //GoldSrc drops every pair whose value is the classname, which drops the classname key read again here.
        if (tokens.Token() == keptClassname)
            continue;

        entity.keys.emplace_back(std::move(key), tokens.Token());
    }

    entities.push_back(std::move(entity));

    return true;
}

static bool ReadEntities(const char* szText, std::vector<StudioMaterialEntity>& entities, std::vector<StudioMaterialDiagnostic>& diagnostics)
{
    CEntityTokenizer tokens(szText);

    while (tokens.Next())
    {
        if (tokens.First() != EntityOpenBrace)
        {
            diagnostics.push_back({StudioMaterialIssue::UnexpectedToken, {}, {}, tokens.Token()});
            return false;
        }

        if (!ReadEntity(tokens, entities, diagnostics))
            return false;
    }

    return true;
}

//Reads the numbers of key into pValues when the entity gives it; a value that does not parse is reported and left out.
static bool ReadEntityValues(const StudioMaterialEntity& entity, const char* szKey, std::uint32_t count, bool bColor, float* pValues, std::vector<StudioMaterialDiagnostic>& diagnostics)
{
    const auto value = GetEntityValue(entity, szKey);

    if (value.empty())
        return false;

    if (!ParseStudioMaterialValues(value.c_str(), count, bColor, pValues))
    {
        diagnostics.push_back({StudioMaterialIssue::InvalidValue, entity.classname, szKey, value});
        return false;
    }

    return true;
}

static void ReadTextureRecord(const StudioMaterialEntity& entity, StudioMaterialFile& file)
{
    StudioMaterialTextureRecord record;
    record.baseTexture = GetEntityValue(entity, StudioBaseTextureKey);

    if (record.baseTexture.empty())
    {
        file.diagnostics.push_back({StudioMaterialIssue::MissingBaseTexture, entity.classname, StudioBaseTextureKey, {}});
        return;
    }

    for (auto pair = entity.keys.rbegin(); pair != entity.keys.rend(); ++pair)
    {
        if (pair->first == StudioFlagsKey)
            record.flags.push_back(pair->second);
    }

    for (std::uint32_t i = 0; i < StudioMaterialImageCount; ++i)
        record.images[i] = GetEntityValue(entity, StudioImageKeys[i]);

    //One scale for both axes, or one for each; GoldSrc ignores a scale that does not parse.
    const auto replaceScale = GetEntityValue(entity, StudioReplaceScaleKey);

    float      scales[StudioAxisScaleValues]{};
    const auto scaleCount = replaceScale.empty() ? 0 : std::sscanf(replaceScale.c_str(), "%f %f", &scales[0], &scales[1]);

    if (scaleCount == StudioUniformScaleValues)
    {
        record.bReplaceScale = true;
        record.replaceScale  = {scales[0], scales[0]};
    }
    else if (scaleCount == StudioAxisScaleValues)
    {
        record.bReplaceScale = true;
        record.replaceScale  = {scales[0], scales[1]};
    }

    float baseSpecular[StudioBaseSpecularValues]{};

    if (ReadEntityValues(entity, StudioBaseSpecularKey, StudioBaseSpecularValues, false, baseSpecular, file.diagnostics))
    {
        record.bBaseSpecular = true;
        record.baseSpecular  = {baseSpecular[0], baseSpecular[1]};
    }

    file.textures.push_back(std::move(record));
}

static void ReadShadingRecord(const StudioMaterialEntity& entity, StudioMaterialFile& file)
{
    for (const auto& key : StudioShadingKeys)
    {
        float values[StudioMaterialMaxValues]{};

        if (!ReadEntityValues(entity, key.szKey, key.valueCount, key.bColor, values, file.diagnostics))
            continue;

        SetStudioShadingParam(file.shading.values, key.param, values);
        file.shading.mask |= 1u << static_cast<std::uint32_t>(key.param);
    }
}

static StudioMaterialRecordFlags ReadRecordFlags(const StudioMaterialEntity& entity)
{
    return {GetEntityValue(entity, StudioRecordNameKey), GetEntityValue(entity, StudioRecordIndexKey), GetEntityValue(entity, StudioFlagsKey)};
}

static void ReadLowerBodyRecord(const StudioMaterialEntity& entity, StudioMaterialFile& file)
{
    auto& lowerBody = file.lowerBody;

    float scale{};
    float origin[StudioLowerBodyOriginValues]{};

    if (ReadEntityValues(entity, StudioLowerBodyScaleKey, StudioLowerBodyScaleValues, false, &scale, file.diagnostics))
    {
        lowerBody.bScale = true;
        lowerBody.scale  = scale;
    }

    if (ReadEntityValues(entity, StudioLowerBodyOriginKey, StudioLowerBodyOriginValues, false, origin, file.diagnostics))
    {
        lowerBody.bOrigin = true;
        lowerBody.origin  = {origin[0], origin[1], origin[2]};
    }

    if (ReadEntityValues(entity, StudioLowerBodyDuckOriginKey, StudioLowerBodyOriginValues, false, origin, file.diagnostics))
    {
        lowerBody.bDuckOrigin = true;
        lowerBody.duckOrigin  = {origin[0], origin[1], origin[2]};
    }
}

ErrorCode ParseStudioMaterialFile(const char* szText, StudioMaterialFile& file)
{
    file = {};

    if (!szText)
        return ErrorCode::InvalidData;

    std::vector<StudioMaterialEntity> entities;
    StudioMaterialFile                read;

    if (!ReadEntities(szText, entities, read.diagnostics))
    {
        file.diagnostics = std::move(read.diagnostics);
        return ErrorCode::InvalidData;
    }

    for (const auto& entity : entities)
    {
        const auto& classname = entity.classname;

        if (classname == StudioTextureClassname)
        {
            ReadTextureRecord(entity, read);
        }
        else if (classname == StudioEfxClassname)
        {
            read.modelFlags.push_back(GetEntityValue(entity, StudioFlagsKey));
        }
        else if (classname == StudioCelshadeClassname)
        {
            ReadShadingRecord(entity, read);
        }
        else if (classname == StudioBoneClassname)
        {
            read.bones.push_back(ReadRecordFlags(entity));
        }
        else if (classname == StudioSequenceClassname)
        {
            read.sequences.push_back(ReadRecordFlags(entity));
        }
        else if (classname == StudioLowerBodyClassname)
        {
            ReadLowerBodyRecord(entity, read);
        }
    }

    file = std::move(read);

    return ErrorCode::None;
}

//A number as GoldSrc's Q_atoi reads it: an optional '-', then hexadecimal digits after "0x", a character's code after
//a quote, or decimal digits, up to the first character that is not one.
static std::int32_t ParseGoldSrcInteger(const std::string& text)
{
    const bool bNegative = !text.empty() && text.front() == '-';
    const auto digits    = text.substr(bNegative ? 1 : 0);
    const auto sign      = bNegative ? -1 : 1;

    const bool bHexadecimal = digits.size() >= HexadecimalPrefixSize && digits[0] == HexadecimalPrefix[0] && std::tolower(static_cast<unsigned char>(digits[1])) == HexadecimalPrefix[1];

    if (!bHexadecimal && !digits.empty() && digits.front() == CharacterCodePrefix)
        return sign * (digits.size() > 1 ? digits[1] : 0);

    const auto base = bHexadecimal ? HexadecimalBase : DecimalBase;

    std::uint32_t value = 0;

    for (std::size_t i = bHexadecimal ? HexadecimalPrefixSize : 0; i < digits.size(); ++i)
    {
        const auto c     = static_cast<unsigned char>(digits[i]);
        const auto digit = std::isdigit(c) ? c - '0' : bHexadecimal && std::isxdigit(c) ? std::tolower(c) - 'a' + DecimalBase :
                                                                                          -1;

        if (digit < 0)
            break;

        value = value * static_cast<std::uint32_t>(base) + static_cast<std::uint32_t>(digit);
    }

    return sign * static_cast<std::int32_t>(value);
}

std::int32_t FindStudioMaterialRecord(const StudioMaterialRecordFlags& record, const char* szClassname, const std::vector<std::string>& names, std::vector<StudioMaterialDiagnostic>& diagnostics)
{
    if (!record.name.empty())
    {
        const auto name = std::find(names.begin(), names.end(), record.name);

        if (name != names.end())
            return static_cast<std::int32_t>(name - names.begin());

        diagnostics.push_back({StudioMaterialIssue::UnknownName, szClassname, StudioRecordNameKey, record.name});
        return -1;
    }

    if (record.index.empty())
        return -1;

    const auto index = ParseGoldSrcInteger(record.index);

    if (index >= 0 && static_cast<std::size_t>(index) < names.size())
        return index;

    diagnostics.push_back({StudioMaterialIssue::UnknownIndex, szClassname, StudioRecordIndexKey, record.index});
    return -1;
}

//Applies a studio_texture record to the textures it names, as GoldSrc's material loader does: flags first, then the
//images, whose mipmapping follows the flags so far, the replace scale and the base specular.
static void ApplyTextureRecord(const StudioMaterialTextureRecord& record, const std::vector<MDLTexture>& textures, std::vector<StudioMaterialFileTexture>& materials, std::vector<bool>& used)
{
    for (std::size_t i = 0; i < textures.size(); ++i)
    {
        const bool bNamed = record.baseTexture == StudioTextureEveryName || record.baseTexture == textures[i].name;

        if (!bNamed)
            continue;

        auto& material = materials[i];

        for (const auto& flag : record.flags)
            ApplyStudioMaterialFlag(StudioMaterialFlagKind::Texture, flag, material.flags);

        const bool bMipmap = !(material.flags & MDLTextureNoMips);

        for (std::uint32_t j = 0; j < StudioMaterialImageCount; ++j)
        {
            if (!record.images[j].empty())
                material.images[j] = {record.images[j], bMipmap};
        }

        if (record.bReplaceScale)
            material.replaceScale = record.replaceScale;

        if (record.bBaseSpecular)
        {
            material.bBaseSpecular = true;
            material.baseSpecular  = record.baseSpecular;
        }

        used[i] = true;
    }
}

ErrorCode ApplyStudioMaterialFile(const StudioMaterialFile& file, const MDLAssetView& asset, StudioMaterialFileModel& model)
{
    model = {};

    MDLNamedRecords records;

    const auto code = ReadMDLNamedRecords(asset, records);
    if (!Succeeded(code))
        return code;

    StudioMaterialFileModel applied;
    applied.modelFlags = records.flags;
    applied.shading    = file.shading;
    applied.boneFlags  = records.boneFlags;

    std::vector<StudioMaterialFileTexture> materials;
    std::vector<bool>                      used(records.textures.size());

    for (std::uint32_t i = 0; i < records.textures.size(); ++i)
    {
        StudioMaterialFileTexture material;
        material.textureIndex = i;
        material.flags        = records.textures[i].flags;

        materials.push_back(material);
    }

    for (const auto& record : file.textures)
    {
        if (records.textures.empty())
        {
            applied.diagnostics.push_back({StudioMaterialIssue::NoTextures, StudioTextureClassname, StudioBaseTextureKey, record.baseTexture});
            continue;
        }

        ApplyTextureRecord(record, records.textures, materials, used);
    }

    for (std::size_t i = 0; i < materials.size(); ++i)
    {
        if (used[i])
            applied.textures.push_back(std::move(materials[i]));
    }

    for (const auto& flag : file.modelFlags)
        ApplyStudioMaterialFlag(StudioMaterialFlagKind::Model, flag, applied.modelFlags);

    for (const auto& record : file.bones)
    {
        const auto bone = FindStudioMaterialRecord(record, StudioBoneClassname, records.boneNames, applied.diagnostics);

        if (bone >= 0)
            ApplyStudioMaterialFlag(StudioMaterialFlagKind::Bone, record.flags, applied.boneFlags[static_cast<std::size_t>(bone)]);
    }

    model = std::move(applied);

    return ErrorCode::None;
}

//The extension of a path as GoldSrc's V_GetFileExtension finds it: after its last '.' that has a character after it,
//unless that character is a path separator.
static bool HasFileExtension(const std::string& path)
{
    if (path.size() < 2)
        return false;

    const auto dot = path.find_last_of('.', path.size() - 2);

    return dot != std::string::npos && path[dot + 1] != '/' && path[dot + 1] != '\\';
}

std::vector<std::string> ListStudioMaterialImagePaths(const std::string& value)
{
    const auto directoryLength = std::strlen(StudioMaterialModelsDirectory);

    const bool bModelsPrefix = value.size() > directoryLength && std::equal(StudioMaterialModelsDirectory, StudioMaterialModelsDirectory + directoryLength, value.begin(), [](char a, char b) {
                                   return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
                               });
    const bool bModelsPath   = bModelsPrefix && (value[directoryLength] == '/' || value[directoryLength] == '\\');

    const auto extension = HasFileExtension(value) ? std::string() : std::string(StudioMaterialDefaultExt);

    std::vector<std::string> paths;

    if (bModelsPath)
        paths.push_back(value + extension);

    paths.push_back(StudioMaterialGfxDirectory + value + extension);

    return paths;
}
} // namespace GoldSrcRender
