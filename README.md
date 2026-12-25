# GoldSrcRenderCore

Backend-neutral CPU reading of GoldSrc assets: the BSP30 (and Blue Shift) world format and studio models (MDL
version 10) with their material files. The library validates files, builds the geometry, lightmaps, texture groups and
visibility of a map, builds studio models with their skins, textures and default pose skeleton, reads their material
files, and defines the plain-data asset types that callers pass in.

It depends on the C++17 standard library only: no engine, graphics API, Windows or third-party code.

## Contents

| Header | Contents |
| --- | --- |
| `GoldSrcRenderBaseTypes.h` | `AssetId`, `Vector2`, `Vector3`, `Color`, `Matrix4`, `ErrorCode`, `Error`, `TextureBinding` and the other types shared by every asset |
| `GoldSrcRenderBSPTypes.h` | `BSPLayout`, `DetailTextureBinding`, `BSPAssetView` |
| `GoldSrcRenderMDLTypes.h` | `StudioShadingParams`, `StudioShadingOverrides`, `StudioMaterial`, `MDLAssetView` |
| `GoldSrcRenderAssetUtil.h` | Asset limits, bounded readers and `ValidateBSPAsset` / `ValidateMDLAsset` |
| `GoldSrcRenderBSP.h` | `ValidateBSPFile`, `BuildBSPWorld`, texture animation and scrolling, leaves, visible leaves and surfaces |
| `GoldSrcRenderMDL.h` | `ValidateMDLFile`, `ValidateMDLTextureFile`, `BuildMDLModel`, `ResolveMDLTexture`, `ParseMDLPackedTextureName`, `ResolveMDLRemapTexture` (the palette entries of player color textures); the default pose skeleton with bind and inverse bind matrices (`BuildMDLSkeleton`) and its signature (`SerializeMDLSkeletonSignature`), texture pixels and palettes (`ReadMDLTextureImage`) and the named records of an asset (`ReadMDLNamedRecords`) |
| `GoldSrcRenderStudioMaterialFile.h` | The material file of a studio model, `<model>_external.txt`: `ParseStudioMaterialFile` reads its entities as GoldSrc does, `ApplyStudioMaterialFile` resolves its textures, model flags, bones and shading against an MDL asset, and `ListStudioMaterialImagePaths` gives the paths of the images it names |

The `*View` types borrow their arrays and strings for the duration of a call. Every type that crosses a module
boundary is standard layout and trivially copyable (checked with `static_assert`): these types are also part of
binary interfaces of consumers, so their layout, enumerator values and names do not change.

## Studio render assets

`BuildStudioRenderAsset` reads a borrowed `MDLAssetView` through `BuildMDLModel` and copies the static texture
bindings, materials and shading overrides. The resulting `StudioRenderAsset` owns its arrays within one module.
Only the view and its plain-data records cross module boundaries. The caller keeps the resources referenced by
`AssetId` alive. Image storage, per-instance texture overrides and animated poses stay with the consumer.

`GoldSrcRenderMDLVertexFrames.h` builds directions in the default pose. Call `BuildMDLBindPose` once for the
whole model, then `BuildMDLSubmodelFrames` with each mesh's texture size and the vertex count already emitted.
`FindMDLDrawnTexture` picks the texture that sizes a mesh; a mesh without one uses `MDLUnscaledTextureSize`.
The indices remain in source corner order, including splits at mirrored UVs and opposed tangent directions.
Use `MDLDirectionInBone` with the normal bone to return a direction to local coordinates.

Other producers can populate the same asset after validating their input. The following conventions apply.

- Positions are local to `positionBone`, normals to `normalBone`. Apply the final bone transform to the position
  and only the rotation to the normal. Keep the original normal length, including zero. Bind matrices and the
  default pose belong to the separate `MDLSkeleton`. Its stricter parent order and finite-value requirements
  apply when building a skeleton. Ordinary MDL geometry still accepts the same files as before.
- Keep triangle indices in GoldSrc order (alternate strip winding, fixed fan center). Keep every body part,
  submodel and mesh in source order, including blank variants. A submodel index is local to its body part.
  For a packed body value use `(body / base) % submodelCount` only with a valid divisor and count.
- `BuildMDLModel` leaves out the triangles of outline shells, copies of other meshes pushed out and turned inside out
  that some models draw an outline with, and marks their meshes with `bOutlineShell`. The mesh keeps its place in its
  submodel.
- `ResolveMDLTexture` maps a mesh's `skinref` through the selected skin family, falling back to family zero.
  Skip a mesh when it returns `-1`. Keep UVs in texels until the selected texture size is known. Preserve
  texture names for packed images and player color remapping.
- Bindings and materials use the resolved texture slot. A material's flags replace the source texture flags.
  See `StudioMaterial` for replacement scaling and additional maps. Only masked shading parameters override
  defaults. An instance can override a slot without changing the static asset. For ordinary textured drawing,
  skip a slot with neither a binding nor an instance override.

`GetStudioRecordingMetadata` derives the same selection limits from a built model as `ReadMDLRecordingMetadata`
does from validated files. `ValidateStudioSubmodelReference` checks body part, submodel, pose bone count and
override slots using only those limits. Matching counts alone do not establish skeleton or skin compatibility.

## Building

Requires CMake 3.20 and a C++17 compiler; continuous integration builds with MSVC (Windows x86 and x64)
and GCC (Linux).

```bash
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

The tests (`goldsrc_render_core_tests`) build their BSP and MDL files in code; no game data is needed.

### As a subproject

```cmake
add_subdirectory(path/to/GoldSrcRenderCore)
target_link_libraries(MyTarget PRIVATE GoldSrcRenderCore)
```

| Target | Kind | Contents |
| --- | --- | --- |
| `GoldSrcRenderCore` | static library | The library; its include directory is `include/` |
| `GoldSrcRenderCoreTestFiles` | interface | Generated BSP / MDL test files and comparison helpers (`tests/`), for the tests of projects that read these assets |

A parent project that already defines `GoldSrcRenderCore` keeps its own targets: the subproject adds nothing then.
`GOLDSRCRENDERCORE_BUILD_TESTS` defaults to `ON` in a standalone build and `OFF` in a subproject.

### Formatting

Sources follow the DiligentCore-derived style of `.clang-format`, checked with clang-format 23.1.3 through
[MetaHookSv/FormatValidation](https://github.com/MetaHookSv/FormatValidation):

```bash
python -m pip install clang-format==23.1.3
cmake -S . -B build/format -DFORMAT_VALIDATION_ONLY=ON
cmake --build build/format --target format-check   # or --target format to apply
```

## Users

- [UtilGoldSrcAssetConverter](https://github.com/HLND2T/UtilGoldSrcAssetConverter): GoldSrc BSP to glTF 2.0 / GLB.

## License

MIT, see [LICENSE](LICENSE) and [NOTICE](NOTICE). Half-Life and GoldSrc are trademarks of Valve Corporation; this
project is not affiliated with or endorsed by Valve.
