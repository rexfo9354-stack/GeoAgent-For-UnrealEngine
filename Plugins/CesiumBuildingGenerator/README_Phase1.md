# CesiumBuildingGenerator — Phase 1

Building Facade Studio (BFS) editor UI migrated from `building-facade.html`.

## Scope (Phase 1 only)
- Three-column Slate panel: building list / viewport link / styles+parts
- Bottom dock: selection props, facade params, actions, log
- Mock city data (seed 20261203), no CesiumRuntime dependency
- Real Level Viewport linkage via preview cube actors (`CBG_Phase1_Preview`)

## Open in Editor
Window → 建筑立面生成器
Tab ID: `CesiumBuildingGeneratorTab` (does not collide with CesiumVegetation / gameBase tabs)

## Conflict avoidance
- Plugin name: CesiumBuildingGenerator (not AIUEBridge / CesiumVegetation)
- Class prefix: CBG*
- Menu entry: OpenCesiumBuildingGeneratorPanel