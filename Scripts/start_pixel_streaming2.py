# -*- coding: utf-8 -*-
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\pixel_streaming_start_status2.txt"
open(STATUS, "w", encoding="utf-8").write("")

def log(msg):
    unreal.log("PS_START2 " + str(msg))
    open(STATUS, "a", encoding="utf-8").write(str(msg) + "\n")

# Inspect PixelStreamingBlueprints
bp = unreal.PixelStreamingBlueprints
log("bp methods: " + ",".join([m for m in dir(bp) if not m.startswith("_")][:100]))

# Inspect streamer component static helpers
sc = unreal.PixelStreamingStreamerComponent
log("sc methods: " + ",".join([m for m in dir(sc) if not m.startswith("_")][:100]))

# Try get streamers async action
try:
    log("AsyncAction_GetStreamers " + ",".join([m for m in dir(unreal.AsyncAction_GetStreamers) if not m.startswith("_")][:50]))
except Exception as exc:
    log("async " + str(exc))

# Try creating a temporary streamer actor and start
try:
    subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = subsystem.spawn_actor_from_class(unreal.Actor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    actor.set_actor_label("PS_TempStreamerHost")
    comp = actor.add_component_by_class(unreal.PixelStreamingStreamerComponent, False, unreal.Transform(), False)
    log("spawned component " + str(comp))
    # set url / start
    for name in ("set_signalling_server_url", "set_stream_url", "start_streaming", "start"):
        fn = getattr(comp, name, None)
        if callable(fn):
            log("comp has " + name)
    props = []
    try:
        for p in comp.get_editor_property.__func__.__code__.co_varnames:
            pass
    except Exception:
        pass
    # try common properties
    for prop in ("signalling_server_url", "streamer_id", "url", "stream_url"):
        try:
            val = comp.get_editor_property(prop)
            log("prop %s=%s" % (prop, val))
        except Exception as exc:
            log("prop %s fail %s" % (prop, exc))
    try:
        comp.set_editor_property("signalling_server_url", "ws://127.0.0.1:8889")
        log("set signalling_server_url")
    except Exception as exc:
        log("set url fail " + str(exc))
    try:
        if hasattr(comp, "start_streaming"):
            comp.start_streaming()
            log("start_streaming called")
        else:
            # try blueprints helper
            for m in ("start_streaming", "start_streaming_with_id"):
                fn = getattr(bp, m, None)
                if callable(fn):
                    try:
                        fn()
                        log("bp." + m)
                    except TypeError:
                        try:
                            fn("Editor")
                            log("bp.%s(Editor)" % m)
                        except Exception as exc2:
                            log("bp.%s err %s" % (m, exc2))
    except Exception as exc:
        log("start fail " + str(exc))
except Exception as exc:
    log("spawn fail " + str(exc))

# Try invoking UI command via editor scripting if available
try:
    # Unreal Editor Utility: execute console to dump commands
    unreal.SystemLibrary.execute_console_command(None, "PixelStreaming.StartStreaming 1")
    log("StartStreaming 1")
except Exception as exc:
    log(str(exc))

log("DONE")
