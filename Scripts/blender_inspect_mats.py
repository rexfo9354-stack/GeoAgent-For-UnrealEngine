# -*- coding: utf-8 -*-
import bpy, sys
SRC = sys.argv[sys.argv.index('--') + 1]
LOG = r'D:\UrealEngie\gameBaseFatapro\Saved\blender_inspect_mats.txt'
def log(msg):
    print(msg)
    open(LOG,'a',encoding='utf-8').write(str(msg)+'\n')
open(LOG,'w',encoding='utf-8').write('')
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=SRC)
log('images %d' % len(bpy.data.images))
for img in bpy.data.images:
    log('image %s size %s file %s' % (img.name, tuple(img.size), img.filepath))
log('materials %d' % len(bpy.data.materials))
for mat in bpy.data.materials:
    tex = []
    if mat.use_nodes and mat.node_tree:
        for n in mat.node_tree.nodes:
            if n.type == 'TEX_IMAGE' and n.image:
                tex.append(n.image.name)
    log('mat %s tex %s' % (mat.name, ','.join(tex) or '-'))
log('DONE')
