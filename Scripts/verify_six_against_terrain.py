# -*- coding: utf-8 -*-
"""Re-sample Cesium World Terrain under the six retried buildings."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\verify_six_against_terrain.txt"
LABELS = [
    "Shape_11546",
    "Shape_11551",
    "Shape_11553",
    "Shape_11554",
    "Shape_11555",
    "Shape_11556",
]
WAIT_TICKS = 480


def log(msg):
    unreal.log("SIX_TERR " + str(msg))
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


class Job(object):
    def __init__(self):
        self.phase = "load"
        self.index = 0
        self.wait = 0
        self.handle = None
        self.world = None
        self.terrain = None
        self.meshes = {}
        self.saved = []
        self.load_ticks = 0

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

    def tick(self, dt):
        try:
            self.step()
        except Exception as exc:
            log("error %s" % exc)
            self.finish()

    def step(self):
        if self.phase == "load":
            self.load_ticks += 1
            actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
            self.meshes = {}
            self.terrain = None
            count = 0
            for actor in actors:
                label = actor.get_actor_label() or ""
                cls = actor.get_class().get_name()
                if cls == "Cesium3DTileset" and "Terrain" in label:
                    self.terrain = actor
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
            if count < 6500 or len(self.meshes) < 6 or not self.terrain:
                if self.load_ticks > 1200:
                    log("load failed")
                    self.finish()
                return
            self.world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            self.phase = "move"
            return
        if self.phase == "move":
            if self.index >= len(LABELS):
                self.finish()
                return
            actor = self.meshes[LABELS[self.index]]
            loc = actor.get_actor_location()
            cam = unreal.Vector(loc.x, loc.y, loc.z + 90000.0)
            rot = unreal.MathLibrary.find_look_at_rotation(cam, loc)
            unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, rot)
            self.wait = 0
            self.phase = "wait"
            return
        if self.phase == "wait":
            self.wait += 1
            label = LABELS[self.index]
            actor = self.meshes[label]
            loc = actor.get_actor_location()
            origin, extent = actor.get_actor_bounds(False)
            bottom = origin.z - extent.z
            start = unreal.Vector(loc.x, loc.y, bottom + 150000.0)
            end = unreal.Vector(loc.x, loc.y, bottom - 150000.0)
            hit = unreal.SystemLibrary.line_trace_single(
                self.world, start, end, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                True, [], unreal.DrawDebugTrace.NONE, True
            )
            blocking, impact, hit_label = parse_hit(hit)
            terrain_z = None
            if blocking and impact is not None and "Terrain" in hit_label:
                terrain_z = impact.z
            if terrain_z is None and self.wait < WAIT_TICKS:
                return
            if terrain_z is None:
                log("miss %s bottom %.1f hit=%s" % (label, bottom, hit_label))
            else:
                log("hit %s bottom %.1f terrain %.1f err %.1f actor %s" % (
                    label, bottom, terrain_z, bottom - terrain_z, hit_label
                ))
            self.index += 1
            self.phase = "move"


JOB = Job()
unreal._verify_six_terrain = JOB
JOB.start()
