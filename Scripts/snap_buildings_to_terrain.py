# -*- coding: utf-8 -*-
"""Snap every city building bottom onto Cesium World Terrain at its location.

Cesium SampleHeightMostDetailed Python callbacks crash UE 5.3, so this job
streams the editor camera over the city and traces Cesium World Terrain.
Shape collision is disabled only while tracing, then restored and the
temporary dirty flags are cleared. Sampled heights are written to disk
before any actor is moved.
"""
import json
import os

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\snap_buildings_to_terrain.txt"
GROUND_CACHE = r"D:\UrealEngie\gameBaseFatapro\Saved\snap_building_grounds.json"
CELL = 50000.0
CAMERA_LIFT = 90000.0
SAMPLE_PER_TICK = 40
APPLY_PER_TICK = 25
COLLISION_PER_TICK = 250
WAIT_MIN_TICKS = 90
WAIT_MAX_TICKS = 1200
RETRY_WAIT_TICKS = 1500
SAVE_EVERY = 200
LOAD_WAIT_TICKS = 3600
VERIFY_COUNT = 12
FIT_TOLERANCE_CM = 50.0


def log(msg):
    unreal.log("SNAP_TERRAIN " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def parse_hit(hit):
    if hit is None:
        return False, None, None
    data = hit.to_tuple()
    return bool(data[0]), data[5], data[9]


class SnapJob(object):
    def __init__(self):
        self.world = None
        self.georef = None
        self.terrain = None
        self.veg = None
        self.meshes = []
        self.roots = {}
        self.ignore = []
        self.grounds = []
        self.cells = []
        self.cell_index = 0
        self.cell_cursor = 0
        self.collision_index = 0
        self.saved_collision = []
        self.collision_disabled = False
        self.orig_camera = None
        self.orig_rotation = None
        self.phase = "wait_load"
        self.handle = None
        self.load_ticks = 0
        self.wait_ticks = 0
        self.retry_pass = False
        self.moved = 0
        self.already = 0
        self.failed = 0
        self.pending_save = []
        self.apply_index = 0
        self.verify_index = 0
        self.verify_ok = 0
        self.verify_checked = 0
        self.failed_labels = []
        self.busy = False
        self.verify_indices = []

    def start(self):
        open(STATUS, "w", encoding="utf-8").write("")
        log("begin crash-safe terrain traces")
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def collect_scene(self):
        self.world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
        self.georef = None
        self.terrain = None
        self.veg = None
        self.meshes = []
        self.roots = {}
        self.ignore = []
        for actor in actors:
            try:
                cls = actor.get_class().get_name()
                label = actor.get_actor_label() or ""
            except Exception:
                continue
            if cls == "CesiumGeoreference":
                self.georef = actor
            elif cls == "Cesium3DTileset" and "Terrain" in label:
                self.terrain = actor
            elif cls == "Cesium3DTileset":
                self.ignore.append(actor)
            elif "CVVegetation" in cls:
                self.veg = actor
            elif label.startswith("Shape") and label.endswith("_Root"):
                self.roots[label] = actor
            elif label.startswith("Shape") and cls == "StaticMeshActor":
                self.meshes.append(actor)
        self.meshes.sort(key=lambda a: a.get_actor_label() or "")
        return len(self.meshes), len(self.roots)

    def set_camera_over(self, x, y, z):
        cam = unreal.Vector(x, y, z + CAMERA_LIFT)
        look_at = unreal.Vector(x, y, z)
        rot = unreal.MathLibrary.find_look_at_rotation(cam, look_at)
        unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, rot)

    def restore_camera(self):
        if self.orig_camera is None or self.orig_rotation is None:
            return
        try:
            unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(
                self.orig_camera, self.orig_rotation
            )
        except Exception as exc:
            log("restore_camera %s" % exc)

    def disable_collision_batch(self):
        end = min(len(self.meshes), self.collision_index + COLLISION_PER_TICK)
        for actor in self.meshes[self.collision_index:end]:
            try:
                comps = actor.get_components_by_class(unreal.PrimitiveComponent)
            except Exception:
                comps = []
            for comp in comps:
                try:
                    old = comp.get_collision_enabled()
                except Exception:
                    continue
                self.saved_collision.append((comp, old))
                try:
                    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                except Exception:
                    pass
        self.collision_index = end
        if self.collision_index >= len(self.meshes):
            self.collision_disabled = True
            return True
        return False

    def restore_collision_batch(self):
        end = min(len(self.saved_collision), self.collision_index + COLLISION_PER_TICK)
        for comp, old in self.saved_collision[self.collision_index:end]:
            try:
                comp.set_collision_enabled(old)
            except Exception:
                pass
        self.collision_index = end
        if self.collision_index >= len(self.saved_collision):
            self.collision_disabled = False
            return True
        return False

    def restore_collision_now(self):
        for comp, old in self.saved_collision:
            try:
                comp.set_collision_enabled(old)
            except Exception:
                pass
        self.collision_disabled = False

    def clear_shape_dirty(self):
        cleared = 0
        failed = 0
        actors = list(self.meshes)
        actors.extend(self.roots.values())
        for actor in actors:
            try:
                actor.get_package().set_dirty_flag(False)
                cleared += 1
            except Exception:
                failed += 1
        log("clear_dirty cleared %d failed %d" % (cleared, failed))

    def terrain_z_at(self, actor):
        loc = actor.get_actor_location()
        origin, extent = actor.get_actor_bounds(False)
        bottom = origin.z - extent.z
        start = unreal.Vector(loc.x, loc.y, bottom + 120000.0)
        end = unreal.Vector(loc.x, loc.y, bottom - 120000.0)
        hits = None
        try:
            hits = unreal.SystemLibrary.line_trace_multi(
                self.world,
                start,
                end,
                unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                True,
                self.ignore,
                unreal.DrawDebugTrace.NONE,
                True,
            )
        except Exception:
            hits = None
        if hits:
            for hit in hits:
                blocking, impact, hit_actor = parse_hit(hit)
                if not blocking or impact is None or hit_actor is None:
                    continue
                if hit_actor == self.terrain:
                    return impact.z
                label = ""
                try:
                    label = hit_actor.get_actor_label() or ""
                except Exception:
                    label = ""
                if "Terrain" in label:
                    return impact.z
        hit = unreal.SystemLibrary.line_trace_single(
            self.world,
            start,
            end,
            unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
            True,
            self.ignore,
            unreal.DrawDebugTrace.NONE,
            True,
        )
        blocking, impact, hit_actor = parse_hit(hit)
        if not blocking or impact is None or hit_actor is None:
            return None
        if hit_actor == self.terrain:
            return impact.z
        try:
            label = hit_actor.get_actor_label() or ""
        except Exception:
            label = ""
        if "Terrain" in label:
            return impact.z
        return None

    def build_cells(self, indices=None):
        if indices is None:
            indices = list(range(len(self.meshes)))
        buckets = {}
        for index in indices:
            loc = self.meshes[index].get_actor_location()
            key = (int(loc.x // CELL), int(loc.y // CELL))
            buckets.setdefault(key, []).append(index)
        cam = None
        try:
            cam, _rot = unreal.get_editor_subsystem(
                unreal.UnrealEditorSubsystem
            ).get_level_viewport_camera_info()
        except Exception:
            cam = None
        cells = []
        for _key, cell_indices in buckets.items():
            sx = sy = sz = 0.0
            for index in cell_indices:
                loc = self.meshes[index].get_actor_location()
                sx += loc.x
                sy += loc.y
                sz += loc.z
            count = float(len(cell_indices))
            cx, cy, cz = sx / count, sy / count, sz / count
            dist = 0.0
            if cam is not None:
                dist = (cx - cam.x) ** 2 + (cy - cam.y) ** 2
            cells.append((dist, cx, cy, cz, cell_indices))
        cells.sort(key=lambda item: item[0])
        self.cells = cells
        log("cells %d buildings %d" % (len(self.cells), len(indices)))

    def current_cell(self):
        return self.cells[self.cell_index]

    def cell_probe_ready(self):
        _dist, _cx, _cy, _cz, indices = self.current_cell()
        probes = [indices[0], indices[len(indices) // 2], indices[-1]]
        hits = 0
        for index in probes:
            if self.terrain_z_at(self.meshes[index]) is not None:
                hits += 1
        needed = 1 if len(indices) < 4 else 2
        return hits >= needed, hits, len(probes)

    def sample_cell_batch(self):
        _dist, _cx, _cy, _cz, indices = self.current_cell()
        end = min(len(indices), self.cell_cursor + SAMPLE_PER_TICK)
        for offset in range(self.cell_cursor, end):
            index = indices[offset]
            if self.grounds[index] is not None:
                continue
            ground_z = self.terrain_z_at(self.meshes[index])
            if ground_z is not None:
                self.grounds[index] = ground_z
        self.cell_cursor = end
        return self.cell_cursor >= len(indices)

    def remaining_misses(self):
        return [i for i, ground in enumerate(self.grounds) if ground is None]

    def write_ground_cache(self):
        payload = {}
        for index, actor in enumerate(self.meshes):
            ground = self.grounds[index]
            if ground is None:
                continue
            payload[actor.get_actor_label() or str(index)] = ground
        with open(GROUND_CACHE, "w", encoding="utf-8") as handle:
            json.dump(payload, handle)
        log("ground_cache %d" % len(payload))

    def load_ground_cache(self):
        if not os.path.isfile(GROUND_CACHE):
            return False
        try:
            with open(GROUND_CACHE, "r", encoding="utf-8") as handle:
                payload = json.load(handle)
        except Exception as exc:
            log("ground_cache_read %s" % exc)
            return False
        if not isinstance(payload, dict) or len(payload) < 6400:
            log("ground_cache incomplete %s" % (len(payload) if isinstance(payload, dict) else "bad"))
            return False
        hits = 0
        self.grounds = [None] * len(self.meshes)
        for index, actor in enumerate(self.meshes):
            label = actor.get_actor_label() or ""
            if label in payload:
                self.grounds[index] = float(payload[label])
                hits += 1
        log("ground_cache loaded %d/%d" % (hits, len(self.meshes)))
        return hits >= 6400

    def save_pending(self):
        if not self.pending_save:
            return
        packages = []
        seen = set()
        for actor in self.pending_save:
            try:
                package = actor.get_package()
                name = package.get_name()
            except Exception:
                continue
            if name in seen:
                continue
            seen.add(name)
            packages.append(package)
        saved = False
        try:
            saved = bool(unreal.EditorLoadingAndSavingUtils.save_packages(packages, False))
        except Exception as exc:
            log("save_packages %s" % exc)
        log("saved packages %d ok=%s moved %d" % (len(packages), saved, self.moved))
        self.pending_save = []

    def apply_one(self, actor, ground_z):
        loc = actor.get_actor_location()
        origin, extent = actor.get_actor_bounds(False)
        bottom = origin.z - extent.z
        delta = ground_z - bottom
        if abs(delta) < 1.0:
            self.already += 1
            return
        root = self.roots.get((actor.get_actor_label() or "") + "_Root")
        attached = False
        if root:
            try:
                attached = actor.get_attach_parent_actor() == root
            except Exception:
                attached = False
        if attached:
            root_loc = root.get_actor_location()
            root.set_actor_location(
                unreal.Vector(root_loc.x, root_loc.y, root_loc.z + delta), False, True
            )
            self.pending_save.append(root)
            self.pending_save.append(actor)
        else:
            actor.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z + delta), False, True)
            self.pending_save.append(actor)
            if root:
                root_loc = root.get_actor_location()
                root.set_actor_location(
                    unreal.Vector(root_loc.x, root_loc.y, root_loc.z + delta), False, True
                )
                self.pending_save.append(root)
        self.moved += 1

    def finish(self, message):
        if self.collision_disabled:
            self.restore_collision_now()
        self.restore_camera()
        log(message)
        self.phase = "done"
        if self.handle is not None:
            try:
                unreal.unregister_slate_post_tick_callback(self.handle)
            except Exception:
                pass
            self.handle = None

    def begin_retry_or_apply(self):
        misses = self.remaining_misses()
        log("sample_done hits %d miss %d retry %s" % (
            len(self.meshes) - len(misses), len(misses), self.retry_pass
        ))
        if misses and not self.retry_pass:
            self.retry_pass = True
            self.build_cells(misses)
            self.cell_index = 0
            self.cell_cursor = 0
            self.phase = "cell_move"
            log("retry_cells %d miss %d" % (len(self.cells), len(misses)))
            return
        self.write_ground_cache()
        self.phase = "restore_collision"
        self.collision_index = 0
        log("restore_collision begin")

    def tick(self, dt):
        if self.busy or self.phase == "done":
            return
        self.busy = True
        try:
            self._tick(dt)
        except Exception as exc:
            log("tick_error %s phase %s" % (exc, self.phase))
            self.finish("READY failed %s" % exc)
        finally:
            self.busy = False

    def _tick(self, dt):
        if self.phase == "wait_load":
            self.load_ticks += 1
            try:
                mesh_count, root_count = self.collect_scene()
            except Exception as exc:
                if self.load_ticks % 120 == 0:
                    log("wait_load %s" % exc)
                return
            if mesh_count >= 6500 and self.terrain and self.georef:
                try:
                    self.orig_camera, self.orig_rotation = unreal.get_editor_subsystem(
                        unreal.UnrealEditorSubsystem
                    ).get_level_viewport_camera_info()
                except Exception:
                    self.orig_camera = None
                    self.orig_rotation = None
                if self.veg:
                    try:
                        self.veg.ensure_height_source_physics_meshes()
                        log("ensure_physics ok")
                    except Exception as exc:
                        log("ensure_physics %s" % exc)
                try:
                    if hasattr(self.terrain, "set_create_physics_meshes"):
                        self.terrain.set_create_physics_meshes(True)
                    else:
                        self.terrain.call_method("SetCreatePhysicsMeshes", (True,))
                except Exception as exc:
                    log("terrain_physics %s" % exc)
                log("loaded meshes %d roots %d" % (mesh_count, root_count))
                if self.load_ground_cache():
                    self.phase = "apply"
                    self.apply_index = 0
                    log("apply begin from cache")
                    return
                self.grounds = [None] * len(self.meshes)
                self.phase = "disable_collision"
                self.collision_index = 0
                self.saved_collision = []
                log("disable_collision begin")
                return
            if self.load_ticks > LOAD_WAIT_TICKS:
                self.finish("READY failed buildings not loaded meshes %d" % mesh_count)
            elif self.load_ticks % 300 == 0:
                log("waiting_load meshes %d" % mesh_count)
            return

        if self.phase == "disable_collision":
            if self.disable_collision_batch():
                log("disable_collision done comps %d" % len(self.saved_collision))
                self.build_cells()
                self.cell_index = 0
                self.phase = "cell_move"
            return

        if self.phase == "restore_collision":
            if self.restore_collision_batch():
                log("restore_collision done")
                self.clear_shape_dirty()
                self.phase = "apply"
                self.apply_index = 0
                log("apply begin")
            return

        if self.phase == "cell_move":
            if self.cell_index >= len(self.cells):
                self.begin_retry_or_apply()
                return
            _dist, cx, cy, cz, indices = self.current_cell()
            try:
                self.set_camera_over(cx, cy, cz)
            except Exception as exc:
                log("camera_move %s" % exc)
            self.wait_ticks = 0
            self.cell_cursor = 0
            self.phase = "cell_wait"
            if self.cell_index % 10 == 0 or self.cell_index + 1 == len(self.cells):
                log("cell_move %d/%d buildings %d" % (
                    self.cell_index + 1, len(self.cells), len(indices)
                ))
            return

        if self.phase == "cell_wait":
            self.wait_ticks += 1
            ready, hits, probes = self.cell_probe_ready()
            limit = RETRY_WAIT_TICKS if self.retry_pass else WAIT_MAX_TICKS
            if ready and self.wait_ticks >= WAIT_MIN_TICKS:
                self.phase = "cell_sample"
                return
            if self.wait_ticks >= limit:
                log("cell_timeout %d/%d probe_hits %d/%d" % (
                    self.cell_index + 1, len(self.cells), hits, probes
                ))
                self.phase = "cell_sample"
            elif self.wait_ticks % 120 == 0:
                log("cell_wait %d/%d ticks %d probe_hits %d/%d" % (
                    self.cell_index + 1, len(self.cells), self.wait_ticks, hits, probes
                ))
            return

        if self.phase == "cell_sample":
            if self.sample_cell_batch():
                self.cell_index += 1
                self.phase = "cell_move"
            return

        if self.phase == "apply":
            end = min(len(self.meshes), self.apply_index + APPLY_PER_TICK)
            for index in range(self.apply_index, end):
                ground_z = self.grounds[index]
                actor = self.meshes[index]
                if ground_z is None:
                    self.failed += 1
                    if len(self.failed_labels) < 16:
                        self.failed_labels.append(actor.get_actor_label() or "")
                    continue
                self.apply_one(actor, ground_z)
            self.apply_index = end
            if len(self.pending_save) >= SAVE_EVERY:
                self.save_pending()
            if self.apply_index % 200 < APPLY_PER_TICK or self.apply_index >= len(self.meshes):
                log("apply_progress %d/%d moved %d already %d failed %d" % (
                    self.apply_index, len(self.meshes), self.moved, self.already, self.failed
                ))
            if self.apply_index >= len(self.meshes):
                self.save_pending()
                self.phase = "verify_disable"
                self.collision_index = 0
                self.saved_collision = []
                log("verify begin")
            return

        if self.phase == "verify_disable":
            if self.disable_collision_batch():
                step = max(1, len(self.meshes) // VERIFY_COUNT)
                self.verify_indices = list(range(0, len(self.meshes), step))[:VERIFY_COUNT]
                self.verify_index = 0
                self.phase = "verify_move"
            return

        if self.phase == "verify_move":
            if self.verify_index >= len(self.verify_indices):
                bottoms = []
                for actor in self.meshes:
                    origin, extent = actor.get_actor_bounds(False)
                    bottoms.append(origin.z - extent.z)
                if bottoms:
                    log("after_bottom_z %.1f..%.1f" % (min(bottoms), max(bottoms)))
                for label in self.failed_labels:
                    log("failed %s" % label)
                log("verify_ok %d/%d" % (self.verify_ok, self.verify_checked))
                self.phase = "verify_restore"
                self.collision_index = 0
                return
            actor = self.meshes[self.verify_indices[self.verify_index]]
            loc = actor.get_actor_location()
            try:
                self.set_camera_over(loc.x, loc.y, loc.z)
            except Exception as exc:
                log("verify_camera %s" % exc)
            self.wait_ticks = 0
            self.phase = "verify_wait"
            return

        if self.phase == "verify_wait":
            self.wait_ticks += 1
            actor = self.meshes[self.verify_indices[self.verify_index]]
            ground_z = self.terrain_z_at(actor)
            if ground_z is None and self.wait_ticks < WAIT_MAX_TICKS:
                return
            origin, extent = actor.get_actor_bounds(False)
            bottom = origin.z - extent.z
            if ground_z is None:
                log("verify_miss %s bottom %.1f" % (actor.get_actor_label(), bottom))
            else:
                self.verify_checked += 1
                err = bottom - ground_z
                if abs(err) <= FIT_TOLERANCE_CM:
                    self.verify_ok += 1
                log("verify %s bottom %.1f terrain %.1f err %.1f" % (
                    actor.get_actor_label(), bottom, ground_z, err
                ))
            self.verify_index += 1
            self.phase = "verify_move"
            return

        if self.phase == "verify_restore":
            if self.restore_collision_batch():
                self.clear_shape_dirty()
                self.finish(
                    "READY moved %d already %d failed %d verify %d/%d"
                    % (self.moved, self.already, self.failed, self.verify_ok, self.verify_checked)
                )
            return


JOB = SnapJob()
unreal._snap_buildings_job = JOB
JOB.start()
