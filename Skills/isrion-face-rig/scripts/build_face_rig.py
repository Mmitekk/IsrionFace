import bpy, bmesh, math, os, sys, json, argparse
from mathutils import Vector
from mathutils.bvhtree import BVHTree

def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    p = argparse.ArgumentParser()
    p.add_argument("--config", required=True, help="Path to face_config.json")
    return p.parse_args(argv)

def smoothstep(e0, e1, x):
    if e1 == e0:
        return 0.0
    t = max(0.0, min(1.0, (x - e0) / (e1 - e0)))
    return t * t * (3.0 - 2.0 * t)

def eye_curves(eye, x):
    u = (x - eye["x_min"]) / (eye["x_max"] - eye["x_min"])
    if u < 0.0 or u > 1.0:
        return None, None, u
    s = math.sin(math.pi * u)
    arch_top = math.pow(max(0.0, s), 0.75)
    arch_bot = math.pow(max(0.0, s), 0.82)
    z_base = (eye["z_out"] * (1.0 - u) + eye["z_in"] * u) if eye["side"] < 0 else (eye["z_in"] * (1.0 - u) + eye["z_out"] * u)
    return z_base + (eye["z_top"] - z_base) * arch_top, z_base + (eye["z_bot"] - z_base) * arch_bot, u

def create_mat_simple(name, rgb, rough=0.5, spec=0.35):
    mat = bpy.data.materials.new(name)
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (*rgb, 1.0)
        bsdf.inputs["Roughness"].default_value = rough
        if "Specular IOR Level" in bsdf.inputs:
            bsdf.inputs["Specular IOR Level"].default_value = spec
    return mat

def main():
    args = parse_args()
    with open(args.config, "r", encoding="utf-8") as f:
        cfg = json.load(f)

    out_dir = cfg["out_dir"]
    os.makedirs(out_dir, exist_ok=True)
    bpy.ops.wm.open_mainfile(filepath=cfg["blend_in"])

    meshes = [o for o in bpy.data.objects if o.type == 'MESH']
    arms   = [o for o in bpy.data.objects if o.type == 'ARMATURE']
    obj = max(meshes, key=lambda o: len(o.data.vertices))
    arm = arms[0] if arms else None
    for o in list(bpy.data.objects):
        if o not in (obj, arm):
            bpy.data.objects.remove(o, do_unlink=True)

    EYE_R = cfg["eye_r"]; EYE_R["name"] = "R"; EYE_R["side"] = -1
    EYE_L = cfg["eye_l"]; EYE_L["name"] = "L"; EYE_L["side"] = +1
    M_X0 = cfg["mouth"]["x_min"]; M_X1 = cfg["mouth"]["x_max"]
    M_CX = 0.5 * (M_X0 + M_X1); M_HW = 0.5 * (M_X1 - M_X0)
    M_Z  = cfg["mouth"]["z_seam"]
    JAW_PIVOT = Vector(cfg["mouth"].get("jaw_pivot", [M_CX, -0.015, M_Z + 0.017]))
    eyelash_mode = cfg.get("eyelash_mode", "replace_cards")
    cavity_thresh = float(cfg.get("cavity_thresh", 0.0036))
    lower_flap_thresh = float(cfg.get("lower_flap_thresh", 0.0019))
    remove_old_lash_faces = bool(cfg.get("remove_old_lash_faces", False))
    skip_lash_tuck = bool(cfg.get("skip_lash_tuck", False))

    def lip_seam_z(x):
        u = max(-1.0, min(1.0, (x - M_CX) / max(1e-4, M_HW)))
        return M_Z + 0.0012 * (1.0 - u * u) - 0.0010 * math.exp(-((u / 0.25) ** 2))

    # Append standard IsrionFace material slots (keeping existing body material slots intact!)
    me = obj.data
    if len(me.materials) == 0:
        me.materials.append(create_mat_simple("Body_Mat", (0.7, 0.55, 0.48), 0.58, 0.28))

    # Optional: physically remove separate legacy Tripo eyelash card slots before building IsrionFace 3D lash ribbons
    if remove_old_lash_faces:
        old_lash_idx = [i for i, m in enumerate(me.materials) if m and ("eyelash" in m.name.lower()) and ("isrionface" not in m.name.lower())]
        if old_lash_idx:
            bm_old = bmesh.new(); bm_old.from_mesh(me); bm_old.faces.ensure_lookup_table()
            dead_old = [f for f in bm_old.faces if f.material_index in old_lash_idx]
            if dead_old:
                bmesh.ops.delete(bm_old, geom=dead_old, context='FACES')
            remap = {}
            ni = 0
            for i in range(len(me.materials)):
                if i in old_lash_idx:
                    continue
                remap[i] = ni; ni += 1
            for f in bm_old.faces:
                f.material_index = remap[f.material_index]
            bm_old.to_mesh(me); bm_old.free(); me.update()
            for i in sorted(old_lash_idx, reverse=True):
                me.materials.pop(index=i)
            print(f"REMOVED OLD LASH SLOTS: {old_lash_idx}")

    def ensure_mat(name, rgb, rough=0.5, spec=0.35):
        for i, m in enumerate(me.materials):
            if m and m.name == name:
                return i
        idx = len(me.materials)
        me.materials.append(create_mat_simple(name, rgb, rough, spec))
        return idx

    idx_lashes    = ensure_mat("M_IsrionFace_Eyelashes",     (0.08, 0.055, 0.042), 0.65, 0.16)
    idx_mouth     = ensure_mat("M_IsrionFace_MouthInterior", (0.04, 0.009, 0.012), 0.90, 0.06)
    idx_inner_lip = ensure_mat("M_IsrionFace_InnerLip",      (0.24, 0.075, 0.082), 0.50, 0.30)
    idx_teeth     = ensure_mat("M_IsrionFace_Teeth",         (0.86, 0.82, 0.74),   0.20, 0.55)
    idx_tongue    = ensure_mat("M_IsrionFace_Tongue",        (0.32, 0.095, 0.105), 0.44, 0.34)
    orig_mat_count = idx_lashes  # all original body slots have index < idx_lashes

    # Pre-build original BVH for outer skin depth probing
    bvh_orig = BVHTree.FromObject(obj, bpy.context.evaluated_depsgraph_get())
    def probe_outer_y(x, z):
        h, n, i, d = bvh_orig.ray_cast(Vector((x, -0.5, z)), Vector((0, 1, 0)))
        return h.y if h else -0.075

    # Track head vertex group index if already rigged with IsrionAutoRig!
    head_vg_name = cfg.get("head_bone", "head")
    head_vg = obj.vertex_groups.get(head_vg_name) if arm else None

    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0001)
    bm.verts.ensure_lookup_table(); bm.edges.ensure_lookup_table(); bm.faces.ensure_lookup_table()
    uv_lay     = bm.loops.layers.uv.verify()
    deform_lay = bm.verts.layers.deform.active
    role_lay   = bm.verts.layers.int.new("face_role")
    lash_v_lay = bm.verts.layers.float.new("lash_v")
    warp_lay   = bm.verts.layers.int.new("is_warped")

    def tag_head_weight(bv):
        if deform_lay is not None and head_vg is not None:
            bv[deform_lay][head_vg.index] = 1.0

    # A. EYELASH CLEANUP + 3D ALPHA LASH RIBBONS
    eye_z0 = min(EYE_R["z_bot"], EYE_L["z_bot"]) - 0.010
    eye_z1 = max(EYE_R["z_top"], EYE_L["z_top"]) + 0.010
    eye_x_lim = max(abs(EYE_R["x_min"]), abs(EYE_L["x_max"])) + 0.010
    b_edges = [e for e in bm.edges if e.is_boundary and all(
        abs(v.co.x) < eye_x_lim and eye_z0 <= v.co.z <= eye_z1 and v.co.y < -0.045 for v in e.verts
    )]
    b_verts = {v for e in b_edges for v in e.verts}
    vis = set(); chains = []
    for v in b_verts:
        if v in vis: continue
        c = []; q = [v]; vis.add(v)
        while q:
            u = q.pop(); c.append(u)
            for e in u.link_edges:
                if e.is_boundary:
                    ov = e.other_vert(u)
                    if ov in b_verts and ov not in vis:
                        vis.add(ov); q.append(ov)
        chains.append(c)
    chains.sort(key=len, reverse=True)

    for ci, ch in enumerate(chains):
        ch_set = set(ch)
        if ci < 4 and len(ch) >= 6:
            for v in ch:
                if not v.is_valid: continue
                roots = [e.other_vert(v) for e in v.link_edges if e.other_vert(v) not in ch_set]
                if roots:
                    avg_root = sum((rv.co for rv in roots), Vector((0, 0, 0))) / len(roots)
                    v.co = avg_root + Vector((0.0, 0.0005, 0.0))
        elif len(ch) <= 5:
            hole_edges = [e for e in b_edges if e.is_valid and e.verts[0] in ch_set and e.verts[1] in ch_set]
            if len(hole_edges) >= 3:
                try:
                    v_uv = {v: v.link_loops[0][uv_lay].uv.copy() for v in ch if v.link_loops}
                    fb_uv = next(iter(v_uv.values()), Vector((0.5, 0.5)))
                    res_fill = bmesh.ops.contextual_create(bm, geom=hole_edges)
                    for g in res_fill.get("faces", []):
                        if isinstance(g, bmesh.types.BMFace):
                            g.material_index = 0; g.smooth = True
                            for l in g.loops: l[uv_lay].uv = v_uv.get(l.vert, fb_uv)
                except Exception:
                    pass

    main_tip_all = {v for ch in chains[:4] if len(ch) >= 6 for v in ch if v.is_valid}
    main_root_all = {e.other_vert(v) for v in main_tip_all for e in v.link_edges if e.other_vert(v) not in main_tip_all}
    for _ in range(3):
        npos = {}
        for rv in main_root_all:
            nb = [e.other_vert(rv) for e in rv.link_edges if e.other_vert(rv) not in main_tip_all]
            if nb:
                npos[rv] = rv.co.lerp(sum((u.co for u in nb), Vector((0, 0, 0))) / len(nb), 0.50)
        for rv, co in npos.items(): rv.co = co

    bm.to_mesh(me); me.update()
    bvh_eyes = BVHTree.FromObject(obj, bpy.context.evaluated_depsgraph_get())
    def probe_eye_y(x, z):
        h, n, i, d = bvh_eyes.ray_cast(Vector((x, -0.5, z)), Vector((0, 1, 0)))
        return h.y if h else -0.072

    if eyelash_mode == "replace_cards":
        for eye in (EYE_R, EYE_L):
            for is_upper in (True, False):
                nu, nv = 28, 3
                role_id = (10 if is_upper else 12) if eye["name"] == "R" else (14 if is_upper else 16)
                v_uv0, v_uv1 = (0.00, 0.47) if is_upper else (0.52, 0.98)
                x_in  = eye["x_max"] if eye["side"] < 0 else eye["x_min"]
                x_out = eye["x_min"] if eye["side"] < 0 else eye["x_max"]
                u0, u1 = (0.06, 0.99) if is_upper else (0.12, 0.94)
                grid, uv_grid = [], []
                for ui in range(nu + 1):
                    up = u0 + (u1 - u0) * (ui / float(nu))
                    x = x_in + (x_out - x_in) * up
                    xc = max(eye["x_min"] + 1e-5, min(eye["x_max"] - 1e-5, x))
                    zt, zb, _ = eye_curves(eye, xc)
                    zr = (zt + 0.0003) if is_upper else (zb - 0.0004)
                    yr = probe_eye_y(xc, zr)
                    env = (math.sin(math.pi * up) ** 0.50) * (0.68 + 0.50 * smoothstep(0.12, 0.78, up))
                    llen = (0.0070 if is_upper else 0.0036) * env
                    fx = (0.0018 if is_upper else 0.0009) * eye["side"] * smoothstep(0.32, 0.95, up)
                    rv, ruv = [], []
                    for vi in range(nv + 1):
                        t = vi / float(nv)
                        if is_upper:
                            dy = 0.0005 - llen * (0.86 * t - 0.14 * t * t)
                            dz = llen * (0.14 * t + 0.48 * t * t)
                        else:
                            dy = 0.0003 - llen * (0.76 * t)
                            dz = -llen * (0.34 * t + 0.36 * t * t)
                        bv = bm.verts.new((x + fx * (t ** 1.3), yr + dy, zr + dz))
                        bv[role_lay] = role_id; bv[lash_v_lay] = t; tag_head_weight(bv)
                        rv.append(bv); ruv.append((up, v_uv0 + (v_uv1 - v_uv0) * t))
                    grid.append(rv); uv_grid.append(ruv)
                for ui in range(nu):
                    for vi in range(nv):
                        try:
                            f = bm.faces.new((grid[ui][vi], grid[ui+1][vi], grid[ui+1][vi+1], grid[ui][vi+1]))
                            f.material_index = idx_lashes; f.smooth = True
                            for l, uv in zip(f.loops, (uv_grid[ui][vi], uv_grid[ui+1][vi], uv_grid[ui+1][vi+1], uv_grid[ui][vi+1])):
                                l[uv_lay].uv = uv
                        except ValueError: pass

    # B. PURGE HIDDEN TRIPO MOUTH POCKET CLUTTER
    bm.faces.ensure_lookup_table()
    z_cav0 = M_Z - 0.022; z_cav1 = M_Z + 0.015
    clutter = []
    for f in bm.faces:
        if not f.is_valid or f.material_index >= orig_mat_count: continue
        c = f.calc_center_median()
        if (M_X0 - 0.008 <= c.x <= M_X1 + 0.008 and z_cav0 <= c.z <= z_cav1 and -0.095 <= c.y <= -0.015):
            y_out = probe_outer_y(c.x, c.z)
            in_low = (M_Z - 0.006 <= c.z <= M_Z + 0.002 and M_X0 + 0.006 <= c.x <= M_X1 - 0.004)
            if c.y > y_out + (lower_flap_thresh if in_low else cavity_thresh):
                clutter.append(f)
    bmesh.ops.delete(bm, geom=clutter, context='FACES')
    lv = [v for v in bm.verts if v.is_valid and len(v.link_faces) == 0]
    if lv: bmesh.ops.delete(bm, geom=lv, context='VERTS')

    # C. RAZOR-CLEAN DUAL-BISECT LIP CUT + SMOOTH MOUTH BAG
    for f in bm.faces:
        if not f.is_valid or f.material_index >= orig_mat_count: continue
        c = f.calc_center_median()
        if (M_X0 - 0.006 <= c.x <= M_X1 + 0.006 and c.y < -0.050 and abs(c.z - lip_seam_z(c.x)) < 0.011):
            for v in f.verts: v[warp_lay] = 1
    for v in bm.verts:
        if v.is_valid and v[warp_lay] == 1: v.co.z -= (lip_seam_z(v.co.x) - M_Z)

    SLIT = 0.00055
    for zc in (M_Z + SLIT, M_Z - SLIT):
        cf = [f for f in bm.faces if f.is_valid and f.material_index < orig_mat_count and any(v[warp_lay] == 1 for v in f.verts)]
        res = bmesh.ops.bisect_plane(
            bm, geom=cf + list({e for f in cf for e in f.edges}) + list({v for f in cf for v in f.verts}),
            dist=0.00002, plane_co=(M_CX, -0.09, zc), plane_no=(0, 0, 1),
            use_snap_center=False, clear_outer=False, clear_inner=False,
        )
        for g in res["geom_cut"]:
            if isinstance(g, bmesh.types.BMVert) and g.is_valid: g[warp_lay] = 1

    del_slit = [f for f in bm.faces if f.is_valid and f.material_index < orig_mat_count and (
        M_X0 + 0.0012 <= f.calc_center_median().x <= M_X1 - 0.0012 and f.calc_center_median().y < -0.050 and abs(f.calc_center_median().z - M_Z) < SLIT + 0.00018
    )]
    bmesh.ops.delete(bm, geom=del_slit, context='FACES')
    lv = [v for v in bm.verts if v.is_valid and len(v.link_faces) == 0]
    if lv: bmesh.ops.delete(bm, geom=lv, context='VERTS')

    mb_edges = [e for e in bm.edges if e.is_valid and e.is_boundary and e.link_faces and e.link_faces[0].material_index < orig_mat_count and (
        M_X0 - 0.002 <= 0.5*(e.verts[0].co.x+e.verts[1].co.x) <= M_X1 + 0.002 and 0.5*(e.verts[0].co.y+e.verts[1].co.y) < -0.050 and abs(0.5*(e.verts[0].co.z+e.verts[1].co.z) - M_Z) < SLIT + 0.0025
    )]
    mb_v = {v for e in mb_edges for v in e.verts}
    vm = set(); loops = []
    for v in mb_v:
        if v in vm: continue
        lv2 = []; q = [v]; vm.add(v)
        while q:
            u = q.pop(); lv2.append(u)
            for e in u.link_edges:
                if e in mb_edges:
                    ov = e.other_vert(u)
                    if ov not in vm: vm.add(ov); q.append(ov)
        loops.append(lv2)
    loops.sort(key=len, reverse=True)
    main_v = set(loops[0]) if loops else set()
    main_e = [e for e in mb_edges if e.verts[0] in main_v and e.verts[1] in main_v]

    up_e = [e for e in main_e if e.link_faces[0].calc_center_median().z >= M_Z]
    lo_e = [e for e in main_e if e.link_faces[0].calc_center_median().z <  M_Z]
    up_v = {v for e in up_e for v in e.verts}; lo_v = {v for e in lo_e for v in e.verts}
    cor_v = up_v & lo_v
    for rs in (up_v - cor_v, lo_v - cor_v):
        for _ in range(3):
            np2 = {}
            for v in rs:
                nb = [e.other_vert(v) for e in v.link_edges if e in main_e]
                if len(nb) == 2:
                    mid = 0.5 * (nb[0].co + nb[1].co)
                    np2[v] = Vector((v.co.x * 0.65 + mid.x * 0.35, v.co.y * 0.55 + mid.y * 0.45, v.co.z))
            for v, co in np2.items(): v.co = co
    for v in up_v - cor_v: v.co.z = M_Z + 0.00004; v[role_lay] = 1
    for v in lo_v - cor_v: v.co.z = M_Z - 0.00004; v[role_lay] = 2
    for v in bm.verts:
        if v.is_valid and v[warp_lay] == 1: v.co.z += (lip_seam_z(v.co.x) - M_Z)

    cur_e = list(main_e); mb_faces = []; last_rv = set()
    for dy, dz_exp, xs, mi, ks in [
        (0.0032, 0.0024, 0.00, idx_inner_lip, True),
        (0.0095, 0.0135, 0.03, idx_mouth,     True),
        (0.0225, 0.0055, 0.14, idx_mouth,     False),
        (0.0140, -0.0065, 0.32, idx_mouth,    False),
    ]:
        if not cur_e: break
        ext = bmesh.ops.extrude_edge_only(bm, edges=cur_e)
        nv = [g for g in ext["geom"] if isinstance(g, bmesh.types.BMVert)]
        ne = [g for g in ext["geom"] if isinstance(g, bmesh.types.BMEdge)]
        nf = [g for g in ext["geom"] if isinstance(g, bmesh.types.BMFace)]
        mb_faces.extend(nf); nvs = set(nv)
        for f in nf: f.material_index = mi; f.smooth = True
        for v in nv:
            tag_head_weight(v)
            s = 0
            for le in v.link_edges:
                ov = le.other_vert(v)
                if ov not in nvs:
                    if ov[role_lay] == 1: s = +1; break
                    elif ov[role_lay] == 2: s = -1; break
            uc = 1.0 - min(1.0, abs(v.co.x - M_CX) / max(0.001, M_HW))
            v.co.y += dy * (0.70 + 0.30 * uc)
            if s != 0: v.co.z += s * dz_exp * (0.35 + 0.65 * uc)
            if xs > 0: v.co.x = v.co.x * (1.0 - xs) + M_CX * xs
            v[role_lay] = (1 if s > 0 else (2 if s < 0 else 3)) if ks else 3
        re = [e for e in ne if e.verts[0] in nvs and e.verts[1] in nvs]
        for _ in range(4):
            np2 = {}
            for v in nv:
                nb = [e.other_vert(v) for e in v.link_edges if e in re]
                if len(nb) == 2: np2[v] = v.co.lerp(0.5 * (nb[0].co + nb[1].co), 0.5)
            for v, co in np2.items(): v.co = co
        cur_e = re; last_rv = nvs

    if cur_e and last_rv:
        cc = sum((v.co for v in last_rv), Vector((0, 0, 0))) / len(last_rv)
        cc.y += 0.006; cv = bm.verts.new(cc); cv[role_lay] = 3; tag_head_weight(cv)
        for e in cur_e:
            try:
                f = bm.faces.new((e.verts[0], e.verts[1], cv))
                f.material_index = idx_mouth; f.smooth = True; mb_faces.append(f)
            except ValueError: pass
    lip_y_center = probe_outer_y(M_CX, M_Z)
    cav_c = Vector((M_CX, lip_y_center + 0.019, M_Z))
    for f in mb_faces:
        if f.is_valid:
            f.normal_update()
            if f.normal.dot(cav_c - f.calc_center_median()) < 0: f.normal_flip()

    # D. UPPER & LOWER TEETH + TONGUE (placed dynamically relative to lip_y_center & M_Z!)
    def add_teeth(is_upper):
        rv_id = 4 if is_upper else 5
        aw = M_HW * (0.77 if is_upper else 0.69)
        ad = aw * 0.90
        yf = lip_y_center + (0.0075 if is_upper else 0.0093)
        zb = M_Z + (-0.0038 if is_upper else -0.0022)
        th = 0.0076 if is_upper else 0.0066; gh = 0.0078; sgn = +1.0 if is_upper else -1.0
        nt, sp = 10, 5; tu = nt * sp
        prof = [
            (0.0045, 1.0+gh/th, 0.0, 0.96), (0.0040, 0.90, 0.0, 0.66), (0.0032, 0.06, 0.0, 0.05),
            (0.0005, 0.00, 0.0003, 0.00), (0.0000, 0.44, 0.0010, 0.28), (0.0006, 0.95, 0.0002, 0.58),
            (0.0015, 1.0+gh/th, 0.0, 0.96),
        ]
        grid, uvg = [], []
        for ui in range(tu + 1):
            un = ui / float(tu); tn = -1.0 + 2.0 * un
            tp = ui / float(sp); ti = min(nt - 1, int(tp)); lu = 1.0 if ui == tu else (tp - math.floor(tp))
            cr = math.sin(math.pi * lu) ** 0.55
            dc = abs(ti - 4.5); ls = 1.06 if dc < 1 else (0.94 if dc < 2 else (1.01 if dc < 3 else 0.88))
            ang = tn * (math.pi * 0.48)
            x = M_CX + aw * math.sin(ang); yb = yf + ad * (1.0 - math.cos(ang))
            nx, ny = math.sin(ang), -math.cos(ang)
            rv2, ruv2 = [], []
            for ri, (db, zf, bg, uvv) in enumerate(prof):
                tb = bg * cr if ri in (3,4,5) else 0.0
                sc = (0.0005 * (1.0 - cr)) if ri == 3 else 0.0
                gr = (0.0007 * (1.0 - cr)) if ri in (3,4,5) else 0.0
                ro = db + gr - tb
                bv = bm.verts.new((x - nx*ro, yb - ny*ro, zb + sgn*(zf*th*ls + sc) + 0.0010*(tn*tn)*sgn))
                bv[role_lay] = rv_id; tag_head_weight(bv)
                rv2.append(bv); ruv2.append((un, uvv))
            grid.append(rv2); uvg.append(ruv2)
        af = []
        for ui in range(tu):
            for ri in range(len(prof)-1):
                vq = (grid[ui][ri], grid[ui+1][ri], grid[ui+1][ri+1], grid[ui][ri+1]) if is_upper else (grid[ui][ri], grid[ui][ri+1], grid[ui+1][ri+1], grid[ui+1][ri])
                uvq = (uvg[ui][ri], uvg[ui+1][ri], uvg[ui+1][ri+1], uvg[ui][ri+1]) if is_upper else (uvg[ui][ri], uvg[ui][ri+1], uvg[ui+1][ri+1], uvg[ui+1][ri])
                try:
                    f = bm.faces.new(vq); f.material_index = idx_teeth; f.smooth = True
                    for l, uv in zip(f.loops, uvq): l[uv_lay].uv = uv
                    af.append(f)
                except ValueError: pass
        bmesh.ops.recalc_face_normals(bm, faces=af)

    add_teeth(True); add_teeth(False)

    tt, tb2 = [], []
    for vi in range(13):
        vf = vi / 12.0; ty = lip_y_center + 0.020 + 0.028 * vf
        hw = M_HW * 0.49 * (math.sin(math.pi * (0.08 + 0.84 * vf)) ** 0.65)
        zm = M_Z - 0.0134 + 0.0042 * math.sin(math.pi * vf); tk = 0.0040 * math.sin(math.pi * (0.05 + 0.90 * vf))
        rt, rb = [], []
        for ui in range(17):
            uf = -1.0 + 2.0 * (ui / 16.0); dm = math.sqrt(max(0.0, 1.0 - uf*uf))
            gr = -0.0009 * math.exp(-((uf/0.22)**2)) * (1.0 - 0.5*vf)
            bt = bm.verts.new((M_CX + hw*uf, ty, zm + tk*dm + gr)); bt[role_lay] = 6; tag_head_weight(bt); rt.append(bt)
            bb = bm.verts.new((M_CX + hw*uf, ty, zm - tk*0.65*dm)); bb[role_lay] = 6; tag_head_weight(bb); rb.append(bb)
        tt.append(rt); tb2.append(rb)
    tf = []
    for vi in range(12):
        for ui in range(16):
            for q in ((tt[vi][ui], tt[vi][ui+1], tt[vi+1][ui+1], tt[vi+1][ui]), (tb2[vi][ui], tb2[vi+1][ui], tb2[vi+1][ui+1], tb2[vi][ui+1])):
                try: f = bm.faces.new(q); f.material_index = idx_tongue; f.smooth = True; tf.append(f)
                except ValueError: pass
    bmesh.ops.recalc_face_normals(bm, faces=tf)

    bm.verts.ensure_lookup_table()
    roles = [v[role_lay] for v in bm.verts]
    lv_arr = [v[lash_v_lay] for v in bm.verts]
    bm.to_mesh(me); bm.free(); me.update()

    # E. BAKE 9 MORPH TARGETS
    obj.shape_key_add(name="Basis", from_mix=False)
    base_cos = [v.co.copy() for v in me.vertices]

    def m_weights(co, role):
        if role in (4, 10, 12, 14, 16): return 0.0, 0.0, 0.0, 0.0
        if role == 5: return 0.74, 0.0, 0.0, 0.0
        if role == 6: return 0.88, 0.0, 0.0, 0.0
        dx = co.x - M_CX; dz = co.z - lip_seam_z(co.x)
        if role == 3: return (0.45 if dz < 0 else 0.0), 0.0, 0.0, 0.0
        if co.y > -0.025 or co.z < M_Z - 0.083 or co.z > M_Z + 0.052: return 0.0, 0.0, 0.0, 0.0
        is_u = (role == 1) or (role == 0 and dz > 0.0)
        is_l = (role == 2) or (role == 0 and dz <= 0.0)
        ax = abs(dx)
        hm = 1.0 - smoothstep(M_HW * 0.45, M_HW * 1.45, ax)
        hj = 1.0 - smoothstep(0.024, 0.070, ax)
        ff = 1.0 - smoothstep(-0.062, -0.025, co.y)
        jw = 0.0
        if is_l:
            nf = smoothstep(M_Z - 0.076, M_Z - 0.050, co.z)
            ct = (1.0 - smoothstep(M_HW * 0.72, M_HW * 1.10, ax)) if (dz > -0.008 and ax > M_HW * 0.72) else 1.0
            jw = hj * nf * ff * ct
            if role == 2: jw = max(jw, 0.96 * (1.0 - smoothstep(M_HW * 0.72, M_HW * 1.02, ax)))
        ulw = ((1.0 - smoothstep(0.003, 0.017, max(0.0, dz))) * (1.0 - smoothstep(M_HW * 0.45, M_HW * 1.02, ax)) * ff) if is_u else 0.0
        if role == 1: ulw = max(ulw, 1.0 - smoothstep(M_HW * 0.45, M_HW * 1.02, ax))
        llw = ((1.0 - smoothstep(0.003, 0.019, max(0.0, -dz))) * (1.0 - smoothstep(M_HW * 0.45, M_HW * 1.02, ax)) * ff) if is_l else 0.0
        if role == 2: llw = max(llw, 1.0 - smoothstep(M_HW * 0.45, M_HW * 1.02, ax))
        fw = (1.0 - smoothstep(0.006, 0.024, abs(dz))) * hm * ff
        if role in (1, 2): fw = max(fw, 1.0 - smoothstep(M_HW * 0.65, M_HW * 1.02, ax))
        return jw, ulw, llw, fw

    mw = [m_weights(base_cos[i], roles[i]) for i in range(len(base_cos))]
    def rjaw(p, ang):
        rel = p - JAW_PIVOT; c, s = math.cos(ang), math.sin(ang)
        return Vector((p.x, JAW_PIVOT.y + rel.y*c - rel.z*s, JAW_PIVOT.z + rel.y*s + rel.z*c))

    for name, fn in [
        ("jawOpen",   lambda co, w: (co.lerp(rjaw(co, math.radians(15.5)), w[0]) + Vector((0, -0.0009*w[1], 0.0030*w[1])))),
        ("viseme_O",  lambda co, w: (co.lerp(rjaw(co, math.radians(9.0)), w[0]) + Vector((-(co.x-M_CX)*0.28*w[3], -0.0065*w[3], 0.0014*w[1]-0.0010*w[2])))),
        ("viseme_E",  lambda co, w: (co.lerp(rjaw(co, math.radians(6.8)), w[0]) + Vector(((co.x-M_CX)*0.14*w[3], 0.0012*w[3], 0.0032*w[1]-0.0020*w[2]+0.0022*smoothstep(0.010,M_HW,abs(co.x-M_CX))*w[3])))),
        ("viseme_PP", lambda co, w: (co + Vector((0, 0.0020*(w[1]+w[2]), -0.0016*w[1]+0.0018*w[2])))),
        ("viseme_FF", lambda co, w: ((co.lerp(rjaw(co, math.radians(3.0)), w[0]) if w[2]<=1e-4 else co) + Vector((0, -0.0012*w[1]+0.0040*w[2], 0.0034*w[1]+0.0014*w[2])))),
    ]:
        sk = obj.shape_key_add(name=name, from_mix=False)
        for i, co in enumerate(base_cos): sk.data[i].co = fn(co, mw[i])

    sk = obj.shape_key_add(name="mouthSmile", from_mix=False)
    for i, co in enumerate(base_cos):
        dx = co.x - M_CX; dz = co.z - lip_seam_z(co.x)
        if co.y < -0.035 and M_Z - 0.028 <= co.z <= M_Z + 0.037 and roles[i] not in (4,5,6):
            wc = 1.0 - smoothstep(0.005, 0.032, math.hypot(min(abs(dx-M_HW*0.9), abs(dx+M_HW*0.9)), dz))
            sk.data[i].co = co + Vector((math.copysign(0.0028, dx)*wc, 0.0022*wc, 0.0052*wc))
        else:
            sk.data[i].co = co.copy()

    def make_blink(name, sides):
        sk = obj.shape_key_add(name=name, from_mix=False)
        act = [e for e in (EYE_R, EYE_L) if e["name"] in sides]
        for i, co in enumerate(base_cos):
            p = co.copy(); r = roles[i]; tv = lv_arr[i]
            if (r == 10 and "R" in sides) or (r == 14 and "L" in sides):
                eye = EYE_R if r == 10 else EYE_L
                xc = max(eye["x_min"]+1e-5, min(eye["x_max"]-1e-5, co.x)); zt, zb, ue = eye_curves(eye, xc)
                arch = math.sin(math.pi * max(0.0, min(1.0, ue))) ** 0.58
                p.z -= ((zt - zb) + 0.0038 * (tv ** 1.2)) * arch; p.y -= (0.0014 + 0.0006 * tv) * arch
                sk.data[i].co = p; continue
            if (r == 12 and "R" in sides) or (r == 16 and "L" in sides):
                eye = EYE_R if r == 12 else EYE_L
                xc = max(eye["x_min"]+1e-5, min(eye["x_max"]-1e-5, co.x)); zt, zb, ue = eye_curves(eye, xc)
                p.z += 0.0014 * (math.sin(math.pi * max(0.0, min(1.0, ue))) ** 0.60)
                sk.data[i].co = p; continue
            if r == 0 and co.y < -0.045:
                for eye in act:
                    if eye["x_min"] - 0.006 <= co.x <= eye["x_max"] + 0.006:
                        xc = max(eye["x_min"]+1e-5, min(eye["x_max"]-1e-5, co.x)); zt, zb, ue = eye_curves(eye, xc)
                        arch = math.sin(math.pi * max(0.0, min(1.0, ue))) ** 0.58
                        if arch < 0.015: continue
                        span = max(0.002, zt - zb)
                        if zt - 0.0022 <= co.z <= zt + 0.0140:
                            wv = ((1.0 - smoothstep(0.0, 0.0140, co.z - zt)) ** 1.1) if co.z >= zt else (1.0 - smoothstep(0.0, 0.0022, zt - co.z))
                            w = wv * arch
                            p.z = co.z * (1.0 - w) + (zb - 0.0004 * arch) * w
                            p.y = co.y * (1.0 - w * 0.72) + (min(co.y, probe_eye_y(xc, 0.5*(zt+zb))) - 0.0018) * (w * 0.72)
                        elif zb + 0.0010 < co.z < zt - 0.0022:
                            wi = (math.sin(math.pi * max(0.0, min(1.0, (co.z - zb)/span))) ** 0.45) * arch
                            p.y += 0.0056 * wi; p.z = co.z * (1.0 - 0.50 * wi) + (zb + 0.0010) * (0.50 * wi)
                        elif zb - 0.0055 <= co.z <= zb + 0.0010:
                            wb = (1.0 - smoothstep(0.0, 0.0055, abs(co.z - zb))) * arch
                            p.z += 0.0015 * wb; p.y -= 0.0004 * wb
            sk.data[i].co = p

    make_blink("eyeBlinkLeft", {"L"}); make_blink("eyeBlinkRight", {"R"}); make_blink("eyeBlinkBoth", {"L", "R"})

    # F. CREATE MINIMAL ARMATURE ONLY IF NOT ALREADY RIGGED!
    if arm is None:
        ad = bpy.data.armatures.new("SK_IsrionFace"); arm = bpy.data.objects.new("Armature", ad)
        bpy.context.scene.collection.objects.link(arm); bpy.context.view_layer.objects.active = arm
        bpy.ops.object.mode_set(mode='EDIT')
        br = ad.edit_bones.new("root"); br.head = (0,0,0); br.tail = (0,0,0.2)
        bh = ad.edit_bones.new("head"); bh.head = (0,0,M_Z-0.07); bh.tail = (0,0,M_Z+0.19); bh.parent = br
        bpy.ops.object.mode_set(mode='OBJECT')
        vg = obj.vertex_groups.new(name="root"); vg.add([v.index for v in me.vertices], 1.0, 'REPLACE')
        obj.parent = arm; mod = obj.modifiers.new(name="Armature", type='ARMATURE'); mod.object = arm

    for kb in me.shape_keys.key_blocks: kb.value = 0.0

    # CRITICAL UNREAL ENGINE SCALE CONVERSION (prevents root/head bone scale=(100,100,100) & giant sockets!):
    # Switch Blender scene to Unreal centimeters (scale_length=0.01) and bake 100x directly into
    # edit_bones, vertices, and ALL shape keys while keeping arm.scale = obj.scale = (1, 1, 1).
    bpy.context.scene.unit_settings.system = 'METRIC'
    bpy.context.scene.unit_settings.scale_length = 0.01
    h_local_m = max(v.co.z for v in me.vertices) - min(v.co.z for v in me.vertices)
    if h_local_m < 10.0:
        cm_scale = 100.0
        arm.scale = (1.0, 1.0, 1.0); obj.scale = (1.0, 1.0, 1.0)
        arm.location = (0.0, 0.0, 0.0); obj.location = (0.0, 0.0, 0.0)
        bpy.context.view_layer.objects.active = arm
        bpy.ops.object.mode_set(mode='EDIT')
        for eb in arm.data.edit_bones:
            eb.head *= cm_scale
            eb.tail *= cm_scale
            eb.head_radius *= cm_scale
            eb.tail_radius *= cm_scale
        bpy.ops.object.mode_set(mode='OBJECT')
        if me.shape_keys:
            for kb in me.shape_keys.key_blocks:
                for d in kb.data:
                    d.co *= cm_scale
        for v in me.vertices:
            v.co *= cm_scale
        me.update()

    bpy.ops.object.select_all(action='DESELECT'); arm.select_set(True); obj.select_set(True)
    bpy.context.view_layer.objects.active = arm

    fbx_out = os.path.join(out_dir, cfg.get("output_fbx_name", "SKM_Character_FaceRig.fbx"))
    bpy.ops.export_scene.fbx(
        filepath=fbx_out, use_selection=True, object_types={'ARMATURE', 'MESH'},
        use_mesh_modifiers=False, mesh_smooth_type='FACE', add_leaf_bones=False,
        bake_anim=False, global_scale=1.0, apply_unit_scale=True,
        apply_scale_options='FBX_SCALE_NONE', axis_forward='-Y', axis_up='Z',
    )
    print(f"EXPORTED (UE cm, scale=1.0): {fbx_out} (verts={len(me.vertices)}, polys={len(me.polygons)}, mats={[m.name for m in me.materials]})")

if __name__ == "__main__":
    main()
