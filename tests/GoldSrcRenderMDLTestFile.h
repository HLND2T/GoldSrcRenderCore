#pragma once

#include "GoldSrcRenderBSPTestFile.h"
#include "GoldSrcRenderMDL.h"

#include <array>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

//A small studio model (MDL version 10) for tests:
//
//  bone  name   parent      bodypart  submodels
//  0     root   none        0 body    0 main: mesh 0 (a strip of 4 points, skinref 0), mesh 1 (a fan of 4, skinref 1)
//  1     child  0                     1 blank: no meshes
//                           1 head    0 head: mesh 0 (a fan of 3 points, skinref 0)
//
//Every bone's default values are zero. Bodypart base values are 1 for the body and 2 for the head.
//The texture header holds two 4x4 textures, skin_a and Packed_D0_N1 (chrome), and two skin families: {0, 1} and
//{1, 0}. Its texture data, every texture's pixels and palette, ends the file. A model with TestMDLParts::Model only
//has an empty texture header; a TestMDLParts::Textures file is its T.mdl, with no bones or bodyparts.
namespace GoldSrcRenderTest
{
using namespace GoldSrcRender;

constexpr std::uint32_t TestMDLBoneCount       = 2;
constexpr std::uint32_t TestMDLBodyPartCount   = 2;
constexpr std::uint32_t TestMDLSubmodelCount   = 3;
constexpr std::uint32_t TestMDLMeshCount       = 3;
constexpr std::uint32_t TestMDLTextureCount    = 2;
constexpr std::uint32_t TestMDLSkinRefCount    = 2;
constexpr std::uint32_t TestMDLSkinFamilyCount = 2;
constexpr std::uint32_t TestMDLTextureSize     = 4;
constexpr std::uint32_t TestMDLPaletteBytes    = 768;

//Bodypart 0 has the main and blank submodels, bodypart 1 the head.
constexpr std::uint32_t TestMDLBodySubmodels = 2;
constexpr std::uint32_t TestMDLHeadSubmodels = 1;
constexpr std::int32_t  TestMDLBodyBase      = 1;
constexpr std::int32_t  TestMDLHeadBase      = 2;

//Points of the triangle commands: the main submodel's strip and fan, the head's fan. A negative count is a fan.
constexpr std::int16_t  TestMDLStripPoints   = 4;
constexpr std::int16_t  TestMDLFanPoints     = -4;
constexpr std::int16_t  TestMDLHeadFanPoints = -3;
constexpr std::uint32_t TestMDLMainVertices  = 4;
constexpr std::uint32_t TestMDLHeadVertices  = 3;

//The skin families, family by family.
constexpr std::array<std::int16_t, TestMDLSkinRefCount * TestMDLSkinFamilyCount> TestMDLSkinRefs = {0, 1, 1, 0};

//Header fields and record layouts the tests patch (studiohdr_t, mstudiobone_t, mstudiobodyparts_t, mstudiomodel_t,
//mstudiomesh_t, mstudiotexture_t).
constexpr std::uint32_t TestMDLNameBytes                = 64;
constexpr std::uint32_t TestMDLFlagsOffset              = 136;
constexpr std::uint32_t TestMDLBoneCountOffset          = 140;
constexpr std::uint32_t TestMDLBoneIndexOffset          = 144;
constexpr std::uint32_t TestMDLTextureCountOffset       = 180;
constexpr std::uint32_t TestMDLTextureIndexOffset       = 184;
constexpr std::uint32_t TestMDLTextureDataIndexOffset   = 188;
constexpr std::uint32_t TestMDLSkinRefCountOffset       = 192;
constexpr std::uint32_t TestMDLSkinFamilyCountOffset    = 196;
constexpr std::uint32_t TestMDLSkinIndexOffset          = 200;
constexpr std::uint32_t TestMDLBodyPartCountOffset      = 204;
constexpr std::uint32_t TestMDLBodyPartIndexOffset      = 208;
constexpr std::uint32_t TestMDLBoneBytes                = 112;
constexpr std::uint32_t TestMDLBoneNameBytes            = 32;
constexpr std::uint32_t TestMDLBoneParentOffset         = 32;
constexpr std::uint32_t TestMDLBoneFlagsOffset          = 36;
constexpr std::uint32_t TestMDLBoneValueOffset          = 64;
constexpr std::uint32_t TestMDLBodyPartBytes            = 76;
constexpr std::uint32_t TestMDLBodyPartModelCountOffset = 64;
constexpr std::uint32_t TestMDLBodyPartModelIndexOffset = 72;
constexpr std::uint32_t TestMDLSubmodelBytes            = 112;
constexpr std::uint32_t TestMDLSubmodelMeshCountOffset  = 72;
constexpr std::uint32_t TestMDLSubmodelVertCountOffset  = 80;
constexpr std::uint32_t TestMDLSubmodelNormCountOffset  = 92;
constexpr std::uint32_t TestMDLMeshBytes                = 20;
constexpr std::uint32_t TestMDLMeshCommandsOffset       = 4;
constexpr std::uint32_t TestMDLMeshSkinRefOffset        = 8;
constexpr std::uint32_t TestMDLTextureBytes             = 80;
constexpr std::uint32_t TestMDLTextureWidthOffset       = 68;
constexpr std::uint32_t TestMDLTexturePixelsOffset      = 76;
constexpr std::uint32_t TestMDLVectorBytes              = 12;
constexpr std::uint32_t TestMDLCommandPointBytes        = 8;
constexpr std::uint32_t TestMDLCommandCountBytes        = 2;

enum class TestMDLParts
{
    Complete,
    Model,
    Textures
};

//A test file and where its tables start; a table the file does not have starts at 0.
struct TestMDLFile
{
    std::vector<std::uint8_t> bytes;
    std::uint32_t             bones{};
    std::uint32_t             bodyParts{};
    std::uint32_t             submodels{};
    std::uint32_t             meshes{};
    std::uint32_t             mainVertexBones{};
    std::uint32_t             mainNormalBones{};
    std::uint32_t             mainCommands{};
    std::uint32_t             textures{};
    std::uint32_t             skins{};
    std::uint32_t             textureData{};
};

//One submodel's vertices and normals, one normal per vertex, with the bone of each.
struct TestMDLSubmodelData
{
    std::uint32_t               vertexCount{};
    std::uint32_t               vertices{};
    std::uint32_t               vertexBones{};
    std::uint32_t               normals{};
    std::uint32_t               normalBones{};
    std::array<std::uint8_t, 4> bones{};
};

//Position of point i of a submodel: the corners of a unit square in the z = 0 plane.
inline std::array<float, 3> TestMDLPosition(std::uint32_t i)
{
    return {static_cast<float>(i % 2), static_cast<float>(i / 2), 0};
}

//Texel coordinates of point i of a command: s = 10 + i, t = 20 + i.
constexpr std::int16_t TestMDLTexcoordS = 10;
constexpr std::int16_t TestMDLTexcoordT = 20;

inline TestMDLFile MakeTestMDL(TestMDLParts parts = TestMDLParts::Complete, std::uint32_t textureCount = TestMDLTextureCount)
{
    const bool bModel    = parts != TestMDLParts::Textures;
    const bool bTextures = parts != TestMDLParts::Model;

    TestMDLFile file;

    //Lay out every table after the header, the texture data last.
    std::uint32_t offset = MDLHeaderBytes;

    const auto take = [&offset](std::uint32_t bytes) {
        const auto start = offset;
        offset += bytes;
        return start;
    };

    TestMDLSubmodelData main;
    TestMDLSubmodelData head;
    std::uint32_t       fanCommands{};
    std::uint32_t       headCommands{};

    main.vertexCount = TestMDLMainVertices;
    main.bones       = {0, 1, 0, 1};
    head.vertexCount = TestMDLHeadVertices;
    head.bones       = {1, 1, 1, 0};

    const auto commandBytes = [](std::int16_t points) {
        return TestMDLCommandCountBytes + static_cast<std::uint32_t>(points < 0 ? -points : points) * TestMDLCommandPointBytes + TestMDLCommandCountBytes;
    };

    if (bModel)
    {
        file.bones     = take(TestMDLBoneCount * TestMDLBoneBytes);
        file.bodyParts = take(TestMDLBodyPartCount * TestMDLBodyPartBytes);
        file.submodels = take(TestMDLSubmodelCount * TestMDLSubmodelBytes);
        file.meshes    = take(TestMDLMeshCount * TestMDLMeshBytes);

        for (auto* pData : {&main, &head})
        {
            pData->vertices    = take(pData->vertexCount * TestMDLVectorBytes);
            pData->vertexBones = take(pData->vertexCount);
            pData->normals     = take(pData->vertexCount * TestMDLVectorBytes);
            pData->normalBones = take(pData->vertexCount);
        }

        file.mainVertexBones = main.vertexBones;
        file.mainNormalBones = main.normalBones;
        file.mainCommands    = take(commandBytes(TestMDLStripPoints));
        fanCommands          = take(commandBytes(TestMDLFanPoints));
        headCommands         = take(commandBytes(TestMDLHeadFanPoints));
    }

    if (bTextures)
    {
        file.textures    = take(textureCount * TestMDLTextureBytes);
        file.skins       = take(static_cast<std::uint32_t>(TestMDLSkinRefs.size() * sizeof(std::int16_t)));
        file.textureData = take(textureCount * (TestMDLTextureSize * TestMDLTextureSize + TestMDLPaletteBytes));
    }

    const auto fileBytes = offset;

    CBSPWriter writer;

    //Header.
    writer.UInt32(MDLIdentifier);
    writer.UInt32(MDLVersion);
    writer.Name(bModel ? "test.mdl" : "testT.mdl", TestMDLNameBytes);
    writer.UInt32(fileBytes);

    while (writer.Bytes().size() < MDLHeaderBytes)
        writer.UInt8(0);

    auto& bytes = writer.Bytes();

    PatchUInt32(bytes, TestMDLBoneCountOffset, bModel ? TestMDLBoneCount : 0);
    PatchUInt32(bytes, TestMDLBoneIndexOffset, file.bones);
    PatchUInt32(bytes, TestMDLTextureCountOffset, bTextures ? textureCount : 0);
    PatchUInt32(bytes, TestMDLTextureIndexOffset, file.textures);
    PatchUInt32(bytes, TestMDLTextureDataIndexOffset, file.textureData);
    PatchUInt32(bytes, TestMDLSkinRefCountOffset, bTextures ? TestMDLSkinRefCount : 0);
    PatchUInt32(bytes, TestMDLSkinFamilyCountOffset, bTextures ? TestMDLSkinFamilyCount : 0);
    PatchUInt32(bytes, TestMDLSkinIndexOffset, file.skins);
    PatchUInt32(bytes, TestMDLBodyPartCountOffset, bModel ? TestMDLBodyPartCount : 0);
    PatchUInt32(bytes, TestMDLBodyPartIndexOffset, file.bodyParts);

    if (bModel)
    {
        //Bones: a root and its child.
        for (std::uint32_t i = 0; i < TestMDLBoneCount; ++i)
        {
            writer.Name(i ? "child" : "root", TestMDLBoneNameBytes);
            writer.Int32(i ? 0 : -1);

            while (writer.Bytes().size() < file.bones + (i + 1) * TestMDLBoneBytes)
                writer.UInt8(0);
        }

        //Bodyparts: their submodel counts, bases and tables.
        const std::uint32_t submodelCounts[TestMDLBodyPartCount] = {TestMDLBodySubmodels, TestMDLHeadSubmodels};
        const std::int32_t  bases[TestMDLBodyPartCount]          = {TestMDLBodyBase, TestMDLHeadBase};

        for (std::uint32_t i = 0, first = 0; i < TestMDLBodyPartCount; first += submodelCounts[i], ++i)
        {
            writer.Name(i ? "head" : "body", TestMDLNameBytes);
            writer.UInt32(submodelCounts[i]);
            writer.Int32(bases[i]);
            writer.UInt32(file.submodels + first * TestMDLSubmodelBytes);
        }

        //Submodels: main, blank and head.
        const auto writeSubmodel = [&writer](const char* szName, std::uint32_t meshCount, std::uint32_t meshes, const TestMDLSubmodelData* pData) {
            writer.Name(szName, TestMDLNameBytes);
            writer.UInt32(0); //type
            writer.Float(0);  //bounding radius
            writer.UInt32(meshCount);
            writer.UInt32(meshes);
            writer.UInt32(pData ? pData->vertexCount : 0);
            writer.UInt32(pData ? pData->vertexBones : 0);
            writer.UInt32(pData ? pData->vertices : 0);
            writer.UInt32(pData ? pData->vertexCount : 0);
            writer.UInt32(pData ? pData->normalBones : 0);
            writer.UInt32(pData ? pData->normals : 0);
            writer.UInt32(0); //groups
            writer.UInt32(0);
        };

        writeSubmodel("main", 2, file.meshes, &main);
        writeSubmodel("blank", 0, 0, nullptr);
        writeSubmodel("head", 1, file.meshes + 2 * TestMDLMeshBytes, &head);

        //Meshes: triangle count, commands, skinref, normal count and table (not read).
        const std::uint32_t meshCommands[TestMDLMeshCount] = {file.mainCommands, fanCommands, headCommands};
        const std::int32_t  meshSkinrefs[TestMDLMeshCount] = {0, 1, 0};

        for (std::uint32_t i = 0; i < TestMDLMeshCount; ++i)
        {
            writer.UInt32(2);
            writer.UInt32(meshCommands[i]);
            writer.Int32(meshSkinrefs[i]);
            writer.UInt32(0);
            writer.UInt32(0);
        }

        //Vertices and normals: the normal of point i is (0, 0, 1 + i).
        for (const auto* pData : {&main, &head})
        {
            for (std::uint32_t i = 0; i < pData->vertexCount; ++i)
            {
                const auto position = TestMDLPosition(i);
                writer.Vector(position[0], position[1], position[2]);
            }

            for (std::uint32_t i = 0; i < pData->vertexCount; ++i)
                writer.UInt8(pData->bones[i]);

            for (std::uint32_t i = 0; i < pData->vertexCount; ++i)
                writer.Vector(0, 0, static_cast<float>(1 + i));

            for (std::uint32_t i = 0; i < pData->vertexCount; ++i)
                writer.UInt8(pData->bones[i]);
        }

        //Triangle commands: point i uses vertex and normal i.
        for (const auto points : {TestMDLStripPoints, TestMDLFanPoints, TestMDLHeadFanPoints})
        {
            writer.Int16(points);

            for (std::int16_t i = 0; i < (points < 0 ? -points : points); ++i)
            {
                writer.Int16(i);
                writer.Int16(i);
                writer.Int16(static_cast<std::int16_t>(TestMDLTexcoordS + i));
                writer.Int16(static_cast<std::int16_t>(TestMDLTexcoordT + i));
            }

            writer.Int16(0);
        }
    }

    if (bTextures)
    {
        const char*         names[TestMDLTextureCount] = {"skin_a", "Packed_D0_N1"};
        const std::uint32_t flags[TestMDLTextureCount] = {0, MDLTextureChrome};

        for (std::uint32_t i = 0; i < textureCount; ++i)
        {
            writer.Name(names[i % TestMDLTextureCount], TestMDLNameBytes);
            writer.UInt32(flags[i % TestMDLTextureCount]);
            writer.UInt32(TestMDLTextureSize);
            writer.UInt32(TestMDLTextureSize);
            writer.UInt32(file.textureData + i * (TestMDLTextureSize * TestMDLTextureSize + TestMDLPaletteBytes));
        }

        for (const auto texture : TestMDLSkinRefs)
            writer.Int16(texture);

        while (writer.Bytes().size() < fileBytes)
            writer.UInt8(0);
    }

    file.bytes = std::move(writer.Bytes());

    return file;
}

//A bone of a skeleton test file (see MakeTestMDLSkeleton).
struct TestMDLBone
{
    const char*  szName;
    std::int32_t parent;
    Vector3      position;
    Vector3      rotation;
};

//A studio model with only bones: no bodyparts and an empty texture header.
inline std::vector<std::uint8_t> MakeTestMDLSkeleton(const std::vector<TestMDLBone>& bones)
{
    const auto boneCount = static_cast<std::uint32_t>(bones.size());
    const auto fileBytes = MDLHeaderBytes + boneCount * TestMDLBoneBytes;

    CBSPWriter writer;

    writer.UInt32(MDLIdentifier);
    writer.UInt32(MDLVersion);
    writer.Name("skeleton.mdl", TestMDLNameBytes);
    writer.UInt32(fileBytes);

    while (writer.Bytes().size() < MDLHeaderBytes)
        writer.UInt8(0);

    PatchUInt32(writer.Bytes(), TestMDLBoneCountOffset, boneCount);
    PatchUInt32(writer.Bytes(), TestMDLBoneIndexOffset, boneCount ? MDLHeaderBytes : 0);

    for (std::uint32_t i = 0; i < boneCount; ++i)
    {
        const auto record = MDLHeaderBytes + i * TestMDLBoneBytes;

        writer.Name(bones[i].szName, TestMDLBoneNameBytes);
        writer.Int32(bones[i].parent);

        while (writer.Bytes().size() < record + TestMDLBoneValueOffset)
            writer.UInt8(0);

        writer.Vector(bones[i].position);
        writer.Vector(bones[i].rotation);

        while (writer.Bytes().size() < record + TestMDLBoneBytes)
            writer.UInt8(0);
    }

    return std::move(writer.Bytes());
}

//A mesh of a geometry test file: the corners of its triangles, three each, clockwise seen from the side GoldSrc draws.
struct TestMDLTriangles
{
    std::vector<Vector3> corners;
    std::int32_t         skinref{};
};

using TestMDLMeshes    = std::vector<TestMDLTriangles>;
using TestMDLSubmodels = std::vector<TestMDLMeshes>;

//A texture of a geometry test file: every pixel black, or pixel i the gray i.
struct TestMDLGrayTexture
{
    const char*   szName{};
    std::uint32_t flags{};
    bool          bOneColor{};
};

//Bodyparts of submodels of meshes, and skin families of a texture per skin reference.
struct TestMDLGeometry
{
    std::vector<TestMDLSubmodels>          bodyParts;
    std::vector<TestMDLGrayTexture>        textures;
    std::vector<std::vector<std::int16_t>> skinFamilies;
};

//A studio model of geometry with one bone at the origin. Each corner has a vertex of its own; the normals point up.
inline std::vector<std::uint8_t> MakeTestMDLGeometry(const TestMDLGeometry& geometry)
{
    constexpr std::int16_t  TriangleCorners   = 3;
    constexpr std::uint32_t TriangleBytes     = TestMDLCommandCountBytes + TriangleCorners * TestMDLCommandPointBytes;
    constexpr std::uint32_t PixelCount        = TestMDLTextureSize * TestMDLTextureSize;
    constexpr std::uint32_t PaletteColors     = TestMDLPaletteBytes / 3;
    constexpr std::uint32_t BoneCount         = 1;
    constexpr std::uint32_t SubmodelTypeBytes = 8; //type and bounding radius

    std::vector<const TestMDLMeshes*> submodels;
    std::uint32_t                     meshCount = 0;

    for (const auto& bodyPart : geometry.bodyParts)
    {
        for (const auto& submodel : bodyPart)
        {
            submodels.push_back(&submodel);
            meshCount += static_cast<std::uint32_t>(submodel.size());
        }
    }

    const auto bones          = MDLHeaderBytes;
    const auto bodyParts      = bones + BoneCount * TestMDLBoneBytes;
    const auto submodelTable  = bodyParts + static_cast<std::uint32_t>(geometry.bodyParts.size()) * TestMDLBodyPartBytes;
    const auto meshTable      = submodelTable + static_cast<std::uint32_t>(submodels.size()) * TestMDLSubmodelBytes;
    const auto submodelTables = meshTable + meshCount * TestMDLMeshBytes;

    CBSPWriter writer;
    const auto PadTo = [&writer](std::size_t size) {
        while (writer.Bytes().size() < size) writer.UInt8(0);
    };
    const auto Offset = [&writer] {
        return static_cast<std::uint32_t>(writer.Bytes().size());
    };

    writer.UInt32(MDLIdentifier);
    writer.UInt32(MDLVersion);
    PadTo(bones);
    writer.Name("root", TestMDLBoneNameBytes);
    writer.Int32(-1);
    PadTo(bodyParts);

    std::uint32_t firstSubmodel = 0;

    for (const auto& bodyPart : geometry.bodyParts)
    {
        writer.Name("part", TestMDLNameBytes);
        writer.UInt32(static_cast<std::uint32_t>(bodyPart.size()));
        writer.Int32(1);
        writer.UInt32(submodelTable + firstSubmodel * TestMDLSubmodelBytes);
        firstSubmodel += static_cast<std::uint32_t>(bodyPart.size());
    }

    //The records of the submodels and meshes are patched as their tables are written.
    PadTo(submodelTables);

    std::uint32_t mesh = 0;

    for (std::size_t i = 0; i < submodels.size(); ++i)
    {
        std::vector<Vector3> vertices;

        for (const auto& triangles : *submodels[i])
            vertices.insert(vertices.end(), triangles.corners.begin(), triangles.corners.end());

        const auto vertexCount = static_cast<std::uint32_t>(vertices.size());

        const auto positions = Offset();
        for (const auto& vertex : vertices)
            writer.Vector(vertex);

        const auto normals = Offset();
        for (std::uint32_t j = 0; j < vertexCount; ++j)
            writer.Vector(0, 0, 1);

        //Every vertex and normal belongs to bone 0.
        const auto vertexBones = Offset();
        PadTo(vertexBones + vertexCount);

        const std::uint32_t record[] = {static_cast<std::uint32_t>(submodels[i]->size()), meshTable + mesh * TestMDLMeshBytes, vertexCount, vertexBones, positions, vertexCount, vertexBones, normals};
        const auto          fields   = submodelTable + static_cast<std::uint32_t>(i) * TestMDLSubmodelBytes + TestMDLNameBytes + SubmodelTypeBytes;

        for (std::uint32_t j = 0; j < std::size(record); ++j)
            PatchUInt32(writer.Bytes(), fields + j * sizeof(std::uint32_t), record[j]);

        std::int16_t vertex = 0;

        for (const auto& triangles : *submodels[i])
        {
            const auto meshRecord = meshTable + mesh++ * TestMDLMeshBytes;
            PatchUInt32(writer.Bytes(), meshRecord + TestMDLMeshCommandsOffset, Offset());
            PatchUInt32(writer.Bytes(), meshRecord + TestMDLMeshSkinRefOffset, static_cast<std::uint32_t>(triangles.skinref));

            const auto end = Offset() + triangles.corners.size() / TriangleCorners * TriangleBytes;

            while (Offset() < end)
            {
                writer.Int16(TriangleCorners);

                for (std::int16_t j = 0; j < TriangleCorners; ++j, ++vertex)
                {
                    writer.Int16(vertex);
                    writer.Int16(vertex);
                    writer.Int16(j);
                    writer.Int16(j);
                }
            }

            writer.Int16(0);
        }
    }

    const auto textureCount = static_cast<std::uint32_t>(geometry.textures.size());
    const auto familyCount  = static_cast<std::uint32_t>(geometry.skinFamilies.size());
    const auto skinRefCount = familyCount ? static_cast<std::uint32_t>(geometry.skinFamilies.front().size()) : 0;
    const auto textures     = Offset();
    const auto skins        = textures + textureCount * TestMDLTextureBytes;
    const auto textureData  = skins + familyCount * skinRefCount * static_cast<std::uint32_t>(sizeof(std::int16_t));

    for (std::uint32_t i = 0; i < textureCount; ++i)
    {
        writer.Name(geometry.textures[i].szName, TestMDLNameBytes);
        writer.UInt32(geometry.textures[i].flags);
        writer.UInt32(TestMDLTextureSize);
        writer.UInt32(TestMDLTextureSize);
        writer.UInt32(textureData + i * (PixelCount + TestMDLPaletteBytes));
    }

    for (const auto& family : geometry.skinFamilies)
    {
        for (const auto texture : family)
            writer.Int16(texture);
    }

    for (const auto& texture : geometry.textures)
    {
        for (std::uint32_t i = 0; i < PixelCount; ++i)
            writer.UInt8(static_cast<std::uint8_t>(texture.bOneColor ? 0 : i));

        for (std::uint32_t i = 0; i < PaletteColors; ++i)
        {
            for (std::uint32_t channel = 0; channel < TestMDLPaletteBytes / PaletteColors; ++channel)
                writer.UInt8(static_cast<std::uint8_t>(i));
        }
    }

    auto& bytes = writer.Bytes();
    PatchUInt32(bytes, 2 * sizeof(std::uint32_t) + TestMDLNameBytes, Offset());
    PatchUInt32(bytes, TestMDLBoneCountOffset, BoneCount);
    PatchUInt32(bytes, TestMDLBoneIndexOffset, bones);
    PatchUInt32(bytes, TestMDLTextureCountOffset, textureCount);
    PatchUInt32(bytes, TestMDLTextureIndexOffset, textures);
    PatchUInt32(bytes, TestMDLTextureDataIndexOffset, textureData);
    PatchUInt32(bytes, TestMDLSkinRefCountOffset, skinRefCount);
    PatchUInt32(bytes, TestMDLSkinFamilyCountOffset, familyCount);
    PatchUInt32(bytes, TestMDLSkinIndexOffset, skins);
    PatchUInt32(bytes, TestMDLBodyPartCountOffset, static_cast<std::uint32_t>(geometry.bodyParts.size()));
    PatchUInt32(bytes, TestMDLBodyPartIndexOffset, bodyParts);

    return std::move(bytes);
}

constexpr std::uint32_t TestMDLAxes = 3;

//A cube around the origin, of half extent extent, whose drawn sides point outwards, or inwards when bInwards.
inline std::vector<Vector3> TestMDLCube(float extent, bool bInwards)
{
    std::vector<Vector3> corners;

    for (std::uint32_t axis = 0; axis < TestMDLAxes; ++axis)
    {
        for (const float side : {-extent, extent})
        {
            const auto Corner = [&](float u, float v) {
                float values[TestMDLAxes]{};
                values[axis]                     = side;
                values[(axis + 1) % TestMDLAxes] = u * extent;
                values[(axis + 2) % TestMDLAxes] = v * extent;

                return Vector3{values[0], values[1], values[2]};
            };

            //Seen from the positive side of the axis, u to v turns counterclockwise.
            const Vector3 quad[]            = {Corner(-1, -1), Corner(1, -1), Corner(1, 1), Corner(-1, 1)};
            const bool    bCounterclockwise = (side > 0) == bInwards;

            for (const auto [b, c] : {std::pair(1, 2), std::pair(2, 3)})
            {
                corners.push_back(quad[0]);
                corners.push_back(quad[bCounterclockwise ? b : c]);
                corners.push_back(quad[bCounterclockwise ? c : b]);
            }
        }
    }

    return corners;
}

inline MDLAssetView TestMDLAsset(const std::vector<std::uint8_t>& file)
{
    MDLAssetView asset;
    asset.pFile     = file.data();
    asset.fileBytes = static_cast<std::uint32_t>(file.size());

    return asset;
}
} // namespace GoldSrcRenderTest
