# gameBaseFatapro - Session Feature Implementation

> Date: 2026-08-29
> Project: UE5 Substation Digital Twin + Pixel Streaming Web Console
> Workspace: `D:\UrealEngie\gameBaseFatapro` (compile sync often `D:\UnrealEngine\gameBaseFuture`)

This document summarizes features implemented, rolled back, and root-caused in the **current session**.

---

## 1. Architecture

```
Web (pixelstreaming / scene2)
    |  DataChannel JSON: actionType + params
    v
UDT Communication -> Dispatcher -> Handler
    |
    |- VIEW_CONTROL  -> UDTViewHandler -> BPC_Pawn fly / orbit
    |- MEASURE       -> UDTMeasureHandler -> MeasureToolActor
    |- Select / Highlight / Disassemble -> Handlers + UDTEntityRegistry
    v
Scene Actors (UDTEntityComponent.EntityId = business ID)
```

| Layer | Key paths |
|-------|-----------|
| Web console | `Web/pixelstreaming/src/main.ts`, `src/index.html` |
| Business HUD | `Web/pixelstreaming/yewujiemian/3/scene2.html` |
| Embed | `Web/pixelstreaming/src/ps-embed.ts` -> `dist/ps-embed.js` |
| Orbit camera | `Source/gameBase/BPC_Pawn.h/.cpp` |
| Fly-to | `Source/gameBase/UDT/Handlers/UDTViewHandler.cpp` |
| Measure | `Source/gameBase/Measure/MeasureToolActor.*` |
| Entity | `Source/gameBase/UDT/UDTEntityComponent.*`, `UDTEntityRegistry.*` |

---

## 2. VIEW_CONTROL / FLY_TO

### 2.1 Behavior

- Web / device tree sends: `VIEW_CONTROL` + `viewType=FLY_TO` + `targetId`
- UE resolves by **EntityId / Tags / Actor Label** (no `searchDevice` required)
- On hit: `BPC_Pawn::FlyToActor`

### 2.2 Contract (final in this session)

| Item | Rule |
|------|------|
| **Works** | English / ASCII `targetId` (e.g. `Building_A`, `Transformer_01`) |
| **Not supported** | Chinese `targetId` |
| Web payload | Only `params.targetId` -- Hex/Base64 Chinese path **rolled back** |
| UE EntityId | `FString` on `UUDTEntityComponent`; fill English ID matching Web |

### 2.3 Session changes

1. Device tree and left panel share the same `FLY_TO` path (not `FLY_TO_TAG` as primary)
2. Chinese Hex/B64 attempt rolled back after English worked / Chinese failed
3. Compile fix: `FLY_TO_CURSOR` must call `FlyToUnderCursor()` (not `FlyToCursorHit`)

### 2.4 Example

```json
{
  "actionType": "VIEW_CONTROL",
  "params": {
    "viewType": "FLY_TO",
    "targetId": "Building_A",
    "distance": 1200
  }
}
```

- Web: `sendViewFlyTo(targetId, distance)` in `main.ts`
- Device tree: `flyToDeviceByName` in `scene2.html`

### 2.5 Other viewTypes kept

| viewType | Action |
|----------|--------|
| `ORBIT_SETTINGS` | Pan / rotate speed, invert left pan |
| `RESET` / `HOME` | `ResetToHomeView` |
| `TOP_DOWN` / `PLAN` / `BIRDEYE` | `FlyToTopDownView` |
| `FLY_TO_CURSOR` | `FlyToUnderCursor` |
| `FLY_TO_TAG` | Debug; same match rules as FLY_TO |

---

## 3. Measure Tool (MEASURE)

### 3.1 Behavior

- Distance (2 points), area (polygon), clear / cancel
- World lines, markers, TextRender labels
- Web: `MEASURE` + `measureType` (`VERTICAL` / `AREA` / `CLEAR` / `CANCEL`)

### 3.2 Pick pipeline (session fix)

Entry: `ABPC_Pawn::TryPickMeasurePointUnderCursor()`.

**Final order (aligned with rubber-band preview):**

1. **First**: `GetHitResultUnderCursor` / camera ray (surface under cursor)
2. **Filter**: discard hits much higher than FocusZ (~80 cm = roof)
3. **Fallback**: FocusZ plane XY + vertical ground snap (roof-steal cases)
4. **Last**: plane at FocusZ if no collision

### 3.3 Root causes recorded

| Symptom | Root cause |
|---------|------------|
| Click A, start at B (large vertical offset) | Click used **FocusZ plane first** then vertical snap; oblique view XY != ray-ground hit. Rubber-band used cursor ray (A); commit used FocusZ (B) |
| Overall Web click offset | `#ps-player video` with `object-fit: cover` crops video vs mouse mapping |
| Line floats / roof height | Missing/weak ground collision, oversized building volumes, or plane fallback |
| Mirrored labels | Extra 180 yaw on TextRender (fixed to face camera) |

### 3.4 Web display alignment

- `scene2.html` `#ps-player video` -> **`object-fit: fill`**
- Console `index.html` main player already `fill`
- For measure accuracy: enable **MatchViewport** and reconnect

### 3.5 Scene modeling (stick-to-ground)

- Ground / Landscape: BlockAll (at least Visibility / WorldStatic)
- Avoid huge mid-air collision boxes over empty ground
- PIE: Show -> Collision
- Log `[Measure] plane fallback at focus Z` => no usable ground collision under XY

---

## 4. Business Entity ID

| Field | Meaning |
|-------|---------|
| `EntityId` | = Web `targetId`, **English by contract** |
| `ElementType` | Type (`DEVICE` / `BUILDING`); not the fly key |
| Registry | `UDTEntityRegistry` (+ string keys `RegisterActorByKey`) |

Chinese tree labels must map to English EntityId before send.

---

## 5. Ops issues in this session

### 5.1 Build fail: disk full

- `C1083` / `No space left on device` (UBT writes `%TEMP%`)
- Cleaned Temp / npm-cache / pip cache; C: free ~0.6 GB -> ~14 GB
- Keep >=15-20 GB on C:, or point `TEMP`/`TMP` to D:

### 5.2 Build fail: missing member

- Use `FlyToUnderCursor()`, not `FlyToCursorHit`

### 5.3 Verify checklist

1. Rebuild `gameBase` (and Future sync tree if used)
2. Web: `npm run build` if `src/` changed + Ctrl+F5 on business page
3. Measure: `object-fit: fill` + optional MatchViewport
4. Fly-to: EntityId = English targetId

---

## 6. Session conclusions

| Topic | Conclusion |
|-------|------------|
| Chinese FLY_TO | **Out of scope**; English targetId only |
| Measure aim | Cursor-ray first; Web `fill`; MatchViewport helps |
| Measure ground stick | Depends on scene collision; code only fallbacks |
| Disk | Free C: space before Rebuild |

---

## 7. File index

```
Source/gameBase/BPC_Pawn.cpp
Source/gameBase/UDT/Handlers/UDTViewHandler.cpp
Source/gameBase/UDT/UDTEntityComponent.h
Source/gameBase/UDT/UDTEntityRegistry.*
Source/gameBase/Measure/MeasureToolActor.*
Web/pixelstreaming/src/main.ts
Web/pixelstreaming/yewujiemian/3/scene2.html
Web/pixelstreaming/src/index.html
```

---

*Generated from this session implementation and debugging. Update if Chinese targetId or pick strategy changes.*

---

## Appendix: Chinese title

Document title (CN): 本会话功能实现说明
Covers: FLY_TO English-only contract, measure pick vs rubber-band, Web object-fit fill, C: disk cleanup, FlyToUnderCursor compile fix.
