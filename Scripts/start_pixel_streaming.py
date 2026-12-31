# -*- coding: utf-8 -*-
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\pixel_streaming_start_status.txt"
URL = "ws://127.0.0.1:8889"
LABEL = "PS_EditorStreamerHost"


def log(msg):
    unreal.log("PS_START " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
unreal.SystemLibrary.execute_console_command(world, "PixelStreaming.Editor.UseRemoteSignallingServer 1")
unreal.SystemLibrary.execute_console_command(world, "PixelStreaming.Encoder.Codec H264")

# Inspect blueprints helpers
methods = [m for m in dir(unreal.PixelStreamingBlueprints) if not m.startswith("_")]
log("bp " + ",".join(methods))

subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
host = None
for actor in subsystem.get_all_level_actors():
    try:
        if (actor.get_actor_label() or "") == LABEL:
            host = actor
            break
    except Exception:
        pass
if host is None:
    host = subsystem.spawn_actor_from_class(unreal.Actor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    host.set_actor_label(LABEL)
    log("spawned host")
else:
    log("reuse host")

comp = None
try:
    comps = host.get_components_by_class(unreal.PixelStreamingStreamerComponent)
    if comps:
        comp = comps[0]
        log("found existing component")
except Exception as exc:
    log("get_components " + str(exc))

if comp is None:
    try:
        comp = unreal.new_object(unreal.PixelStreamingStreamerComponent, host, "PSStreamer")
        host.add_instance_component(comp)
        try:
            comp.register_component()
        except Exception as exc:
            log("register " + str(exc))
        log("created component via new_object")
    except Exception as exc:
        log("new_object fail " + str(exc))
        # try Scripting subsystem helpers
        try:
            usub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
            # some engines expose:
            if hasattr(usub, "add_component"):
                comp = usub.add_component(host, unreal.PixelStreamingStreamerComponent, False)
                log("subsystem.add_component")
        except Exception as exc2:
            log("subsystem add fail " + str(exc2))

if comp is None:
    log("FAIL no component")
else:
    try:
        comp.set_editor_property("signalling_server_url", URL)
        comp.set_editor_property("streamer_id", "EditorStreamer")
        comp.set_editor_property("stream_fps", 30)
        log("props set")
    except Exception as exc:
        log("props " + str(exc))
    try:
        if hasattr(comp, "is_streaming") and comp.is_streaming():
            comp.stop_streaming()
            log("stopped")
    except Exception as exc:
        log("stop " + str(exc))
    try:
        comp.start_streaming()
        log("start_streaming called")
    except Exception as exc:
        log("start fail " + str(exc))
    try:
        log("READY streaming=%s connected=%s" % (comp.is_streaming(), comp.is_signalling_connected()))
    except Exception as exc:
        log("READY query fail " + str(exc))

# Also try blueprints static start if any
for m in methods:
    if "start" in m.lower() or "stream" in m.lower():
        log("bp candidate " + m)
