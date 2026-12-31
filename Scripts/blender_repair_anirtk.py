# -*- coding: utf-8 -*-
import os
import bpy
import bmesh

SRC = r'C:\Users\Admin\Desktop\anirtk\anirtk.fbx'
DST = r'D:\UrealEngie\gameBaseFatapro\Saved\anirtk_repaired.fbx'
LOG = r'D:\UrealEngie\gameBaseFatapro\Saved\blender_repair_anirtk.txt'

def log(msg):
    print(msg)
    with open(LOG, 'a', encoding='utf-8') as handle:
        handle.write(str(msg) + '\n')

def uv_area(mesh, poly, uv_data):
    if poly.loop_total < 3:
        return 0.0
    uvs = [uv_data[i].uv.copy() for i in range(poly.loop_start, poly.loop_start + poly.loop_total)]
    area = 0.0
    for i in range(1, len(uvs) - 1):
        a = uvs[i] - uvs[0]
        b = uvs[i + 1] - uvs[0]
        area += abs(a.x * b.y - a.y * b.x) * 0.5
    return area

open(LOG, 'w', encoding='utf-8').write('')
log('begin')
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=SRC, automatic_bone_orientation=False)
meshes = [obj for obj in bpy.data.objects if obj.type == 'MESH']
log('meshes %d objects %d actions %d' % (len(meshes), len(bpy.data.objects), len(bpy.data.actions)))

for obj in meshes:
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    mesh = obj.data
    if mesh.uv_layers.active is None:
        mesh.uv_layers.new(name='UVMap')
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.triangulate(bm, faces=bm.faces[:], quad_method='BEAUTY', ngon_method='BEAUTY')
    degenerates = [f for f in bm.faces if f.calc_area() <= 1e-12]
    if degenerates:
        bmesh.ops.delete(bm, geom=degenerates, context='FACES')
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    mesh.validate(clean_customdata=False)
    uv_data = mesh.uv_layers.active.data
    fixed = 0
    for poly in mesh.polygons:
        if poly.loop_total != 3:
            continue
        if uv_area(mesh, poly, uv_data) > 1e-12:
            continue
        uv_data[poly.loop_start].uv = (0.0, 0.0)
        uv_data[poly.loop_start + 1].uv = (1.0, 0.0)
        uv_data[poly.loop_start + 2].uv = (0.0, 1.0)
        fixed += 1
    mesh.update()
    try:
        mesh.calc_tangents()
        tangents = 'ok'
    except Exception as exc:
        tangents = 'fail %s' % exc
    log('repaired %s verts %d polys %d uv_fixed %d tangents %s' % (
        obj.name, len(mesh.vertices), len(mesh.polygons), fixed, tangents
    ))
    obj.select_set(False)

os.makedirs(os.path.dirname(DST), exist_ok=True)
log('export ' + DST)
bpy.ops.export_scene.fbx(
    filepath=DST,
    use_selection=False,
    object_types={'EMPTY', 'MESH'},
    use_mesh_modifiers=True,
    mesh_smooth_type='FACE',
    use_tspace=True,
    use_triangles=True,
    add_leaf_bones=False,
    bake_anim=True,
    bake_anim_use_all_bones=True,
    bake_anim_use_nla_strips=False,
    bake_anim_use_all_actions=True,
    path_mode='AUTO',
    embed_textures=False,
    axis_forward='-Z',
    axis_up='Y',
    apply_unit_scale=True,
    apply_scale_options='FBX_SCALE_NONE',
)
log('exported_size %d' % (os.path.getsize(DST) if os.path.isfile(DST) else -1))
log('DONE')
