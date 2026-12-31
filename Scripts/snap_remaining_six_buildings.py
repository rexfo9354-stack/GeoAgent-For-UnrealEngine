# -*- coding: utf-8 -*-
"""Snap the six buildings that still have no terrain sample."""
import json
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\snap_remaining_six_buildings.txt"
CACHE = r"D:\UrealEngie\gameBaseFatapro\Saved\snap_building_grounds.json"
LABELS = [
    "Shape_11546",
    "Shape_11551",
    "Shape_11553",
    "Shape_11554",
    "Shape_11555",
    "Shape_11556",
]
WAIT_TICKS = 600
CAMERA_LIFT = 90000.0


def log(msg):
    unreal.log("SNAP_SIX " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def parse_hit(hit):
    if hit is None:
        return False, None, None
    data = hit.to_tuple()
    return bool(data[0]), data[5], data[9]


class Job(object):
    def __init__(self):
        self.world = None
        self.terrain = None
        self.veg = None
        self.meshes = {}
        self.roots = {}
        self.google = []
        self.saved = []
        self.index = 0
        self.wait = 0
        self.phase = "load"
        self.handle = None
        self.moved = 0
        self.failed = []
        self.cache = {}
        self.load_ticks = 0

    def start(self):
        open(STATUS, "w", encoding="utf-8").write("")
        log("begin")
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def collect(self):
        self.world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
        self.meshes = {}
        self.roots = {}
        self.google = []
        self.terrain = None
        self.veg = None
        shape_meshes = 0
        for actor in actors:
            cls = actor.get_class().get_name()
            label = actor.get_actor_label() or ""
            if cls == "Cesium3DTileset" and "Terrain" in label:
                self.terrain = actor
            elif cls == "Cesium3DTileset":
                self.google.append(actor)
            elif "CVVegetation" in cls:
                self.veg = actor
            elif label.startswith("Shape") and label.endswith("_Root"):
                self.roots[label] = actor
            elif label.startswith("Shape") and cls == "StaticMeshActor":
                shape_meshes += 1
                if label in LABELS:
                    self.meshes[label] = actor
        return shape_meshes

    def disable_collision(self):
        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
        self.saved = []
        for actor in actors:
            label = actor.get_actor_label() or ""
            if not label.startswith("Shape") or actor.get_class().get_name() != "StaticMeshActor":
                continue
            for comp in actor.get_components_by_class(unreal.PrimitiveComponent):
                try:
                    old = comp.get_collision_enabled()
                    self.saved.append((comp, old))
                    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                except Exception:
                    pass

    def restore_collision(self):
        for comp, old in self.saved:
            try:
                comp.set_collision_enabled(old)
            except Exception:
                pass

    def bottom_z(self, actor):
        origin, extent = actor.get_actor_bounds(False)
        return origin.z - extent.z

    def sample(self, actor):
        loc = actor.get_actor_location()
        bottom = self.bottom_z(actor)
        offsets = [(0.0, 0.0), (200.0, 0.0), (-200.0, 0.0), (0.0, 200.0), (0.0, -200.0)]
        for dx, dy in offsets:
            start = unreal.Vector(loc.x + dx, loc.y + dy, bottom + 120000.0)
            end = unreal.Vector(loc.x + dx, loc.y + dy, bottom - 120000.0)
            hit = unreal.SystemLibrary.line_trace_single(
                self.world, start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                True, self.google, unreal.DrawDebugTrace.NONE, True
            )
            blocking, impact, hit_actor = parse_hit(hit)
            if not blocking or impact is None or hit_actor is None:
                continue
            if hit_actor == self.terrain:
                return impact.z, "trace"
            try:
                label = hit_actor.get_actor_label() or ""
            except Exception:
                label = ""
            if "Terrain" in label:
                return impact.z, "trace"
        if self.veg:
            try:
                ground = self.veg.sample_ground_at_world(unreal.Vector(loc.x, loc.y, bottom))
                if ground is not None:
                    return ground.z, "veg"
            except Exception:
                pass
        return None, ""

    def move_to_ground(self, mesh, ground_z):
        bottom = self.bottom_z(mesh)
        delta = ground_z - bottom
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
        if root and not attached:
            root_loc = root.get_actor_location()
            root.set_actor_location(
                unreal.Vector(root_loc.x, root_loc.y, root_loc.z + delta), False, True
            )
        self.moved += 1

    def save_actors(self, actors):
        packages = []
        seen = set()
        for actor in actors:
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

    def finish(self, message):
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
        try:
            self.step()
        except Exception as exc:
            log("error %s" % exc)
            self.finish("READY failed %s" % exc)

    def step(self):
        if self.phase == "done":
            return
        if self.phase == "load":
            self.load_ticks += 1
            count = self.collect()
            if count < 6500 or len(self.meshes) < 6 or not self.terrain:
                if self.load_ticks > 1800:
                    self.finish("READY failed load meshes %d found %d" % (count, len(self.meshes)))
                return
            if os_cache_exists():
                with open(CACHE, "r", encoding="utf-8") as handle:
                    self.cache = json.load(handle)
            self.disable_collision()
            log("ready targets %d" % len(self.meshes))
            self.phase = "move"
            return
        if self.phase == "move":
            if self.index >= len(LABELS):
                self.phase = "save"
                return
            actor = self.meshes[LABELS[self.index]]
            loc = actor.get_actor_location()
            cam = unreal.Vector(loc.x, loc.y, loc.z + CAMERA_LIFT)
            rot = unreal.MathLibrary.find_look_at_rotation(cam, loc)
            unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, rot)
            log("camera %s %.1f,%.1f,%.1f" % (LABELS[self.index], loc.x, loc.y, loc.z))
            self.wait = 0
            self.phase = "wait"
            return
        if self.phase == "wait":
            self.wait += 1
            label = LABELS[self.index]
            actor = self.meshes[label]
            ground, source = self.sample(actor)
            if ground is None and self.wait < WAIT_TICKS:
                return
            if ground is None:
                self.failed.append(label)
                log("failed %s bottom %.1f" % (label, self.bottom_z(actor)))
            else:
                self.move_to_ground(actor, ground)
                self.cache[label] = ground
                log("snapped %s bottom %.1f ground %.1f via %s" % (
                    label, self.bottom_z(actor), ground, source
                ))
            self.index += 1
            self.phase = "move"
            return
        if self.phase == "save":
            actors = []
            for label in LABELS:
                mesh = self.meshes.get(label)
                actors.append(mesh)
                actors.append(self.roots.get(label + "_Root"))
            self.save_actors(actors)
            with open(CACHE, "w", encoding="utf-8") as handle:
                json.dump(self.cache, handle)
            self.finish("READY moved %d failed %d" % (self.moved, len(self.failed)))


def os_cache_exists():
    import os
    return os.path.isfile(CACHE)


JOB = Job()
unreal._snap_remaining_six = JOB
JOB.start()
