# CesiumBuildingGenerator — Phase 3: Dynamic Building Mesh

## Why a generated mesh

The Hefei tileset (`E:/GBA/hefei_tiles/`) contains no `EXT_mesh_features`,
feature IDs, or property tables, so there is no static `B030_Base` asset to
load. The base shell is therefore generated at runtime from the building
record's real dimensions (`W`, `D`, `Floors`) instead of being loaded from a
`.uasset` path.

## Panel usage

The BuildingFacade panel (`Shift+4`) now has working mesh actions:

| Button | Behaviour |
| --- | --- |
| **应用B030网格** | Generates `<Id>_Base` for `Id=B030` and attaches it to the B030 preview actor. |
| **生成并替换** | Generates the same shell for the currently selected building. |
| **回滚白膜** | Removes the generated component and restores the original cube preview. |

The panel never replaces the actor root. It keeps the original
`UStaticMeshComponent`, hides it, and attaches a tagged
`UProceduralMeshComponent` as a child, which avoids the Slate `IsValid`
crash caused by the earlier `SetRootComponent` console script.

## Console usage

```
CBG.B030.Apply          # generate + apply B030_Base
CBG.B030.Apply quit     # ...then exit the editor (automation)
```

## Implementation

| File | Role |
| --- | --- |
| `CBGBuildingMeshBuilder.h/.cpp` | Reusable generator/applicator. Builds a box with `UKismetProceduralMeshLibrary::GenerateBoxMesh`, names it `<Id>_Base`, applies the style wall colour, and keeps/hides the original static mesh. |
| `CBGPreviewWorld.cpp` | Adopts existing `CBG_PreviewBuilding` actors so multiple panel instances / the console command do not spawn duplicates. |
| `SCBGBuildingGeneratorPanel.h/.cpp` | Adds `OnApplyB030Mesh`, makes `OnGenerate` generate for the selected building, and makes `OnRollback` restore the raw preview. |
| `CBGPhase3BuildingGeneratorCommands.cpp` | Adds the `CBG.B030.Apply` console command, sharing the same builder as the panel. |

## Verification

Headless run on 2026-12-06 with
`-Map=/Game/StarterContent/Maps/Minimal_Default -ExecCmds="CBG.B030.Apply quit"`:

```
LogCesiumBuildingGeneratorPhase3: Display: [B030] applied=1
  component=B030_Base_0
  size=85.35x65.78x97.20 m
  verts=24 tris=12 msg=ok
  actor=CBG Preview B030
```

The dimensions come from the real `FCBGBuildingRecord` (85.35 × 65.78 m,
27 floors × 3.6 m), and no material-parent warning is emitted.
