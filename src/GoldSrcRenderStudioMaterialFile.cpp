#include "GoldSrcRenderStudioMaterialFile.h"
#include "GoldSrcRenderMDL.h"

#include <algorithm>
#include <cctype>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstdlib>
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

//GoldSrc's Q_atoi reads an optional sign, then hexadecimal numbers after "0x" or "0X", a character's code after a quote,
//or decimal numbers.
constexpr char          IntegerNegativeSign         = '-';
constexpr char          HexadecimalPrefixZero       = '0';
constexpr char          HexadecimalPrefixX          = 'x';
constexpr std::size_t   HexadecimalPrefixSize       = 2;
constexpr char          CharacterCodePrefix         = '\'';
constexpr std::size_t   CharacterCodeOffset         = 1;
constexpr std::uint32_t DecimalBase                 = 10;
constexpr std::uint32_t HexadecimalBase             = 16;
constexpr std::uint32_t HexadecimalFirstLetterValue = 10;

//A color channel of a material file, 0-255 as GoldSrc writes colors.
constexpr float StudioColorChannelMax = 255;

//The directories of material images (see ListStudioMaterialImagePaths), and the path separators GoldSrc reads.
constexpr char        PathSeparator                 = '/';
constexpr char        WindowsPathSeparator          = '\\';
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

//GoldSrc's model flags (studiohdr_t::flags), named FMODEL_* in its headers. Their EF_* names name the same bits:
//EF_NOSHADELIGHT and EF_HITBOXCOLLISIONS those of FMODEL_DYNAMIC_LIGHT and FMODEL_TRACE_HITBOX.
constexpr std::uint32_t StudioModelRocket        = 0x1;
constexpr std::uint32_t StudioModelGrenade       = 0x2;
constexpr std::uint32_t StudioModelGib           = 0x4;
constexpr std::uint32_t StudioModelRotate        = 0x8;
constexpr std::uint32_t StudioModelTracer        = 0x10;
constexpr std::uint32_t StudioModelZomGib        = 0x20;
constexpr std::uint32_t StudioModelTracer2       = 0x40;
constexpr std::uint32_t StudioModelTracer3       = 0x80;
constexpr std::uint32_t StudioModelDynamicLight  = 0x100;
constexpr std::uint32_t StudioModelTraceHitbox   = 0x200;
constexpr std::uint32_t StudioModelForceSkylight = 0x400;
constexpr std::uint32_t StudioModelNoBloom       = 0x2000;
constexpr std::uint32_t StudioModelNoShadow      = 0x4000;

static const StudioMaterialFlagName s_ModelFlags[] = {
    {"FMODEL_ROCKET", StudioModelRocket},
    {"FMODEL_GRENADE", StudioModelGrenade},
    {"FMODEL_GIB", StudioModelGib},
    {"FMODEL_ROTATE", StudioModelRotate},
    {"FMODEL_TRACER", StudioModelTracer},
    {"FMODEL_ZOMGIB", StudioModelZomGib},
    {"FMODEL_TRACER2", StudioModelTracer2},
    {"FMODEL_TRACER3", StudioModelTracer3},
    {"FMODEL_DYNAMIC_LIGHT", StudioModelDynamicLight},
    {"FMODEL_TRACE_HITBOX", StudioModelTraceHitbox},
    {"FMODEL_FORCESKYLIGHT", StudioModelForceSkylight},
    {"FMODEL_OUTLINE", MDLModelOutline},
    {"FMODEL_NOBLOOM", StudioModelNoBloom},
    {"FMODEL_NOSHADOW", StudioModelNoShadow},
    {"EF_ROCKET", StudioModelRocket},
    {"EF_GRENADE", StudioModelGrenade},
    {"EF_GIB", StudioModelGib},
    {"EF_ROTATE", StudioModelRotate},
    {"EF_TRACER", StudioModelTracer},
    {"EF_ZOMGIB", StudioModelZomGib},
    {"EF_TRACER2", StudioModelTracer2},
    {"EF_TRACER3", StudioModelTracer3},
    {"EF_NOSHADELIGHT", StudioModelDynamicLight},
    {"EF_HITBOXCOLLISIONS", StudioModelTraceHitbox},
    {"EF_FORCESKYLIGHT", StudioModelForceSkylight},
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

//The C locale, in which GoldSrc reads numbers, whatever locale the process has set: created once, never freed. Its
//functions are POSIX's newlocale and strtof_l, or the CRT's _create_locale and _strtof_l on Windows, which <clocale> and
//<cstdlib> declare there and with glibc.
#ifdef _WIN32
using NumberLocale = _locale_t;

static NumberLocale GetNumberLocale()
{
    static const NumberLocale s_Locale = _create_locale(LC_NUMERIC, "C");
    return s_Locale;
}

static float ReadLocaleFloat(const char* szText, char** ppEnd)
{
    return _strtof_l(szText, ppEnd, GetNumberLocale());
}
#else
using NumberLocale = locale_t;

static NumberLocale GetNumberLocale()
{
    static const NumberLocale s_Locale = newlocale(LC_NUMERIC_MASK, "C", static_cast<locale_t>(nullptr));
    return s_Locale;
}

static float ReadLocaleFloat(const char* szText, char** ppEnd)
{
    return strtof_l(szText, ppEnd, GetNumberLocale());
}
#endif

//The white space a scanf directive skips in the C locale.
constexpr const char* ScanWhiteSpace = " \t\n\v\f\r";

//Reads up to maxCount numbers, separated by white space, from szText into pValues, as sscanf reads them with a "%f" per
//number in the C locale: how many it reads, EOF when the text ends before the first.
static int ScanNumbers(const char* szText, std::uint32_t maxCount, float* pValues)
{
    int read = 0;

    for (std::uint32_t i = 0; i < maxCount; ++i)
    {
        szText += std::strspn(szText, ScanWhiteSpace);

        if (!*szText)
            return read ? read : EOF;

        char*       pEnd  = nullptr;
        const float value = ReadLocaleFloat(szText, &pEnd);

        if (pEnd == szText)
            return read;

        pValues[i] = value;
        szText     = pEnd;
        ++read;
    }

    return read;
}

bool ParseStudioMaterialValues(const char* szText, std::uint32_t count, bool bColor, float* pValues)
{
    std::array<float, StudioMaterialMaxValues> parsed{};

    if (!szText || count > StudioMaterialMaxValues)
        return false;

    //Exactly count numbers: GoldSrc's sscanf reads up to four, and any other count fails.
    if (ScanNumbers(szText, StudioMaterialMaxValues, parsed.data()) != static_cast<int>(count))
        return false;

    for (std::uint32_t i = 0; i < count; ++i)
        pValues[i] = bColor ? std::clamp(parsed[i], 0.0f, StudioColorChannelMax) / StudioColorChannelMax : parsed[i];

    return true;
}

void SetStudioShadingParam(StudioShadingParams& params, StudioShadingParam param, const float* pValues)
{
    using Param = StudioShadingParam;

    switch (param)
    {
        case Param::CelshadeSpecular: std::copy_n(pValues, params.celshadeSpecular.size(), params.celshadeSpecular.begin()); break;
        case Param::CelshadeMidpoint: params.celshadeMidpoint = pValues[0]; break;
        case Param::CelshadeSoftness: params.celshadeSoftness = pValues[0]; break;
        case Param::CelshadeShadowColor: params.celshadeShadowColor = {pValues[0], pValues[1], pValues[2]}; break;
        case Param::CelshadeHeadOffset: params.celshadeHeadOffset = {pValues[0], pValues[1], pValues[2]}; break;
        case Param::CelshadeLightdirAdjust: params.celshadeLightdirAdjust = {pValues[0], pValues[1]}; break;
        case Param::OutlineSize: params.outlineSize = pValues[0]; break;
        case Param::OutlineDark: params.outlineDark = pValues[0]; break;
        case Param::RimlightPower: params.rimlightPower = pValues[0]; break;
        case Param::RimlightSmooth: params.rimlightSmooth = pValues[0]; break;
        case Param::RimlightSmooth2: params.rimlightSmooth2 = {pValues[0], pValues[1]}; break;
        case Param::RimlightColor: params.rimlightColor = {pValues[0], pValues[1], pValues[2]}; break;
        case Param::RimdarkPower: params.rimdarkPower = pValues[0]; break;
        case Param::RimdarkSmooth: params.rimdarkSmooth = pValues[0]; break;
        case Param::RimdarkSmooth2: params.rimdarkSmooth2 = {pValues[0], pValues[1]}; break;
        case Param::RimdarkColor: params.rimdarkColor = {pValues[0], pValues[1], pValues[2]}; break;
        case Param::HairSpecularExp: params.hairSpecularExp = pValues[0]; break;
        case Param::HairSpecularIntensity: params.hairSpecularIntensity = {pValues[0], pValues[1], pValues[2]}; break;
        case Param::HairSpecularNoise: std::copy_n(pValues, params.hairSpecularNoise.size(), params.hairSpecularNoise.begin()); break;
        case Param::HairSpecularExp2: params.hairSpecularExp2 = pValues[0]; break;
        case Param::HairSpecularIntensity2: params.hairSpecularIntensity2 = {pValues[0], pValues[1], pValues[2]}; break;
        case Param::HairSpecularNoise2: std::copy_n(pValues, params.hairSpecularNoise2.size(), params.hairSpecularNoise2.begin()); break;
        case Param::HairSpecularSmooth: params.hairSpecularSmooth = {pValues[0], pValues[1]}; break;
        case Param::HairShadowOffset: params.hairShadowOffset = {pValues[0], pValues[1]}; break;
        default: break;
    }
}

static void CopyVector(const Vector2& vector, float* pValues)
{
    pValues[0] = vector.x;
    pValues[1] = vector.y;
}

static void CopyVector(const Vector3& vector, float* pValues)
{
    pValues[0] = vector.x;
    pValues[1] = vector.y;
    pValues[2] = vector.z;
}

void GetStudioShadingParam(const StudioShadingParams& params, StudioShadingParam param, float* pValues)
{
    using Param = StudioShadingParam;

    switch (param)
    {
        case Param::CelshadeSpecular: std::copy_n(params.celshadeSpecular.begin(), params.celshadeSpecular.size(), pValues); break;
        case Param::CelshadeMidpoint: pValues[0] = params.celshadeMidpoint; break;
        case Param::CelshadeSoftness: pValues[0] = params.celshadeSoftness; break;
        case Param::CelshadeShadowColor: CopyVector(params.celshadeShadowColor, pValues); break;
        case Param::CelshadeHeadOffset: CopyVector(params.celshadeHeadOffset, pValues); break;
        case Param::CelshadeLightdirAdjust: CopyVector(params.celshadeLightdirAdjust, pValues); break;
        case Param::OutlineSize: pValues[0] = params.outlineSize; break;
        case Param::OutlineDark: pValues[0] = params.outlineDark; break;
        case Param::RimlightPower: pValues[0] = params.rimlightPower; break;
        case Param::RimlightSmooth: pValues[0] = params.rimlightSmooth; break;
        case Param::RimlightSmooth2: CopyVector(params.rimlightSmooth2, pValues); break;
        case Param::RimlightColor: CopyVector(params.rimlightColor, pValues); break;
        case Param::RimdarkPower: pValues[0] = params.rimdarkPower; break;
        case Param::RimdarkSmooth: pValues[0] = params.rimdarkSmooth; break;
        case Param::RimdarkSmooth2: CopyVector(params.rimdarkSmooth2, pValues); break;
        case Param::RimdarkColor: CopyVector(params.rimdarkColor, pValues); break;
        case Param::HairSpecularExp: pValues[0] = params.hairSpecularExp; break;
        case Param::HairSpecularIntensity: CopyVector(params.hairSpecularIntensity, pValues); break;
        case Param::HairSpecularNoise: std::copy_n(params.hairSpecularNoise.begin(), params.hairSpecularNoise.size(), pValues); break;
        case Param::HairSpecularExp2: pValues[0] = params.hairSpecularExp2; break;
        case Param::HairSpecularIntensity2: CopyVector(params.hairSpecularIntensity2, pValues); break;
        case Param::HairSpecularNoise2: std::copy_n(params.hairSpecularNoise2.begin(), params.hairSpecularNoise2.size(), pValues); break;
        case Param::HairSpecularSmooth: CopyVector(params.hairSpecularSmooth, pValues); break;
        case Param::HairShadowOffset: CopyVector(params.hairShadowOffset, pValues); break;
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
static std::string GetEntityValueOrEmpty(const StudioMaterialEntity& entity, const char* szKey)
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
static bool PeekEntityClassname(CEntityTokenizer tokens, std::string& classname)
{
    bool bHasToken = tokens.Next();

    while (bHasToken && tokens.First() != EntityCloseBrace)
    {
        const auto key = TruncateEntityKey(tokens.Token());

        bHasToken = tokens.Next();

        if (key == EntityClassnameKey)
        {
            classname = tokens.Token();
            return true;
        }

        if (!bHasToken)
            return false;

        bHasToken = tokens.Next();
    }

    return false;
}

//Reads the entity after its opening brace, as GoldSrc's entity parser does: an entity without classname is skipped to
//its closing brace. False, with the diagnostic in diagnostics, on a syntax error.
static bool ReadEntity(CEntityTokenizer& tokens, std::vector<StudioMaterialEntity>& entities, std::vector<StudioMaterialDiagnostic>& diagnostics)
{
    std::string classname;

    if (!PeekEntityClassname(tokens, classname))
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
        const bool bHasKey = tokens.Next();

        if (tokens.First() == EntityCloseBrace)
            break;

        if (!bHasKey)
        {
            diagnostics.push_back({StudioMaterialIssue::MissingClosingBrace, classname, {}, {}});
            return false;
        }

        //Spaces that end a key are dropped.
        auto key = TruncateEntityKey(tokens.Token());
        key.erase(key.find_last_not_of(EntitySpace) + 1);

        const bool bHasValue = tokens.Next();

        if (!bHasValue)
        {
            diagnostics.push_back({StudioMaterialIssue::MissingClosingBrace, classname, key, {}});
            return false;
        }

        if (tokens.First() == EntityCloseBrace)
        {
            diagnostics.push_back({StudioMaterialIssue::MissingValue, classname, key, {}});
            return false;
        }

        //GoldSrc drops every pair whose value is the classname: the classname key, which is read again here, and any
        //other. A later classname key with another value replaces the classname the entity is read as.
        if (tokens.Token() == keptClassname)
            continue;

        if (key == EntityClassnameKey)
            entity.classname = tokens.Token();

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

//Reads the numbers of key into pValues when the entity gives it; false when it does not, or when its value does not
//parse, which is reported and leaves pValues unchanged.
static bool TryReadEntityValues(const StudioMaterialEntity& entity, const char* szKey, std::uint32_t count, bool bColor, float* pValues, std::vector<StudioMaterialDiagnostic>& diagnostics)
{
    const auto value = GetEntityValueOrEmpty(entity, szKey);

    if (value.empty())
        return false;

    if (!ParseStudioMaterialValues(value.c_str(), count, bColor, pValues))
    {
        diagnostics.push_back({StudioMaterialIssue::InvalidValue, entity.classname, szKey, value});
        return false;
    }

    return true;
}

//Reads the scales of a replacescale value into scales: how many it reads, as GoldSrc's sscanf counts them, zero for an
//empty value.
static int ParseReplaceScales(const std::string& value, float (&scales)[StudioAxisScaleValues])
{
    return value.empty() ? 0 : ScanNumbers(value.c_str(), StudioAxisScaleValues, scales);
}

static void ReadTextureRecord(const StudioMaterialEntity& entity, StudioMaterialFile& file)
{
    StudioMaterialTextureRecord record;
    record.baseTexture = GetEntityValueOrEmpty(entity, StudioBaseTextureKey);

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
        record.images[i] = GetEntityValueOrEmpty(entity, StudioImageKeys[i]);

    //One scale for both axes, or one for each; GoldSrc ignores a scale that does not parse.
    float      scales[StudioAxisScaleValues]{};
    const auto scaleCount = ParseReplaceScales(GetEntityValueOrEmpty(entity, StudioReplaceScaleKey), scales);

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

    if (TryReadEntityValues(entity, StudioBaseSpecularKey, StudioBaseSpecularValues, false, baseSpecular, file.diagnostics))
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

        if (!TryReadEntityValues(entity, key.szKey, key.valueCount, key.bColor, values, file.diagnostics))
            continue;

        SetStudioShadingParam(file.shading.values, key.param, values);
        file.shading.mask |= 1u << static_cast<std::uint32_t>(key.param);
    }
}

static StudioMaterialRecordFlags ReadRecordFlags(const StudioMaterialEntity& entity)
{
    return {GetEntityValueOrEmpty(entity, StudioRecordNameKey), GetEntityValueOrEmpty(entity, StudioRecordIndexKey), GetEntityValueOrEmpty(entity, StudioFlagsKey)};
}

//Reads the three numbers of key into vector, setting bSet, when the entity gives it and its value parses.
static void TryReadEntityVector(const StudioMaterialEntity& entity, const char* szKey, bool& bSet, Vector3& vector, std::vector<StudioMaterialDiagnostic>& diagnostics)
{
    float values[StudioLowerBodyOriginValues]{};

    if (TryReadEntityValues(entity, szKey, StudioLowerBodyOriginValues, false, values, diagnostics))
    {
        bSet   = true;
        vector = {values[0], values[1], values[2]};
    }
}

static void ReadLowerBodyRecord(const StudioMaterialEntity& entity, StudioMaterialFile& file)
{
    auto& lowerBody = file.lowerBody;

    float scale{};

    if (TryReadEntityValues(entity, StudioLowerBodyScaleKey, StudioLowerBodyScaleValues, false, &scale, file.diagnostics))
    {
        lowerBody.bScale = true;
        lowerBody.scale  = scale;
    }

    TryReadEntityVector(entity, StudioLowerBodyOriginKey, lowerBody.bOrigin, lowerBody.origin, file.diagnostics);
    TryReadEntityVector(entity, StudioLowerBodyDuckOriginKey, lowerBody.bDuckOrigin, lowerBody.duckOrigin, file.diagnostics);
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
            read.modelFlags.push_back(GetEntityValueOrEmpty(entity, StudioFlagsKey));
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

//Whether digits start with GoldSrc's hexadecimal prefix, "0x" or "0X".
static bool HasHexadecimalPrefix(const std::string& digits)
{
    return digits.size() >= HexadecimalPrefixSize && digits[0] == HexadecimalPrefixZero && std::tolower(static_cast<unsigned char>(digits[1])) == HexadecimalPrefixX;
}

//The value of a digit in base, or -1 for a character that is not one.
static std::int32_t GetDigitValue(unsigned char c, std::uint32_t base)
{
    if (std::isdigit(c))
        return c - '0';

    if (base == HexadecimalBase && std::isxdigit(c))
        return static_cast<std::int32_t>(std::tolower(c) - 'a' + HexadecimalFirstLetterValue);

    return -1;
}

//A number as GoldSrc's Q_atoi reads it: an optional '-', then hexadecimal digits after "0x", a character's code after
//a quote, or decimal digits, up to the first character that is not one. Numbers past 32 bits wrap around.
static std::int32_t ParseGoldSrcInteger(const std::string& text)
{
    const bool bNegative = !text.empty() && text.front() == IntegerNegativeSign;
    const auto digits    = text.substr(bNegative ? 1 : 0);

    const bool bHexadecimal   = HasHexadecimalPrefix(digits);
    const bool bCharacterCode = !bHexadecimal && !digits.empty() && digits.front() == CharacterCodePrefix;

    std::uint32_t value = 0;

    if (bCharacterCode)
    {
        const auto code = digits.size() > CharacterCodeOffset ? digits[CharacterCodeOffset] : '\0';

        value = static_cast<std::uint32_t>(static_cast<std::int32_t>(code));
    }
    else
    {
        const auto base = bHexadecimal ? HexadecimalBase : DecimalBase;

        for (std::size_t i = bHexadecimal ? HexadecimalPrefixSize : 0; i < digits.size(); ++i)
        {
            const auto digit = GetDigitValue(static_cast<unsigned char>(digits[i]), base);

            if (digit < 0)
                break;

            value = value * base + static_cast<std::uint32_t>(digit);
        }
    }

    //The sign is applied in unsigned arithmetic, which wraps where a signed product would overflow.
    return static_cast<std::int32_t>(bNegative ? 0u - value : value);
}

std::int32_t ResolveStudioMaterialRecord(const StudioMaterialRecordFlags& record, const char* szClassname, const std::vector<std::string>& names, std::vector<StudioMaterialDiagnostic>& diagnostics)
{
    if (!record.name.empty())
    {
        const auto found = std::find(names.begin(), names.end(), record.name);

        if (found != names.end())
            return static_cast<std::int32_t>(found - names.begin());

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
//requests of its images, whose mipmapping follows the flags so far, the replace scale and the base specular. requestCount
//counts the image requests of the file so far, which numbers them (see StudioMaterialFileImage::order).
static void ApplyTextureRecord(
    const StudioMaterialTextureRecord&      record,
    const std::vector<MDLTexture>&          textures,
    std::vector<StudioMaterialFileTexture>& materials,
    std::vector<bool>&                      namedTextures,
    std::uint32_t&                          requestCount)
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
                material.images[j].push_back({record.images[j], bMipmap, requestCount++});
        }

        if (record.bReplaceScale)
            material.replaceScale = record.replaceScale;

        if (record.bBaseSpecular)
        {
            material.bBaseSpecular = true;
            material.baseSpecular  = record.baseSpecular;
        }

        namedTextures[i] = true;
    }
}

//Whether a material's values are finite, which GoldSrc's renderer requires of an asset.
static bool IsFiniteMaterial(const StudioMaterialFileTexture& material)
{
    const auto IsFinite = [](const Vector2& vector) {
        return std::isfinite(vector.x) && std::isfinite(vector.y);
    };

    return IsFinite(material.replaceScale) && IsFinite(material.baseSpecular);
}

//Applies the records of a material file to an asset, as GoldSrc's material loader does:
//1. the texture records, in file order, to the textures they name, starting from the flags of the texture header;
//2. the model flag records, keeping the flags they add to the main file's;
//3. the bone records, by name or index, starting from the flags of the main file;
//4. the shading parameters, as the file sets them.
//The result must hold finite values, as the asset GoldSrc's renderer is given; otherwise the file sets nothing.
ErrorCode ApplyStudioMaterialFile(const StudioMaterialFile& file, const MDLAssetView& asset, StudioMaterialFileModel& model)
{
    model = {};

    MDLNamedRecords records;

    const auto code = ReadMDLNamedRecords(asset, records);
    if (!Succeeded(code))
        return code;

    StudioMaterialFileModel applied;
    applied.shading   = file.shading;
    applied.boneFlags = records.boneFlags;

    std::vector<StudioMaterialFileTexture> materials;
    std::vector<bool>                      namedTextures(records.textures.size());

    for (std::uint32_t i = 0; i < records.textures.size(); ++i)
    {
        StudioMaterialFileTexture material;
        material.textureIndex = i;
        material.flags        = records.textures[i].flags;

        materials.push_back(material);
    }

    std::uint32_t requestCount = 0;

    for (const auto& record : file.textures)
    {
        if (records.textures.empty())
        {
            applied.diagnostics.push_back({StudioMaterialIssue::NoTextures, StudioTextureClassname, StudioBaseTextureKey, record.baseTexture});
            continue;
        }

        ApplyTextureRecord(record, records.textures, materials, namedTextures, requestCount);
    }

    for (std::size_t i = 0; i < materials.size(); ++i)
    {
        if (namedTextures[i])
            applied.textures.push_back(std::move(materials[i]));
    }

    //GoldSrc's loader gives the renderer only the flags the file adds: it cannot clear the main file's.
    auto modelFlags = records.flags;

    for (const auto& flag : file.modelFlags)
        ApplyStudioMaterialFlag(StudioMaterialFlagKind::Model, flag, modelFlags);

    applied.extraModelFlags = modelFlags & ~records.flags;

    for (const auto& record : file.bones)
    {
        const auto bone = ResolveStudioMaterialRecord(record, StudioBoneClassname, records.boneNames, applied.diagnostics);

        if (bone >= 0)
            ApplyStudioMaterialFlag(StudioMaterialFlagKind::Bone, record.flags, applied.boneFlags[static_cast<std::size_t>(bone)]);
    }

    const bool bFinite = ValidStudioShadingParams(applied.shading.values) && std::all_of(applied.textures.begin(), applied.textures.end(), IsFiniteMaterial);

    if (!bFinite)
    {
        model.diagnostics = std::move(applied.diagnostics);
        return ErrorCode::InvalidData;
    }

    model = std::move(applied);

    return ErrorCode::None;
}

static bool IsPathSeparator(char c)
{
    return c == PathSeparator || c == WindowsPathSeparator;
}

//The extension of a path as GoldSrc's V_GetFileExtension finds it: after its last '.' followed by a character, which
//must not be a path separator. A '.' ending the path is not looked at, so the search starts before the last character.
static bool HasFileExtension(const std::string& path)
{
    if (path.empty())
        return false;

    const auto dot = path.find_last_of('.', path.size() - 1 - 1);

    return dot != std::string::npos && !IsPathSeparator(path[dot + 1]);
}

//Whether a value starts with "models" and a path separator, in any case.
static bool StartsWithModelsDirectory(const std::string& value)
{
    const auto length = std::strlen(StudioMaterialModelsDirectory);

    if (value.size() <= length || !IsPathSeparator(value[length]))
        return false;

    const auto IsSameLetter = [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };

    return std::equal(StudioMaterialModelsDirectory, StudioMaterialModelsDirectory + length, value.begin(), IsSameLetter);
}

std::vector<std::string> ListStudioMaterialImagePaths(const std::string& value)
{
    const auto extension = HasFileExtension(value) ? std::string() : std::string(StudioMaterialDefaultExt);

    std::vector<std::string> paths;

    if (StartsWithModelsDirectory(value))
        paths.push_back(value + extension);

    paths.push_back(StudioMaterialGfxDirectory + value + extension);

    return paths;
}
} // namespace GoldSrcRender
