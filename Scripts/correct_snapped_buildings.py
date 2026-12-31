# -*- coding: utf-8 -*-
"""Correct snapped buildings after attached meshes were moved twice.

Roots already hold the sampled terrain height. Attached meshes received an
extra identical offset. This places every cached building bottom on the
sampled terrain Z, then retries the six buildings that missed sampling.
"""
import json
import os

import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\correct_snapped_buildings.txt"
CACHE = r"D:\UrealEngie\gameBaseFatapro\Saved\snap_building_grounds.json"
APPLY_PER_TICK = 30
SAVE_EVERY = 200
WAIT_TICKS = 180
CAMERA_LIFT = 90000.0
FIT_TOLERANCE_CM = 50.0


def log(msg):
    unreal.log("SNAP_FIX " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def parse_hit(hit):
    if hit is None:
        return False, None, None
    data = hit.to_tuple()
    return bool(data[0]), data[5], data[9]


class FixJob(object):
    def __init__(self):
        self.world = None
        self.terrain = None
        self.meshes = []
        self.roots = {}
        self.cache = {}
        self.google = []
        self.saved_collision = []
        self.collision_disabled = False
        self.phase = "load"
        self.index = 0
        self.moved = 0
        self.already = 0
        self.failed = 0
        self.pending = []
        self.misses = []
        self.miss_index = 0
        self.wait = 0
        self.verify_indices = []
        self.verify_index = 0
        self.verify_ok = 0
        self.verify_checked = 0
        self.handle = None
        self.busy = False
        self.load_ticks = 0

    def start(self):
        open(STATUS, "w", encoding="utf-8").write("")
        log("begin")
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def collect(self):
        self.world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
        self.meshes = []
        self.roots = {}
        self.google = []
        self.terrain = None
        for actor in actors:
            cls = actor.get_class().get_name()
            label = actor.get_actor_label() or ""
            if cls == "Cesium3DTileset" and "Terrain" in label:
                self.terrain = actor
            elif cls == "Cesium3DTileset":
                self.google.append(actor)
            elif label.startswith("Shape") and label.endswith("_Root"):
                self.roots[label] = actor
            elif label.startswith("Shape") and cls == "StaticMeshActor":
                self.meshes.append(actor)
        self.meshes.sort(key=lambda a: a.get_actor_label() or "")
        return len(self.meshes)

    def bottom_z(self, actor):
        origin, extent = actor.get_actor_bounds(False)
        return origin.z - extent.z

    def attached_root(self, mesh):
        label = mesh.get_actor_label() or ""
        root = self.roots.get(label + "_Root")
        if not root:
            return None
        try:
            parent = mesh.get_attach_parent_actor()
        except Exception:
            parent = None
        if parent == root:
            return root
        return None

    def move_to_ground(self, mesh, ground_z):
        bottom = self.bottom_z(mesh)
        delta = ground_z - bottom
        if abs(delta) < 1.0:
            self.already += 1
            return
        root = self.attached_root(mesh)
        if root:
            loc = root.get_actor_location()
            root.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z + delta), False, True)
            self.pending.append(root)
            self.pending.append(mesh)
        else:
            loc = mesh.get_actor_location()
            mesh.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z + delta), False, True)
            self.pending.append(mesh)
            loose_root = self.roots.get((mesh.get_actor_label() or "") + "_Root")
            if loose_root:
                root_loc = loose_root.get_actor_location()
                loose_root.set_actor_location(
                    unreal.Vector(root_loc.x, root_loc.y, root_loc.z + delta), False, True
                )
                self.pending.append(loose_root)
        self.moved += 1

    def save_pending(self):
        if not self.pending:
            return
        packages = []
        seen = set()
        for actor in self.pending:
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
        self.pending = []

    def disable_collision(self):
        self.saved_collision = []
        for actor in self.meshes:
            try:
                comps = actor.get_components_by_class(unreal.PrimitiveComponent)
            except Exception:
                comps = []
            for comp in comps:
                try:
                    old = comp.get_collision_enabled()
                    self.saved_collision.append((comp, old))
                    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                except Exception:
                    pass
        self.collision_disabled = True

    def restore_collision(self):
        for comp, old in self.saved_collision:
            try:
                comp.set_collision_enabled(old)
            except Exception:
                pass
        self.collision_disabled = False

    def terrain_z_at(self, actor):
        loc = actor.get_actor_location()
        bottom = self.bottom_z(actor)
        start = unreal.Vector(loc.x, loc.y, bottom + 120000.0)
        end = unreal.Vector(loc.x, loc.y, bottom - 120000.0)
        hit = unreal.SystemLibrary.line_trace_single(
            self.world,
            start,
            end,
            unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
            True,
            self.google,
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

    def set_camera_over(self, actor):
        loc = actor.get_actor_location()
        cam = unreal.Vector(loc.x, loc.y, loc.z + CAMERA_LIFT)
        rot = unreal.MathLibrary.find_look_at_rotation(cam, loc)
        unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, rot)

    def finish(self, message):
        if self.collision_disabled:
            self.restore_collision()
        log(message)
        self.phase = "done"
        if self.handle is not None:
            try:
                unreal.unregister_slate_post_tick_callback(self.handle)
            except Exception:
                pass
            self.handle = None

    def tick(self, dt):
        if self.busy or self.phase == "done":
            return
        self.busy = True
        try:
            self.step()
        except Exception as exc:
            log("tick_error %s" % exc)
            self.finish("READY failed %s" % exc)
        finally:
            self.busy = False

    def step(self):
        if self.phase == "load":
            self.load_ticks += 1
            count = self.collect()
            if count < 6500 or not self.terrain:
                if self.load_ticks > 2400:
                    self.finish("READY failed load %d" % count)
                return
            with open(CACHE, "r", encoding="utf-8") as handle:
                self.cache = json.load(handle)
            log("loaded meshes %d cache %d" % (count, len(self.cache)))
            self.phase = "apply"
            self.index = 0
            return

        if self.phase == "apply":
            end = min(len(self.meshes), self.index + APPLY_PER_TICK)
            for mesh in self.meshes[self.index:end]:
                label = mesh.get_actor_label() or ""
                if label not in self.cache:
                    self.misses.append(mesh)
                    continue
                self.move_to_ground(mesh, float(self.cache[label]))
            self.index = end
            if len(self.pending) >= SAVE_EVERY:
                self.save_pending()
            if self.index % 600 < APPLY_PER_TICK or self.index >= len(self.meshes):
                log("apply_progress %d/%d moved %d already %d misses %d" % (
                    self.index, len(self.meshes), self.moved, self.already, len(self.misses)
                ))
            if self.index >= len(self.meshes):
                self.save_pending()
                self.phase = "miss_prepare"
                log("miss_retry %d" % len(self.misses))
            return

        if self.phase == "miss_prepare":
            if not self.misses:
                self.phase = "verify_prepare"
                return
            self.disable_collision()
            self.miss_index = 0
            self.phase = "miss_move"
            return

        if self.phase == "miss_move":
            if self.miss_index >= len(self.misses):
                self.save_pending()
                self.restore_collision()
                self.phase = "verify_prepare"
                return
            self.set_camera_over(self.misses[self.miss_index])
            self.wait = 0
            self.phase = "miss_wait"
            return

        if self.phase == "miss_wait":
            self.wait += 1
            mesh = self.misses[self.miss_index]
            ground = self.terrain_z_at(mesh)
            if ground is None and self.wait < WAIT_TICKS:
                return
            label = mesh.get_actor_label() or ""
            if ground is None:
                self.failed += 1
                log("miss_failed %s" % label)
            else:
                self.cache[label] = ground
                self.move_to_ground(mesh, ground)
                log("miss_snapped %s ground %.1f" % (label, ground))
            self.miss_index += 1
            self.phase = "miss_move"
            return

        if self.phase == "verify_prepare":
            mismatch = 0
            worst = 0.0
            bottoms = []
            for mesh in self.meshes:
                label = mesh.get_actor_label() or ""
                bottom = self.bottom_z(mesh)
                bottoms.append(bottom)
                if label not in self.cache:
                    continue
                err = abs(bottom - float(self.cache[label]))
                if err > FIT_TOLERANCE_CM:
                    mismatch += 1
                    if err > worst:
                        worst = err
            log("cache_fit mismatch %d worst %.1f" % (mismatch, worst))
            if bottoms:
                log("bottom_z %.1f..%.1f" % (min(bottoms), max(bottoms)))
            self.disable_collision()
            step = max(1, len(self.meshes) // 12)
            self.verify_indices = list(range(0, len(self.meshes), step))[:12]
            self.verify_index = 0
            self.phase = "verify_move"
            return

        if self.phase == "verify_move":
            if self.verify_index >= len(self.verify_indices):
                self.restore_collision()
                with open(CACHE, "w", encoding="utf-8") as handle:
                    json.dump(self.cache, handle)
                self.finish(
                    "READY moved %d already %d failed %d verify %d/%d"
                    % (self.moved, self.already, self.failed, self.verify_ok, self.verify_checked)
                )
                return
            self.set_camera_over(self.meshes[self.verify_indices[self.verify_index]])
            self.wait = 0
            self.phase = "verify_wait"
            return

        if self.phase == "verify_wait":
            self.wait += 1
            mesh = self.meshes[self.verify_indices[self.verify_index]]
            ground = self.terrain_z_at(mesh)
            if ground is None and self.wait < WAIT_TICKS:
                return
            bottom = self.bottom_z(mesh)
            label = mesh.get_actor_label() or ""
            if ground is None:
                log("verify_miss %s bottom %.1f" % (label, bottom))
            else:
                self.verify_checked += 1
                err = bottom - ground
                if abs(err) <= FIT_TOLERANCE_CM:
                    self.verify_ok += 1
                log("verify %s bottom %.1f terrain %.1f err %.1f" % (label, bottom, ground, err))
            self.verify_index += 1
            self.phase = "verify_move"
            return


JOB = FixJob()
unreal._correct_snapped_buildings = JOB
JOB.start()
