# -*- coding: utf-8 -*-
"""Check whether Cesium World Terrain collision can be traced in the editor."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_terrain_collision_ready.txt"


def log(msg):
    unreal.log("TERR_COLL " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def parse_hit(hit):
    if hit is None:
        return False, None, ""
    data = hit.to_tuple()
    actor = data[9]
    label = ""
    try:
        if actor:
            label = "%s/%s" % (actor.get_class().get_name(), actor.get_actor_label())
    except Exception:
        label = ""
    return bool(data[0]), data[5], label


class Probe(object):
    def __init__(self):
        self.phase = 0
        self.wait = 0
        self.world = None
        self.terrain = None
        self.veg = None
        self.meshes = []
        self.saved = []
        self.handle = None
        self.sample = None

    def start(self):
        open(STATUS, "w", encoding="utf-8").write("")
        log("begin")
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def finish(self):
        for comp, old in self.saved:
            try:
                comp.set_collision_enabled(old)
            except Exception:
                pass
        log("DONE")
        if self.handle is not None:
            try:
                unreal.unregister_slate_post_tick_callback(self.handle)
            except Exception:
                pass
            self.handle = None

    def colliding_count(self):
        coll = 0
        total = 0
        try:
            comps = self.terrain.get_components_by_class(unreal.PrimitiveComponent)
        except Exception as exc:
            log("terrain_comps %s" % exc)
            return 0, 0
        for comp in comps:
            total += 1
            try:
                if comp.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION:
                    coll += 1
            except Exception:
                pass
        return coll, total

    def trace_xy(self, tag, x, y, z):
        start = unreal.Vector(x, y, z + 120000.0)
        end = unreal.Vector(x, y, z - 120000.0)
        hit = unreal.SystemLibrary.line_trace_single(
            self.world, start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
            True, [], unreal.DrawDebugTrace.NONE, True
        )
        blocking, impact, label = parse_hit(hit)
        if blocking and impact is not None:
            log("%s hit z=%.1f %s" % (tag, impact.z, label))
        else:
            log("%s miss" % tag)

    def tick(self, dt):
        try:
            self.step()
        except Exception as exc:
            log("error %s" % exc)
            self.finish()

    def step(self):
        if self.phase == 0:
            self.wait += 1
            actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
            self.meshes = []
            self.terrain = None
            self.veg = None
            for actor in actors:
                cls = actor.get_class().get_name()
                label = actor.get_actor_label() or ""
                if cls == "Cesium3DTileset" and "Terrain" in label:
                    self.terrain = actor
                elif "CVVegetation" in cls:
                    self.veg = actor
                elif label.startswith("Shape") and cls == "StaticMeshActor":
                    self.meshes.append(actor)
            if len(self.meshes) < 6500 or not self.terrain:
                if self.wait > 2400:
                    log("READY failed load meshes %d" % len(self.meshes))
                    self.finish()
                return
            self.world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            cam, _rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
            log("meshes %d camera %.1f,%.1f,%.1f" % (len(self.meshes), cam.x, cam.y, cam.z))
            try:
                physics = self.terrain.get_editor_property("create_physics_meshes")
            except Exception as exc:
                physics = "err %s" % exc
            log("create_physics_meshes %s" % physics)
            coll, total = self.colliding_count()
            log("terrain_colliding %d/%d" % (coll, total))
            self.trace_xy("camera_asis", cam.x, cam.y, -24339.5)
            self.sample = sorted(self.meshes, key=lambda a: a.get_actor_label() or "")[len(self.meshes)//2]
            loc = self.sample.get_actor_location()
            log("sample %s %.1f,%.1f,%.1f" % (self.sample.get_actor_label(), loc.x, loc.y, loc.z))
            self.trace_xy("sample_asis", loc.x, loc.y, loc.z)
            self.phase = 1
            return
        if self.phase == 1:
            log("disable_begin")
            for actor in self.meshes:
                for comp in actor.get_components_by_class(unreal.PrimitiveComponent):
                    try:
                        old = comp.get_collision_enabled()
                    except Exception:
                        continue
                    self.saved.append((comp, old))
                    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            log("disable_done %d" % len(self.saved))
            cam, _rot = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_level_viewport_camera_info()
            self.trace_xy("camera_nocollision", cam.x, cam.y, -24339.5)
            loc = self.sample.get_actor_location()
            self.trace_xy("sample_nocollision", loc.x, loc.y, loc.z)
            if self.veg:
                try:
                    ground = self.veg.sample_ground_at_world(unreal.Vector(cam.x, cam.y, -24339.5))
                    log("veg_camera %s" % ground)
                except Exception as exc:
                    log("veg_camera %s" % exc)
                try:
                    ground = self.veg.sample_ground_at_world(loc)
                    log("veg_sample %s" % ground)
                except Exception as exc:
                    log("veg_sample %s" % exc)
            self.phase = 2
            self.wait = 0
            cam_loc = unreal.Vector(loc.x, loc.y, loc.z + 90000.0)
            rot = unreal.MathLibrary.find_look_at_rotation(cam_loc, loc)
            unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam_loc, rot)
            log("moved_camera_to_sample")
            return
        if self.phase == 2:
            self.wait += 1
            if self.wait not in (90, 300, 600):
                return
            coll, total = self.colliding_count()
            log("after_wait %d colliding %d/%d" % (self.wait, coll, total))
            loc = self.sample.get_actor_location()
            self.trace_xy("sample_wait_%d" % self.wait, loc.x, loc.y, loc.z)
            if self.veg:
                try:
                    ground = self.veg.sample_ground_at_world(loc)
                    log("veg_wait_%d %s" % (self.wait, ground))
                except Exception as exc:
                    log("veg_wait_%d %s" % (self.wait, exc))
            if self.wait >= 600:
                log("READY")
                self.finish()


PROBE = Probe()
unreal._terrain_collision_ready_probe = PROBE
PROBE.start()
