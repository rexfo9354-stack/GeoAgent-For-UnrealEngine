# -*- coding: utf-8 -*-
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\pixel_streaming_start_status.txt"
URL = "ws://127.0.0.1:8889"
LABEL = "PS_EditorStreamerHost"
STREAMER_ID = "EditorStreamer"


def log(msg):
    unreal.log("PS_START " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
unreal.SystemLibrary.execute_console_command(world, "PixelStreaming.Editor.UseRemoteSignallingServer 1")
unreal.SystemLibrary.execute_console_command(world, "PixelStreaming.Encoder.Codec H264")
log("cvars set")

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
        comp = host.add_component_by_class(
            unreal.PixelStreamingStreamerComponent, False, unreal.Transform(), False
        )
        log("created component via add_component_by_class")
    except Exception as exc:
        log("add_component_by_class fail " + str(exc))
        try:
            comp = unreal.new_object(unreal.PixelStreamingStreamerComponent, host, "PSStreamer")
            log("created component via new_object")
        except Exception as exc2:
            log("new_object fail " + str(exc2))

if comp is None:
    log("FAIL no component")
else:
    try:
        if hasattr(comp, "is_streaming") and comp.is_streaming():
            comp.stop_streaming()
            log("stopped previous stream")
    except Exception as exc:
        log("stop " + str(exc))
    try:
        video = unreal.new_object(unreal.PixelStreamingStreamerVideoInputBackBuffer, comp, "PSBackBuffer")
        comp.set_editor_property("video_input", video)
        log("video_input backbuffer")
    except Exception as exc:
        log("video_input " + str(exc))
    try:
        comp.set_editor_property("signalling_server_url", URL)
        comp.set_editor_property("streamer_id", STREAMER_ID)
        comp.set_editor_property("stream_fps", 30)
        log("props set url=%s id=%s" % (URL, STREAMER_ID))
    except Exception as exc:
        log("props " + str(exc))
    try:
        comp.start_streaming()
        log("start_streaming called")
    except Exception as exc:
        log("start fail " + str(exc))
    try:
        log("READY streaming=%s connected=%s id=%s" % (
            comp.is_streaming(),
            comp.is_signalling_connected(),
            comp.get_id() if hasattr(comp, "get_id") else STREAMER_ID,
        ))
    except Exception as exc:
        log("READY query fail " + str(exc))
