# -*- coding: utf-8 -*-
"""Snap six buildings to Cesium World Terrain, ignoring their own meshes and occluders."""
import json
import os
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\snap_six_ignore_occluders.txt"
CACHE = r"D:\UrealEngie\gameBaseFatapro\Saved\snap_building_grounds.json"
LABELS = [
    "Shape_11546",
    "Shape_11551",
    "Shape_11553",
    "Shape_11554",
    "Shape_11555",
    "Shape_11556",
]
WAIT_TICKS = 420


def log(msg):
    unreal.log("SNAP_SIX2 " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def parse_hit(hit):
    if hit is None:
        return False, None, None
    data = hit.to_tuple()
    return bool(data[0]), data[5], data[9]


class Job(object):
    def __init__(self):
        self.phase = "load"
        self.index = 0
        self.wait = 0
        self.handle = None
        self.world = None
        self.terrain = None
        self.meshes = {}
        self.roots = {}
        self.ignore = []
        self.saved = []
        self.cache = {}
        self.moved = 0
        self.failed = []
        self.load_ticks = 0
        self.busy = False
        self.finished = False

    def start(self):
        open(STATUS, "w", encoding="utf-8").write("")
        log("begin")
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def finish(self, message):
        if self.finished:
            return
        self.finished = True
        for comp, old in self.saved:
            try:
                comp.set_collision_enabled(old)
            except Exception:
                pass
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
            self.finish("READY failed %s" % exc)
        finally:
            self.busy = False

    def bottom_z(self, actor):
        origin, extent = actor.get_actor_bounds(False)
        return origin.z - extent.z

    def terrain_z(self, actor):
        loc = actor.get_actor_location()
        bottom = self.bottom_z(actor)
        start = unreal.Vector(loc.x, loc.y, max(bottom, 2000.0) + 200000.0)
        end = unreal.Vector(loc.x, loc.y, bottom - 200000.0)
        hits = unreal.SystemLibrary.line_trace_multi(
            self.world, start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
            True, self.ignore, unreal.DrawDebugTrace.NONE, True
        )
        blockers = []
        if hits:
            for hit in hits:
                blocking, impact, hit_actor = parse_hit(hit)
                if impact is None or hit_actor is None:
                    continue
                label = ""
                cls = ""
                try:
                    label = hit_actor.get_actor_label() or ""
                    cls = hit_actor.get_class().get_name()
                except Exception:
                    pass
                if hit_actor == self.terrain or "Terrain" in label:
                    return impact.z, "%s/%s" % (cls, label)
                if len(blockers) < 4:
                    blockers.append("%s/%s@%.1f" % (cls, label, impact.z))
        hit = unreal.SystemLibrary.line_trace_single(
            self.world, start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
            True, self.ignore, unreal.DrawDebugTrace.NONE, True
        )
        blocking, impact, hit_actor = parse_hit(hit)
        if blocking and impact is not None and hit_actor is not None:
            label = ""
            try:
                label = hit_actor.get_actor_label() or ""
            except Exception:
                label = ""
            if hit_actor == self.terrain or "Terrain" in label:
                return impact.z, label
            blockers.append(label)
        return None, ",".join(blockers)

    def move_to_ground(self, mesh, ground_z):
        delta = ground_z - self.bottom_z(mesh)
        if abs(delta) < 1.0:
            return
        label = mesh.get_actor_label() or ""
        root = self.roots.get(label + "_Root")
        attached = False
        if root:
            try:
                attached = mesh.get_attach_parent_actor() == root
            except Exception:
                attached = False
        target = root if attached else mesh
        loc = target.get_actor_location()
        target.set_actor_location(unreal.Vector(loc.x, loc.y, loc.z + delta), False, True)
        self.moved += 1

    def save_labels(self):
        packages = []
        seen = set()
        for label in LABELS:
            for actor in (self.meshes.get(label), self.roots.get(label + "_Root")):
                if not actor:
                    continue
                package = actor.get_package()
                name = package.get_name()
                if name in seen:
                    continue
                seen.add(name)
                packages.append(package)
        saved = bool(unreal.EditorLoadingAndSavingUtils.save_packages(packages, False))
        log("saved packages %d ok=%s" % (len(packages), saved))

    def step(self):
        if self.phase == "load":
            self.load_ticks += 1
            actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
            self.meshes = {}
            self.roots = {}
            self.ignore = []
            self.terrain = None
            count = 0
            for actor in actors:
                label = actor.get_actor_label() or ""
                cls = actor.get_class().get_name()
                if cls == "Cesium3DTileset" and "Terrain" in label:
                    self.terrain = actor
                elif cls == "Cesium3DTileset":
                    self.ignore.append(actor)
                elif label.startswith("Shape") and label.endswith("_Root"):
                    self.roots[label] = actor
                elif label.startswith("Shape") and cls == "StaticMeshActor":
                    count += 1
                    if label in LABELS:
                        self.meshes[label] = actor
                    for comp in actor.get_components_by_class(unreal.PrimitiveComponent):
                        try:
                            old = comp.get_collision_enabled()
                            self.saved.append((comp, old))
                            comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                        except Exception:
                            pass
                elif cls == "StaticMeshActor":
                    self.ignore.append(actor)
            if count < 6500 or len(self.meshes) < 6 or not self.terrain:
                if self.load_ticks > 1200:
                    self.finish("READY failed load")
                return
            self.world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            if os.path.isfile(CACHE):
                with open(CACHE, "r", encoding="utf-8") as handle:
                    self.cache = json.load(handle)
            log("loaded ignore %d" % len(self.ignore))
            self.phase = "move"
            return
        if self.phase == "move":
            if self.index >= len(LABELS):
                self.save_labels()
                with open(CACHE, "w", encoding="utf-8") as handle:
                    json.dump(self.cache, handle)
                self.finish("READY moved %d failed %d" % (self.moved, len(self.failed)))
                return
            actor = self.meshes[LABELS[self.index]]
            loc = actor.get_actor_location()
            cam = unreal.Vector(loc.x, loc.y, loc.z + 90000.0)
            rot = unreal.MathLibrary.find_look_at_rotation(cam, loc)
            unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, rot)
            log("camera %s" % LABELS[self.index])
            self.wait = 0
            self.phase = "wait"
            return
        if self.phase == "wait":
            self.wait += 1
            label = LABELS[self.index]
            actor = self.meshes[label]
            ground, info = self.terrain_z(actor)
            if ground is None and self.wait < WAIT_TICKS:
                return
            if ground is None:
                self.failed.append(label)
                log("failed %s bottom %.1f blockers %s" % (label, self.bottom_z(actor), info))
            else:
                before = self.bottom_z(actor)
                self.move_to_ground(actor, ground)
                self.cache[label] = ground
                log("snapped %s before %.1f after %.1f terrain %.1f %s" % (
                    label, before, self.bottom_z(actor), ground, info
                ))
            self.index += 1
            self.phase = "move"


JOB = Job()
unreal._snap_six_ignore_occluders = JOB
JOB.start()
