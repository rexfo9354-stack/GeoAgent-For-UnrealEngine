import unreal
OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_default_pipeline.txt"
open(OUT, "w", encoding="utf-8").write("")
def log(msg):
    with open(OUT, "a", encoding="utf-8") as h:
        h.write(str(msg) + "\n")
    unreal.log("PROBE_PIPE " + str(msg))

candidates = [
    "/Interchange/Pipelines/DefaultAssetsPipeline.DefaultAssetsPipeline",
    "/Interchange/Pipelines/DefaultAssetsPipeline",
    "/Interchange/Pipelines/DefaultGLTFPipeline.DefaultGLTFPipeline",
    "/Interchange/Pipelines/DefaultGLTFAssetsPipeline.DefaultGLTFAssetsPipeline",
]
for path in candidates:
    exists = unreal.EditorAssetLibrary.does_asset_exist(path)
    log("exists %s %s" % (path, exists))
    if exists:
        asset = unreal.EditorAssetLibrary.load_asset(path)
        log(" loaded %s class %s" % (path, asset.get_class().get_name() if asset else None))

# list interchange content
try:
    assets = unreal.EditorAssetLibrary.list_assets("/Interchange", recursive=True, include_folder=False)
    for a in assets:
        if "Pipeline" in a or "pipeline" in a:
            log("asset %s" % a)
except Exception as exc:
    log("list fail %s" % exc)
log("DONE")