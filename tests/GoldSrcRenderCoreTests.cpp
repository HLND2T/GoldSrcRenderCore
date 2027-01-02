#include "GoldSrcRenderBSPTestFile.h"
#include "GoldSrcRenderMDLTestFile.h"
#include "GoldSrcRenderMDLVertexFrames.h"
#include "GoldSrcRenderCoreTestUtil.h"
#include "GoldSrcRenderStudioMaterialFile.h"

#include <algorithm>
#include <array>
#include <climits>
#include <clocale>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <numeric>
#include <random>
#include <string>
#include <vector>

//BSP, MDL and material file reading of GoldSrcRenderCore on generated test files, without any bridge.
using namespace GoldSrcRender;
using namespace GoldSrcRenderTest;

static void Require(bool bCondition, const char* pMessage)
{
    if (!bCondition)
    {
        std::cerr << pMessage << '\n';
        std::exit(EXIT_FAILURE);
    }
}

static bool SameLuxel(const BSPWorld& world, std::uint32_t layer, std::uint32_t x, std::uint32_t y, const std::array<std::uint8_t, 3>& color)
{
    const auto* pLuxel = world.lightmaps[layer].data() + (static_cast<std::size_t>(y) * BSPLightmapPageSize + x) * RGBABytes;

    return pLuxel[0] == color[0] && pLuxel[1] == color[1] && pLuxel[2] == color[2] && pLuxel[3] == 255;
}

static std::uint32_t CountVisible(const BSPWorld& world, std::uint32_t leaf)
{
    std::vector<std::uint8_t> visible;
    std::vector<std::uint8_t> visibleWater;
    FindBSPVisibleSurfaces(world, leaf, visible, visibleWater);

    Require(visible.size() == world.surfaces.size(), "one visibility flag per surface");
    Require(visibleWater.size() == world.waterSurfaces.size(), "one visibility flag per water surface");

    std::vector<std::uint8_t> leaves;
    std::vector<std::uint8_t> ofLeaves;
    std::vector<std::uint8_t> waterOfLeaves;
    FindBSPVisibleLeaves(world, leaf, leaves);
    FindBSPSurfacesOfLeaves(world, leaves, ofLeaves, waterOfLeaves);
    Require(ofLeaves == visible && waterOfLeaves == visibleWater, "the leaves a leaf sees show the surfaces it sees");

    leaves.assign(leaves.size(), 0);
    FindBSPSurfacesOfLeaves(world, leaves, ofLeaves, waterOfLeaves);
    Require(std::count(ofLeaves.begin(), ofLeaves.end(), 1) == 0, "no leaf shows no surface");

    return static_cast<std::uint32_t>(std::count(visible.begin(), visible.end(), 1));
}

//The leaves visible from leaf, one flag per leaf, as a list of their numbers.
static std::vector<std::uint32_t> ListVisibleLeaves(const BSPWorld& world, std::uint32_t leaf)
{
    std::vector<std::uint8_t> visible;
    FindBSPVisibleLeaves(world, leaf, visible);

    Require(visible.size() == world.leaves.size(), "one visibility flag per leaf");

    std::vector<std::uint32_t> leaves;
    for (std::uint32_t i = 0; i < visible.size(); ++i)
    {
        if (visible[i])
            leaves.push_back(i);
    }

    return leaves;
}

static std::uint32_t CountVisibleWater(const BSPWorld& world, std::uint32_t leaf)
{
    std::vector<std::uint8_t> visible;
    std::vector<std::uint8_t> visibleWater;
    FindBSPVisibleSurfaces(world, leaf, visible, visibleWater);

    return static_cast<std::uint32_t>(std::count(visibleWater.begin(), visibleWater.end(), 1));
}

//Water vertices and indices follow those of every drawn surface: the first water index is the first water vertex.
static std::size_t CountDrawnIndices(const BSPWorld& world)
{
    return world.waterSurfaces.empty() ? world.indices.size() : world.waterSurfaces.front().firstIndex;
}

static std::size_t CountDrawnVertices(const BSPWorld& world)
{
    return world.waterSurfaces.empty() ? world.positions.size() : world.indices[world.waterSurfaces.front().firstIndex];
}

//Index of slot's binding in bindings, BSPMissingTextureBinding without one: what texture groups keep.
static std::uint32_t FindTestBinding(const std::vector<TextureBinding>& bindings, std::uint32_t slot)
{
    const auto itor = std::find_if(bindings.begin(), bindings.end(), [slot](const TextureBinding& binding) { return binding.slot == slot; });

    return itor == bindings.end() ? BSPMissingTextureBinding : static_cast<std::uint32_t>(itor - bindings.begin());
}

//Builds the test world: only opaque faces are drawn, grouped by texture, with their luxels in every lightstyle layer;
//the TEX_SPECIAL trigger is drawn too, without lightmap and tiled, as GoldSrc's Mod_LoadFaces and
//GL_CreateSurfaceLightmap treat it; visibility follows the leaves' rows.
//The drawn faces are those BuildBSPWorld builds into surfaces, with and without bindings and in every submodel.
static void TestBSPDrawnFaces()
{
    using namespace GoldSrcRenderTest;

    const auto                        file     = MakeTestBSPWithSubmodel();
    const auto                        bindings = MakeTestBSPBindings(1);
    const std::vector<TextureBinding> unbound;

    for (const auto* pBindings : {&bindings, &unbound})
    {
        const auto asset = TestBSPAsset(file, *pBindings);

        BSPWorld                  world;
        std::vector<std::uint8_t> drawnFaces;
        Require(BuildBSPWorld(asset, world) == ErrorCode::None && FindBSPDrawnFaces(asset, drawnFaces) == ErrorCode::None, "find the drawn faces of the built world");

        std::uint32_t drawnCount{};
        for (std::uint32_t submodel = 0; submodel < world.submodels.size(); ++submodel)
        {
            const auto& model = world.submodels[submodel];

            for (auto face = model.firstFace; face < model.firstFace + model.faceCount; ++face)
            {
                const bool bSurface = FindBSPSubmodelFace(world, submodel, face)->surface != BSPNoSurface;
                Require(face < drawnFaces.size() && bSurface == (drawnFaces[face] != 0), "a face is drawn exactly when it is built into a surface");
                drawnCount += bSurface;
            }
        }

        Require(drawnCount == world.surfaces.size(), "every surface is a drawn face");
    }

    auto truncated = file;
    truncated.resize(truncated.size() / 2);

    std::vector<std::uint8_t> drawnFaces{1};
    Require(FindBSPDrawnFaces(TestBSPAsset(truncated, bindings), drawnFaces) == ErrorCode::InvalidData && drawnFaces.empty(), "an invalid file has no drawn face");
}

static void TestBSPWorldBuild()
{
    using namespace GoldSrcRenderTest;

    const auto                        file     = MakeTestBSP();
    const auto                        bindings = MakeTestBSPBindings(1);
    const std::vector<TextureBinding> unbound;

    BSPWorld world;
    Require(BuildBSPWorld(TestBSPAsset(file, bindings), world) == ErrorCode::None, "build the test world");

    //The masked {grate is drawn like the opaque faces; its texture decides which texels are transparent.
    Require(world.surfaces.size() == 5 && world.textureGroups.size() == 5, "five drawn faces in five groups");
    Require(world.submodels.size() == 1 && world.submodels[0].surfaceCount == 5 && world.submodels[0].textureGroupCount == 5, "the world is submodel 0");
    Require(world.surfaces[0].slot == TestBSPFloorSlot && world.surfaces[1].slot == TestBSPGrateSlot && world.surfaces[2].slot == TestBSPFloor2Slot && world.surfaces[3].slot == TestBSPTriggerSlot && world.surfaces[4].slot == BSPMissingTextureSlot, "surfaces sorted by slot, the missing texture last");
    Require(world.skipped.sky == 1 && world.skipped.degenerate == 1, "unsupported faces are counted by category");

    //The trigger keeps page 0 at 0, 0 and scrolls at its miptex width; only its group is unlit, and no other face
    //scrolls.
    const auto* pTriggerFace = FindBSPSubmodelFace(world, 0, TestBSPTriggerFace);
    Require(world.surfaces[3].lightmapPage == 0 && pTriggerFace && pTriggerFace->surface == 3 && pTriggerFace->lightmapX == 0 && pTriggerFace->lightmapY == 0, "the trigger has no lightmap placement");
    Require(world.textureGroups[3].bUnlit && world.textureGroups[3].scrollWidth == TestBSPTextureSize, "the trigger's group is unlit and tiled");

    for (std::size_t i = 0; i < world.textureGroups.size(); ++i)
        Require(i == 3 || (!world.textureGroups[i].bUnlit && !world.textureGroups[i].scrollWidth), "the other groups are lit and still");

    //The !water face is a water surface, whatever its TEX_SPECIAL flag: one 64x64 piece on the horizontal plane z = 0,
    //unlit, after the drawn surfaces.
    Require(world.waterSurfaces.size() == 1 && world.waterGroups.size() == 1, "one water surface in one group");
    Require(world.submodels[0].firstWaterSurface == 0 && world.submodels[0].waterSurfaceCount == 1 && world.submodels[0].firstWaterGroup == 0 && world.submodels[0].waterGroupCount == 1, "the world owns the water");

    const auto& waterGroup = world.waterGroups[0];
    Require(waterGroup.slot == TestBSPWaterSlot && waterGroup.binding == FindTestBinding(bindings, TestBSPWaterSlot) && waterGroup.firstSurface == 0 && waterGroup.surfaceCount == 1, "the water group keeps its slot's binding");
    Require(waterGroup.normal.z == 1.0f && waterGroup.dist == 0.0f && !waterGroup.bBack && waterGroup.bHorizontal, "the water group keeps its plane");

    //Only the water face maps to the water surface; the other faces have none.
    for (std::uint32_t face = 0; face < TestBSPFaceCount; ++face)
    {
        const auto* pFace = FindBSPSubmodelFace(world, 0, face);
        Require(pFace && pFace->waterSurface == (face == TestBSPWaterFace ? 0 : BSPNoSurface), "faces map to their water surface");
    }

    const auto& water      = world.waterSurfaces[0];
    const auto  waterFirst = world.indices[water.firstIndex];
    Require(water.indexCount == 6 && water.firstPieceIndexCount == 6 && water.reversedFirstIndex == water.firstIndex + water.indexCount && water.referenceHeight == 0.0f, "one piece, forward then reversed");
    Require(world.indices[water.firstIndex + 1] == waterFirst + 1 && world.indices[water.firstIndex + 2] == waterFirst + 2, "the forward fan starts at the first corner");
    Require(world.indices[water.reversedFirstIndex] == waterFirst + 3 && world.indices[water.reversedFirstIndex + 1] == waterFirst + 2 && world.indices[water.reversedFirstIndex + 2] == waterFirst + 1, "the reversed fan starts at the last corner");
    Require(world.texcoords[waterFirst + 2].x == 64.0f && world.texcoords[waterFirst + 2].y == 64.0f, "water keeps raw texture coordinates for the warp");
    Require(world.lightmapTexcoords[waterFirst + 2].x == 0.0f && world.normals[waterFirst].z == 1.0f, "water has no lightmap coordinates and keeps its normal");
    Require(CountDrawnIndices(world) == 30 && CountDrawnVertices(world) == 20, "water follows the drawn surfaces");

    //Each group keeps the index of its slot's binding, so receivers do not search the bindings. The test bindings skip
    //unbound slots, so binding indices and slots differ.
    const std::uint32_t groupSlots[] = {TestBSPFloorSlot, TestBSPGrateSlot, TestBSPFloor2Slot, TestBSPTriggerSlot, BSPMissingTextureSlot};

    for (std::size_t i = 0; i < world.textureGroups.size(); ++i)
        Require(world.textureGroups[i].slot == groupSlots[i] && world.textureGroups[i].binding == FindTestBinding(bindings, groupSlots[i]), "groups keep their slot's binding");

    Require(world.textureGroups[1].binding != world.textureGroups[1].slot, "a binding index is not a slot");

    //Bindings in another order change only the groups' binding indices.
    const std::vector<TextureBinding> reversed(bindings.rbegin(), bindings.rend());

    BSPWorld reordered;
    Require(BuildBSPWorld(TestBSPAsset(file, reversed), reordered) == ErrorCode::None, "build with reversed bindings");
    Require(SameRecords(world.surfaces, reordered.surfaces) && reordered.textureGroups.size() == world.textureGroups.size(), "the binding order does not change the surfaces");

    for (std::size_t i = 0; i < reordered.textureGroups.size(); ++i)
        Require(reordered.textureGroups[i].slot == groupSlots[i] && reordered.textureGroups[i].binding == FindTestBinding(reversed, groupSlots[i]), "groups follow the bindings' order");

    Require(world.positions.size() == 24 && world.indices.size() == 42, "two triangles per quad, twice for water");
    Require(world.normals.size() == 24 && world.sTangents.size() == 24 && world.tTangents.size() == 24 && world.texcoords.size() == 24 && world.lightmapTexcoords.size() == 24, "every vertex attribute per vertex");

    const auto& grate       = world.surfaces[1];
    const auto  grateVertex = world.indices[grate.firstIndex] + 2;
    Require(grate.indexCount == 6 && world.texcoords[grateVertex].x == 4.0f && world.texcoords[grateVertex].y == 4.0f, "the masked face has its geometry and 16x16 texture coordinates");
    Require(grate.styles[0] == TestBSPNoStyle && grate.lightmapPage == 0, "the masked face keeps its lightmap placement");

    const auto& floor = world.surfaces[0];
    Require(floor.indexCount == 6 && world.indices[floor.firstIndex] + 1 == world.indices[floor.firstIndex + 1], "a fan starting at the first corner");

    //Texture coordinates divide by the miptex size; corner 2 is (64, 64).
    const auto first  = world.indices[floor.firstIndex];
    const auto corner = first + 2;
    Require(world.texcoords[corner].x == 1.0f && world.texcoords[corner].y == 2.0f, "floor texture coordinates use its 64x32 miptex");
    Require(world.normals[corner].z == 1.0f && world.sTangents[corner].x == 1.0f && world.tTangents[corner].y == 1.0f, "plane normal and texture axes");
    Require(world.lightmapTexcoords[first].x == 8.0f / 2048.0f && world.lightmapTexcoords[corner].x == 72.0f / 2048.0f, "lightmap coordinates sample luxel centers");

    //Faces are packed in face order: floor (0, 0), wall (5, 0), {grate (10, 0), floor2 (15, 0).
    const std::array<std::uint8_t, 3> black{};
    Require(world.lightmapPages == 1 && world.usedStyleLayers == 3, "one page, two lightstyle layers used");
    Require(SameLuxel(world, 0, 0, 0, TestBSPFloorSample) && SameLuxel(world, 1, 0, 0, black), "floor samples in its first layer only");
    Require(SameLuxel(world, 0, 5, 0, black) && SameLuxel(world, 1, 5, 0, black), "a face without samples is black");
    Require(SameLuxel(world, 0, 14, 4, black), "the masked face without samples is black");
    Require(SameLuxel(world, 0, 19, 4, TestBSPFloor2Sample) && SameLuxel(world, 1, 19, 4, TestBSPFloor2Style), "floor2 samples in two layers");
    Require(world.lightmaps[2].empty() && world.lightmaps[3].empty(), "layers no face has samples for are not allocated");
    Require(world.surfaces[2].styles[1] == TestBSPAnimatedStyle && world.surfaces[2].styles[2] == TestBSPNoStyle, "surfaces keep their lightstyles");
    Require(!world.bFullbright, "a lit world is not fully bright");

    //Only a face without styles can ignore an offset past the lighting lump here.
    auto           lumps            = MakeTestBSPLumps();
    constexpr auto floorLightOffset = TestBSPFloorFace * TestBSPFaceBytes + TestBSPFaceLightOffset;
    const auto     pastLighting     = static_cast<std::uint32_t>(lumps[BSPLightingLump].size()) + 1;
    PatchUInt32(lumps[BSPFaceLump], floorLightOffset, pastLighting);
    const auto invalidFloor = AssembleTestBSP(lumps);
    Require(ErrorCode::InvalidData == ValidateBSPAsset(TestBSPAsset(invalidFloor, bindings)), "a lit face requires an offset inside the lighting lump");

    lumps[BSPFaceLump][TestBSPFloorFace * TestBSPFaceBytes + TestBSPFaceStyleOffset] = TestBSPNoStyle;
    const auto unusedOffset                                                          = AssembleTestBSP(lumps);
    BSPWorld   noFloorSamples;
    Require(ErrorCode::None == BuildBSPWorld(TestBSPAsset(unusedOffset, bindings), noFloorSamples), "ignore the unused offset of a face without styles");
    Require(SameLuxel(noFloorSamples, 0, 0, 0, black) && SameLuxel(noFloorSamples, 0, 19, 4, TestBSPFloor2Sample), "the floor stays black and floor2 keeps its samples");

    PatchUInt32(lumps[BSPFaceLump], floorLightOffset, static_cast<std::uint32_t>(TestBSPNoOffset - 1));
    const auto negativeOffset = AssembleTestBSP(lumps);
    Require(ErrorCode::InvalidData == ValidateBSPAsset(TestBSPAsset(negativeOffset, bindings)), "reject invalid negative offsets even without styles");

    //An unlit face takes no room: with the floor unlit, the faces after it are packed from the corner.
    lumps = MakeTestBSPLumps();
    PatchUInt16(lumps[BSPFaceLump], TestBSPFaceInfoOffset, static_cast<std::uint16_t>(TestBSPTriggerSlot));
    const auto unlitFloor = AssembleTestBSP(lumps);

    BSPWorld packed;
    Require(BuildBSPWorld(TestBSPAsset(unlitFloor, bindings), packed) == ErrorCode::None, "build with an unlit first face");
    Require(SameLuxel(packed, 0, 10, 0, TestBSPFloor2Sample) && SameLuxel(packed, 0, 0, 0, black) && packed.usedStyleLayers == 3, "the unlit face is skipped by the packing and its samples are not read");

    //With floor2 down to one lightstyle, only the first layer is allocated; its luxels are those of the full world.
    constexpr std::uint32_t secondStyle = 1;

    lumps = MakeTestBSPLumps();

    lumps[BSPFaceLump][TestBSPFloor2Face * TestBSPFaceBytes + TestBSPFaceStyleOffset + secondStyle] = TestBSPNoStyle;

    const auto oneStyle = AssembleTestBSP(lumps);

    BSPWorld single;
    Require(BuildBSPWorld(TestBSPAsset(oneStyle, bindings), single) == ErrorCode::None && single.usedStyleLayers == 1, "build with one lightstyle layer used");
    Require(single.lightmapPages == world.lightmapPages && single.lightmaps[0] == world.lightmaps[0], "the used layer keeps its luxels");
    Require(single.lightmaps[1].empty() && single.lightmaps[2].empty() && single.lightmaps[3].empty(), "the unused layers are not allocated");

    //A lit world whose faces have no samples allocates no layer, but keeps its lightmap placement.
    lumps = MakeTestBSPLumps();
    PatchUInt32(lumps[BSPFaceLump], TestBSPFloorFace * TestBSPFaceBytes + TestBSPFaceLightOffset, static_cast<std::uint32_t>(TestBSPNoOffset));
    PatchUInt32(lumps[BSPFaceLump], TestBSPFloor2Face * TestBSPFaceBytes + TestBSPFaceLightOffset, static_cast<std::uint32_t>(TestBSPNoOffset));
    const auto noSamples = AssembleTestBSP(lumps);

    BSPWorld dark;
    Require(BuildBSPWorld(TestBSPAsset(noSamples, bindings), dark) == ErrorCode::None && !dark.bFullbright && !dark.usedStyleLayers, "build a lit world without samples");
    Require(dark.lightmapPages == world.lightmapPages && SameRecords(dark.surfaces, world.surfaces), "the faces keep their lightmap placement");
    Require(std::all_of(dark.lightmaps.begin(), dark.lightmaps.end(), [](const std::vector<std::uint8_t>& layer) { return layer.empty(); }), "no layer is allocated");

    Require(FindBSPLeaf(world, {1, 1, 10}) == 1 && FindBSPLeaf(world, {2000, 0, 0}) == 2 && FindBSPLeaf(world, {1, 1, -10}) == 0, "leaves follow the world tree");
    Require(CountVisible(world, 1) == 5, "leaf 1 sees its faces, the masked and unlit ones included");
    Require(CountVisible(world, 2) == 0, "leaf 2 sees none of them");
    Require(CountVisible(world, BSPSolidLeaf) == 5, "the solid leaf sees everything");
    Require(CountVisibleWater(world, 1) == 1 && CountVisibleWater(world, 2) == 0 && CountVisibleWater(world, BSPSolidLeaf) == 1, "water follows the same visibility");

    const std::vector<std::uint32_t> firstLeaf{1};
    const std::vector<std::uint32_t> secondLeaf{2};
    const std::vector<std::uint32_t> everyLeaf{1, 2};
    Require(ListVisibleLeaves(world, 1) == firstLeaf && ListVisibleLeaves(world, 2) == secondLeaf, "each leaf sees the leaves of its row");
    Require(ListVisibleLeaves(world, BSPSolidLeaf) == everyLeaf, "the solid leaf sees every world leaf but itself");
    Require(SeesEveryBSPLeaf(world, BSPSolidLeaf) && !SeesEveryBSPLeaf(world, 1), "only the solid leaf has no PVS");

    lumps = MakeTestBSPLumps();
    lumps[BSPVisibilityLump].clear();
    lumps[BSPLightingLump].clear();
    const auto unlit = AssembleTestBSP(lumps);

    Require(BuildBSPWorld(TestBSPAsset(unlit, bindings), world) == ErrorCode::None && world.bFullbright && !world.usedStyleLayers, "a world without lighting is fully bright");
    Require(world.lightmapPages && std::all_of(world.lightmaps.begin(), world.lightmaps.end(), [](const std::vector<std::uint8_t>& layer) { return layer.empty(); }), "a fully bright world keeps its pages but allocates no layer");
    Require(CountVisible(world, 2) == 5, "without visibility every leaf sees everything");
    Require(ListVisibleLeaves(world, 2) == everyLeaf, "without visibility every leaf sees every world leaf");
    Require(SeesEveryBSPLeaf(world, 2), "without visibility no leaf has a PVS");

    //Unbound textures are missing, except sky, which stays skipped.
    Require(BuildBSPWorld(TestBSPAsset(file, unbound), world) == ErrorCode::None, "build without bindings");
    Require(world.textureGroups.size() == 1 && world.textureGroups[0].slot == BSPMissingTextureSlot && world.textureGroups[0].binding == BSPMissingTextureBinding && world.skipped.sky == 1, "unbound faces use the missing texture");
    Require(world.surfaces.size() == 6 && world.waterSurfaces.empty() && !world.textureGroups[0].bUnlit, "unbound faces lose their category and TEX_SPECIAL flag");

    const std::vector<std::uint8_t> truncated(file.begin(), file.end() - 1);
    Require(BuildBSPWorld(TestBSPAsset(truncated, bindings), world) == ErrorCode::InvalidData && world.surfaces.empty(), "an invalid file builds nothing");
}

//Texture groups whose miptex name starts with "scroll", matched with case as GoldSrc's Mod_LoadFaces does, keep the
//miptex width; the others have none. GetBSPScrollOffset wraps speed times time into (-width, width), keeping the sign
//of the motion, exactly even at a long scene time, and gives 0 without width or for inputs that are not finite.
static void TestBSPScrollTextures()
{
    using namespace GoldSrcRenderTest;

    static constexpr char s_szScrollName[]    = "scroll";
    static constexpr char s_szNotScrollName[] = "Scroll";
    static constexpr char s_szFloor2Name[]    = "floor2";

    static_assert(sizeof(s_szScrollName) == sizeof(s_szFloor2Name) && sizeof(s_szNotScrollName) == sizeof(s_szFloor2Name), "the renamed miptex keeps its name length");

    const auto bindings = MakeTestBSPBindings(1);

    //The test file with floor2 renamed, so its faces keep their texture coordinates and binding.
    const auto buildWorld = [&bindings](const char* szName, BSPWorld& world) {
        auto       file  = MakeTestBSP();
        const auto pName = std::search(file.begin(), file.end(), std::begin(s_szFloor2Name), std::end(s_szFloor2Name));
        Require(pName != file.end(), "find the floor2 miptex name");

        std::copy(szName, szName + sizeof(s_szFloor2Name), pName);
        Require(BuildBSPWorld(TestBSPAsset(file, bindings), world) == ErrorCode::None, "build the world with a renamed miptex");
    };

    BSPWorld world;
    buildWorld(s_szScrollName, world);

    const std::uint32_t groupSlots[]        = {TestBSPFloorSlot, TestBSPGrateSlot, TestBSPFloor2Slot, TestBSPTriggerSlot, BSPMissingTextureSlot};
    const std::uint32_t groupScrollWidths[] = {0, 0, TestBSPTextureSize, TestBSPTextureSize, 0};

    Require(world.textureGroups.size() == std::size(groupSlots), "scrolling textures do not change the groups");

    for (std::size_t i = 0; i < world.textureGroups.size(); ++i)
        Require(world.textureGroups[i].slot == groupSlots[i] && world.textureGroups[i].scrollWidth == groupScrollWidths[i], "only the scroll and TEX_SPECIAL groups keep their miptex width");

    BSPWorld caseWorld;
    buildWorld(s_szNotScrollName, caseWorld);

    for (const auto& group : caseWorld.textureGroups)
        Require(group.scrollWidth == (group.bUnlit ? TestBSPTextureSize : 0), "a name matching scroll only without case does not scroll");

    constexpr float         s_Speed          = 24;
    constexpr double        s_Time           = 1.5;
    constexpr std::uint32_t s_Width          = 16;
    constexpr float         s_WrappedOffset  = 4;
    constexpr double        s_LongTime       = 1e7 + 0.25;
    constexpr float         s_LongTimeOffset = 6;

    Require(GetBSPScrollOffset(s_Speed, s_Time, s_Width) == s_WrappedOffset, "a forward offset wraps at the width");
    Require(GetBSPScrollOffset(-s_Speed, s_Time, s_Width) == -s_WrappedOffset, "a backward offset keeps its sign");
    Require(GetBSPScrollOffset(s_Speed, s_LongTime, s_Width) == s_LongTimeOffset, "a long scene time keeps an exact offset");
    Require(GetBSPScrollOffset(s_Speed, s_Time, 0) == 0, "no width does not scroll");
    Require(GetBSPScrollOffset(s_Speed, std::numeric_limits<double>::quiet_NaN(), s_Width) == 0, "a time that is not a number does not scroll");
    Require(GetBSPScrollOffset(s_Speed, std::numeric_limits<double>::infinity(), s_Width) == 0, "an infinite time does not scroll");
    Require(GetBSPScrollOffset(std::numeric_limits<float>::infinity(), s_Time, s_Width) == 0, "an infinite speed does not scroll");
}

//Bound miptexes named '+' or '-', a frame character and a shared rest of the name are sequenced as GoldSrc's
//Mod_LoadTextures does: frames '0' to '9' and alternate frames 'A' to 'J' (without case), in frame order, a rest of the
//name compared with case. Texture groups of a sequence show all its frames in turn, ten a second, and the other
//sequence in the alternate state; a name group with a missing frame or another frame character, and unbound slots, are
//not animated. Random tiling ('-') groups show the one frame GetBSPRandomTextureFrame picks for their surface, the same
//in every build; its cells repeat every 20 texture sizes and stay in range for negative lightmap origins.
static void TestBSPAnimatedTextures()
{
    using namespace GoldSrcRenderTest;

    using Renames = std::initializer_list<std::pair<const char*, const char*>>;

    constexpr std::size_t s_FloorGroup  = 0;
    constexpr std::size_t s_GrateGroup  = 1;
    constexpr std::size_t s_Floor2Group = 2;

    const auto bindings      = MakeTestBSPBindings(1);
    const auto floorBinding  = FindTestBinding(bindings, TestBSPFloorSlot);
    const auto grateBinding  = FindTestBinding(bindings, TestBSPGrateSlot);
    const auto floor2Binding = FindTestBinding(bindings, TestBSPFloor2Slot);

    //The test file with miptexes renamed, each new name written over the whole name of the miptex it replaces, so
    //their faces keep their texture coordinates and bindings.
    const auto buildWorld = [&bindings](Renames renames, BSPWorld& world) {
        auto file = MakeTestBSP();

        for (const auto& [szName, szNewName] : renames)
        {
            const auto pName = std::search(file.begin(), file.end(), szName, szName + std::strlen(szName) + 1);
            Require(pName != file.end(), "find the renamed miptex name");

            std::fill_n(pName, TestBSPMiptexNameBytes, 0);
            std::copy(szNewName, szNewName + std::strlen(szNewName), pName);
        }

        Require(BuildBSPWorld(TestBSPAsset(file, bindings), world) == ErrorCode::None, "build the world with renamed miptexes");
    };

    const auto sameAnimation = [](const BSPTextureAnimation& animation, std::uint32_t firstFrame, std::uint32_t frameCount) {
        return animation.firstFrame == firstFrame && animation.frameCount == frameCount;
    };

    const auto isStill = [&sameAnimation](const BSPWorld& world) {
        return world.textureFrames.empty() && std::all_of(world.textureGroups.begin(), world.textureGroups.end(), [&sameAnimation](const BSPWorldTextureGroup& group) {
                   return sameAnimation(group.animation, 0, 0) && sameAnimation(group.alternateAnimation, 0, 0);
               });
    };

    constexpr std::size_t   s_GroupCount      = 5;
    constexpr double        s_FirstFrameTime  = 0.05;
    constexpr double        s_SecondFrameTime = 0.15;
    constexpr double        s_WrappedTime     = 0.25;
    constexpr double        s_LongTime        = 1e7 + 0.15;
    constexpr std::uint32_t s_SequenceFrames  = 2;
    constexpr std::size_t   s_WithAlternate   = 3;
    constexpr std::uint32_t s_AlternateFirst  = 2;

    BSPWorld world;
    buildWorld({{"floor", "+0lab"}, {"floor2", "+1lab"}}, world);

    Require(world.textureGroups.size() == s_GroupCount && world.textureFrames.size() == s_SequenceFrames, "one sequence of two frames, the groups unchanged");
    Require(world.textureFrames[0].binding == floorBinding && world.textureFrames[1].binding == floor2Binding, "frames follow their frame characters");

    for (const auto group : {s_FloorGroup, s_Floor2Group})
        Require(sameAnimation(world.textureGroups[group].animation, 0, s_SequenceFrames) && sameAnimation(world.textureGroups[group].alternateAnimation, 0, s_SequenceFrames), "both frames show the sequence, the same without alternate frames");

    Require(sameAnimation(world.textureGroups[s_GrateGroup].animation, 0, 0), "other slots are not animated");

    const auto& floorGroup = world.textureGroups[s_FloorGroup];

    constexpr BSPTextureAnimationState s_Timed;
    constexpr BSPTextureAnimationState s_TimedAlternate{BSPTextureAnimationMode::Timed, true};

    Require(SelectBSPTextureFrame(world, floorGroup, s_Timed, s_FirstFrameTime).binding == floorBinding, "the first tenth of a second shows frame 0");
    Require(SelectBSPTextureFrame(world, floorGroup, s_Timed, s_SecondFrameTime).binding == floor2Binding, "the second shows frame 1");
    Require(SelectBSPTextureFrame(world, floorGroup, s_Timed, s_WrappedTime).binding == floorBinding, "the frames start over");
    Require(SelectBSPTextureFrame(world, floorGroup, s_Timed, s_LongTime).binding == floor2Binding, "a long scene time keeps an exact frame");
    Require(SelectBSPTextureFrame(world, floorGroup, s_TimedAlternate, s_SecondFrameTime).binding == floor2Binding, "without alternate frames the alternate state shows the sequence");
    Require(SelectBSPTextureFrame(world, world.textureGroups[s_GrateGroup], s_Timed, s_SecondFrameTime).binding == grateBinding, "a still group shows its own slot");

    for (const auto invalidTime : {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(), -s_SecondFrameTime})
        Require(SelectBSPTextureFrame(world, floorGroup, s_Timed, invalidTime).binding == floorBinding, "a time that is negative or not finite shows frame 0");

    //The modes of Sven Co-op's EF_NOANIMTEXTURES and EF_FRAMEANIMTEXTURES do not follow the scene time.
    constexpr std::uint32_t            s_OneStep    = 1;
    constexpr std::uint32_t            s_ThreeSteps = 3;
    constexpr BSPTextureAnimationState s_Frozen{BSPTextureAnimationMode::Frozen};
    constexpr BSPTextureAnimationState s_FrozenAlternate{BSPTextureAnimationMode::Frozen, true};
    constexpr BSPTextureAnimationState s_SteppedNone{BSPTextureAnimationMode::Stepped};
    constexpr BSPTextureAnimationState s_SteppedAlternate{BSPTextureAnimationMode::Stepped, true};
    constexpr BSPTextureAnimationState s_SteppedOne{BSPTextureAnimationMode::Stepped, false, s_OneStep};
    constexpr BSPTextureAnimationState s_SteppedThree{BSPTextureAnimationMode::Stepped, false, s_ThreeSteps};
    constexpr BSPTextureAnimationState s_SteppedMax{BSPTextureAnimationMode::Stepped, false, std::numeric_limits<std::uint32_t>::max()};

    const auto& floor2Group = world.textureGroups[s_Floor2Group];
    const auto& grateGroup  = world.textureGroups[s_GrateGroup];

    Require(SelectBSPTextureFrame(world, floorGroup, s_Frozen, s_SecondFrameTime).binding == floorBinding, "a frozen face shows its own texture");
    Require(SelectBSPTextureFrame(world, floor2Group, s_Frozen, s_FirstFrameTime).binding == floor2Binding, "a frozen face of a later frame shows that frame");
    Require(SelectBSPTextureFrame(world, floor2Group, s_FrozenAlternate, s_FirstFrameTime).binding == floor2Binding, "without alternate frames the frozen alternate state shows the face's own texture");
    Require(SelectBSPTextureFrame(world, floorGroup, s_SteppedNone, s_SecondFrameTime).binding == floorBinding, "zero steps show the face's own texture");
    Require(SelectBSPTextureFrame(world, floorGroup, s_SteppedOne, s_FirstFrameTime).binding == floor2Binding, "a step shows the next frame");
    Require(SelectBSPTextureFrame(world, floor2Group, s_SteppedOne, s_SecondFrameTime).binding == floorBinding, "steps wrap around the sequence");
    Require(SelectBSPTextureFrame(world, floorGroup, s_SteppedThree, s_FirstFrameTime).binding == floor2Binding, "steps count around the sequence");
    Require(SelectBSPTextureFrame(world, floorGroup, s_SteppedMax, s_FirstFrameTime).binding == floor2Binding, "the largest step count stays in the sequence");

    for (const auto& state : {s_Frozen, s_SteppedOne})
        Require(SelectBSPTextureFrame(world, grateGroup, state, s_SecondFrameTime).binding == grateBinding, "a still group shows its own slot in every mode");

    BSPWorld alternateWorld;
    buildWorld({{"floor", "+0lab"}, {"floor2", "+1lab"}, {"{grate", "+Alab"}}, alternateWorld);

    const auto& alternateFloor = alternateWorld.textureGroups[s_FloorGroup];
    const auto& alternateGrate = alternateWorld.textureGroups[s_GrateGroup];

    Require(alternateWorld.textureFrames.size() == s_WithAlternate && alternateWorld.textureFrames[s_AlternateFirst].binding == grateBinding, "the alternate sequence follows the sequence");
    Require(sameAnimation(alternateFloor.animation, 0, s_SequenceFrames) && sameAnimation(alternateFloor.alternateAnimation, s_AlternateFirst, 1), "a frame shows the alternate sequence in the alternate state");
    Require(sameAnimation(alternateGrate.animation, s_AlternateFirst, 1) && sameAnimation(alternateGrate.alternateAnimation, 0, s_SequenceFrames), "an alternate frame shows the sequence in the alternate state");
    Require(SelectBSPTextureFrame(alternateWorld, alternateFloor, s_TimedAlternate, s_SecondFrameTime).binding == grateBinding, "the alternate state shows the alternate frames");
    Require(SelectBSPTextureFrame(alternateWorld, alternateGrate, s_TimedAlternate, s_SecondFrameTime).binding == floor2Binding, "the alternate state of an alternate frame shows the sequence");
    Require(SelectBSPTextureFrame(alternateWorld, alternateFloor, s_FrozenAlternate, s_SecondFrameTime).binding == grateBinding, "the frozen alternate state shows the first alternate frame");
    Require(SelectBSPTextureFrame(alternateWorld, alternateGrate, s_FrozenAlternate, s_SecondFrameTime).binding == floorBinding, "the frozen alternate state of an alternate frame shows the first frame");
    Require(SelectBSPTextureFrame(alternateWorld, alternateGrate, s_Frozen, s_FirstFrameTime).binding == grateBinding, "a frozen alternate frame shows its own texture");
    Require(SelectBSPTextureFrame(alternateWorld, alternateFloor, s_SteppedAlternate, s_SecondFrameTime).binding == floorBinding, "steps ignore the alternate state");

    BSPWorld lowerWorld;
    buildWorld({{"floor", "+0lab"}, {"{grate", "+alab"}}, lowerWorld);
    Require(sameAnimation(lowerWorld.textureGroups[s_FloorGroup].alternateAnimation, 1, 1), "alternate frame characters ignore case");

    BSPWorld caseWorld;
    buildWorld({{"floor", "+0lab"}, {"floor2", "+0LAB"}}, caseWorld);
    Require(sameAnimation(caseWorld.textureGroups[s_FloorGroup].animation, 0, 1) && sameAnimation(caseWorld.textureGroups[s_Floor2Group].animation, 1, 1), "names differing in case form two sequences");

    BSPWorld unboundWorld;
    buildWorld({{"floor", "+0lab"}, {"wall", "+1lab"}}, unboundWorld);
    Require(unboundWorld.textureFrames.size() == 1 && sameAnimation(unboundWorld.textureGroups[s_FloorGroup].animation, 0, 1), "an unbound slot is no frame");

    for (const Renames renames : {Renames{{"floor", "+0lab"}, {"floor2", "+2lab"}}, Renames{{"floor", "+0lab"}, {"floor2", "+Klab"}}})
    {
        BSPWorld stillWorld;
        buildWorld(renames, stillWorld);
        Require(isStill(stillWorld), "a missing frame or another frame character stops the animation of the name");
    }

    const Renames randomRenames = {{"floor", "-0lab"}, {"floor2", "-1lab"}};

    BSPWorld randomWorld, randomAgain;
    buildWorld(randomRenames, randomWorld);
    buildWorld(randomRenames, randomAgain);

    Require(SameBSPWorld(randomWorld, randomAgain), "random tiling picks the same frames in every build");

    //Each random tiling group starts from its own slot, with that slot's size.
    const std::size_t   randomGroups[]  = {s_FloorGroup, s_Floor2Group};
    const std::uint32_t randomWidths[]  = {TestBSPFloorWidth, TestBSPTextureSize};
    const std::uint32_t randomHeights[] = {TestBSPFloorHeight, TestBSPTextureSize};

    for (std::size_t i = 0; i < std::size(randomGroups); ++i)
    {
        const auto& group = randomWorld.textureGroups[randomGroups[i]];
        const auto  pFace = std::find_if(randomWorld.faces.begin(), randomWorld.faces.end(), [&group](const BSPWorldFace& face) { return face.surface == group.firstSurface; });
        Require(pFace != randomWorld.faces.end() && group.surfaceCount == 1, "find the face of a random tiling group");

        const auto frame = GetBSPRandomTextureFrame(pFace->textureMins, randomWidths[i], randomHeights[i], s_SequenceFrames);
        Require(sameAnimation(group.animation, frame, 1) && sameAnimation(group.alternateAnimation, frame, 1), "a random tiling surface shows the frame its cell picks");

        const auto picked = randomWorld.textureFrames[frame].binding;
        Require(SelectBSPTextureFrame(randomWorld, group, s_Frozen, s_SecondFrameTime).binding == picked, "a frozen random tiling surface keeps the frame its cell picks");
        Require(SelectBSPTextureFrame(randomWorld, group, s_FrozenAlternate, s_SecondFrameTime).binding == picked, "a frozen random tiling surface keeps that frame in the alternate state too");
    }

    const auto& randomFloor2 = randomWorld.textureGroups[s_Floor2Group];
    Require(SelectBSPTextureFrame(randomWorld, randomFloor2, s_SteppedNone, s_FirstFrameTime).binding == floor2Binding, "a random tiling surface steps from its own texture");
    Require(SelectBSPTextureFrame(randomWorld, randomFloor2, s_SteppedOne, s_FirstFrameTime).binding == floorBinding, "a random tiling surface steps through its whole sequence");

    constexpr std::uint32_t s_CellRepeat   = 20;
    constexpr std::uint32_t s_FrameCount   = 7;
    constexpr std::int32_t  s_NegativeMin  = -1000000;
    const std::int32_t      origin[]       = {0, 0};
    const std::int32_t      repeated[]     = {static_cast<std::int32_t>(TestBSPTextureSize * s_CellRepeat), 0};
    const std::int32_t      negativeMins[] = {s_NegativeMin, s_NegativeMin};

    Require(GetBSPRandomTextureFrame(origin, TestBSPTextureSize, TestBSPTextureSize, s_FrameCount) == GetBSPRandomTextureFrame(repeated, TestBSPTextureSize, TestBSPTextureSize, s_FrameCount), "cells repeat every 20 texture sizes");
    Require(GetBSPRandomTextureFrame(negativeMins, TestBSPTextureSize, TestBSPTextureSize, s_FrameCount) < s_FrameCount, "a negative lightmap origin picks a frame in range");
}

//Surfaces of a submodel follow the world's: the world builds as without the submodel, which gets its own surfaces and
//texture groups, drawn with the same texture and lightmap coordinates wherever it is placed, and no visibility.
static void TestBSPSubmodels()
{
    using namespace GoldSrcRenderTest;

    const auto bindings = MakeTestBSPBindings(1);

    BSPWorld single;
    BSPWorld world;
    Require(BuildBSPWorld(TestBSPAsset(MakeTestBSP(), bindings), single) == ErrorCode::None, "build the world alone");
    Require(BuildBSPWorld(TestBSPAsset(MakeTestBSPWithSubmodel(), bindings), world) == ErrorCode::None, "build the world and its submodel");

    Require(world.submodels.size() == 2, "one entry per model");

    const auto& worldModel = world.submodels[0];
    const auto& submodel   = world.submodels[1];
    Require(worldModel.firstSurface == 0 && worldModel.surfaceCount == single.surfaces.size(), "the world's surfaces come first");
    Require(worldModel.firstTextureGroup == 0 && worldModel.textureGroupCount == single.textureGroups.size(), "the world's groups come first");
    Require(std::equal(single.surfaces.begin(), single.surfaces.end(), world.surfaces.begin(), [](const BSPWorldSurface& a, const BSPWorldSurface& b) { return std::memcmp(&a, &b, sizeof(a)) == 0; }), "world surfaces are unchanged");
    Require(std::equal(single.indices.begin(), single.indices.begin() + CountDrawnIndices(single), world.indices.begin()), "world indices are unchanged");
    Require(std::equal(single.lightmapTexcoords.begin(), single.lightmapTexcoords.begin() + CountDrawnVertices(single), world.lightmapTexcoords.begin(), [](const Vector2& a, const Vector2& b) { return a.x == b.x && a.y == b.y; }), "world lightmap placement is unchanged");

    //The submodel has no water; the world's water follows every drawn surface of both.
    Require(!submodel.waterSurfaceCount && !submodel.waterGroupCount && world.waterSurfaces.size() == single.waterSurfaces.size(), "only the world has water");
    Require(CountDrawnIndices(world) == CountDrawnIndices(single) + 18 && world.waterSurfaces[0].indexCount == single.waterSurfaces[0].indexCount, "water indices follow the submodel's");

    //{grate, floor2 and trigger are drawn side by side in their own groups; floor is degenerate, counted with the
    //world's own.
    Require(submodel.firstSurface == worldModel.surfaceCount && submodel.surfaceCount == 3, "the submodel draws {grate, floor2 and trigger");
    Require(submodel.firstTextureGroup == worldModel.textureGroupCount && submodel.textureGroupCount == 3, "the submodel has its own groups");

    const auto& maskedGroup  = world.textureGroups[submodel.firstTextureGroup];
    const auto& group        = world.textureGroups[submodel.firstTextureGroup + 1];
    const auto& triggerGroup = world.textureGroups[submodel.firstTextureGroup + 2];
    Require(maskedGroup.slot == TestBSPGrateSlot && maskedGroup.firstSurface == submodel.firstSurface && maskedGroup.surfaceCount == 1, "the masked face has its own group");
    Require(group.slot == TestBSPFloor2Slot && group.firstSurface == submodel.firstSurface + 1 && group.surfaceCount == 1, "the ordinary face has another group");
    Require(triggerGroup.slot == TestBSPTriggerSlot && triggerGroup.firstSurface == submodel.firstSurface + 2 && triggerGroup.bUnlit && !group.bUnlit, "the unlit face has a third group");
    Require(maskedGroup.binding == FindTestBinding(bindings, TestBSPGrateSlot) && group.binding == FindTestBinding(bindings, TestBSPFloor2Slot), "submodel groups keep their slot's binding");
    Require(world.skipped.degenerate == 2 && world.skipped.sky == single.skipped.sky, "skipped faces of every submodel are counted");

    //The submodel's copy of floor2 keeps the texture coordinates and lightmap layers of the world's.
    const auto& copy     = world.surfaces[group.firstSurface];
    const auto& original = world.surfaces[2];
    Require(copy.slot == original.slot && copy.styles == original.styles && copy.indexCount == original.indexCount && copy.firstIndex >= CountDrawnIndices(single), "the copy has its own indices");

    const auto copyVertex     = world.indices[copy.firstIndex];
    const auto originalVertex = world.indices[original.firstIndex];
    Require(world.texcoords[copyVertex].x == world.texcoords[originalVertex].x && world.texcoords[copyVertex].y == world.texcoords[originalVertex].y, "the copy has the same texture coordinates");
    Require(world.positions[copyVertex].x == world.positions[originalVertex].x && world.positions[copyVertex].y == world.positions[originalVertex].y, "vertices stay in model coordinates");
    Require(copy.lightmapPage == 0 && SameLuxel(world, 0, 29, 4, TestBSPFloor2Sample) && SameLuxel(world, 1, 29, 4, TestBSPFloor2Style), "the copy has its own luxels after the world's and the submodel's {grate");

    Require(world.surfaceNode[submodel.firstSurface] == -1 && world.surfaceNode[group.firstSurface] == -1, "no world node owns the submodel's faces");
    Require(CountVisible(world, 1) == 5 && CountVisible(world, BSPSolidLeaf) == 5, "no leaf sees the submodel");
}

static bool SamePolygon(const std::vector<Vector3>& a, const std::vector<Vector3>& b)
{
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const Vector3& x, const Vector3& y) { return x.x == y.x && x.y == y.y && x.z == y.z; });
}

//GoldSrc's SubdividePolygon: cuts on the 64 unit grid line nearest to the middle of a piece, unless it is closer than
//8 units to an edge, front part first; pieces are drawn in the reverse order they are made.
static void TestBSPWaterSubdivision()
{
    constexpr float gridSize    = BSPWaterSubdivideSize;
    constexpr float twoCells    = 2 * gridSize;
    constexpr float marginWidth = gridSize + BSPWaterMinCutMargin;
    constexpr float narrowWidth = marginWidth - 2;

    //Grid lines near GoldSrc's BoundPoly bounds of +-9999, within and past them, and near SvEngine's of +-131072: a
    //face from 10112 is cut on a line at its edge when the bounds start at 9999.
    constexpr float lastLineWithinBounds         = 9984;
    constexpr float firstLinePastBounds          = 10112;
    constexpr float lastLineWithinSvEngineBounds = 131072;
    constexpr float firstLinePastSvEngineBounds  = 131136;

    std::vector<std::vector<Vector3>> pieces;

    Require(SubdivideBSPWaterPolygon(MakeWaterRectangle(gridSize, gridSize), BSPLayout::GoldSrc, pieces) == ErrorCode::None && pieces.size() == 1, "a single cell is not cut");
    Require(SamePolygon(pieces[0], MakeWaterRectangle(gridSize, gridSize)), "an uncut piece keeps its corners");

    //Cut at x = 64 first, the front (x >= 64) before the back, then each at y = 64: made in the order
    //(64..128, 64..128), (64..128, 0..64), (0..64, 64..128), (0..64, 0..64), drawn in reverse.
    Require(SubdivideBSPWaterPolygon(MakeWaterRectangle(twoCells, twoCells), BSPLayout::GoldSrc, pieces) == ErrorCode::None && pieces.size() == 4, "two cells each way make four pieces");
    Require(SamePolygon(pieces[0], MakeWaterRectangle(gridSize, gridSize)), "the last piece made is drawn first, its corners in order");

    //Cut pieces start at the first corner on their side, clipped corners where the cut crosses an edge.
    const std::vector<Vector3> lastPiece = {{twoCells, gridSize, 0}, {twoCells, twoCells, 0}, {gridSize, twoCells, 0}, {gridSize, gridSize, 0}};
    Require(SamePolygon(pieces[3], lastPiece), "the first piece made is drawn last");

    //A cut needs 8 units on both sides.
    Require(SubdivideBSPWaterPolygon(MakeWaterRectangle(marginWidth, gridSize), BSPLayout::GoldSrc, pieces) == ErrorCode::None && pieces.size() == 2, "a cut 8 units from an edge is made");
    Require(SubdivideBSPWaterPolygon(MakeWaterRectangle(narrowWidth, gridSize), BSPLayout::GoldSrc, pieces) == ErrorCode::None && pieces.size() == 1, "a cut closer to an edge is not");

    //A vertical face is cut along its own extents.
    const std::vector<Vector3> wall = {{0, 0, 0}, {0, twoCells, 0}, {0, twoCells, gridSize}, {0, 0, gridSize}};
    Require(SubdivideBSPWaterPolygon(wall, BSPLayout::GoldSrc, pieces) == ErrorCode::None && pieces.size() == 2, "a vertical face is cut too");

    //GoldSrc stops on pieces of more than 60 corners; huge faces are refused before they exhaust memory.
    std::vector<Vector3> polygon;

    for (std::uint32_t i = 0; i <= BSPMaxWaterPieceVertices; ++i)
        polygon.push_back({static_cast<float>(i), static_cast<float>(i * i) / gridSize, 0});

    Require(SubdivideBSPWaterPolygon(polygon, BSPLayout::GoldSrc, pieces) == ErrorCode::InvalidData && pieces.empty(), "reject a piece of more than 60 corners");

    polygon.pop_back();
    Require(SubdivideBSPWaterPolygon(polygon, BSPLayout::GoldSrc, pieces) == ErrorCode::None, "accept a piece of 60 corners");

    Require(SubdivideBSPWaterPolygon(MakeWaterRectangle(-lastLineWithinBounds, -lastLineWithinBounds, lastLineWithinBounds, lastLineWithinBounds), BSPLayout::GoldSrc, pieces) == ErrorCode::InvalidData && pieces.empty(), "reject a face cut into too many pieces");

    //Past the bounds GoldSrc keeps cutting a piece on a line at its edge, which leaves it whole.
    Require(SubdivideBSPWaterPolygon(MakeWaterRectangle(firstLinePastBounds, 0, firstLinePastBounds + twoCells, gridSize), BSPLayout::GoldSrc, pieces) == ErrorCode::InvalidData && pieces.empty(), "reject a face past GoldSrc's bounds");
    Require(SubdivideBSPWaterPolygon(MakeWaterRectangle(lastLineWithinBounds - twoCells, 0, lastLineWithinBounds, gridSize), BSPLayout::GoldSrc, pieces) == ErrorCode::None && pieces.size() == 2, "cut a face within GoldSrc's bounds");

    //SvEngine's bounds start at the largest coordinate of its maps: it cuts a face past GoldSrc's bounds, such as the
    //sky and water of Sven Co-op's th_ep3_02, and only stops past its own.
    Require(SubdivideBSPWaterPolygon(MakeWaterRectangle(firstLinePastBounds, 0, firstLinePastBounds + twoCells, gridSize), BSPLayout::SvEngine, pieces) == ErrorCode::None && pieces.size() == 2, "SvEngine cuts a face past GoldSrc's bounds");
    Require(SubdivideBSPWaterPolygon(MakeWaterRectangle(-firstLinePastBounds - twoCells, 0, -firstLinePastBounds, gridSize), BSPLayout::SvEngine, pieces) == ErrorCode::None && pieces.size() == 2, "SvEngine cuts a face past GoldSrc's negative bounds");
    Require(SubdivideBSPWaterPolygon(MakeWaterRectangle(lastLineWithinSvEngineBounds - twoCells, 0, lastLineWithinSvEngineBounds, gridSize), BSPLayout::SvEngine, pieces) == ErrorCode::None && pieces.size() == 2, "SvEngine cuts a face ending at its bounds");
    Require(SubdivideBSPWaterPolygon(MakeWaterRectangle(firstLinePastSvEngineBounds, 0, firstLinePastSvEngineBounds + twoCells, gridSize), BSPLayout::SvEngine, pieces) == ErrorCode::InvalidData && pieces.empty(), "reject a face past SvEngine's bounds");
}

//The backend sorts using the actual model-bounds center, its affine placement and the recorded camera.
static void TestBSPCameraDistance()
{
    using namespace GoldSrcRenderTest;
    const auto bindings = MakeTestBSPBindings(1);
    auto       file     = MakeTestBSPWithSubmodel();
    BSPWorld   world;
    Require(ErrorCode::None == BuildBSPWorld(TestBSPAsset(file, bindings), world), "Build bounds for sorting");
    const auto&     model    = world.submodels[1];
    constexpr float s_Center = TestBSPQuadSize / 2;
    Require(s_Center == model.center.x && s_Center == model.center.y && 0 == model.center.z, "Use model bounds rather than entity origin");
    Matrix4       transform;
    const Vector3 camera{s_Center, s_Center, 0};
    Require(0 == GetBSPSubmodelCameraDistance(model, transform, camera), "Camera at center has zero distance");
    constexpr float s_Translation = 128;
    transform.values[3]           = s_Translation;
    Require(s_Translation == GetBSPSubmodelCameraDistance(model, transform, camera), "Entity translation changes distance");
    const Vector3 movedCamera{s_Center + s_Translation, s_Center, 0};
    Require(0 == GetBSPSubmodelCameraDistance(model, transform, movedCamera), "Each view supplies its own origin");
    transform.values = {0, -1, 0, s_Translation, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const Vector3 rotatedCenter{s_Translation - s_Center, s_Center, 0};
    Require(0 == GetBSPSubmodelCameraDistance(model, transform, rotatedCenter), "Rotate the center before sorting");
    constexpr float s_Maximum = std::numeric_limits<float>::max();
    transform.values[3]       = s_Maximum;
    const Vector3 distantCamera{-s_Maximum, 0, 0};
    Require(s_Maximum == GetBSPSubmodelCameraDistance(model, transform, distantCamera), "Extreme finite distances saturate");

    const auto modelOffset = ReadBSPLumpOffset(file.data(), BSPModelLump) + BSPModelBytes;
    for (const auto invalidMinimum : {std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN(), static_cast<float>(TestBSPQuadSize + 1)})
    {
        auto          invalidFile = file;
        std::uint32_t bits;
        std::memcpy(&bits, &invalidMinimum, sizeof(bits));
        PatchUInt32(invalidFile, modelOffset, bits);
        Require(ErrorCode::InvalidData == ValidateBSPAsset(TestBSPAsset(invalidFile, bindings)), "Reject invalid sorting bounds");
    }
}

//The leaf MakeTestBSPLumpsWithInlineLeaf appends after the world's, and its VIS offset within the leaf lump.
constexpr std::uint32_t TestBSPInlineLeaf          = TestBSPVisibleLeaves + 1;
constexpr std::uint32_t TestBSPInlineLeafVisOffset = TestBSPInlineLeaf * TestBSPLeafBytes + TestBSPLeafVisOffset;

static std::uint16_t MakeLeafChild(std::uint32_t leaf)
{
    return static_cast<std::uint16_t>(-1 - static_cast<std::int32_t>(leaf));
}

//Adds an inline model with its own node and leaf. Its compiler left the next free VIS offset on the leaf.
static BSPTestLumps MakeTestBSPLumpsWithInlineLeaf()
{
    auto lumps = MakeTestBSPLumps();

    auto& leaves = lumps[BSPLeafLump];
    leaves.resize(leaves.size() + TestBSPLeafBytes);
    PatchUInt32(leaves, TestBSPInlineLeaf * TestBSPLeafBytes, static_cast<std::uint32_t>(TestBSPEmptyContents));
    PatchUInt32(leaves, TestBSPInlineLeafVisOffset, static_cast<std::uint32_t>(lumps[BSPVisibilityLump].size()));

    auto&      nodes      = lumps[BSPNodeLump];
    const auto nodeOffset = nodes.size();
    nodes.resize(nodeOffset + TestBSPNodeBytes);
    PatchUInt16(nodes, nodeOffset + TestBSPNodeChildOffset, MakeLeafChild(TestBSPInlineLeaf));
    PatchUInt16(nodes, nodeOffset + TestBSPNodeChildOffset + sizeof(std::int16_t), MakeLeafChild(BSPSolidLeaf));

    AddTestBSPSubmodel(lumps, static_cast<std::int32_t>(nodeOffset / TestBSPNodeBytes));

    return lumps;
}

//An end offset on an unused inline leaf is built as an absent PVS; every other row stays as it is.
static void TestBSPUnusedLeafVisibility()
{
    const auto bindings = MakeTestBSPBindings(1);
    const auto lumps    = MakeTestBSPLumpsWithInlineLeaf();
    BSPWorld   world;

    for (const auto layout : {BSPLayout::GoldSrc, BSPLayout::BlueShift, BSPLayout::SvEngine})
    {
        const auto file  = AssembleTestBSP(lumps, layout);
        auto       asset = TestBSPAsset(file, bindings);
        asset.layout     = layout;

        Require(ErrorCode::None == ValidateBSPAsset(asset), "accept an unused inline leaf at the end of VIS");
        Require(ErrorCode::None == BuildBSPWorld(asset, world), "build the world with an unused inline leaf");
        Require(TestBSPNoOffset == world.leaves.at(TestBSPInlineLeaf).visibilityOffset && SeesEveryBSPLeaf(world, TestBSPInlineLeaf), "turn the unused end offset into an absent PVS");
        Require(std::vector<std::uint32_t>{TestBSPVisibleLeaves} == ListVisibleLeaves(world, TestBSPVisibleLeaves), "keep the last world leaf's PVS");
        Require(AssembleTestBSP(lumps, layout) == file, "leave the borrowed file intact");
    }

    auto validRow = lumps;
    PatchUInt32(validRow[BSPLeafLump], TestBSPInlineLeafVisOffset, 0);
    Require(ErrorCode::None == BuildBSPWorld(TestBSPAsset(AssembleTestBSP(validRow), bindings), world), "accept a valid inline row");
    Require(0 == world.leaves.at(TestBSPInlineLeaf).visibilityOffset, "preserve a valid inline row");
}

//Offsets stay strict on leaves that need their PVS, in files whose leaves cannot be told unused, and past the end.
static void TestBSPInvalidLeafVisibility()
{
    const auto bindings  = MakeTestBSPBindings(1);
    const auto lumps     = MakeTestBSPLumpsWithInlineLeaf();
    const auto endOffset = static_cast<std::uint32_t>(lumps[BSPVisibilityLump].size());

    const auto RequireRejected = [&bindings](const std::vector<std::uint8_t>& file, const char* pMessage) {
        Require(ErrorCode::InvalidData == ValidateBSPAsset(TestBSPAsset(file, bindings)), pMessage);
    };

    auto countedLeaf = lumps;
    PatchUInt32(countedLeaf[BSPModelLump], TestBSPModelVisLeavesOffset, TestBSPInlineLeaf);
    RequireRejected(AssembleTestBSP(countedLeaf), "reject an end offset on a counted leaf outside the world tree");

    auto reachedLeaf = lumps;
    PatchUInt16(reachedLeaf[BSPNodeLump], TestBSPNodeChildOffset, MakeLeafChild(TestBSPInlineLeaf));
    RequireRejected(AssembleTestBSP(reachedLeaf), "reject an end offset on an uncounted leaf the world tree reaches");

    //Without counted leaves the rows are empty.
    auto reachedLeafEmptyRow = reachedLeaf;
    PatchUInt32(reachedLeafEmptyRow[BSPModelLump], TestBSPModelVisLeavesOffset, 0);
    RequireRejected(AssembleTestBSP(reachedLeafEmptyRow), "reject an end offset on a reached leaf with an empty row");

    auto nonzeroRoot = lumps;
    PatchUInt32(nonzeroRoot[BSPModelLump], TestBSPModelHeadNodeOffset, TestBSPSubmodelHeadNode);
    RequireRejected(AssembleTestBSP(nonzeroRoot), "reject an end offset with a nonzero world root");

    auto overlappingLeafLump = AssembleTestBSP(lumps);
    PatchUInt32(overlappingLeafLump, BSPLumpTableOffset + BSPEntityLump * BSPLumpEntryBytes, ReadBSPLumpOffset(overlappingLeafLump.data(), BSPLeafLump));
    RequireRejected(overlappingLeafLump, "reject an end offset in a leaf lump another lump overlaps");

    auto offsetPastEnd = lumps;
    PatchUInt32(offsetPastEnd[BSPLeafLump], TestBSPInlineLeafVisOffset, endOffset + 1);
    RequireRejected(AssembleTestBSP(offsetPastEnd), "reject an inline offset past the end of VIS");

    auto negativeOffset = lumps;
    PatchUInt32(negativeOffset[BSPLeafLump], TestBSPInlineLeafVisOffset, static_cast<std::uint32_t>(TestBSPNoOffset - 1));
    RequireRejected(AssembleTestBSP(negativeOffset), "reject a negative inline offset other than absent");

    auto truncatedRow = lumps;
    truncatedRow[BSPVisibilityLump].push_back(0);
    RequireRejected(AssembleTestBSP(truncatedRow), "reject a truncated zero run on an inline leaf");
}

static void TestBSPEmptyDrawingHull()
{
    using namespace GoldSrcRenderTest;
    const auto bindings = MakeTestBSPBindings(1);
    auto       lumps    = MakeTestBSPLumps();
    AddTestBSPSubmodel(lumps, TestBSPEmptyContents, 0);
    BSPWorld world;
    Require(ErrorCode::None == BuildBSPWorld(TestBSPAsset(AssembleTestBSP(lumps), bindings), world), "Build faceless inline model without a drawing tree");
    Require(world.submodels.size() == 2 && world.submodels[1].faceCount == 0, "Keep the empty inline model's index");
    AddTestBSPSubmodel(lumps, TestBSPEmptyContents, TestBSPSubmodelFaceCount);
    Require(ErrorCode::InvalidData == ValidateBSPAsset(TestBSPAsset(AssembleTestBSP(lumps), bindings)), "Reject faces without a drawing tree");
}

static bool SameVector(const Vector3& a, const Vector3& b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

static void TestBSPModelMarkers()
{
    const auto bindings     = MakeTestBSPBindings(1);
    auto       lumps        = MakeTestBSPLumps();
    auto&      models       = lumps[BSPModelLump];
    const auto AppendMarker = [&](float firstWord) {
        constexpr float markerZ = 9999.0f;
        CBSPWriter      marker;
        marker.Vector(firstWord, 0, 0);
        marker.Vector(0, 0, 0);
        marker.Vector(0, 0, markerZ);
        marker.Bytes().resize(BSPModelBytes);
        models.insert(models.end(), marker.Bytes().begin(), marker.Bytes().end());
    };

    AppendMarker(TestBSPQuadSize);
    AddTestBSPSubmodel(lumps);
    Require(ErrorCode::None == ValidateBSPAsset(TestBSPAsset(AssembleTestBSP(lumps), bindings)), "Accept a marker before a drawable submodel");
    AppendMarker(std::numeric_limits<float>::quiet_NaN());

    BSPWorld world;
    Require(ErrorCode::None == BuildBSPWorld(TestBSPAsset(AssembleTestBSP(lumps), bindings), world), "Build world with multiple model markers");
    constexpr std::size_t firstMarker = 1;
    constexpr std::size_t drawable    = firstMarker + 1;
    constexpr std::size_t lastMarker  = drawable + 1;
    Require(lastMarker + 1 == world.submodels.size(), "Keep both marker slots");
    for (const auto index : {firstMarker, lastMarker})
    {
        const auto& model = world.submodels[index];
        Require(SameVector(model.center, {}) && model.faceCount == 0 && model.surfaceCount == 0, "Markers have neutral bounds and no geometry");
    }
    Require(TestBSPSubmodelFaceCount == world.submodels[drawable].faceCount, "Keep the intervening submodel at its original index");

    auto invalidWorld = lumps;
    std::copy_n(models.begin() + firstMarker * BSPModelBytes, BSPModelBytes, invalidWorld[BSPModelLump].begin());
    Require(ErrorCode::InvalidData == ValidateBSPAsset(TestBSPAsset(AssembleTestBSP(invalidWorld), bindings)), "The world model cannot be a marker");
    PatchUInt32(models, firstMarker * BSPModelBytes + BSPModelFaceCountOffset, TestBSPSubmodelFaceCount);
    Require(ErrorCode::InvalidData == ValidateBSPAsset(TestBSPAsset(AssembleTestBSP(lumps), bindings)), "A model with faces still requires ordered bounds");
}

//The lightmap extent of a face without TEX_SPECIAL may reach 1024 texels, as SvEngine allows (GoldSrc allows 512), and
//no more. The wall's texinfo stretches its s axis so that the quad spans the given extent.
static void TestBSPSurfaceExtentLimit()
{
    using namespace GoldSrcRenderTest;

    constexpr std::uint32_t maxSurfaceExtent = 1024;
    constexpr std::uint32_t luxelSize        = 16;
    const auto              bindings         = MakeTestBSPBindings(1);

    for (const auto extent : {maxSurfaceExtent, maxSurfaceExtent + luxelSize})
    {
        auto       file          = MakeTestBSP();
        const auto texInfoOffset = ReadBSPLumpOffset(file.data(), BSPTexInfoLump) + TestBSPWallSlot * TestBSPTexInfoBytes;
        const auto sScale        = static_cast<float>(extent) / TestBSPQuadSize;

        std::uint32_t bits;
        std::memcpy(&bits, &sScale, sizeof(bits));
        PatchUInt32(file, texInfoOffset, bits);

        const auto expected = extent <= maxSurfaceExtent ? ErrorCode::None : ErrorCode::InvalidData;
        Require(expected == ValidateBSPAsset(TestBSPAsset(file, bindings)), extent <= maxSurfaceExtent ? "accept an extent up to SvEngine's limit" : "reject an extent past SvEngine's limit");

        //The wall's lightmap is one luxel wider than its extent in luxels.
        BSPWorld   world;
        const auto width           = extent / luxelSize + 1;
        const auto IsStretchedWall = [width](const BSPWorldFace& face) {
            return face.surface != BSPNoSurface && face.lightmapWidth == width;
        };
        Require(extent > maxSurfaceExtent || (ErrorCode::None == BuildBSPWorld(TestBSPAsset(file, bindings), world) && std::any_of(world.faces.begin(), world.faces.end(), IsStretchedWall)),
                "the world face carries the lightmap width of its extent");
    }
}

static void TestBSPSvEngineTextureCoordinates()
{
    using namespace GoldSrcRenderTest;

    constexpr float tMinimum                      = -192384.0f;
    constexpr float tExtent                       = 128.0f;
    constexpr float tVector[BSPTextureVectorSize] = {0, tExtent / TestBSPQuadSize, 0, tMinimum};
    auto            file                          = MakeTestBSP();
    const auto      texInfo                       = ReadBSPLumpOffset(file.data(), BSPTexInfoLump) + TestBSPFloorSlot * TestBSPTexInfoBytes;
    std::memcpy(file.data() + texInfo + sizeof(tVector), tVector, sizeof(tVector));

    const auto bindings = MakeTestBSPBindings(1);
    auto       asset    = TestBSPAsset(file, bindings);
    Require(ErrorCode::InvalidData == ValidateBSPAsset(asset), "GoldSrc retains its original texture coordinate bounds");

    asset.layout = BSPLayout::SvEngine;
    BSPWorld world;
    Require(ErrorCode::None == ValidateBSPAsset(asset), "accept a SvEngine face below the GoldSrc coordinate bound");
    Require(ErrorCode::None == BuildBSPWorld(asset, world), "build the SvEngine face with its lightmap");
    const auto      first      = world.indices[world.surfaces.front().firstIndex];
    const auto      corner     = first + 2;
    constexpr float pageExtent = BSPLightmapPageSize * 16.0f;
    Require(tMinimum == world.faces.front().textureMins[1] &&
                tExtent == (world.lightmapTexcoords[corner].y - world.lightmapTexcoords[first].y) * pageExtent,
            "the face spans 128 texture units at its negative T origin");
    //Past GoldSrc's initial bound of -99999 for the largest T, only SvEngine's bounds give the face 9 rows.
    constexpr std::uint32_t luxelSize = 16;
    Require(static_cast<std::uint32_t>(tExtent) / luxelSize + 1 == world.faces.front().lightmapHeight, "the SvEngine face carries the lightmap height of its extents");
}

static void TestBSPSvEngineFloatExtentsRounding()
{
    using namespace GoldSrcRenderTest;

    //At +/-512, 64 * 2^-22 = 2^-16 is below half-ULP(512.0f) = 2^-15: double crosses the 16-texel boundary into 6x5
    //luxels (overflowing floor2's exact 5x5 two-style tail), while float rounds back to +/-512.0f and keeps 5x5.
    constexpr float         baseOffset     = 448.0f;
    constexpr float         expectedNegMin = -512.0f;
    constexpr float         subUlpScale    = 1.0f / 4194304.0f;
    constexpr float         unitScale      = 1.0f;
    constexpr std::int32_t  expectedExtent = static_cast<std::int32_t>(TestBSPQuadSize);
    constexpr float         pageExtent     = BSPLightmapPageSize * 16.0f;
    constexpr std::uint32_t luxelSize      = 16;
    const auto              bindings       = MakeTestBSPBindings(1);

    struct BoundaryCase
    {
        float        sVector[BSPTextureVectorSize];
        std::int32_t expectedTextureMinS;
        const char*  szLabel;
    };

    const BoundaryCase cases[] = {
        {{-(unitScale + subUlpScale), 0, 0, -baseOffset}, static_cast<std::int32_t>(expectedNegMin), "negative floor boundary"},
        {{unitScale + subUlpScale, 0, 0, baseOffset}, static_cast<std::int32_t>(baseOffset), "positive ceil boundary"},
    };

    for (const auto& testCase : cases)
    {
        auto lumps = MakeTestBSPLumps();
        std::memcpy(lumps[BSPTexInfoLump].data() + TestBSPFloor2Slot * TestBSPTexInfoBytes, testCase.sVector, sizeof(testCase.sVector));

        const auto file  = AssembleTestBSP(lumps, BSPLayout::SvEngine);
        auto       asset = TestBSPAsset(file, bindings);
        asset.layout     = BSPLayout::SvEngine;

        BSPWorld world;
        Require(ErrorCode::None == ValidateBSPAsset(asset), testCase.szLabel);
        Require(ErrorCode::None == BuildBSPWorld(asset, world), testCase.szLabel);

        const auto& face = world.faces[TestBSPFloor2Face];
        Require(face.textureMins[0] == testCase.expectedTextureMinS, "SvEngine rounds face extents to float before luxel alignment");

        const auto& surface = world.surfaces[face.surface];
        const auto  first   = world.indices[surface.firstIndex];
        const auto  corner  = first + 2;
        Require(static_cast<float>(expectedExtent) == std::fabs(world.lightmapTexcoords[corner].x - world.lightmapTexcoords[first].x) * pageExtent,
                "SvEngine lightmap span matches the 5x5 float-rounded extents");
        Require(static_cast<std::uint32_t>(expectedExtent) / luxelSize + 1 == face.lightmapWidth, "the world face carries the 5 luxel width of the float-rounded extents");

        lumps[BSPLightingLump].pop_back();
        const auto truncated      = AssembleTestBSP(lumps, BSPLayout::SvEngine);
        auto       truncatedAsset = TestBSPAsset(truncated, bindings);
        truncatedAsset.layout     = BSPLayout::SvEngine;
        Require(ErrorCode::InvalidData == ValidateBSPAsset(truncatedAsset), "truncated SvEngine lighting lump is still rejected");
    }
}

//A map whose faces all lie past GoldSrc's water bounds: GoldSrc cannot cut its water face, SvEngine builds it.
static void TestBSPSvEngineWaterPastGoldSrcBounds()
{
    using namespace GoldSrcRenderTest;

    //A grid line past GoldSrc's BoundPoly bounds of +-9999, where GoldSrc cuts a face on its edge.
    constexpr float firstLinePastBounds = 10112;
    constexpr float quadEnd             = firstLinePastBounds + TestBSPQuadSize;
    const auto      bindings            = MakeTestBSPBindings(1);

    //The water face is a single piece of one grid cell, drawn as a fan of two triangles.
    constexpr std::uint32_t pieceIndices = 2 * 3;

    auto lumps = MakeTestBSPLumps();

    CBSPWriter vertices;
    vertices.Vector(firstLinePastBounds, 0, 0);
    vertices.Vector(quadEnd, 0, 0);
    vertices.Vector(quadEnd, TestBSPQuadSize, 0);
    vertices.Vector(firstLinePastBounds, TestBSPQuadSize, 0);
    lumps[BSPVertexLump] = std::move(vertices.Bytes());

    const auto goldSrcFile = AssembleTestBSP(lumps);
    Require(ErrorCode::InvalidData == ValidateBSPAsset(TestBSPAsset(goldSrcFile, bindings)), "GoldSrc cannot cut water past its bounds");

    const auto svEngineFile = AssembleTestBSP(lumps, BSPLayout::SvEngine);
    auto       asset        = TestBSPAsset(svEngineFile, bindings);
    asset.layout            = BSPLayout::SvEngine;

    BSPWorld world;
    Require(ErrorCode::None == ValidateBSPAsset(asset), "accept SvEngine water past GoldSrc's bounds");
    Require(ErrorCode::None == BuildBSPWorld(asset, world) && world.waterSurfaces.size() == 1, "build the SvEngine water surface");
    Require(pieceIndices == world.waterSurfaces.front().indexCount, "the SvEngine water surface keeps its piece");
}

//Every submodel has an entry per face of its range, in order; a drawn face names its surface and gives the lightmap
//coordinates and frame of the surface's vertices exactly, so that what is drawn over it lines up with it.
static void TestBSPFaces()
{
    using namespace GoldSrcRenderTest;

    BSPWorld world;
    Require(BuildBSPWorld(TestBSPAsset(MakeTestBSPWithSubmodel(), MakeTestBSPBindings(1)), world) == ErrorCode::None, "build the world and its submodel");

    const auto& worldModel = world.submodels[0];
    const auto& submodel   = world.submodels[1];
    Require(worldModel.firstFace == 0 && worldModel.faceCount == TestBSPFaceCount && worldModel.firstFaceEntry == 0, "the world lists every face");
    Require(submodel.firstFace == TestBSPSubmodelFirstFace && submodel.faceCount == TestBSPSubmodelFaceCount && submodel.firstFaceEntry == TestBSPFaceCount, "the submodel's entries follow the world's");
    Require(world.faces.size() == TestBSPFaceCount + TestBSPSubmodelFaceCount, "one entry per face of each submodel");

    Require(!FindBSPSubmodelFace(world, 1, TestBSPSubmodelFirstFace - 1) && !FindBSPSubmodelFace(world, 1, TestBSPFaceCount), "faces outside the submodel's range have no entry");
    Require(!FindBSPSubmodelFace(world, 2, 0), "a missing submodel has no faces");
    Require(FindBSPSubmodelFace(world, 1, TestBSPSubmodelFirstFace) == &world.faces[submodel.firstFaceEntry], "a face of the submodel finds its own entry");
    Require(FindBSPSubmodelFace(world, 0, TestBSPSubmodelFirstFace) == &world.faces[TestBSPSubmodelFirstFace], "the world's entry of a shared face is its own");

    //Sky, water and degenerate faces are not drawn as surfaces.
    for (const auto face : {1u, 2u, TestBSPDegenerateFace})
    {
        Require(world.faces[face].surface == BSPNoSurface, "undrawn world faces have no surface");

        if (face >= TestBSPSubmodelFirstFace)
            Require(FindBSPSubmodelFace(world, 1, face)->surface == BSPNoSurface, "undrawn submodel faces have no surface");
    }

    const auto& grate  = *FindBSPSubmodelFace(world, 1, TestBSPSubmodelFirstFace);
    const auto& floor2 = *FindBSPSubmodelFace(world, 1, 6);
    Require(grate.surface == submodel.firstSurface && floor2.surface == submodel.firstSurface + 1, "submodel faces name the submodel's surfaces");
    Require(world.surfaces[world.faces[0].surface].slot == TestBSPFloorSlot && world.faces[6].surface < worldModel.surfaceCount, "world faces name the world's surfaces");

    for (const auto& face : world.faces)
    {
        if (face.surface == BSPNoSurface)
            continue;

        const auto& surface = world.surfaces[face.surface];

        for (std::uint32_t i = 0; i < surface.indexCount; ++i)
        {
            const auto vertex   = world.indices[surface.firstIndex + i];
            const auto lightmap = GetBSPFaceLightmapTexcoord(face, world.positions[vertex]);

            Require(lightmap.x == world.lightmapTexcoords[vertex].x && lightmap.y == world.lightmapTexcoords[vertex].y, "face lightmap coordinates match its vertices bit for bit");
            Require(SameVector(face.normal, world.normals[vertex]) && SameVector(face.sTangent, world.sTangents[vertex]) && SameVector(face.tTangent, world.tTangents[vertex]), "face frame matches its vertices");
        }
    }
}

//A normalized edge divided by its actual UV change, independent of the frame produced by ReadFaceFrame.
static Vector3 FaceUVDirection(const Vector3& start, const Vector3& end, float uvChange)
{
    const Vector3 derivative{(end.x - start.x) / uvChange, (end.y - start.y) / uvChange, (end.z - start.z) / uvChange};
    const float   length = std::sqrt(derivative.x * derivative.x + derivative.y * derivative.y + derivative.z * derivative.z);
    return {derivative.x / length, derivative.y / length, derivative.z / length};
}

static bool IsAlignedFaceDirection(const Vector3& expected, const Vector3& actual)
{
    constexpr float tolerance     = 0.00001f;
    const float     alignment     = expected.x * actual.x + expected.y * actual.y + expected.z * actual.z;
    const float     lengthSquared = actual.x * actual.x + actual.y * actual.y + actual.z * actual.z;
    return alignment > 1 - tolerance && std::abs(lengthSquared - 1) < tolerance;
}

static Vector3 Scale(const Vector3& vector, float scale)
{
    return {vector.x * scale, vector.y * scale, vector.z * scale};
}

static Vector3 Add(const Vector3& a, const Vector3& b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

//An actual face normal and the texture axes along which the floor quad of TestBSPFaceFrames is generated.
struct TestBSPFaceOrientation
{
    Vector3 normal;
    Vector3 sAxis;
    Vector3 tAxis;
};

//The test BSP with its floor face spanning sAxis and tAxis, stored on the given side of its plane so that its actual
//normal stays orientation.normal. Every texinfo maps s along sAxis and t along tAxis times tSign.
static std::vector<std::uint8_t> MakeOrientedFloorBSP(const TestBSPFaceOrientation& orientation, std::uint16_t side, float tSign)
{
    auto lumps = MakeTestBSPLumps();

    const float planeSign = side ? -1.0f : 1.0f;
    CBSPWriter  plane;
    plane.Vector(Scale(orientation.normal, planeSign));
    plane.Float(0);
    plane.Int32(TestBSPPlaneAnyX);
    std::copy(plane.Bytes().begin(), plane.Bytes().end(), lumps[BSPPlaneLump].begin());
    PatchUInt16(lumps[BSPFaceLump], TestBSPFaceSideOffset, side);

    constexpr float quadSize = TestBSPQuadSize;
    const auto      sEdge    = Scale(orientation.sAxis, quadSize);
    const auto      tEdge    = Scale(orientation.tAxis, quadSize);
    CBSPWriter      vertices;
    vertices.Vector(0, 0, 0);
    vertices.Vector(sEdge);
    vertices.Vector(Add(sEdge, tEdge));
    vertices.Vector(tEdge);
    lumps[BSPVertexLump] = vertices.Bytes();

    CBSPWriter texInfos;
    for (std::uint32_t slot = 0; slot < TestBSPMiptexCount; ++slot)
    {
        texInfos.Vector(orientation.sAxis);
        texInfos.Float(0);
        texInfos.Vector(Scale(orientation.tAxis, tSign));
        texInfos.Float(0);
        texInfos.Int32(static_cast<std::int32_t>(slot));
        const bool bSpecial = slot == TestBSPSkySlot || slot == TestBSPWaterSlot || slot == TestBSPTriggerSlot;
        texInfos.Int32(bSpecial ? TestBSPSpecialFlag : 0);
    }
    lumps[BSPTexInfoLump] = texInfos.Bytes();

    return AssembleTestBSP(lumps);
}

//Six actual normal directions, each stored as either side of its BSP plane, with both UV handednesses. Keeping the
//expected derivatives independent of both face and vertex frames catches the same wrong sign shared by the two.
static void TestBSPFaceFrames()
{
    const TestBSPFaceOrientation orientations[] = {
        {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},
        {{-1, 0, 0}, {0, 1, 0}, {0, 0, 1}},
        {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}},
        {{0, -1, 0}, {0, 0, 1}, {1, 0, 0}},
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},
        {{0, 0, -1}, {1, 0, 0}, {0, 1, 0}}};

    for (const auto& orientation : orientations)
    {
        for (const std::uint16_t side : {std::uint16_t{0}, std::uint16_t{1}})
        {
            for (const float tSign : {1.0f, -1.0f})
            {
                const auto bytes = MakeOrientedFloorBSP(orientation, side, tSign);
                BSPWorld   world;
                Require(ErrorCode::None == BuildBSPWorld(TestBSPAsset(bytes, MakeTestBSPBindings(1)), world), "build the oriented face frame fixture");
                const auto* pFace = FindBSPSubmodelFace(world, 0, TestBSPFloorFace);
                Require(pFace && pFace->surface != BSPNoSurface, "the oriented floor is drawn");

                const auto& surface   = world.surfaces[pFace->surface];
                const auto  first     = world.indices[surface.firstIndex];
                const auto  expectedS = FaceUVDirection(world.positions[first], world.positions[first + 1], world.texcoords[first + 1].x - world.texcoords[first].x);
                const auto  expectedT = FaceUVDirection(world.positions[first + 1], world.positions[first + 2], world.texcoords[first + 2].y - world.texcoords[first + 1].y);
                Require(SameVector(orientation.normal, pFace->normal), "side chooses the actual face normal");
                Require(IsAlignedFaceDirection(expectedS, pFace->sTangent), "face s axis follows its actual U derivative on either side");
                Require(IsAlignedFaceDirection(expectedT, pFace->tTangent), "face t axis follows its actual V derivative on either side");

                for (std::uint32_t i = 0; i < surface.indexCount; ++i)
                {
                    const auto vertex = world.indices[surface.firstIndex + i];
                    Require(SameVector(orientation.normal, world.normals[vertex]), "vertex normals follow the face side");
                    Require(IsAlignedFaceDirection(expectedS, world.sTangents[vertex]), "vertex s axes follow the actual U derivative on either side");
                    Require(IsAlignedFaceDirection(expectedT, world.tTangents[vertex]), "vertex t axes follow the actual V derivative on either side");
                }
            }
        }
    }
}

//Both builders must match the fixture's triangle commands and texture header.
static void RequireTestMDLModel(const MDLModel& model)
{
    Require(model.flags == MDLModelOutline && model.boneCount == TestMDLBoneCount, "model flags and bones");

    Require(model.bodyParts.size() == TestMDLBodyPartCount, "bodyparts");
    Require(model.bodyParts[0].firstSubmodel == 0 && model.bodyParts[0].submodelCount == TestMDLBodySubmodels, "body submodels");
    Require(model.bodyParts[1].firstSubmodel == TestMDLBodySubmodels && model.bodyParts[1].submodelCount == TestMDLHeadSubmodels, "head submodels");
    Require(model.bodyParts[0].name == "body" && model.bodyParts[0].base == TestMDLBodyBase, "body name and base");
    Require(model.bodyParts[1].name == "head" && model.bodyParts[1].base == TestMDLHeadBase, "head name and base");

    Require(model.submodels.size() == TestMDLSubmodelCount && model.submodels[0].name == "main" && model.submodels[2].name == "head", "submodel names");
    Require(model.submodels[0].firstMesh == 0 && model.submodels[0].meshCount == 2, "main meshes");
    Require(model.submodels[1].firstMesh == 2 && model.submodels[1].meshCount == 0, "blank submodel has no meshes");
    Require(model.submodels[2].firstMesh == 2 && model.submodels[2].meshCount == 1, "head meshes");

    //Every point has its own vertex: the strip's 4, the fan's 4 and the head's 3.
    Require(model.vertices.size() == 2 * TestMDLMainVertices + TestMDLHeadVertices, "one vertex per point");

    //A strip turns every other triangle around; a fan turns around its first point.
    const std::vector<std::uint32_t> expectedIndices = {0, 1, 2, 2, 1, 3, 4, 5, 6, 4, 6, 7, 8, 9, 10};
    Require(expectedIndices == model.indices, "strip and fan triangles");

    Require(model.meshes.size() == TestMDLMeshCount, "meshes");
    Require(model.meshes[0].firstIndex == 0 && model.meshes[0].indexCount == 6 && model.meshes[0].skinref == 0, "strip mesh");
    Require(model.meshes[1].firstIndex == 6 && model.meshes[1].indexCount == 6 && model.meshes[1].skinref == 1, "fan mesh");
    Require(model.meshes[2].firstIndex == 12 && model.meshes[2].indexCount == 3 && model.meshes[2].skinref == 0, "head mesh");

    const auto& vertex = model.vertices[1];
    Require(vertex.position.x == 1 && vertex.position.y == 0 && vertex.normal.z == 2, "vertex position and normal");
    Require(vertex.texcoord.x == TestMDLTexcoordS + 1 && vertex.texcoord.y == TestMDLTexcoordT + 1, "texel coordinates as stored");
    Require(vertex.positionBone == 1 && vertex.normalBone == 1 && model.vertices[2].positionBone == 0, "vertex bones");
    Require(model.vertices[2 * TestMDLMainVertices].positionBone == 1, "head vertex bone");

    Require(model.textures.size() == TestMDLTextureCount && model.textures[0].name == "skin_a" && model.textures[1].name == "Packed_D0_N1", "texture names");
    Require(model.textures[1].flags == MDLTextureChrome && model.textures[1].width == TestMDLTextureSize, "texture flags and size");
    Require(model.skinRefCount == TestMDLSkinRefCount && model.skinFamilyCount == TestMDLSkinFamilyCount, "skin table");
    Require(std::equal(TestMDLSkinRefs.begin(), TestMDLSkinRefs.end(), model.skinRefs.begin(), model.skinRefs.end()), "skin references");
}

static void TestMDLBuild()
{
    const auto complete   = MakeTestMDL();
    auto       asset      = TestMDLAsset(complete.bytes);
    asset.extraModelFlags = MDLModelOutline;

    MDLModel model;
    Require(BuildMDLModel(asset, model) == ErrorCode::None, "build test model");
    RequireTestMDLModel(model);

    //Bones keep the flags of the file unless the asset gives every bone's.
    auto lowerBody = complete;
    PatchUInt32(lowerBody.bytes, lowerBody.bones + TestMDLBoneBytes + TestMDLBoneFlagsOffset, MDLBoneLowerBody);

    MDLModel fileFlags;
    Require(BuildMDLModel(TestMDLAsset(lowerBody.bytes), fileFlags) == ErrorCode::None, "build a model with bone flags");

    const std::vector<std::uint32_t> expectedFileFlags = {0, MDLBoneLowerBody};
    Require(expectedFileFlags == fileFlags.boneFlags, "bone flags of the file");

    const std::array<std::uint32_t, TestMDLBoneCount> assetFlags = {MDLBoneLowerBody, 0};

    auto flagged          = TestMDLAsset(lowerBody.bytes);
    flagged.pBoneFlags    = assetFlags.data();
    flagged.boneFlagCount = TestMDLBoneCount;

    MDLModel assetFlagged;
    Require(BuildMDLModel(flagged, assetFlagged) == ErrorCode::None, "build a model with asset bone flags");
    Require(std::equal(assetFlags.begin(), assetFlags.end(), assetFlagged.boneFlags.begin(), assetFlagged.boneFlags.end()), "bone flags of the asset");

    //A T.mdl gives the texture header of a model without textures.
    const auto textureless = MakeTestMDL(TestMDLParts::Model);
    const auto textures    = MakeTestMDL(TestMDLParts::Textures);

    MDLModel bare;
    Require(BuildMDLModel(TestMDLAsset(textureless.bytes), bare) == ErrorCode::None && bare.textures.empty() && bare.skinRefs.empty(), "model without textures");
    Require(bare.indices == model.indices, "same geometry without textures");

    auto split             = TestMDLAsset(textureless.bytes);
    split.pTextureFile     = textures.bytes.data();
    split.textureFileBytes = static_cast<std::uint32_t>(textures.bytes.size());

    MDLModel splitModel;
    Require(BuildMDLModel(split, splitModel) == ErrorCode::None && splitModel.textures.size() == TestMDLTextureCount && splitModel.skinRefs == model.skinRefs, "texture header of the T.mdl");

    auto invalid = complete.bytes;
    invalid.pop_back();
    Require(BuildMDLModel(TestMDLAsset(invalid), splitModel) == ErrorCode::InvalidData && splitModel.meshes.empty(), "an invalid model builds nothing");
}

//The model and its static bindings outlive the input view. File and model selection limits agree.
//A cube and, in ShellMesh, a cube of one color around it, inside out, as models with an outline of their own have it.
constexpr float         TestShellBodyExtent = 10;
constexpr float         TestShellExtent     = 10.1f;
constexpr std::uint32_t TestShellMesh       = 1;
constexpr std::uint32_t TestCubeIndices     = 36;

//The meshes are the body, the shell and another body, drawing textures 0, 1 and 0 in the only skin family.
static TestMDLGeometry MakeTestShellGeometry(const std::vector<Vector3>& shell)
{
    TestMDLGeometry geometry;
    geometry.bodyParts    = {{{{TestMDLCube(TestShellBodyExtent, false), 0}, {shell, 1}, {TestMDLCube(TestShellBodyExtent / 2, false), 0}}}};
    geometry.textures     = {{"body.bmp", 0, false}, {"outline.bmp", 0, true}};
    geometry.skinFamilies = {{0, 1}};

    return geometry;
}

//How many meshes of geometry BuildMDLModel marks as outline shells. Those have no triangles, the others the ones of
//geometry, and the triangles stay contiguous, in mesh order.
static std::size_t CountOutlineShells(const TestMDLGeometry& geometry)
{
    const auto file = MakeTestMDLGeometry(geometry);

    MDLModel model;
    Require(ErrorCode::None == BuildMDLModel(TestMDLAsset(file), model), "build the outline shell model");

    std::size_t shells = 0;
    std::size_t mesh   = 0;
    std::size_t index  = 0;

    for (const auto& bodyPart : geometry.bodyParts)
    {
        for (const auto& submodel : bodyPart)
        {
            for (const auto& triangles : submodel)
            {
                const auto& built    = model.meshes.at(mesh++);
                const auto  expected = built.bOutlineShell ? 0 : triangles.corners.size();

                Require(index == built.firstIndex && expected == built.indexCount, "only shells lose their triangles");

                for (std::size_t i = 0; i < expected; ++i, ++index)
                {
                    const auto& position = model.vertices.at(model.indices.at(index)).position;
                    const auto& corner   = triangles.corners[i];
                    Require(corner.x == position.x && corner.y == position.y && corner.z == position.z, "the other meshes keep their own triangles");
                }

                shells += built.bOutlineShell;
            }
        }
    }

    Require(mesh == model.meshes.size() && index == model.indices.size(), "no mesh or triangle is added");

    return shells;
}

static void TestMDLOutlineShells()
{
    const auto shell    = TestMDLCube(TestShellExtent, true);
    const auto geometry = MakeTestShellGeometry(shell);
    const auto file     = MakeTestMDLGeometry(geometry);

    MDLModel model;
    Require(ErrorCode::None == BuildMDLModel(TestMDLAsset(file), model), "build the model with a shell");
    Require(3 == model.meshes.size() && model.meshes[TestShellMesh].bOutlineShell && 0 == model.meshes[TestShellMesh].indexCount, "the shell keeps its mesh without triangles");
    Require(1 == model.meshes[TestShellMesh].skinref, "the shell keeps its skin reference");
    Require(2 * TestCubeIndices == model.indices.size() && TestCubeIndices == model.meshes[2].firstIndex && TestCubeIndices == model.meshes[2].indexCount, "the other meshes stay contiguous");
    Require(TestShellBodyExtent / 2 == std::abs(model.vertices[model.indices[model.meshes[2].firstIndex]].position.x), "the mesh after the shell keeps its own triangles");

    Require(1 == CountOutlineShells(geometry), "a shell between other meshes");

    //Shells first, last and in a row, and meshes that are empty in the file, which are no shells.
    auto                mixed      = geometry;
    const TestMDLMeshes shellFirst = {{shell, 1}, {shell, 1}, {{}, 1}, {TestMDLCube(TestShellBodyExtent, false), 0}, {{}, 0}, {shell, 1}};
    mixed.bodyParts                = {{shellFirst}, {{{shell, 1}}}, {{{TestMDLCube(TestShellBodyExtent / 2, false), 0}}}};
    Require(4 == CountOutlineShells(mixed), "shells and empty meshes side by side");

    //A shell in a bodypart of its own, shown with the body.
    auto apart      = geometry;
    apart.bodyParts = {{{{TestMDLCube(TestShellBodyExtent, false), 0}}}, {{{shell, 1}}}};
    Require(1 == CountOutlineShells(apart), "a shell in another bodypart");

    //Submodels of one bodypart are never drawn together.
    auto variants      = geometry;
    variants.bodyParts = {{{{TestMDLCube(TestShellBodyExtent, false), 0}}, {{shell, 1}}}};
    Require(0 == CountOutlineShells(variants), "a variant does not wrap another");

    //Another bodypart that does not always show the body: with a blank variant, or half of the body in each.
    auto optional      = apart;
    optional.bodyParts = {{{{TestMDLCube(TestShellBodyExtent, false), 0}}, {}}, {{{shell, 1}}}};
    Require(0 == CountOutlineShells(optional), "a body that a variant leaves out");

    const auto body    = TestMDLCube(TestShellBodyExtent, false);
    const auto half    = body.begin() + body.size() / 2;
    optional.bodyParts = {{{{std::vector<Vector3>(body.begin(), half), 0}}, {{std::vector<Vector3>(half, body.end()), 0}}}, {{{shell, 1}}}};
    Require(0 == CountOutlineShells(optional), "variants that wrap only together");

    //A flat mesh in front of an opposite one encloses nothing, whatever its rounding errors: a slanted square at
    //several heights, both ways around.
    constexpr std::uint32_t Heights    = 16;
    constexpr float         HeightStep = 0.37f;
    constexpr float         Gap        = 0.01f;

    for (std::uint32_t i = 0; i < Heights; ++i)
    {
        const float height = HeightStep * static_cast<float>(i);
        const auto  Corner = [height](float x, float y, float gap) {
            return Vector3{x, y, height + x * 0.7f + y * 0.3f + gap};
        };
        const std::vector<Vector3> front = {Corner(0, 0, 0), Corner(0, 1, 0), Corner(1, 0, 0), Corner(1, 0, 0), Corner(0, 1, 0), Corner(1, 1, 0)};
        const std::vector<Vector3> back  = {Corner(0, 0, Gap), Corner(1, 0, Gap), Corner(0, 1, Gap), Corner(1, 0, Gap), Corner(1, 1, Gap), Corner(0, 1, Gap)};

        auto flat      = geometry;
        flat.bodyParts = {{{{front, 0}, {back, 1}}}, {{{back, 0}, {front, 1}}}};
        Require(0 == CountOutlineShells(flat), "a flat mesh");
    }

    //A room whose walls have a small detail in front of the center of each triangle.
    TestMDLTriangles details;
    for (std::size_t i = 0; i < shell.size(); i += 3)
    {
        constexpr float DetailScale = 0.1f;
        constexpr float DetailDepth = 0.99f;

        const Vector3 center{(shell[i].x + shell[i + 1].x + shell[i + 2].x) / 3, (shell[i].y + shell[i + 1].y + shell[i + 2].y) / 3, (shell[i].z + shell[i + 1].z + shell[i + 2].z) / 3};

        //Turned around, to face the wall.
        for (const auto corner : {shell[i], shell[i + 2], shell[i + 1]})
        {
            const auto Shrink = [&](float middle, float value) {
                return (middle + (value - middle) * DetailScale) * DetailDepth;
            };
            details.corners.push_back({Shrink(center.x, corner.x), Shrink(center.y, corner.y), Shrink(center.z, corner.z)});
        }
    }
    auto room      = geometry;
    room.bodyParts = {{{details, {shell, 1}}}};
    Require(0 == CountOutlineShells(room), "a room with small details");

    Require(0 == CountOutlineShells(MakeTestShellGeometry(TestMDLCube(TestShellExtent, false))), "faces that point outwards");
    Require(0 == CountOutlineShells(MakeTestShellGeometry(TestMDLCube(TestShellBodyExtent, true))), "the back sides of the body itself");
    Require(0 == CountOutlineShells(MakeTestShellGeometry(TestMDLCube(TestShellBodyExtent * 0.99f, true))), "a lining inside the body");
    Require(0 == CountOutlineShells(MakeTestShellGeometry(TestMDLCube(TestShellBodyExtent * 2, true))), "a room far around the body");

    //A shell with a face more, not around anything: a seventh of its area.
    auto       extended = shell;
    const auto face     = std::vector<Vector3>(shell.begin(), shell.begin() + 6);
    for (auto corner : face)
    {
        corner.x *= 3;
        extended.push_back(corner);
    }
    Require(0 == CountOutlineShells(MakeTestShellGeometry(extended)), "a mesh that wraps others with only part of its area");

    auto textured                  = geometry;
    textured.textures[1].bOneColor = false;
    Require(0 == CountOutlineShells(textured), "a texture of several colors");

    for (const auto flag : {MDLTextureAlpha, MDLTextureAdditive, MDLTextureMasked, MDLTextureDoubleFace})
    {
        auto blended              = geometry;
        blended.textures[1].flags = flag;
        Require(0 == CountOutlineShells(blended), "a texture that is not opaque or shows back faces");
    }

    //Every skin family has to draw one color.
    auto families         = geometry;
    families.skinFamilies = {{0, 1}, {0, 0}};
    Require(0 == CountOutlineShells(families), "a skin family of several colors");
    families.skinFamilies = {{0, 1}, {0, 1}};
    Require(1 == CountOutlineShells(families), "one color in every skin family");

    //A header without skin references can store any family count.
    auto noSkins = file;
    PatchUInt32(noSkins, TestMDLSkinRefCountOffset, 0);
    PatchUInt32(noSkins, TestMDLSkinFamilyCountOffset, std::numeric_limits<std::int32_t>::max());
    Require(ErrorCode::None == BuildMDLModel(TestMDLAsset(noSkins), model) && 3 * TestCubeIndices == model.indices.size(), "a model without skin references keeps its meshes");
}

static void TestStudioRenderAsset()
{
    constexpr AssetId Diffuse     = 11;
    constexpr AssetId Normal      = 12;
    constexpr float   OutlineSize = 2.5f;
    constexpr auto    OutlineMask = 1u << static_cast<std::uint32_t>(StudioShadingParam::OutlineSize);

    auto              file     = MakeTestMDL(TestMDLParts::Model);
    const auto        textures = MakeTestMDL(TestMDLParts::Textures);
    auto              asset    = TestMDLAsset(file.bytes);
    StudioRenderAsset render;
    Require(ErrorCode::None == BuildStudioRenderAsset(asset, render), "build textureless studio asset");
    Require(!render.model.meshes.empty() && -1 == ResolveMDLTexture(render.model, 0, render.model.meshes.front().skinref), "skip mesh without a skin table");

    TextureBinding binding{1, Diffuse};
    StudioMaterial material;
    material.textureIndex            = binding.slot;
    material.normalTexture           = Normal;
    material.flags                   = MDLTextureMasked;
    asset.pTextureFile               = textures.bytes.data();
    asset.textureFileBytes           = static_cast<std::uint32_t>(textures.bytes.size());
    asset.pTextures                  = &binding;
    asset.textureCount               = 1;
    asset.pMaterials                 = &material;
    asset.materialCount              = 1;
    asset.extraModelFlags            = MDLModelOutline;
    asset.shading.mask               = OutlineMask;
    asset.shading.values.outlineSize = OutlineSize;

    Require(ErrorCode::None == BuildStudioRenderAsset(asset, render), "build studio asset with separate textures");
    binding.texture        = InvalidAssetId;
    material.normalTexture = InvalidAssetId;
    asset.shading          = {};
    Require(1 == render.textureBindings.size() && 1 == render.textureBindings.front().slot && Diffuse == render.textureBindings.front().texture, "own the sparse texture bindings");
    Require(1 == render.materials.size() && Normal == render.materials.front().normalTexture && MDLTextureMasked == render.materials.front().flags, "own the materials");
    Require(OutlineMask == render.shading.mask && OutlineSize == render.shading.values.outlineSize, "own the shading overrides");
    const auto& model = render.model;
    RequireTestMDLModel(model);
    Require(0 == ResolveMDLTexture(model, 0, 0) && 1 == ResolveMDLTexture(model, 1, 0), "resolve both skin families independently of bindings");

    const auto metadata = GetStudioRecordingMetadata(model);
    const auto recorded = ReadMDLRecordingMetadata(asset);
    Require(recorded.boneCount == metadata.boneCount && recorded.textureCount == metadata.textureCount && recorded.bodySubmodels == metadata.bodySubmodels, "same recording limits from model and files");
    const auto Check = [&](ErrorCode expected, std::uint32_t body, std::uint32_t submodel, std::uint32_t bones, const TextureBinding* pOverrides, std::uint32_t count) {
        Require(expected == ValidateStudioSubmodelReference(metadata, body, submodel, bones, pOverrides, count), "selection from metadata");
        Require(expected == ValidateMDLSubmodelReference(asset, body, submodel, bones, pOverrides, count), "selection from files");
    };
    const TextureBinding overrides[] = {{1, Diffuse}, {TestMDLTextureCount, Normal}};
    Check(ErrorCode::None, 0, 1, TestMDLBoneCount, overrides, 1);
    Check(ErrorCode::None, 1, 0, TestMDLBoneCount, nullptr, 0);
    Check(ErrorCode::InvalidData, TestMDLBodyPartCount, 0, TestMDLBoneCount, nullptr, 0);
    Check(ErrorCode::InvalidData, 1, TestMDLHeadSubmodels, TestMDLBoneCount, nullptr, 0);
    Check(ErrorCode::InvalidData, 0, 0, TestMDLBoneCount - 1, nullptr, 0);
    Check(ErrorCode::InvalidData, 0, 0, TestMDLBoneCount, overrides, 2);
    Check(ErrorCode::InvalidData, 0, 0, TestMDLBoneCount, nullptr, 1);

    //A mesh whose texture reference is missing from the T.mdl keeps its place, but resolves no texture.
    PatchUInt32(file.bytes, file.meshes + TestMDLMeshSkinRefOffset, TestMDLSkinRefCount);
    Require(ErrorCode::None == BuildStudioRenderAsset(asset, render), "build with a missing skin reference");
    Require(TestMDLMeshCount == model.meshes.size() && -1 == ResolveMDLTexture(model, 0, model.meshes[0].skinref) && 1 == ResolveMDLTexture(model, 0, model.meshes[1].skinref), "skip only the unresolved mesh");

    material.textureIndex = TestMDLTextureCount;
    Require(ErrorCode::InvalidData == BuildStudioRenderAsset(asset, render), "reject invalid material slot");
    Require(render.model.meshes.empty() && render.textureBindings.empty() && render.materials.empty() && !render.shading.mask, "failed rebuild clears all output");
}

//The texture a mesh draws, as GoldSrc's StudioDrawPoints picks it (the old StudioResolveTextureIndex cases).
static void TestMDLTextureResolve()
{
    using namespace GoldSrcRenderTest;

    MDLModel model;
    model.textures.resize(2);
    model.skinRefCount    = 4;
    model.skinFamilyCount = 1;
    model.skinRefs        = {0, 1, -1, 2};

    Require(ResolveMDLTexture(model, 0, 0) == 0 && ResolveMDLTexture(model, 0, 1) == 1, "references of the family");
    Require(ResolveMDLTexture(model, 0, -1) == -1 && ResolveMDLTexture(model, 0, 4) == -1, "references out of range");
    Require(ResolveMDLTexture(model, 0, 2) == -1 && ResolveMDLTexture(model, 0, 3) == -1, "textures out of range");

    auto noTable         = model;
    noTable.skinRefCount = 0;
    Require(ResolveMDLTexture(noTable, 0, 0) == -1, "no references");

    noTable                 = model;
    noTable.skinFamilyCount = 0;
    Require(ResolveMDLTexture(noTable, 0, 0) == -1, "no families");

    noTable = model;
    noTable.textures.clear();
    Require(ResolveMDLTexture(noTable, 0, 0) == -1, "no textures");

    //A replacement texture model can have fewer references than the body's meshes.
    MDLModel errorSkin;
    errorSkin.textures.resize(1);
    errorSkin.skinRefCount    = 1;
    errorSkin.skinFamilyCount = 1;
    errorSkin.skinRefs        = {0};

    constexpr std::int32_t s_MaxMeshSkinref = 25;

    for (std::int32_t skinref = 1; skinref <= s_MaxMeshSkinref; ++skinref)
        Require(ResolveMDLTexture(errorSkin, 0, skinref) == -1, "missing reference");

    Require(ResolveMDLTexture(errorSkin, 0, 0) == 0, "present reference");

    //A skin past the families draws the first family.
    MDLModel families;
    families.textures.resize(TestMDLTextureCount);
    families.skinRefCount    = TestMDLSkinRefCount;
    families.skinFamilyCount = TestMDLSkinFamilyCount;
    families.skinRefs.assign(TestMDLSkinRefs.begin(), TestMDLSkinRefs.end());

    Require(ResolveMDLTexture(families, 1, 0) == 1 && ResolveMDLTexture(families, 1, 1) == 0, "second family");
    Require(ResolveMDLTexture(families, TestMDLSkinFamilyCount, 0) == 0, "skin past the families");
}

//Packed texture names list their images by letter after the prefix, as StudioParsePackedSkin read them.
static void TestMDLPackedTextureNames()
{
    const auto packed = ParseMDLPackedTextureName("Packed_D0_N1");
    Require(packed.diffuse == 0 && packed.normal == 1 && packed.parallax == -1 && packed.specular == -1 && packed.count == 2, "two packed images");

    const auto all = ParseMDLPackedTextureName("packed_S3_P2_N1_D0");
    Require(all.diffuse == 0 && all.normal == 1 && all.parallax == 2 && all.specular == 3 && all.count == 4, "four images, the prefix in any case");

    const auto repeated = ParseMDLPackedTextureName("Packed_D1_D2");
    Require(repeated.diffuse == 1 && repeated.count == 1, "a repeated letter keeps its first image");

    const auto lower = ParseMDLPackedTextureName("Packed_d1_N2");
    Require(lower.diffuse == -1 && lower.normal == 2 && lower.count == 1, "image letters are upper case");

    const auto plain = ParseMDLPackedTextureName("skin_a");
    Require(plain.diffuse == -1 && plain.count == 0, "not a packed name");

    Require(ParseMDLPackedTextureName("Packed_").count == 0 && ParseMDLPackedTextureName("Packed_D").count == 0, "incomplete parts");
}

//The entries of the remapped texture names of TestMDLRemapTextureNames.
constexpr std::int32_t TestRemapDefaultLow  = 160;
constexpr std::int32_t TestRemapDefaultMid  = 191;
constexpr std::int32_t TestRemapDefaultHigh = 223;
constexpr std::int32_t TestRemapLow         = 16;
constexpr std::int32_t TestRemapMid         = 127;
constexpr std::int32_t TestRemapHigh        = 255;
constexpr std::int32_t TestRemapNegative    = -12;
constexpr std::int32_t TestRemapUntouched   = 7;

static bool IsSameRemap(const MDLRemapTexture& remap, std::int32_t low, std::int32_t mid, std::int32_t high)
{
    return remap.low == low && remap.mid == mid && remap.high == high;
}

//Remapped texture names give their palette entries, as GoldSrc's studio renderer picks them.
static void TestMDLRemapTextureNames()
{
    MDLRemapTexture remap;
    Require(ResolveMDLRemapTexture("DM_Base.bmp", remap) && IsSameRemap(remap, TestRemapDefaultLow, TestRemapDefaultMid, TestRemapDefaultHigh), "the default name");
    Require(ResolveMDLRemapTexture("dm_base.BMP", remap) && IsSameRemap(remap, TestRemapDefaultLow, TestRemapDefaultMid, TestRemapDefaultHigh), "the default name in any case");

    Require(ResolveMDLRemapTexture("Remap1_016_127_255.bmp", remap) && IsSameRemap(remap, TestRemapLow, TestRemapMid, TestRemapHigh), "low, mid and high");
    Require(ResolveMDLRemapTexture("remapC_016_127.bmp", remap) && IsSameRemap(remap, TestRemapLow, TestRemapMid, 0), "low and mid, the letter in any case");
    Require(ResolveMDLRemapTexture("Remapc_016_127_255", remap) && IsSameRemap(remap, TestRemapLow, TestRemapMid, 0), "a name of the low and mid length has no high");
    Require(ResolveMDLRemapTexture("Remap1_-12_0x9_255.bmp", remap) && IsSameRemap(remap, TestRemapNegative, 0, TestRemapHigh), "a sign, and digits up to another character");
    Require(ResolveMDLRemapTexture("Remapx_016_127_255.txt", remap) && IsSameRemap(remap, TestRemapLow, TestRemapMid, TestRemapHigh), "other characters are not checked");

    //A name ends at its first null character.
    const std::string defaultWithTail("DM_Base.bmp\0x", sizeof("DM_Base.bmp\0x") - 1);
    const std::string remapWithTail("Remap1_016_127_255.bmp\0tail", sizeof("Remap1_016_127_255.bmp\0tail") - 1);
    const std::string cutPrefix("Remap\0_016_127_255.bmp", sizeof("Remap\0_016_127_255.bmp") - 1);

    Require(ResolveMDLRemapTexture(defaultWithTail, remap) && IsSameRemap(remap, TestRemapDefaultLow, TestRemapDefaultMid, TestRemapDefaultHigh), "the default name before a null character");
    Require(ResolveMDLRemapTexture(remapWithTail, remap) && IsSameRemap(remap, TestRemapLow, TestRemapMid, TestRemapHigh), "a remapped name before a null character");

    MDLRemapTexture cut{TestRemapUntouched, TestRemapUntouched, TestRemapUntouched};
    Require(!ResolveMDLRemapTexture(cutPrefix, cut) && IsSameRemap(cut, TestRemapUntouched, TestRemapUntouched, TestRemapUntouched), "a name cut by a null character");

    const char* const notRemapped[] = {"skin_a", "Remap", "DM_Base.bmpx", "DM_Base", "Remap1_016_127.bmp", "Remapc_016_127.bmpx", "Remap1_016_127_255.bmpx", "XRemap_016_127_255.bmp"};

    for (const auto* szName : notRemapped)
    {
        MDLRemapTexture untouched{TestRemapUntouched, TestRemapUntouched, TestRemapUntouched};
        Require(!ResolveMDLRemapTexture(szName, untouched) && IsSameRemap(untouched, TestRemapUntouched, TestRemapUntouched, TestRemapUntouched), szName);
    }
}

//Axes and matrix layout of the skeleton tests (see Matrix4: row-major, translation in the last column).
constexpr std::size_t TestAxisCount         = 3;
constexpr std::size_t TestAxisX             = 0;
constexpr std::size_t TestAxisY             = 1;
constexpr std::size_t TestAxisZ             = 2;
constexpr std::size_t TestMatrixDimension   = 4;
constexpr std::size_t TestTranslationColumn = 3;
constexpr std::size_t TestLastRow           = 3;

static float MatrixValue(const Matrix4& matrix, std::size_t row, std::size_t column)
{
    return matrix.values[row * TestMatrixDimension + column];
}

//A rigid transform in double precision, for the oracle of the skeleton tests: rotation rows and translation.
struct TestTransform
{
    std::array<std::array<double, TestAxisCount>, TestAxisCount> rotation{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    std::array<double, TestAxisCount>                            translation{};
};

static TestTransform MultiplyTransforms(const TestTransform& a, const TestTransform& b)
{
    TestTransform product;

    for (std::size_t row = 0; row < TestAxisCount; ++row)
    {
        product.translation[row] = a.translation[row];

        for (std::size_t column = 0; column < TestAxisCount; ++column)
        {
            product.rotation[row][column] = 0;

            for (std::size_t i = 0; i < TestAxisCount; ++i)
                product.rotation[row][column] += a.rotation[row][i] * b.rotation[i][column];

            product.translation[row] += a.rotation[row][column] * b.translation[column];
        }
    }

    return product;
}

//The rotation about one axis (0 x, 1 y, 2 z) by angle radians.
static TestTransform MakeAxisRotation(std::size_t axis, double angle)
{
    const auto first  = (axis + 1) % TestAxisCount;
    const auto second = (axis + 2) % TestAxisCount;

    TestTransform rotation;
    rotation.rotation[first][first]   = std::cos(angle);
    rotation.rotation[first][second]  = -std::sin(angle);
    rotation.rotation[second][first]  = std::sin(angle);
    rotation.rotation[second][second] = std::cos(angle);

    return rotation;
}

//A bone's local transform as GoldSrc defines it, built from Euler rotations rather than the quaternion the library uses:
//translation, then Rz(z) * Ry(y) * Rx(x).
static TestTransform MakeOracleBoneTransform(const Vector3& position, const Vector3& rotation)
{
    auto transform        = MultiplyTransforms(MultiplyTransforms(MakeAxisRotation(TestAxisZ, rotation.z), MakeAxisRotation(TestAxisY, rotation.y)), MakeAxisRotation(TestAxisX, rotation.x));
    transform.translation = {position.x, position.y, position.z};

    return transform;
}

static std::array<double, TestAxisCount> TransformPoint(const Matrix4& matrix, const std::array<double, TestAxisCount>& point)
{
    std::array<double, TestAxisCount> result{};

    for (std::size_t row = 0; row < TestAxisCount; ++row)
    {
        result[row] = MatrixValue(matrix, row, TestTranslationColumn);

        for (std::size_t column = 0; column < TestAxisCount; ++column)
            result[row] += MatrixValue(matrix, row, column) * point[column];
    }

    return result;
}

static std::array<double, TestAxisCount> TransformPoint(const TestTransform& transform, const std::array<double, TestAxisCount>& point)
{
    std::array<double, TestAxisCount> result = transform.translation;

    for (std::size_t row = 0; row < TestAxisCount; ++row)
    {
        for (std::size_t column = 0; column < TestAxisCount; ++column)
            result[row] += transform.rotation[row][column] * point[column];
    }

    return result;
}

static std::array<double, TestAxisCount> RotateVector(const TestTransform& transform, const std::array<double, TestAxisCount>& vector)
{
    std::array<double, TestAxisCount> result{};

    for (std::size_t row = 0; row < TestAxisCount; ++row)
    {
        for (std::size_t column = 0; column < TestAxisCount; ++column)
            result[row] += transform.rotation[row][column] * vector[column];
    }

    return result;
}

static std::array<double, TestAxisCount> RotateVector(const Matrix4& matrix, const std::array<double, TestAxisCount>& vector)
{
    std::array<double, TestAxisCount> result{};

    for (std::size_t row = 0; row < TestAxisCount; ++row)
    {
        for (std::size_t column = 0; column < TestAxisCount; ++column)
            result[row] += MatrixValue(matrix, row, column) * vector[column];
    }

    return result;
}

static double Distance(const std::array<double, TestAxisCount>& a, const std::array<double, TestAxisCount>& b)
{
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

static double Dot(const std::array<double, TestAxisCount>& a, const std::array<double, TestAxisCount>& b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static std::array<double, TestAxisCount> Normalize(const std::array<double, TestAxisCount>& vector)
{
    const auto length = std::sqrt(Dot(vector, vector));

    return {vector[0] / length, vector[1] / length, vector[2] / length};
}

static std::array<double, TestAxisCount> ToArray(const Vector3& vector)
{
    return {vector.x, vector.y, vector.z};
}

//The issue's tolerances: positions within 1e-4 units, relative to their size beyond one unit, and normals within a dot
//product of 0.99999.
constexpr double TestPositionTolerance = 1e-4;
constexpr double TestNormalMinDot      = 0.99999;

static bool SamePosition(const std::array<double, TestAxisCount>& expected, const std::array<double, TestAxisCount>& actual)
{
    return Distance(expected, actual) <= TestPositionTolerance * std::max(1.0, std::sqrt(Dot(expected, expected)));
}

static bool SameMatrix(const TestTransform& expected, const Matrix4& actual)
{
    for (std::size_t row = 0; row < TestAxisCount; ++row)
    {
        for (std::size_t column = 0; column < TestAxisCount; ++column)
        {
            if (std::abs(expected.rotation[row][column] - MatrixValue(actual, row, column)) > TestPositionTolerance)
                return false;
        }

        if (std::abs(expected.translation[row] - MatrixValue(actual, row, TestTranslationColumn)) > TestPositionTolerance)
            return false;
    }

    const std::array<float, TestMatrixDimension> lastRow = {0, 0, 0, 1};

    return std::equal(lastRow.begin(), lastRow.end(), actual.values.begin() + TestLastRow * TestMatrixDimension);
}

//A skeleton with two roots, three levels under the first and non-zero default values everywhere:
//  0 pelvis (root), 1 spine (0), 2 head (1), 3 arm (1), 4 prop (root).
static const std::vector<TestMDLBone> s_TestSkeletonBones = {
    {"pelvis", -1, {1, 2, 3}, {0.1f, 0.2f, 0.3f}},
    {"spine", 0, {4, -5, 6}, {-0.3f, 0.5f, 0.7f}},
    {"head", 1, {0, 0, 8}, {1.2f, -0.4f, 2.5f}},
    {"arm", 1, {-3, 2, 1}, {0, 1.5f, -0.9f}},
    {"prop", -1, {10, 0, -2}, {3.0f, 0, 0}},
};

//The model space transforms of the test skeleton, chained by the oracle.
static std::vector<TestTransform> MakeOracleBindTransforms(const std::vector<TestMDLBone>& bones)
{
    std::vector<TestTransform> transforms;

    for (const auto& bone : bones)
    {
        const auto local = MakeOracleBoneTransform(bone.position, bone.rotation);

        transforms.push_back(bone.parent < 0 ? local : MultiplyTransforms(transforms[static_cast<std::size_t>(bone.parent)], local));
    }

    return transforms;
}

//BuildMDLSkeleton chains the default values of the bones into bind matrices that an independent oracle reproduces,
//with their inverses, and rejects what cannot be chained.
static void TestMDLSkeleton()
{
    const auto file = MakeTestMDLSkeleton(s_TestSkeletonBones);

    MDLSkeleton skeleton;
    Require(BuildMDLSkeleton(TestMDLAsset(file), skeleton) == ErrorCode::None, "build the test skeleton");
    Require(skeleton.bones.size() == s_TestSkeletonBones.size(), "one bone per file bone");

    const auto oracle = MakeOracleBindTransforms(s_TestSkeletonBones);

    for (std::size_t i = 0; i < skeleton.bones.size(); ++i)
    {
        const auto& bone     = skeleton.bones[i];
        const auto& expected = s_TestSkeletonBones[i];

        Require(bone.name == expected.szName && bone.parent == expected.parent, "bone name and parent");
        Require(bone.position.x == expected.position.x && bone.position.z == expected.position.z && bone.rotation.y == expected.rotation.y, "default values as stored");
        Require(SameMatrix(oracle[i], bone.bindMatrix), "bind matrix of the oracle");

        //The inverse takes the bone's model space position back to its own origin and axes.
        const std::array<double, TestAxisCount> origin = {0, 0, 0};
        const std::array<double, TestAxisCount> axis   = {1, 0, 0};

        Require(SamePosition(origin, TransformPoint(bone.inverseBindMatrix, TransformPoint(bone.bindMatrix, origin))), "inverse bind of the origin");
        Require(SamePosition(axis, TransformPoint(bone.inverseBindMatrix, TransformPoint(bone.bindMatrix, axis))), "inverse bind of an axis");
    }

    //The asset's bone flags replace the file's.
    std::vector<std::uint32_t> flags(s_TestSkeletonBones.size());
    flags[2] = MDLBoneLowerBody;

    auto flagged          = TestMDLAsset(file);
    flagged.pBoneFlags    = flags.data();
    flagged.boneFlagCount = static_cast<std::uint32_t>(flags.size());

    MDLSkeleton flaggedSkeleton;
    Require(BuildMDLSkeleton(flagged, flaggedSkeleton) == ErrorCode::None && flaggedSkeleton.bones[2].flags == MDLBoneLowerBody, "asset bone flags");
    Require(skeleton.bones[2].flags == 0, "file bone flags");

    //A parent after its child, a bone that is its own parent and a cycle cannot be chained in file order.
    const auto RequireRejected = [](std::vector<TestMDLBone> bones, const char* pMessage) {
        MDLSkeleton rejected;
        Require(BuildMDLSkeleton(TestMDLAsset(MakeTestMDLSkeleton(bones)), rejected) == ErrorCode::InvalidData && rejected.bones.empty(), pMessage);
    };

    auto later      = s_TestSkeletonBones;
    later[1].parent = 3;
    RequireRejected(later, "parent after its child");

    auto self      = s_TestSkeletonBones;
    self[2].parent = 2;
    RequireRejected(self, "bone that is its own parent");

    auto cycle      = s_TestSkeletonBones;
    cycle[0].parent = 1;
    RequireRejected(cycle, "cycle of bones");

    //ValidateMDLFile, which GoldSrc's loader matches, still accepts the order.
    const auto laterFile = MakeTestMDLSkeleton(later);
    Require(ValidateMDLFile(laterFile.data(), static_cast<std::uint32_t>(laterFile.size())) == ErrorCode::None, "the loader accepts any parent order");
    StudioRenderAsset render;
    Require(ErrorCode::None == BuildStudioRenderAsset(TestMDLAsset(laterFile), render), "render asset does not require chained bind matrices");

    auto nan          = s_TestSkeletonBones;
    nan[3].rotation.y = std::numeric_limits<float>::quiet_NaN();
    RequireRejected(nan, "rotation not a number");

    auto infinite          = s_TestSkeletonBones;
    infinite[0].position.x = std::numeric_limits<float>::infinity();
    RequireRejected(infinite, "infinite position");

    //Translations that overflow when chained.
    auto overflow = s_TestSkeletonBones;
    for (auto& bone : overflow)
        bone.position = {std::numeric_limits<float>::max(), 0, 0};
    for (auto& bone : overflow)
        bone.rotation = {};
    RequireRejected(overflow, "bind matrix overflow");

    //A finite bind matrix whose inverse overflows: its rotation adds both translation axes into one.
    constexpr float QuarterTurn = 0.78539816f;

    const std::vector<TestMDLBone> inverseOverflow = {{"root", -1, {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), 0}, {0, 0, QuarterTurn}}};
    RequireRejected(inverseOverflow, "inverse bind matrix overflow");

    //An invalid file builds nothing.
    auto truncated = file;
    truncated.pop_back();
    Require(BuildMDLSkeleton(TestMDLAsset(truncated), skeleton) == ErrorCode::InvalidData && skeleton.bones.empty(), "an invalid file builds no skeleton");
}

static std::uint32_t ReadSignatureUInt32(const std::vector<std::uint8_t>& bytes, std::size_t offset)
{
    std::uint32_t value = 0;

    for (std::size_t i = 0; i < sizeof(value); ++i)
        value |= static_cast<std::uint32_t>(bytes[offset + i]) << (i * CHAR_BIT);

    return value;
}

//The skeleton signature is a versioned little endian serialization of the structure and default values only.
static void TestMDLSkeletonSignature()
{
    const auto file = MakeTestMDLSkeleton(s_TestSkeletonBones);

    MDLSkeleton skeleton;
    Require(BuildMDLSkeleton(TestMDLAsset(file), skeleton) == ErrorCode::None, "build the signed skeleton");

    const auto signature = SerializeMDLSkeletonSignature(skeleton);

    constexpr std::size_t FieldBytes = sizeof(std::uint32_t);
    constexpr std::size_t ValueBytes = 2 * TestAxisCount * FieldBytes;

    Require(ReadSignatureUInt32(signature, 0) == MDLSkeletonSignatureVersion && ReadSignatureUInt32(signature, FieldBytes) == s_TestSkeletonBones.size(), "signature version and bone count");

    //The first bone, after the version and count: its name's length and bytes, its parent and the bits of its default
    //values.
    const auto        firstBone = 2 * FieldBytes;
    const std::string name      = s_TestSkeletonBones[0].szName;
    const auto        parent    = firstBone + FieldBytes + name.size();

    Require(ReadSignatureUInt32(signature, firstBone) == name.size() && std::equal(name.begin(), name.end(), signature.begin() + firstBone + FieldBytes), "signature name");
    Require(static_cast<std::int32_t>(ReadSignatureUInt32(signature, parent)) == -1, "signature parent of a root");

    std::uint32_t positionBits;
    std::memcpy(&positionBits, &s_TestSkeletonBones[0].position.x, sizeof(positionBits));
    Require(ReadSignatureUInt32(signature, parent + FieldBytes) == positionBits, "signature position bits");

    std::size_t expected = firstBone;
    for (const auto& bone : s_TestSkeletonBones)
        expected += FieldBytes + std::strlen(bone.szName) + FieldBytes + ValueBytes;
    Require(signature.size() == expected, "signature size");

    //Flags do not change it; default values and names do.
    std::vector<std::uint32_t> flags(s_TestSkeletonBones.size(), MDLBoneLowerBody);

    auto flagged          = TestMDLAsset(file);
    flagged.pBoneFlags    = flags.data();
    flagged.boneFlagCount = static_cast<std::uint32_t>(flags.size());

    MDLSkeleton flaggedSkeleton;
    Require(BuildMDLSkeleton(flagged, flaggedSkeleton) == ErrorCode::None && SerializeMDLSkeletonSignature(flaggedSkeleton) == signature, "flags leave the signature");

    auto moved          = s_TestSkeletonBones;
    moved[4].rotation.x = 3.0001f;
    MDLSkeleton movedSkeleton;
    Require(BuildMDLSkeleton(TestMDLAsset(MakeTestMDLSkeleton(moved)), movedSkeleton) == ErrorCode::None && SerializeMDLSkeletonSignature(movedSkeleton) != signature, "default values change the signature");

    auto renamed      = s_TestSkeletonBones;
    renamed[1].szName = "spine1";
    MDLSkeleton renamedSkeleton;
    Require(BuildMDLSkeleton(TestMDLAsset(MakeTestMDLSkeleton(renamed)), renamedSkeleton) == ErrorCode::None && SerializeMDLSkeletonSignature(renamedSkeleton) != signature, "names change the signature");

    //Parents do, written for every bone: the arm moved from the spine to the pelvis.
    constexpr std::size_t ArmBone = 3;

    auto reparented            = s_TestSkeletonBones;
    reparented[ArmBone].parent = 0;
    MDLSkeleton reparentedSkeleton;
    Require(BuildMDLSkeleton(TestMDLAsset(MakeTestMDLSkeleton(reparented)), reparentedSkeleton) == ErrorCode::None, "build the reparented skeleton");

    std::size_t armParent = firstBone;
    for (std::size_t i = 0; i < ArmBone; ++i)
        armParent += FieldBytes + std::strlen(s_TestSkeletonBones[i].szName) + FieldBytes + ValueBytes;
    armParent += FieldBytes + std::strlen(s_TestSkeletonBones[ArmBone].szName);

    const auto reparentedSignature = SerializeMDLSkeletonSignature(reparentedSkeleton);
    Require(ReadSignatureUInt32(signature, armParent) == static_cast<std::uint32_t>(s_TestSkeletonBones[ArmBone].parent), "signature parent of a child");
    Require(ReadSignatureUInt32(reparentedSignature, armParent) == 0 && reparentedSignature != signature, "parents change the signature");
}

//Sets the default values of bone of a test model.
static void PatchTestBoneValues(TestMDLFile& file, std::uint32_t bone, const Vector3& position, const Vector3& rotation)
{
    auto offset = file.bones + bone * TestMDLBoneBytes + TestMDLBoneValueOffset;

    for (const auto value : {position.x, position.y, position.z, rotation.x, rotation.y, rotation.z})
    {
        std::uint32_t bits;
        std::memcpy(&bits, &value, sizeof(bits));

        PatchUInt32(file.bytes, offset, bits);
        offset += sizeof(bits);
    }
}

//Random poses of the equivalence test: how many, and the range of their angles and translations.
constexpr std::uint32_t TestPoseCount          = 16;
constexpr double        TestPoseMaxAngle       = 3.14159265358979323846;
constexpr double        TestPoseMaxTranslation = 64;
constexpr std::uint32_t TestPoseSeed           = 2270;

//The contract of a converted model: a vertex stored in model space as its bone's bind matrix times its file position,
//then skinned with a pose's bone matrix times the bone's inverse bind matrix, lands where GoldSrc draws the file
//position with that pose; a normal likewise with its own bone's rotation, which may differ from the vertex's bone.
static void TestMDLBindPoseEquivalence()
{
    auto file = MakeTestMDL();
    PatchTestBoneValues(file, 0, {1, 2, 3}, {0.4f, -0.2f, 1.1f});
    PatchTestBoneValues(file, 1, {-2, 5, 0.5f}, {-1.3f, 0.6f, 0.2f});

    //The main submodel's normals take the other bone than their vertices.
    for (std::uint32_t i = 0; i < TestMDLMainVertices; ++i)
        file.bytes[file.mainNormalBones + i] = static_cast<std::uint8_t>(TestMDLBoneCount - 1 - file.bytes[file.mainVertexBones + i]);

    const auto asset = TestMDLAsset(file.bytes);

    StudioRenderAsset render;
    MDLSkeleton       skeleton;
    Require(BuildStudioRenderAsset(asset, render) == ErrorCode::None && BuildMDLSkeleton(asset, skeleton) == ErrorCode::None, "build the posed model");
    const auto& model = render.model;

    const bool bSplitBones = std::any_of(model.vertices.begin(), model.vertices.end(), [](const MDLVertex& vertex) { return vertex.positionBone != vertex.normalBone; });
    Require(bSplitBones, "normals with their own bones");

    std::mt19937                           random(TestPoseSeed);
    std::uniform_real_distribution<double> angle(-TestPoseMaxAngle, TestPoseMaxAngle);
    std::uniform_real_distribution<double> translation(-TestPoseMaxTranslation, TestPoseMaxTranslation);

    for (std::uint32_t pose = 0; pose < TestPoseCount; ++pose)
    {
        //A pose chains random local transforms as GoldSrc chains animated bones.
        std::vector<TestTransform> bones;

        for (const auto& bone : skeleton.bones)
        {
            auto local        = MultiplyTransforms(MultiplyTransforms(MakeAxisRotation(TestAxisZ, angle(random)), MakeAxisRotation(TestAxisY, angle(random))), MakeAxisRotation(TestAxisX, angle(random)));
            local.translation = {translation(random), translation(random), translation(random)};

            bones.push_back(bone.parent < 0 ? local : MultiplyTransforms(bones[static_cast<std::size_t>(bone.parent)], local));
        }

        for (const auto& vertex : model.vertices)
        {
            const auto& positionBone = skeleton.bones[vertex.positionBone];
            const auto& normalBone   = skeleton.bones[vertex.normalBone];

            //What the file gives GoldSrc's renderer.
            const auto drawnPosition = TransformPoint(bones[vertex.positionBone], ToArray(vertex.position));
            const auto drawnNormal   = Normalize(RotateVector(bones[vertex.normalBone], ToArray(vertex.normal)));

            //What a converted file stores, as floats, and its skinning.
            const auto storedPosition = TransformPoint(positionBone.bindMatrix, ToArray(vertex.position));
            const auto storedNormal   = RotateVector(normalBone.bindMatrix, ToArray(vertex.normal));

            const std::array<double, TestAxisCount> floatPosition = {static_cast<float>(storedPosition[0]), static_cast<float>(storedPosition[1]), static_cast<float>(storedPosition[2])};
            const std::array<double, TestAxisCount> floatNormal   = {static_cast<float>(storedNormal[0]), static_cast<float>(storedNormal[1]), static_cast<float>(storedNormal[2])};

            const auto skinnedPosition = TransformPoint(bones[vertex.positionBone], TransformPoint(positionBone.inverseBindMatrix, floatPosition));
            const auto skinnedNormal   = Normalize(RotateVector(bones[vertex.normalBone], RotateVector(normalBone.inverseBindMatrix, floatNormal)));

            Require(SamePosition(drawnPosition, skinnedPosition), "skinned position of the converted vertex");
            Require(Dot(drawnNormal, skinnedNormal) >= TestNormalMinDot, "skinned normal of the converted vertex");
        }
    }
}

//ReadMDLTextureImage reads a texture's palette indices and palette from the texture header, the T.mdl's when it has one.
static void TestMDLTextureImage()
{
    auto file = MakeTestMDL();

    constexpr std::uint32_t PixelCount   = TestMDLTextureSize * TestMDLTextureSize;
    constexpr std::uint8_t  LastIndex    = 255;
    const auto              secondPixels = file.textureData + PixelCount + TestMDLPaletteBytes;

    for (std::uint32_t i = 0; i < PixelCount; ++i)
        file.bytes[secondPixels + i] = static_cast<std::uint8_t>(i);

    file.bytes[secondPixels + PixelCount - 1] = LastIndex;

    const std::array<std::uint8_t, MDLPaletteColorBytes> firstColor = {10, 20, 30};
    const std::array<std::uint8_t, MDLPaletteColorBytes> lastColor  = {200, 0, 255};

    std::copy(firstColor.begin(), firstColor.end(), file.bytes.begin() + secondPixels + PixelCount);
    std::copy(lastColor.begin(), lastColor.end(), file.bytes.begin() + secondPixels + PixelCount + MDLPaletteBytes - lastColor.size());

    MDLTextureImage image;
    Require(ReadMDLTextureImage(TestMDLAsset(file.bytes), 1, image) == ErrorCode::None, "read a texture image");
    Require(image.width == TestMDLTextureSize && image.height == TestMDLTextureSize && image.indices.size() == PixelCount, "texture image size");
    Require(image.indices[1] == 1 && image.indices[PixelCount - 1] == LastIndex, "texture image indices as stored");
    Require(std::equal(firstColor.begin(), firstColor.end(), image.palette.begin()) && std::equal(lastColor.begin(), lastColor.end(), image.palette.end() - lastColor.size()), "texture image palette");

    Require(ReadMDLTextureImage(TestMDLAsset(file.bytes), TestMDLTextureCount, image) == ErrorCode::InvalidData && image.indices.empty(), "texture out of range");

    //A model without textures has none, unless its T.mdl gives them.
    const auto textureless = MakeTestMDL(TestMDLParts::Model);
    auto       textures    = MakeTestMDL(TestMDLParts::Textures);

    Require(ReadMDLTextureImage(TestMDLAsset(textureless.bytes), 0, image) == ErrorCode::InvalidData, "model without textures");

    textures.bytes[textures.textureData] = LastIndex;

    auto split             = TestMDLAsset(textureless.bytes);
    split.pTextureFile     = textures.bytes.data();
    split.textureFileBytes = static_cast<std::uint32_t>(textures.bytes.size());

    Require(ReadMDLTextureImage(split, 0, image) == ErrorCode::None && image.indices[0] == LastIndex, "texture image of the T.mdl");
}

//ReadMDLNamedRecords reads the names and flags the files store, not the asset's.
static void TestMDLNamedRecords()
{
    auto file = MakeTestMDL();
    PatchUInt32(file.bytes, file.bones + TestMDLBoneBytes + TestMDLBoneFlagsOffset, MDLBoneLowerBody);

    const std::array<std::uint32_t, TestMDLBoneCount> assetFlags = {MDLBoneLowerBody, MDLBoneLowerBody};

    auto asset            = TestMDLAsset(file.bytes);
    asset.extraModelFlags = MDLModelOutline;
    asset.pBoneFlags      = assetFlags.data();
    asset.boneFlagCount   = TestMDLBoneCount;

    MDLNamedRecords records;
    Require(ReadMDLNamedRecords(asset, records) == ErrorCode::None, "read named records");
    Require(records.flags == 0 && records.boneNames == std::vector<std::string>{"root", "child"}, "model flags and bone names");
    Require(records.boneFlags == std::vector<std::uint32_t>{0, MDLBoneLowerBody}, "bone flags of the file");
    Require(records.textures.size() == TestMDLTextureCount && records.textures[1].name == "Packed_D0_N1", "texture names");

    //Every reader checks the asset's bindings before reading them: a binding count without bindings is invalid.
    auto unbound         = TestMDLAsset(file.bytes);
    unbound.textureCount = 1;

    MDLModel        model;
    MDLSkeleton     skeleton;
    MDLTextureImage image;
    Require(ReadMDLNamedRecords(unbound, records) == ErrorCode::InvalidData && BuildMDLModel(unbound, model) == ErrorCode::InvalidData, "named records and model without bindings");
    Require(BuildMDLSkeleton(unbound, skeleton) == ErrorCode::InvalidData && ReadMDLTextureImage(unbound, 0, image) == ErrorCode::InvalidData, "skeleton and texture image without bindings");
}

//A material file setting every kind of record of the test model, with values that do not parse.
static const char* const s_TestMaterialFile = R"(// A comment, then the textures.
{
"classname" "studio_texture"
"basetexture" "skin_a"
"flags" "STUDIO_NF_FULLBRIGHT"
"flags" "-STUDIO_NF_FULLBRIGHT"
"replacetexture" "models/test/skin_a_hd"
"normaltexture" "normal.png"
"replacescale" "2"
"base_specular" "0.5 3"
}
{
"classname" "studio_texture"
"basetexture" "*"
"flags" "STUDIO_NF_NOMIPS"
"speculartexture" "spec"
"replacescale" "1 -2"
}
{ "classname" "studio_efx" "flags" "FMODEL_OUTLINE" }
{ "classname" "studio_efx" "flags" "-FMODEL_ROCKET" }
{ "classname" "studio_celshade_control" "outline_size" "1.5" "rimlight_color" "255 510 -10" "celshade_midpoint" "bad" }
{ "classname" "studio_bone" "name" "child" "flags" "STUDIO_BF_LOWERBODY" }
{ "classname" "studio_bone" "index" "0x0" "flags" "STUDIO_BF_LOWERBODY" }
{ "classname" "studio_bone" "name" "missing" "flags" "STUDIO_BF_LOWERBODY" }
{ "classname" "studio_bone" "index" "5" }
{ "classname" "studio_sequence" "name" "run" "flags" "STUDIO_SF_HIDE_LOWERBODY" }
{ "classname" "studio_lowerbody_control" "model_scale" "0.8" "model_origin" "1 2 3" "duck_model_origin" "1 2" }
)";

static bool HasDiagnostic(const std::vector<StudioMaterialDiagnostic>& diagnostics, StudioMaterialIssue issue, const std::string& key)
{
    return std::any_of(diagnostics.begin(), diagnostics.end(), [&](const StudioMaterialDiagnostic& diagnostic) { return diagnostic.issue == issue && diagnostic.key == key; });
}

//ParseStudioMaterialFile reads every record of a material file as GoldSrc's material loader reads its entities.
static void TestStudioMaterialFileParse()
{
    StudioMaterialFile file;
    Require(ParseStudioMaterialFile(s_TestMaterialFile, file) == ErrorCode::None, "parse the test material file");

    Require(file.textures.size() == 2, "texture records");

    const auto& skin = file.textures[0];
    Require(skin.baseTexture == "skin_a", "base texture");

    //GoldSrc applies the flags of an entity from its last to its first.
    const std::vector<std::string> flags = {"-STUDIO_NF_FULLBRIGHT", "STUDIO_NF_FULLBRIGHT"};
    Require(skin.flags == flags, "texture flags, the last first");

    const auto ImageIndex = [](StudioMaterialImage kind) {
        return static_cast<std::size_t>(kind);
    };
    Require(skin.images[ImageIndex(StudioMaterialImage::Replace)] == "models/test/skin_a_hd" && skin.images[ImageIndex(StudioMaterialImage::Normal)] == "normal.png", "texture images");
    Require(skin.images[ImageIndex(StudioMaterialImage::Parallax)].empty() && skin.images[ImageIndex(StudioMaterialImage::Specular)].empty(), "images not named");
    Require(skin.bReplaceScale && skin.replaceScale.x == 2 && skin.replaceScale.y == 2, "one replace scale for both axes");
    Require(skin.bBaseSpecular && skin.baseSpecular.x == 0.5f && skin.baseSpecular.y == 3, "base specular");

    const auto& every = file.textures[1];
    Require(every.baseTexture == "*" && every.replaceScale.x == 1 && every.replaceScale.y == -2 && !every.bBaseSpecular, "second texture record");

    Require(file.modelFlags == std::vector<std::string>{"FMODEL_OUTLINE", "-FMODEL_ROCKET"}, "model flags in file order");

    const auto outlineBit = 1u << static_cast<std::uint32_t>(StudioShadingParam::OutlineSize);
    const auto colorBit   = 1u << static_cast<std::uint32_t>(StudioShadingParam::RimlightColor);
    Require(file.shading.mask == (outlineBit | colorBit) && file.shading.values.outlineSize == 1.5f, "shading parameters that parse");
    Require(file.shading.values.rimlightColor.x == 1 && file.shading.values.rimlightColor.y == 1 && file.shading.values.rimlightColor.z == 0, "colors clamped and normalized");

    Require(file.bones.size() == 4 && file.bones[0].name == "child" && file.bones[1].index == "0x0" && file.bones[3].flags.empty(), "bone records");
    Require(file.sequences.size() == 1 && file.sequences[0].flags == "STUDIO_SF_HIDE_LOWERBODY", "sequence records");

    //i386 GCC compares a literal with its excess precision, so the scale, which a float does not hold exactly, is
    //compared as a float variable.
    constexpr float LowerBodyScale = 0.8f;
    Require(file.lowerBody.bScale && file.lowerBody.scale == LowerBodyScale && file.lowerBody.bOrigin && file.lowerBody.origin.z == 3 && !file.lowerBody.bDuckOrigin, "lower body control");

    Require(file.diagnostics.size() == 2, "a diagnostic per value that does not parse");
    Require(HasDiagnostic(file.diagnostics, StudioMaterialIssue::InvalidValue, "celshade_midpoint") && HasDiagnostic(file.diagnostics, StudioMaterialIssue::InvalidValue, "duck_model_origin"), "values that do not parse");
}

//The original material loader preserved offsets a later record left out, but reset a previously set scale
//to zero. All three properties now keep their last valid value independently.
static void TestRepeatedLowerBodyControl()
{
    constexpr float   Scale     = 1.25f;
    constexpr float   StandingX = 4;
    constexpr float   DuckingZ  = -6;
    const std::string first     = R"({ "classname" "studio_lowerbody_control" "model_scale" "1.25" "model_origin" "4 0 0" })";
    const std::string second    = R"({ "classname" "studio_lowerbody_control" "duck_model_origin" "0 0 -6" })";
    const std::string invalid   = R"({ "classname" "studio_lowerbody_control" "model_scale" "bad" "model_origin" "1 2" })";

    StudioMaterialFile file;
    Require(ParseStudioMaterialFile(second.c_str(), file) == ErrorCode::None, "parse a duck offset alone");
    Require(!file.lowerBody.bScale && !file.lowerBody.bOrigin && file.lowerBody.bDuckOrigin, "missing fields use the caller's defaults");
    for (const auto& text : {first + second, first + second + invalid})
    {
        Require(ParseStudioMaterialFile(text.c_str(), file) == ErrorCode::None, "parse repeated lower body records");
        const auto& control = file.lowerBody;
        Require(control.bScale && control.scale == Scale, "omitted and malformed scales preserve the preceding scale");
        Require(control.bOrigin && control.origin.x == StandingX && control.bDuckOrigin && control.duckOrigin.z == DuckingZ, "standing and ducking offsets are independent");
    }
    Require(HasDiagnostic(file.diagnostics, StudioMaterialIssue::InvalidValue, "model_scale"), "a malformed scale is reported");
}

//The entity syntax of GoldSrc's entity parser, with its quirks.
static void TestStudioMaterialFileSyntax()
{
    StudioMaterialFile file;

    //A key given twice keeps its last value, spaces ending a key are dropped, and a pair whose value is the classname is
    //dropped.
    Require(ParseStudioMaterialFile(R"({ "classname" "studio_texture" "basetexture" "a" "basetexture  " "skin_a" })", file) == ErrorCode::None && file.textures[0].baseTexture == "skin_a", "last value of a key");
    Require(ParseStudioMaterialFile(R"({ "classname" "studio_texture" "basetexture" "studio_texture" })", file) == ErrorCode::None && file.textures.empty(), "value equal to the classname");
    Require(HasDiagnostic(file.diagnostics, StudioMaterialIssue::MissingBaseTexture, "basetexture"), "texture record without base texture");

    //Bare tokens end at spaces and at the single character tokens, which are tokens of their own.
    Require(ParseStudioMaterialFile("{ classname studio_efx flags FMODEL_GIB,x }", file) == ErrorCode::None && file.modelFlags == std::vector<std::string>{"FMODEL_GIB"}, "bare tokens");

    //An entity without classname is skipped; the classname may follow other keys.
    Require(ParseStudioMaterialFile(R"({ "flags" "FMODEL_ROCKET" } { "flags" "FMODEL_GIB" "classname" "studio_efx" })", file) == ErrorCode::None, "entity without classname");
    Require(file.modelFlags == std::vector<std::string>{"FMODEL_GIB"} && HasDiagnostic(file.diagnostics, StudioMaterialIssue::MissingClassname, ""), "skipped entity");

    //Comments run to the end of their line.
    Require(ParseStudioMaterialFile("// { \"classname\" \"studio_efx\" }\n{ \"classname\" \"studio_efx\" // \"flags\" \"x\"\n\"flags\" \"EF_GIB\" }", file) == ErrorCode::None && file.modelFlags == std::vector<std::string>{"EF_GIB"}, "comments");

    //A later classname key with another value decides what the entity sets.
    Require(ParseStudioMaterialFile("{ classname ignored classname studio_efx flags EF_GIB }", file) == ErrorCode::None && file.modelFlags == std::vector<std::string>{"EF_GIB"}, "second classname");

    //A syntax error leaves the whole file out, entities before it too.
    const auto RequireRejected = [](const char* szText, StudioMaterialIssue issue, const char* pMessage) {
        StudioMaterialFile rejected;
        Require(ParseStudioMaterialFile(szText, rejected) == ErrorCode::InvalidData && rejected.modelFlags.empty() && rejected.diagnostics.size() == 1 && rejected.diagnostics[0].issue == issue, pMessage);
    };

    RequireRejected(R"({ "classname" "studio_efx" "flags" "EF_GIB" } "classname")", StudioMaterialIssue::UnexpectedToken, "token outside an entity");
    RequireRejected(R"({ "classname" "studio_efx" "flags" "EF_GIB" } { "classname" "studio_efx" "flags" "EF_GIB")", StudioMaterialIssue::MissingClosingBrace, "file ending before a key");
    RequireRejected(R"({ "classname" "studio_efx" "flags" "EF_GIB" } { "classname" "studio_efx" "flags")", StudioMaterialIssue::MissingClosingBrace, "file ending before a value");
    RequireRejected(R"({ "classname" "studio_efx" "flags" })", StudioMaterialIssue::MissingValue, "key without value");

    Require(ParseStudioMaterialFile(nullptr, file) == ErrorCode::InvalidData, "no text");
    Require(ParseStudioMaterialFile("", file) == ErrorCode::None && file.textures.empty(), "empty text");
}

//ApplyStudioMaterialFile resolves the records against the test model as GoldSrc's material loader does.
static void TestStudioMaterialFileApply()
{
    StudioMaterialFile file;
    Require(ParseStudioMaterialFile(s_TestMaterialFile, file) == ErrorCode::None, "parse the material file to apply");

    const auto test = MakeTestMDL();

    StudioMaterialFileModel model;
    Require(ApplyStudioMaterialFile(file, TestMDLAsset(test.bytes), model) == ErrorCode::None, "apply the material file");

    Require(model.textures.size() == TestMDLTextureCount, "both textures named");

    const auto ImageRequests = [](const StudioMaterialFileTexture& texture, StudioMaterialImage kind) -> const std::vector<StudioMaterialFileImage>& {
        return texture.images[static_cast<std::size_t>(kind)];
    };
    const auto& skin = model.textures[0];

    //Clearing then setting full bright leaves it set; the "*" record adds no mipmaps to both textures.
    Require(skin.textureIndex == 0 && skin.flags == (MDLTextureFullbright | MDLTextureNoMips), "first texture flags");
    const auto& replace  = ImageRequests(skin, StudioMaterialImage::Replace);
    const auto& specular = ImageRequests(skin, StudioMaterialImage::Specular);
    Require(replace.size() == 1 && replace[0].value == "models/test/skin_a_hd" && replace[0].bMipmap, "image mipmapped when named");
    Require(specular.size() == 1 && specular[0].value == "spec" && !specular[0].bMipmap, "image not mipmapped after no mipmaps");
    Require(skin.replaceScale.x == 1 && skin.replaceScale.y == -2 && skin.bBaseSpecular && skin.baseSpecular.y == 3, "later scale, earlier base specular");

    const auto& packed = model.textures[1];
    Require(packed.textureIndex == 1 && packed.flags == (MDLTextureChrome | MDLTextureNoMips) && ImageRequests(packed, StudioMaterialImage::Replace).empty(), "second texture");

    Require(model.extraModelFlags == MDLModelOutline, "model flags added");
    Require(model.shading.mask == file.shading.mask, "shading parameters");
    Require(model.boneFlags == std::vector<std::uint32_t>{MDLBoneLowerBody, MDLBoneLowerBody}, "bone flags by name and index");
    Require(HasDiagnostic(model.diagnostics, StudioMaterialIssue::UnknownName, "name") && HasDiagnostic(model.diagnostics, StudioMaterialIssue::UnknownIndex, "index"), "bones not found");

    //Texture names are case sensitive, as are flags.
    StudioMaterialFile cased;
    Require(ParseStudioMaterialFile(R"({ "classname" "studio_texture" "basetexture" "SKIN_A" } { "classname" "studio_efx" "flags" "fmodel_outline" })", cased) == ErrorCode::None, "parse cased names");
    Require(ApplyStudioMaterialFile(cased, TestMDLAsset(test.bytes), model) == ErrorCode::None && model.textures.empty() && model.extraModelFlags == 0, "names are case sensitive");

    //Every request of an image is kept, in file order, for the caller to use the last one that loads.
    StudioMaterialFile requests;
    Require(ParseStudioMaterialFile(R"({ "classname" "studio_texture" "basetexture" "skin_a" "replacetexture" "good" } { "classname" "studio_texture" "basetexture" "skin_a" "flags" "STUDIO_NF_NOMIPS" "replacetexture" "missing" })", requests) == ErrorCode::None, "parse image requests");
    Require(ApplyStudioMaterialFile(requests, TestMDLAsset(test.bytes), model) == ErrorCode::None && model.textures.size() == 1, "apply image requests");

    const auto& requested = ImageRequests(model.textures[0], StudioMaterialImage::Replace);
    Require(requested.size() == 2 && requested[0].value == "good" && requested[0].bMipmap && requested[1].value == "missing" && !requested[1].bMipmap, "image requests in file order");

    //Requests are numbered as GoldSrc's loader makes them: entity by entity, texture by texture, then image by image.
    StudioMaterialFile ordered;
    Require(ParseStudioMaterialFile(R"({ "classname" "studio_texture" "basetexture" "*" "normaltexture" "n" "replacetexture" "r" } { "classname" "studio_texture" "basetexture" "skin_a" "replacetexture" "x" })", ordered) == ErrorCode::None, "parse ordered requests");
    Require(ApplyStudioMaterialFile(ordered, TestMDLAsset(test.bytes), model) == ErrorCode::None && model.textures.size() == TestMDLTextureCount, "apply ordered requests");

    const auto& firstReplace  = ImageRequests(model.textures[0], StudioMaterialImage::Replace);
    const auto& firstNormal   = ImageRequests(model.textures[0], StudioMaterialImage::Normal);
    const auto& secondReplace = ImageRequests(model.textures[1], StudioMaterialImage::Replace);
    const auto& secondNormal  = ImageRequests(model.textures[1], StudioMaterialImage::Normal);
    Require(firstReplace.size() == 2 && firstNormal.size() == 1 && secondReplace.size() == 1 && secondNormal.size() == 1, "ordered request counts");

    const std::array<std::uint32_t, 5> expectedOrders = {0, 1, 2, 3, 4};
    const std::array<std::uint32_t, 5> actualOrders   = {firstReplace[0].order, firstNormal[0].order, secondReplace[0].order, secondNormal[0].order, firstReplace[1].order};
    Require(expectedOrders == actualOrders, "requests numbered entity by entity, texture by texture, image by image");

    //The file cannot clear the model flags of the main file.
    auto outlined = test.bytes;
    PatchUInt32(outlined, TestMDLFlagsOffset, MDLModelOutline);

    StudioMaterialFile cleared;
    Require(ParseStudioMaterialFile(R"({ "classname" "studio_efx" "flags" "-FMODEL_OUTLINE" })", cleared) == ErrorCode::None, "parse a cleared model flag");
    Require(ApplyStudioMaterialFile(cleared, TestMDLAsset(outlined), model) == ErrorCode::None && model.extraModelFlags == 0, "model flags of the main file kept");
    Require(ApplyStudioMaterialFile(file, TestMDLAsset(outlined), model) == ErrorCode::None && model.extraModelFlags == 0, "model flags of the main file not added again");

    //Values that are not finite, which GoldSrc's renderer rejects, reject the whole result.
    StudioMaterialFile infinite;
    Require(ParseStudioMaterialFile(R"({ "classname" "studio_celshade_control" "outline_size" "inf" })", infinite) == ErrorCode::None, "parse an infinite value");
    Require(ApplyStudioMaterialFile(infinite, TestMDLAsset(test.bytes), model) == ErrorCode::InvalidData && model.textures.empty() && model.shading.mask == 0, "infinite shading parameter");

    StudioMaterialFile infiniteScale;
    Require(ParseStudioMaterialFile(R"({ "classname" "studio_texture" "basetexture" "skin_a" "replacescale" "inf" })", infiniteScale) == ErrorCode::None, "parse an infinite scale");
    Require(ApplyStudioMaterialFile(infiniteScale, TestMDLAsset(test.bytes), model) == ErrorCode::InvalidData && model.textures.empty(), "infinite replace scale");

    //A model without textures has nothing to name, unless its T.mdl gives the textures.
    const auto textureless = MakeTestMDL(TestMDLParts::Model);
    const auto textures    = MakeTestMDL(TestMDLParts::Textures);

    Require(ApplyStudioMaterialFile(file, TestMDLAsset(textureless.bytes), model) == ErrorCode::None && model.textures.empty(), "model without textures");
    Require(HasDiagnostic(model.diagnostics, StudioMaterialIssue::NoTextures, "basetexture"), "texture records of a model without textures");

    auto split             = TestMDLAsset(textureless.bytes);
    split.pTextureFile     = textures.bytes.data();
    split.textureFileBytes = static_cast<std::uint32_t>(textures.bytes.size());

    Require(ApplyStudioMaterialFile(file, split, model) == ErrorCode::None && model.textures.size() == TestMDLTextureCount, "textures of the T.mdl");

    auto invalid = test.bytes;
    invalid.pop_back();
    Require(ApplyStudioMaterialFile(file, TestMDLAsset(invalid), model) == ErrorCode::InvalidData && model.textures.empty(), "invalid model");
}

//Records found by name, else by index as GoldSrc's Q_atoi reads it.
static void TestStudioMaterialRecords()
{
    const std::vector<std::string> names = {"idle", "run", "jump"};

    std::vector<StudioMaterialDiagnostic> diagnostics;

    const auto FindRecord = [&](const char* szName, const char* szIndex) {
        return ResolveStudioMaterialRecord({szName, szIndex, {}}, "studio_sequence", names, diagnostics);
    };

    Require(FindRecord("run", "0") == 1, "name before index");
    Require(FindRecord("", "2") == 2 && FindRecord("", "0x2") == 2 && FindRecord("", "1abc") == 1, "decimal and hexadecimal indices");
    Require(diagnostics.empty(), "records found");

    Require(FindRecord("walk", "") == -1 && HasDiagnostic(diagnostics, StudioMaterialIssue::UnknownName, "name"), "unknown name");
    Require(FindRecord("", "-1") == -1 && FindRecord("", "3") == -1 && HasDiagnostic(diagnostics, StudioMaterialIssue::UnknownIndex, "index"), "index out of range");
    Require(FindRecord("", "") == -1 && diagnostics.size() == 3, "no record named, nothing reported");

    //Q_atoi's quirks: an uppercase hexadecimal prefix, a character's code, and numbers wrapping around at 32 bits.
    Require(FindRecord("", "0X1") == 1 && FindRecord("", "'\x02") == 2, "uppercase hexadecimal prefix and character code");
    Require(FindRecord("", "-2147483648") == -1 && FindRecord("", "4294967297") == 1, "numbers wrapping around");

    std::uint32_t flags = 0;
    ApplyStudioMaterialFlag(StudioMaterialFlagKind::Sequence, "STUDIO_SF_HIDE_LOWERBODY", flags);
    Require(flags == MDLSequenceHideLowerBody, "sequence flag set");
    ApplyStudioMaterialFlag(StudioMaterialFlagKind::Sequence, "-STUDIO_SF_HIDE_LOWERBODY", flags);
    ApplyStudioMaterialFlag(StudioMaterialFlagKind::Sequence, "-", flags);
    Require(flags == 0, "sequence flag cleared");
}

//Values of keys, and the paths of the images.
static void TestStudioMaterialValues()
{
    std::array<float, StudioMaterialMaxValues> values{};

    Require(ParseStudioMaterialValues("1.5", 1, false, values.data()) && values[0] == 1.5f, "one value");
    Require(!ParseStudioMaterialValues("1 2", 1, false, values.data()) && values[0] == 1.5f, "more values than expected");
    Require(!ParseStudioMaterialValues("1 2 3 4", StudioMaterialMaxValues + 1, false, values.data()), "more values than any key has");
    Require(ParseStudioMaterialValues("255 0 -1", 3, true, values.data()) && values[0] == 1 && values[1] == 0 && values[2] == 0, "colors");

    const auto ListPaths = [](const char* szValue) {
        return ListStudioMaterialImagePaths(szValue);
    };

    Require(ListPaths("models/player/hd") == std::vector<std::string>{"models/player/hd.tga", "gfx/models/player/hd.tga"}, "models path without extension");
    Require(ListPaths("MODELS\\x.bmp") == std::vector<std::string>{"MODELS\\x.bmp", "gfx/MODELS\\x.bmp"}, "models path with extension");
    Require(ListPaths("modelsx/a") == std::vector<std::string>{"gfx/modelsx/a.tga"}, "not a models path");
    Require(ListPaths("dir.v/a") == std::vector<std::string>{"gfx/dir.v/a"}, "extension as GoldSrc finds it");
    Require(ListPaths("dir./a") == std::vector<std::string>{"gfx/dir./a.tga"} && ListPaths("a.") == std::vector<std::string>{"gfx/a..tga"}, "dots that start no extension");
}

//Locales that write numbers with a decimal comma, by their names on Linux and on Windows.
constexpr const char* s_DecimalCommaLocales[] = {"de_DE.UTF-8", "de_DE", "fr_FR.UTF-8", "German_Germany.1252", "de-DE"};

//Numbers are read with a decimal point, as GoldSrc reads them, whatever locale the process has set.
static void TestStudioMaterialValuesInAnyLocale()
{
    const std::string savedLocale = std::setlocale(LC_NUMERIC, nullptr);
    const char*       szLocale    = nullptr;

    for (const auto* szCandidate : s_DecimalCommaLocales)
    {
        if (std::setlocale(LC_NUMERIC, szCandidate))
        {
            szLocale = szCandidate;
            break;
        }
    }

    if (!szLocale)
    {
        std::cout << "no decimal comma locale is installed: numbers are not read in another locale\n";
        return;
    }

    std::array<float, StudioMaterialMaxValues> values{};
    const bool                                 bPoint = ParseStudioMaterialValues("1.5 2.25", 2, false, values.data()) && values[0] == 1.5f && values[1] == 2.25f;
    const bool                                 bComma = ParseStudioMaterialValues("1,5", 1, false, values.data()) && values[0] == 1.5f;

    std::setlocale(LC_NUMERIC, savedLocale.c_str());

    Require(bPoint, "decimal point in a decimal comma locale");
    Require(!bComma, "decimal comma in a decimal comma locale");
}

//Every parameter reads back what was set, from its own member: each is set to values no other parameter has. The value
//past the parameter's values is left as it was.
static void TestStudioShadingParamRoundTrip()
{
    //Values start at 1, so that none is the zero an unset member has; Untouched is no value set.
    static constexpr std::uint32_t FirstValue = 1;
    static constexpr float         Untouched  = -1;

    const auto MakeValues = [](const StudioShadingKey& key) {
        std::array<float, StudioMaterialMaxValues> values{};

        for (std::uint32_t i = 0; i < key.valueCount; ++i)
            values[i] = static_cast<float>(static_cast<std::uint32_t>(key.param) * StudioMaterialMaxValues + i + FirstValue);

        return values;
    };

    StudioShadingParams params;

    for (const auto& key : StudioShadingKeys)
        SetStudioShadingParam(params, key.param, MakeValues(key).data());

    for (const auto& key : StudioShadingKeys)
    {
        //One value more than any parameter has, to catch a write past them.
        std::array<float, StudioMaterialMaxValues + 1> values{};
        values.fill(Untouched);
        GetStudioShadingParam(params, key.param, values.data());

        const auto expected = MakeValues(key);

        Require(std::equal(expected.begin(), expected.begin() + key.valueCount, values.begin()), key.szKey);
        Require(std::all_of(values.begin() + key.valueCount, values.end(), [](float value) { return value == Untouched; }), key.szKey);
    }
}

//The last two corners have different position bones. In their own coordinates all three points coincide.
static void TestBindSpaceFrames()
{
    constexpr float       Side         = 128;
    constexpr float       Tolerance    = 1e-5f;
    constexpr std::size_t TranslationX = 3;
    constexpr std::size_t TranslationY = 7;
    MDLSkeleton           skeleton;
    skeleton.bones.resize(3);
    auto& x                                  = skeleton.bones[1];
    x.bindMatrix.values[TranslationX]        = 1;
    x.inverseBindMatrix.values[TranslationX] = -1;
    auto& y                                  = skeleton.bones[2];
    y.bindMatrix.values[TranslationY]        = 1;
    y.inverseBindMatrix.values[TranslationY] = -1;
    const Vector3 tilted{0.6f, 0, 0.8f};
    MDLModel      model;
    model.vertices = {{{}, tilted, {}, 0, 0}, {{}, tilted, {0, 1}, 1, 0}, {{}, tilted, {1, 0}, 2, 0}};
    model.indices  = {0, 2, 1};
    model.meshes   = {{0, 3, 0}};
    MDLSubmodel part;
    part.meshCount = 1;
    MDLBindPose       pose;
    MDLSubmodelFrames frames;
    Require(MDLFrameStatus::Success == BuildMDLBindPose(model, skeleton, pose), "bind pose of a cross-bone triangle");
    Require(pose.vertices.front().smoothNormal.z > tilted.z, "smooth in the common pose");
    Require(MDLFrameStatus::Success == BuildMDLSubmodelFrames(model, part, pose, {{Side, Side}}, 0, frames), "small chart");
    const auto& corner = frames.vertices.at(frames.indices.front());
    Require(std::abs(corner.tangent.y - 1) < Tolerance && corner.handedness == -1, "small mirrored chart follows positive U");

    constexpr float ThinLength               = 53;
    constexpr float ThinHeight               = 0.23f;
    y.bindMatrix.values[TranslationX]        = ThinLength;
    y.bindMatrix.values[TranslationY]        = ThinHeight;
    y.inverseBindMatrix.values[TranslationX] = -ThinLength;
    y.inverseBindMatrix.values[TranslationY] = -ThinHeight;
    model.indices                            = {2, 1, 0};
    Require(MDLFrameStatus::Success == BuildMDLBindPose(model, skeleton, pose), "thin triangle");
    Require(std::abs(pose.vertices.front().smoothNormal.x + 1) < Tolerance, "thin corner uses the negative edge mean");

    constexpr float LargePosition            = 9.1e15f;
    constexpr float LargeOffset              = 0x1p77f;
    model.vertices[1].position.x             = LargePosition;
    x.bindMatrix.values[TranslationX]        = LargeOffset;
    x.inverseBindMatrix.values[TranslationX] = -LargeOffset;
    Require(MDLFrameStatus::PositionOutOfRange == BuildMDLBindPose(model, skeleton, pose), "float bind round trip exceeds the grid");
}

//The first family draws nothing for the second reference, the second family does.
static void TestMDLDrawnTexture()
{
    constexpr std::int32_t Undrawn = -1;
    MDLModel               model;
    model.textures.resize(2);
    model.skinRefCount    = 2;
    model.skinFamilyCount = 2;
    model.skinRefs        = {0, Undrawn, 1, 1};
    Require(0 == FindMDLDrawnTexture(model, 0), "the first family draws the first reference");
    Require(1 == FindMDLDrawnTexture(model, 1), "a later family draws a reference the first does not");
    Require(Undrawn == FindMDLDrawnTexture(model, 2), "an out-of-range reference draws nothing");
    model.skinRefCount = 0;
    Require(Undrawn == FindMDLDrawnTexture(model, 0), "a model without references has no skin table");
}

static void TestFrameSeams()
{
    constexpr Vector3                Up{0, 0, 1};
    constexpr Vector3                Slant{-0.6f, 0.8f, 0};
    constexpr std::array<Vector3, 5> Directions{{{1, 0, 0}, {0, 1, 0}, Slant, Slant, {-1, 0, 0}}};
    constexpr std::size_t            Corners = 3;
    MDLModel                         model;
    model.vertices.push_back({{}, Up, {}});
    for (const auto& direction : Directions)
    {
        const auto index = static_cast<std::uint32_t>(model.vertices.size());
        model.vertices.push_back({direction, Up, {1, 0}});
        model.vertices.push_back({{-direction.y, direction.x, 0}, Up, {0, 1}});
        model.indices.insert(model.indices.end(), {0, index + 1, index});
    }
    model.meshes = {{0, static_cast<std::uint32_t>(model.indices.size()), 0}};
    MDLSubmodel part;
    part.meshCount = 1;
    MDLSkeleton skeleton;
    skeleton.bones.resize(1);
    MDLBindPose pose;
    Require(MDLFrameStatus::Success == BuildMDLBindPose(model, skeleton, pose), "shared seam pose");
    MDLSubmodelFrames          frames;
    const std::vector<Vector2> sizes{{1, 1}};
    Require(MDLFrameStatus::Success == BuildMDLSubmodelFrames(model, part, pose, sizes, 0, frames), "opposing chart");
    const auto count            = frames.vertices.size();
    const auto previousVertices = MaxVertices - count;
    Require(frames.indices.front() != frames.indices[frames.indices.size() - Corners], "opposed tangents never share a vertex");
    const auto                              original = frames;
    const auto                              indices  = model.indices;
    std::array<unsigned, Directions.size()> order;
    std::iota(order.begin(), order.end(), 0u);
    do
    {
        for (std::size_t i = 0; i < order.size(); ++i)
            std::copy_n(indices.begin() + Corners * order[i], Corners, model.indices.begin() + Corners * i);
        Require(MDLFrameStatus::Success == BuildMDLSubmodelFrames(model, part, pose, sizes, previousVertices, frames), "seams fit MaxVertices exactly");
        Require(count == frames.vertices.size(), "permutation preserves the number of splits");
        for (std::size_t i = 0; i < order.size(); ++i)
        {
            const auto& expected = original.vertices.at(original.indices[Corners * order[i]]).tangent;
            const auto& actual   = frames.vertices.at(frames.indices[Corners * i]).tangent;
            Require(expected.x == actual.x && expected.y == actual.y, "permutation preserves each tangent");
        }
    } while (std::next_permutation(order.begin(), order.end()));
    Require(MDLFrameStatus::TooManyVertices == BuildMDLSubmodelFrames(model, part, pose, sizes, previousVertices + 1, frames), "one seam vertex over MaxVertices");
    Require(frames.vertices.empty() && frames.indices.empty(), "a failed split publishes no partial frames");
}

int main()
{
    TestBSPDrawnFaces();
    TestBSPWorldBuild();
    TestBSPScrollTextures();
    TestBSPAnimatedTextures();
    TestBSPSubmodels();
    TestBSPCameraDistance();
    TestBSPUnusedLeafVisibility();
    TestBSPInvalidLeafVisibility();
    TestBSPSurfaceExtentLimit();
    TestBSPSvEngineTextureCoordinates();
    TestBSPSvEngineWaterPastGoldSrcBounds();
    TestBSPSvEngineFloatExtentsRounding();
    TestBSPEmptyDrawingHull();
    TestBSPModelMarkers();
    TestBSPFaces();
    TestBSPFaceFrames();
    TestBSPWaterSubdivision();
    TestMDLBuild();
    TestMDLOutlineShells();
    TestStudioRenderAsset();
    TestMDLTextureResolve();
    TestMDLPackedTextureNames();
    TestMDLRemapTextureNames();
    TestMDLSkeleton();
    TestMDLSkeletonSignature();
    TestMDLBindPoseEquivalence();
    TestBindSpaceFrames();
    TestMDLDrawnTexture();
    TestFrameSeams();
    TestMDLTextureImage();
    TestMDLNamedRecords();
    TestStudioMaterialFileParse();
    TestRepeatedLowerBodyControl();
    TestStudioMaterialFileSyntax();
    TestStudioMaterialFileApply();
    TestStudioMaterialRecords();
    TestStudioMaterialValues();
    TestStudioMaterialValuesInAnyLocale();
    TestStudioShadingParamRoundTrip();

    std::cout << "GoldSrcRenderCore BSP, MDL and material file tests passed\n";

    return EXIT_SUCCESS;
}
