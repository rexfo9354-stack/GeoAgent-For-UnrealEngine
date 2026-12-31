# -*- coding: utf-8 -*-
import sys
import bpy

SRC = sys.argv[sys.argv.index('--') + 1] if '--' in sys.argv else r'C:\Users\Admin\Desktop\anirtk\anirtk.fbx'
LOG = r'D:\UrealEngie\gameBaseFatapro\Saved\blender_inspect_anirtk.txt'

def log(msg):
    print(msg)
    with open(LOG, 'a', encoding='utf-8') as handle:
        handle.write(str(msg) + '\n')

open(LOG, 'w', encoding='utf-8').write('')
log('src ' + SRC)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=SRC, automatic_bone_orientation=False)

log('objects %d' % len(bpy.data.objects))
for obj in bpy.data.objects:
    parent = obj.parent.name if obj.parent else '-'
    log('obj type=%s name=%s parent=%s loc=%s scale=%s mods=%s' % (
        obj.type, obj.name, parent, tuple(round(v, 4) for v in obj.location),
        tuple(round(v, 4) for v in obj.scale),
        ','.join(m.type for m in obj.modifiers) or '-'
    ))

meshes = [obj for obj in bpy.data.objects if obj.type == 'MESH']
arms = [obj for obj in bpy.data.objects if obj.type == 'ARMATURE']
log('meshes %d armatures %d actions %d' % (len(meshes), len(arms), len(bpy.data.actions)))
for arm in arms:
    log('armature %s bones %d' % (arm.name, len(arm.data.bones)))
    for bone in arm.data.bones:
        log('  bone %s parent %s' % (bone.name, bone.parent.name if bone.parent else '-'))
for act in bpy.data.actions:
    log('action %s frames %s fcurves %d' % (act.name, tuple(act.frame_range), len(act.fcurves)))

for obj in meshes:
    mesh = obj.data
    nverts = len(mesh.vertices)
    npolys = len(mesh.polygons)
    nloops = len(mesh.loops)
    ngons = tris = quads = degen = zero_area = 0
    for poly in mesh.polygons:
        vc = poly.loop_total
        if vc == 3:
            tris += 1
        elif vc == 4:
            quads += 1
        else:
            ngons += 1
        if poly.area <= 1e-12:
            zero_area += 1
        verts = [mesh.vertices[mesh.loops[i].vertex_index].co for i in range(poly.loop_start, poly.loop_start + vc)]
        if vc >= 3:
            a = verts[1] - verts[0]
            b = verts[2] - verts[0]
            if a.cross(b).length <= 1e-12:
                degen += 1
    zero_vn = 0
    try:
        normals = mesh.corner_normals
        for n in normals:
            if n.vector.length <= 1e-8:
                zero_vn += 1
    except Exception as exc:
        log('  corner_normals fail %s' % exc)
        for loop in mesh.loops:
            if loop.normal.length <= 1e-8:
                zero_vn += 1
    uv_layers = len(mesh.uv_layers)
    uv_zero = 0
    if uv_layers:
        uv = mesh.uv_layers.active.data
        for poly in mesh.polygons:
            if poly.loop_total < 3:
                continue
            uvs = [uv[i].uv.copy() for i in range(poly.loop_start, poly.loop_start + poly.loop_total)]
            area = 0.0
            for i in range(1, len(uvs) - 1):
                a = uvs[i] - uvs[0]
                b = uvs[i + 1] - uvs[0]
                area += abs(a.x * b.y - a.y * b.x) * 0.5
            if area <= 1e-16:
                uv_zero += 1
    mats = [slot.material.name if slot.material else '-' for slot in obj.material_slots]
    vgroups = len(obj.vertex_groups)
    log(
        'mesh %s verts %d polys %d loops %d tris %d quads %d ngons %d degen %d zero_area %d zero_split_n %d uv_layers %d uv_zero_poly %d vgroups %d mats %s'
        % (obj.name, nverts, npolys, nloops, tris, quads, ngons, degen, zero_area, zero_vn, uv_layers, uv_zero, vgroups, ','.join(mats))
    )
    try:
        mesh.calc_tangents()
        log('  tangents_ok')
    except Exception as exc:
        log('  tangents_fail %s' % exc)

log('DONE')
