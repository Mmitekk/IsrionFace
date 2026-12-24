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
    arch_top = math.pow(max(0.0, s), 0.72)
    arch_bot = math.pow(max(0.0, s), 0.80)
    z_base = (eye["z_out"] * (1.0 - u) + eye["z_in"] * u) if eye["side"] < 0 else (eye["z_in"] * (1.0 - u) + eye["z_out"] * u)
    return z_base + (eye["z_top"] - z_base) * arch_top, z_base + (eye["z_bot"] - z_base) * arch_bot, u

def broad_eyelid_arch(u):
    """Broad anatomical eyelid closure curve (flat-topped almond dome instead of sharp 1-point V-pinch)."""
    u = max(0.0, min(1.0, u))
    edge_ramp = smoothstep(0.0, 0.16, u) * smoothstep(0.0, 0.16, 1.0 - u)
    dome = 0.88 + 0.12 * math.sin(math.pi * u)
    return edge_ramp * dome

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

    eyelash_mode = cfg.get("eyelash_mode", "replace_cards")
    cavity_thresh = float(cfg.get("cavity_thresh", 0.0036))
    lower_flap_thresh = float(cfg.get("lower_flap_thresh", 0.0019))
    cavity_y_min = float(cfg.get("cavity_y_min", -0.140))
    remove_old_lash_faces = bool(cfg.get("remove_old_lash_faces", True))
    skip_lash_tuck = bool(cfg.get("skip_lash_tuck", False))
    eyeball_forward_m = float(cfg.get("eyeball_forward_mm", 0.0)) * 0.001
    teeth_upper_dy = float(cfg.get("teeth_upper_dy", 0.0044))
    teeth_lower_dy = float(cfg.get("teeth_lower_dy", 0.0058))
    teeth_upper_dz = float(cfg.get("teeth_upper_dz", 0.0))
    teeth_lower_dz = float(cfg.get("teeth_lower_dz", 0.0))
    tongue_lift = float(cfg.get("tongue_lift", 0.0020))

    def lip_seam_z(x):
        u = max(-1.0, min(1.0, (x - M_CX) / max(1e-4, M_HW)))
        return M_Z + 0.0012 * (1.0 - u * u) - 0.0010 * math.exp(-((u / 0.25) ** 2))

    # Append standard IsrionFace material slots (keeping existing body material slots intact!)
    me = obj.data
    if len(me.materials) == 0:
        me.materials.append(create_mat_simple("Body_Mat", (0.7, 0.55, 0.48), 0.58, 0.28))

    # Physically remove separate legacy Tripo eyelash card slots before building IsrionFace 3D lash ribbons
    removed_old_lashes = False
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
            removed_old_lashes = True
            print(f"REMOVED OLD LASH SLOTS: {old_lash_idx}")

    # Detect separate 3D eyeball material slots (e.g. MI_Lucia_Eyes_Brown / M_IsrionEye) so we NEVER deform eyeballs!
    eyeball_mat_indices = {
        i for i, m in enumerate(me.materials)
        if m and any(k in m.name.lower() for k in ("eye", "iris", "cornea", "sclera")) and ("lash" not in m.name.lower())
    }
    has_separate_eyeballs = len(eyeball_mat_indices) > 0
    print(f"SEPARATE EYEBALL SLOTS: {eyeball_mat_indices}")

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

    # Tag separate 3D eyeball vertices (role = 20) and optionally bring slightly forward if recessed in socket
    eye_front_y_map = {"R": -0.090, "L": -0.090}
    if has_separate_eyeballs:
        eyeball_verts = set()
        for f in bm.faces:
            if f.material_index in eyeball_mat_indices:
                for v in f.verts:
                    v[role_lay] = 20
                    eyeball_verts.add(v)
        if abs(eyeball_forward_m) > 1e-6:
            for v in eyeball_verts:
                v.co.y -= eyeball_forward_m  # -Y is forward in Blender
        for side_name, cond in (("R", lambda x: x < 0), ("L", lambda x: x > 0)):
            ys = [v.co.y for v in eyeball_verts if cond(v.co.x)]
            if ys:
                eye_front_y_map[side_name] = min(ys)
        print(f"EYEBALL FRONT Y: {eye_front_y_map} (shifted forward by {eyeball_forward_m*1000:.2f} mm)")

    # A. EYELASH CLEANUP + SUBDIVIDE UPPER EYELID SKIN FOR SMOOTH CURTAIN + 3D ALPHA LASH RIBBONS
    eye_z0 = min(EYE_R["z_bot"], EYE_L["z_bot"]) - 0.010
    eye_z1 = max(EYE_R["z_top"], EYE_L["z_top"]) + 0.010
    eye_x_lim = max(abs(EYE_R["x_min"]), abs(EYE_L["x_max"])) + 0.010

    if (not skip_lash_tuck) and (not removed_old_lashes) and (not has_separate_eyeballs):
        b_edges = [e for e in bm.edges if e.is_boundary and all(
            v[role_lay] == 0 and abs(v.co.x) < eye_x_lim and eye_z0 <= v.co.z <= eye_z1 and v.co.y < -0.045 for v in e.verts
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

    # Subdivide upper eyelid skin band (adds extra vertices/edges so closing eyelids curve smoothly without V-pinching!)
    lid_subdiv_edges = set()
    for f in bm.faces:
        if not f.is_valid or f.material_index >= orig_mat_count or f.material_index in eyeball_mat_indices:
            continue
        c = f.calc_center_median()
        if c.y >= -0.055:
            continue
        for eye in (EYE_R, EYE_L):
            if (eye["x_min"] - 0.005 <= c.x <= eye["x_max"] + 0.005) and (eye["z_bot"] - 0.003 <= c.z <= eye["z_top"] + 0.011):
                for e in f.edges:
                    if e.calc_length() > 0.0022:
                        lid_subdiv_edges.add(e)
                break
    if lid_subdiv_edges:
        bmesh.ops.subdivide_edges(
            bm, edges=list(lid_subdiv_edges), cuts=1,
            use_grid_fill=True, smooth=0.0, use_single_edge=True,
        )
        # Ensure any newly created eyelid skin verts have head weight if deform layer exists
        for v in bm.verts:
            if v.is_valid and v[role_lay] == 0 and deform_lay is not None and head_vg is not None:
                if len(v[deform_lay]) == 0:
                    v[deform_lay][head_vg.index] = 1.0
        print(f"SUBDIVIDED UPPER EYELID EDGES: {len(lid_subdiv_edges)}")

    bm.to_mesh(me); me.update()
    bvh_eyes = BVHTree.FromObject(obj, bpy.context.evaluated_depsgraph_get())
    # Build skin-only BVH (excluding eyeball polys) to locate true eyelid skin rim for eyelash roots!
    bm_skin = bmesh.new(); bm_skin.from_mesh(me)
    non_skin_f = [f for f in bm_skin.faces if f.material_index >= orig_mat_count or f.material_index in eyeball_mat_indices]
    if non_skin_f:
        bmesh.ops.delete(bm_skin, geom=non_skin_f, context='FACES')
    bvh_skin = BVHTree.FromBMesh(bm_skin)
    bm_skin.free()

    def probe_eye_y(x, z):
        h, n, i, d = bvh_eyes.ray_cast(Vector((x, -0.5, z)), Vector((0, 1, 0)))
        return h.y if h else -0.085

    def probe_eyelid_rim_y(x, z, is_upper):
        """Find the frontmost eyelid skin margin Y near (x, z), stepping slightly outward onto the eyelid skin if ray hits the socket hole."""
        offsets = (0.0, 0.0008, 0.0016, 0.0025, 0.0035, -0.0008) if is_upper else (0.0, -0.0008, -0.0016, -0.0025, -0.0035, 0.0008)
        for dz in offsets:
            h, n, i, d = bvh_skin.ray_cast(Vector((x, -0.5, z + dz)), Vector((0, 1, 0)))
            if h is not None and -0.125 < h.y < -0.060:
                return h.y
        return probe_eye_y(x, z)

    # Extract true 3D skin eyelid boundary curve (Y(x), Z(x)) for meshes with open eye sockets!
    # This guarantees eyelashes hug the exact 3D curved eyelid from inner to outer corner (never floating in air!).
    def extract_socket_lid_curves(eye):
        x0, x1 = eye["x_min"] - 0.004, eye["x_max"] + 0.004
        z0, z1 = eye["z_bot"] - 0.006, eye["z_top"] + 0.006
        y_cut = eye_front_y_map[eye["name"]] + 0.012  # ignore deep socket back-wall verts
        pts = []
        for e in bm.edges:
            if not e.is_valid or not e.is_boundary or not e.link_faces:
                continue
            f0 = e.link_faces[0]
            if f0.material_index >= orig_mat_count or f0.material_index in eyeball_mat_indices:
                continue
            for v in e.verts:
                if x0 <= v.co.x <= x1 and z0 <= v.co.z <= z1 and v.co.y < y_cut:
                    pts.append(v.co.copy())
        if len(pts) < 8:
            return None, None
        z_mid = 0.5 * (eye["z_top"] + eye["z_bot"])
        up_pts = sorted([p for p in pts if p.z >= z_mid - 0.0005], key=lambda p: p.x)
        lo_pts = sorted([p for p in pts if p.z <  z_mid + 0.0005], key=lambda p: p.x)
        return (up_pts if len(up_pts) >= 4 else None), (lo_pts if len(lo_pts) >= 4 else None)

    def sample_3d_curve(pts, x):
        if not pts:
            return None
        # Gaussian-weighted local average in X -> ultra-smooth 3D (y, z) hugging the real curved eyelid!
        sigma = 0.0022
        sw = 0.0; sy = 0.0; sz = 0.0
        for p in pts:
            dx = p.x - x
            w = math.exp(-0.5 * (dx / sigma) ** 2)
            sw += w; sy += w * p.y; sz += w * p.z
        if sw < 1e-8:
            return None
        return sy / sw, sz / sw

    if eyelash_mode == "replace_cards":
        for eye in (EYE_R, EYE_L):
            up_curve, lo_curve = extract_socket_lid_curves(eye) if has_separate_eyeballs else (None, None)
            for is_upper in (True, False):
                nu, nv = 28, 3
                role_id = (10 if is_upper else 12) if eye["name"] == "R" else (14 if is_upper else 16)
                v_uv0, v_uv1 = (0.00, 0.47) if is_upper else (0.52, 0.98)
                x_in  = eye["x_max"] if eye["side"] < 0 else eye["x_min"]
                x_out = eye["x_min"] if eye["side"] < 0 else eye["x_max"]
                u0, u1 = (0.06, 0.97) if is_upper else (0.14, 0.92)
                curve_pts = up_curve if is_upper else lo_curve

                # First sample raw (x, yr, zr) along the true 3D eyelid contour, then smooth yr/zr so zero jitter!
                samples = []
                for ui in range(nu + 1):
                    up = u0 + (u1 - u0) * (ui / float(nu))
                    x = x_in + (x_out - x_in) * up
                    xc = max(eye["x_min"] + 1e-5, min(eye["x_max"] - 1e-5, x))
                    zt, zb, _ = eye_curves(eye, xc)
                    zr = (zt + 0.0001) if is_upper else (zb - 0.0002)
                    sampled = sample_3d_curve(curve_pts, xc)
                    if sampled is not None:
                        yr, zr_mesh = sampled
                        # Blend 75% true mesh boundary Z with 25% parametric arch for smoothness, 100% true 3D Y!
                        zr = zr_mesh * 0.75 + zr * 0.25
                        yr = yr - 0.0004  # sit cleanly on the frontmost eyelid margin (follows 3D curve, never flat-clamped!)
                    else:
                        yr = probe_eyelid_rim_y(xc, zr, is_upper) - 0.0004
                    samples.append([up, x, yr, zr])

                for _ in range(3):
                    for ui in range(1, nu):
                        samples[ui][2] = 0.25 * samples[ui-1][2] + 0.50 * samples[ui][2] + 0.25 * samples[ui+1][2]
                        samples[ui][3] = 0.25 * samples[ui-1][3] + 0.50 * samples[ui][3] + 0.25 * samples[ui+1][3]

                grid, uv_grid = [], []
                for ui in range(nu + 1):
                    up, x, yr, zr = samples[ui]
                    env = (math.sin(math.pi * up) ** 0.42) * (0.76 + 0.44 * smoothstep(0.12, 0.78, up))
                    llen = (0.0085 if is_upper else 0.0040) * env
                    fx = (0.0022 if is_upper else 0.0010) * eye["side"] * smoothstep(0.28, 0.95, up)
                    rv, ruv = [], []
                    for vi in range(nv + 1):
                        t = vi / float(nv)
                        if is_upper:
                            dy = -llen * (0.92 * t - 0.14 * t * t)
                            dz = llen * (0.10 * t + 0.44 * t * t)
                        else:
                            dy = -llen * (0.82 * t)
                            dz = -llen * (0.34 * t + 0.34 * t * t)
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

    # B. PURGE HIDDEN TRIPO MOUTH POCKET CLUTTER (extended cleanly to mouth corners!)
    bm.faces.ensure_lookup_table()
    z_cav0 = M_Z - 0.022; z_cav1 = M_Z + 0.015
    clutter = []
    for f in bm.faces:
        if not f.is_valid or f.material_index >= orig_mat_count or f.material_index in eyeball_mat_indices:
            continue
        c = f.calc_center_median()
        if (M_X0 - 0.008 <= c.x <= M_X1 + 0.008 and z_cav0 <= c.z <= z_cav1 and cavity_y_min <= c.y <= -0.015):
            y_out = probe_outer_y(c.x, c.z)
            in_low = (M_Z - 0.006 <= c.z <= M_Z + 0.002 and M_X0 + 0.0015 <= c.x <= M_X1 - 0.0015)
            if c.y > y_out + (lower_flap_thresh if in_low else cavity_thresh):
                clutter.append(f)
    bmesh.ops.delete(bm, geom=clutter, context='FACES')
    lv = [v for v in bm.verts if v.is_valid and len(v.link_faces) == 0]
    if lv: bmesh.ops.delete(bm, geom=lv, context='VERTS')

    # C. RAZOR-CLEAN DUAL-BISECT LIP CUT + SMOOTH MOUTH BAG
    for f in bm.faces:
        if not f.is_valid or f.material_index >= orig_mat_count or f.material_index in eyeball_mat_indices:
            continue
        c = f.calc_center_median()
        if (M_X0 - 0.006 <= c.x <= M_X1 + 0.006 and c.y < -0.050 and abs(c.z - lip_seam_z(c.x)) < 0.011):
            for v in f.verts: v[warp_lay] = 1
    for v in bm.verts:
        if v.is_valid and v[warp_lay] == 1: v.co.z -= (lip_seam_z(v.co.x) - M_Z)

    SLIT = float(cfg.get("lip_slit_half_m", 0.00055))
    for zc in (M_Z + SLIT, M_Z - SLIT):
        cf = [f for f in bm.faces if f.is_valid and f.material_index < orig_mat_count and f.material_index not in eyeball_mat_indices and any(v[warp_lay] == 1 for v in f.verts)]
        res = bmesh.ops.bisect_plane(
            bm, geom=cf + list({e for f in cf for e in f.edges}) + list({v for f in cf for v in f.verts}),
            dist=0.00002, plane_co=(M_CX, -0.09, zc), plane_no=(0, 0, 1),
            use_snap_center=False, clear_outer=False, clear_inner=False,
        )
        for g in res["geom_cut"]:
            if isinstance(g, bmesh.types.BMVert) and g.is_valid: g[warp_lay] = 1

    del_slit = [f for f in bm.faces if f.is_valid and f.material_index < orig_mat_count and f.material_index not in eyeball_mat_indices and (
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

    # Measure TRUE frontmost lip surface Y & actual left/right cut corners directly from main_v!
    cut_x_min = min((v.co.x for v in main_v), default=M_X0)
    cut_x_max = max((v.co.x for v in main_v), default=M_X1)
    cut_half_w = max(0.008, 0.5 * (cut_x_max - cut_x_min))
    lip_front_y = min((v.co.y for v in main_v), default=probe_outer_y(M_CX, M_Z))
    # Dynamic anatomical jaw pivot relative to actual lip_front_y (never hardcoded to Sofia's Y=-0.015!)
    JAW_PIVOT = Vector(cfg["mouth"].get("jaw_pivot", [M_CX, lip_front_y + 0.068, M_Z + 0.018]))
    print(f"MOUTH METRICS: lip_front_y={lip_front_y:.4f}, cut_x=[{cut_x_min:.4f},{cut_x_max:.4f}], JAW_PIVOT={tuple(round(x,4) for x in JAW_PIVOT)}")

    up_e = [e for e in main_e if e.link_faces[0].calc_center_median().z >= M_Z]
    lo_e = [e for e in main_e if e.link_faces[0].calc_center_median().z <  M_Z]
    up_v = {v for e in up_e for v in e.verts}; lo_v = {v for e in lo_e for v in e.verts}
    cor_v = up_v & lo_v
    # Relax both the cut lip-seam edges AND their 1-ring outer skin neighbors to melt away Tripo's raw lip-corner steps/folds!
    ring1_up = {e.other_vert(v) for v in (up_v - cor_v) for e in v.link_edges if e.other_vert(v) not in main_v and e.other_vert(v)[role_lay] == 0}
    ring1_lo = {e.other_vert(v) for v in (lo_v - cor_v) for e in v.link_edges if e.other_vert(v) not in main_v and e.other_vert(v)[role_lay] == 0}
    for _ in range(8):
        np2 = {}
        for rs in (up_v - cor_v, lo_v - cor_v):
            for v in rs:
                nb = [e.other_vert(v) for e in v.link_edges if e in main_e]
                if len(nb) == 2:
                    mid = 0.5 * (nb[0].co + nb[1].co)
                    np2[v] = Vector((v.co.x * 0.55 + mid.x * 0.45, v.co.y * 0.35 + mid.y * 0.65, v.co.z))
        for rv in (ring1_up | ring1_lo):
            nb = [e.other_vert(rv) for e in rv.link_edges if e.other_vert(rv)[role_lay] == 0]
            if len(nb) >= 2:
                avg = sum((u.co for u in nb), Vector((0, 0, 0))) / len(nb)
                # Stronger smoothing near mouth corners where Tripo creates stepped lip folds
                corner_f = 0.25 + 0.45 * smoothstep(cut_half_w * 0.45, cut_half_w * 0.95, abs(rv.co.x - M_CX))
                np2[rv] = Vector((rv.co.x * (1.0 - 0.3 * corner_f) + avg.x * (0.3 * corner_f),
                                  rv.co.y * (1.0 - corner_f) + avg.y * corner_f,
                                  rv.co.z * (1.0 - 0.5 * corner_f) + avg.z * (0.5 * corner_f)))
        for v, co in np2.items(): v.co = co
    for v in up_v - cor_v: v.co.z = M_Z + 0.00004; v[role_lay] = 1
    for v in lo_v - cor_v: v.co.z = M_Z - 0.00004; v[role_lay] = 2
    for v in cor_v: v[role_lay] = 7  # explicit pinned mouth-corner vertices!
    for v in bm.verts:
        if v.is_valid and v[warp_lay] == 1: v.co.z += (lip_seam_z(v.co.x) - M_Z)

    cur_e = list(main_e); mb_faces = []; last_rv = set()
    for dy, dz_exp, xs, mi, ks in [
        (0.0030, 0.0024, 0.00, idx_inner_lip, True),
        (0.0105, 0.0150, -0.14, idx_mouth,    True),  # widen slightly inside cheeks to comfortably enclose 14-tooth wide arch!
        (0.0250, 0.0065, 0.04, idx_mouth,     False),
        (0.0150, -0.0065, 0.24, idx_mouth,    False),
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
            uc = 1.0 - min(1.0, abs(v.co.x - M_CX) / max(0.001, cut_half_w))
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
    cav_c = Vector((M_CX, lip_front_y + 0.019, M_Z))
    for f in mb_faces:
        if f.is_valid:
            f.normal_update()
            if f.normal.dot(cav_c - f.calc_center_median()) < 0: f.normal_flip()

    # D. WIDE FULL-ARCH UPPER & LOWER TEETH (14 teeth filling mouth corners!) + FULL ANATOMICAL TONGUE & MOUTH FLOOR
    def add_teeth(is_upper):
        rv_id = 4 if is_upper else 5
        # Wide human dental arch: fills the full visible mouth width all the way back into the corners!
        aw = cut_half_w * (1.10 if is_upper else 1.01)
        ad = aw * 0.96
        yf = lip_front_y + (teeth_upper_dy if is_upper else teeth_lower_dy)
        zb = M_Z + ((-0.0022 + teeth_upper_dz) if is_upper else (-0.0022 + teeth_lower_dz))
        th = 0.0086 if is_upper else 0.0074
        gh = 0.0074 if is_upper else 0.0040
        sgn = +1.0 if is_upper else -1.0
        nt, sp = 14, 4; tu = nt * sp
        # Lower gum root curves backward (+0.0060 in +Y) so it NEVER pokes through the mentolabial chin groove!
        root_back_outer = 0.0020 if is_upper else 0.0060
        prof = [
            (0.0048, 1.0+gh/th, 0.0, 0.96), (0.0042, 0.90, 0.0, 0.66), (0.0034, 0.06, 0.0, 0.05),
            (0.0005, 0.00, 0.0003, 0.00), (0.0000, 0.44, 0.0011, 0.28), (0.0006, 0.95, 0.0002, 0.58),
            (root_back_outer, 1.0+gh/th, 0.0, 0.96),
        ]
        grid, uvg = [], []
        for ui in range(tu + 1):
            un = ui / float(tu); tn = -1.0 + 2.0 * un
            tp = ui / float(sp); ti = min(nt - 1, int(tp)); lu = 1.0 if ui == tu else (tp - math.floor(tp))
            cr = math.sin(math.pi * lu) ** 0.52
            # Natural tooth sizing across 14 teeth (center index 6.5): central incisors largest, canines prominent, molars slightly shorter
            dc = abs(ti - 6.5)
            ls = 1.07 if dc < 1 else (0.95 if dc < 2 else (1.03 if dc < 3 else (0.93 if dc < 5 else 0.86)))
            ang = tn * (math.pi * 0.62)
            # Elliptical horseshoe curve: full wide smile in front, smoothly curving back behind the cheeks for molars
            x = M_CX + aw * math.sin(ang) * (1.0 - 0.08 * (tn * tn))
            yb = yf + ad * (1.0 - math.cos(ang)) * 0.78
            nx, ny = math.sin(ang), -math.cos(ang)
            rv2, ruv2 = [], []
            for ri, (db, zf, bg, uvv) in enumerate(prof):
                tb = bg * cr if ri in (3,4,5) else 0.0
                sc = (0.00055 * (1.0 - cr)) if ri == 3 else 0.0
                gr = (0.00075 * (1.0 - cr)) if ri in (3,4,5) else 0.0
                ro = db + gr - tb
                bv = bm.verts.new((x - nx*ro, yb - ny*ro, zb + sgn*(zf*th*ls + sc) + 0.0012*(tn*tn)*sgn))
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

    # Full sculpted anatomical 3D tongue + sublingual mouth-floor apron (eliminates black void when mouth opens!)
    tt, tb2, floor_ring = [], [], []
    t_nv, t_nu = 16, 20
    ty_start = lip_front_y + teeth_lower_dy + 0.0022
    ty_len   = 0.042
    for vi in range(t_nv + 1):
        vf = vi / float(t_nv)
        ty = ty_start + ty_len * vf
        # Wide organic tongue outline: rounded tip at front, full width filling the lower dental arch, tapering smoothly at throat
        tip_env = math.pow(max(0.02, math.sin(math.pi * (0.04 + 0.90 * vf))), 0.45)
        hw = cut_half_w * 0.86 * tip_env * (0.88 + 0.18 * smoothstep(0.15, 0.65, vf))
        # Realistic arched dorsum: tip rests behind & slightly below lower tooth tips, dorsum curves softly upward inside oral cavity!
        arch_z = 0.0062 * math.sin(math.pi * math.pow(vf, 0.85)) - 0.0045 * smoothstep(0.68, 1.0, vf)
        zm = M_Z - 0.0110 + tongue_lift + arch_z
        tk = 0.0052 * math.pow(max(0.08, math.sin(math.pi * (0.04 + 0.92 * vf))), 0.55)
        rt, rb, rf = [], [], []
        for ui in range(t_nu + 1):
            uf = -1.0 + 2.0 * (ui / float(t_nu))
            dm = math.sqrt(max(0.0, 1.0 - uf * uf))
            # Natural central longitudinal sulcus (median groove) along dorsum
            sulcus = -0.0014 * math.exp(-((uf / 0.24) ** 2)) * math.sin(math.pi * vf)
            # Soft rounded edge lip at sides of tongue
            z_top = zm + tk * (0.28 + 0.72 * dm) + sulcus
            z_bot = zm - tk * (0.35 + 0.55 * dm)
            # Tip curves slightly upward and back on underside
            bt = bm.verts.new((M_CX + hw * uf, ty, z_top)); bt[role_lay] = 6; tag_head_weight(bt); rt.append(bt)
            bb = bm.verts.new((M_CX + hw * uf * 0.96, ty + 0.0010 * (1.0 - vf), z_bot)); bb[role_lay] = 6; tag_head_weight(bb); rb.append(bb)
            # Sublingual floor-of-mouth apron tucked safely behind the lower jawbone (never pokes through chin groove!)
            fl_w = cut_half_w * 0.88 * (0.45 + 0.55 * math.sin(math.pi * (0.05 + 0.90 * vf)))
            fl_y = ty + 0.0070 * (1.0 - 0.7 * vf)
            bf = bm.verts.new((M_CX + fl_w * uf, fl_y, zm - 0.0055 - 0.0025 * vf)); bf[role_lay] = 6; tag_head_weight(bf); rf.append(bf)
        tt.append(rt); tb2.append(rb); floor_ring.append(rf)
    tf = []
    for vi in range(t_nv):
        for ui in range(t_nu):
            for q in (
                (tt[vi][ui], tt[vi][ui+1], tt[vi+1][ui+1], tt[vi+1][ui]),
                (tb2[vi][ui], tb2[vi+1][ui], tb2[vi+1][ui+1], tb2[vi][ui+1]),
                (floor_ring[vi][ui], floor_ring[vi][ui+1], floor_ring[vi+1][ui+1], floor_ring[vi+1][ui]),
            ):
                try:
                    f = bm.faces.new(q); f.material_index = idx_tongue; f.smooth = True
                    for l in f.loops:
                        l[uv_lay].uv = (0.5 + 0.45 * ((l.vert.co.x - M_CX) / max(0.01, cut_half_w)), max(0.0, min(1.0, (l.vert.co.y - ty_start) / ty_len)))
                    tf.append(f)
                except ValueError: pass
    # Stitch smooth rounded lateral rims & rounded front tip between top and bottom tongue surfaces!
    for vi in range(t_nv):
        for side_u in (0, t_nu):
            q = (tt[vi][side_u], tt[vi+1][side_u], tb2[vi+1][side_u], tb2[vi][side_u]) if side_u == t_nu else (tt[vi][side_u], tb2[vi][side_u], tb2[vi+1][side_u], tt[vi+1][side_u])
            try:
                f = bm.faces.new(q); f.material_index = idx_tongue; f.smooth = True; tf.append(f)
            except ValueError: pass
    for ui in range(t_nu):
        try:
            f = bm.faces.new((tt[0][ui], tb2[0][ui], tb2[0][ui+1], tt[0][ui+1]))
            f.material_index = idx_tongue; f.smooth = True; tf.append(f)
        except ValueError: pass
    bmesh.ops.recalc_face_normals(bm, faces=tf)

    bm.verts.ensure_lookup_table()
    roles = [v[role_lay] for v in bm.verts]
    lv_arr = [v[lash_v_lay] for v in bm.verts]
    # Capture neighbor adjacency on skin + inner-lip/mouthbag for smooth corner jaw-weight diffusion!
    adj_all = [[] for _ in range(len(bm.verts))]
    for v in bm.verts:
        if v[role_lay] in (0, 1, 2, 3, 7):
            adj_all[v.index] = [e.other_vert(v).index for e in v.link_edges if e.other_vert(v)[role_lay] in (0, 1, 2, 3, 7)]
    bm.to_mesh(me); bm.free(); me.update()

    # E. BAKE 9 MORPH TARGETS
    obj.shape_key_add(name="Basis", from_mix=False)
    base_cos = [v.co.copy() for v in me.vertices]

    def dist_inward_from_corner(x):
        """Distance inward from the nearest ACTUAL mouth cut corner (0.0 at or outside corners -> smooth C1 taper)."""
        if x <= cut_x_min or x >= cut_x_max:
            return 0.0
        return min(x - cut_x_min, cut_x_max - x)

    corner_taper_len = max(0.008, cut_half_w * 0.62)

    def m_weights(co, role):
        # Exclude upper teeth (4), lashes (10..16), eyeballs (20), and pinned lip corners (7) from tearing!
        if role in (4, 10, 12, 14, 16, 20): return [0.0, 0.0, 0.0, 0.0]
        if role == 7: return [0.0, 0.0, 0.0, 0.05]
        if role == 5: return [0.88, 0.0, 0.0, 0.0]  # lower teeth track lower lip closely!
        if role == 6: return [0.85, 0.0, 0.0, 0.0]  # sculpted tongue tracks lower jaw right behind lower teeth!
        dx = co.x - M_CX; dz = co.z - lip_seam_z(co.x)
        seam_corner_taper = smoothstep(0.0, corner_taper_len, dist_inward_from_corner(co.x))
        if role == 3:
            # MouthBag inner rings also taper smoothly to 0 at corners -> eliminates 13x corner quad stretch!
            bag_low = 1.0 - smoothstep(-0.006, 0.004, dz)
            return [0.55 * bag_low * seam_corner_taper, 0.0, 0.0, 0.0]
        if co.y > lip_front_y + 0.085 or co.z < M_Z - 0.083 or co.z > M_Z + 0.052:
            return [0.0, 0.0, 0.0, 0.0]

        ax = abs(dx)
        hm = 1.0 - smoothstep(cut_half_w * 0.45, cut_half_w * 1.45, ax)
        hj = 1.0 - smoothstep(0.026, 0.072, ax)
        ff = 1.0 - smoothstep(lip_front_y + 0.048, lip_front_y + 0.085, co.y)
        nf = smoothstep(M_Z - 0.076, M_Z - 0.050, co.z)

        if role == 1:
            lower_blend = 0.0
            upper_blend = 1.0
            jw = 0.0
        elif role == 2:
            lower_blend = 1.0
            upper_blend = 0.0
            jw = 0.94 * seam_corner_taper
        else:
            # Smooth continuous transition around & outside actual cut corners!
            d_in = dist_inward_from_corner(co.x)
            outside_t = 1.0 - smoothstep(0.0, 0.0035, d_in)
            hard_l = 1.0 if dz <= 0.0 else 0.0
            soft_l = 1.0 - smoothstep(-0.014, 0.003, dz)
            lower_blend = hard_l * (1.0 - outside_t) + soft_l * outside_t
            upper_blend = 1.0 - lower_blend

            lip_band = 1.0 - smoothstep(0.003, 0.018, max(0.0, -dz))
            x_weight = seam_corner_taper * lip_band + hj * (1.0 - lip_band)
            jw = x_weight * nf * ff * lower_blend

        ulw = ((1.0 - smoothstep(0.003, 0.017, max(0.0, dz))) * seam_corner_taper * ff) * upper_blend
        if role == 1: ulw = max(ulw, seam_corner_taper)
        llw = ((1.0 - smoothstep(0.003, 0.019, max(0.0, -dz))) * seam_corner_taper * ff) * lower_blend
        if role == 2: llw = max(llw, seam_corner_taper)
        fw = (1.0 - smoothstep(0.006, 0.024, abs(dz))) * hm * ff
        if role in (1, 2): fw = max(fw, seam_corner_taper)
        return [jw, ulw, llw, fw]

    mw = [m_weights(base_cos[i], roles[i]) for i in range(len(base_cos))]

    # Smooth jw around both mouth corners (skin + inner lip + mouthbag) so NO corner quad ever shears!
    corner_ids = [
        i for i in range(len(base_cos))
        if roles[i] in (0, 2, 3) and dist_inward_from_corner(base_cos[i].x) < 0.0065 and abs(base_cos[i].z - M_Z) < 0.018 and base_cos[i].y < lip_front_y + 0.055
    ]
    for _ in range(4):
        new_jw = {}
        for i in corner_ids:
            nbs = [j for j in adj_all[i] if not (roles[i] == 2 and roles[j] == 1) and not (roles[i] == 1 and roles[j] == 2)]
            if nbs:
                avg = sum(mw[j][0] for j in nbs) / len(nbs)
                new_jw[i] = mw[i][0] * 0.40 + avg * 0.60
        for i, val in new_jw.items():
            mw[i][0] = val

    def rjaw(p, ang):
        rel = p - JAW_PIVOT; c, s = math.cos(ang), math.sin(ang)
        return Vector((p.x, JAW_PIVOT.y + rel.y*c - rel.z*s, JAW_PIVOT.z + rel.y*s + rel.z*c))

    for name, fn in [
        ("jawOpen",   lambda co, w: (co.lerp(rjaw(co, math.radians(15.0)), w[0]) + Vector((0, -0.0009*w[1], 0.0028*w[1])))),
        ("viseme_O",  lambda co, w: (co.lerp(rjaw(co, math.radians(8.8)), w[0]) + Vector((-(co.x-M_CX)*0.28*w[3], -0.0062*w[3], 0.0014*w[1]-0.0010*w[2])))),
        ("viseme_E",  lambda co, w: (co.lerp(rjaw(co, math.radians(6.5)), w[0]) + Vector(((co.x-M_CX)*0.14*w[3], 0.0012*w[3], 0.0030*w[1]-0.0018*w[2]+0.0020*smoothstep(0.010,cut_half_w,abs(co.x-M_CX))*w[3])))),
        ("viseme_PP", lambda co, w: (co + Vector((0, 0.0020*(w[1]+w[2]), -0.0016*w[1]+0.0018*w[2])))),
        ("viseme_FF", lambda co, w: ((co.lerp(rjaw(co, math.radians(3.0)), w[0]) if w[2]<=1e-4 else co) + Vector((0, -0.0012*w[1]+0.0038*w[2], 0.0032*w[1]+0.0014*w[2])))),
    ]:
        sk = obj.shape_key_add(name=name, from_mix=False)
        for i, co in enumerate(base_cos): sk.data[i].co = fn(co, mw[i])

    sk = obj.shape_key_add(name="mouthSmile", from_mix=False)
    for i, co in enumerate(base_cos):
        dx = co.x - M_CX; dz = co.z - lip_seam_z(co.x)
        if co.y < lip_front_y + 0.055 and M_Z - 0.028 <= co.z <= M_Z + 0.037 and roles[i] not in (4, 5, 6, 20):
            wc = 1.0 - smoothstep(0.005, 0.032, math.hypot(min(abs(dx-cut_half_w*0.9), abs(dx+cut_half_w*0.9)), dz))
            sk.data[i].co = co + Vector((math.copysign(0.0028, dx)*wc, 0.0022*wc, 0.0052*wc))
        else:
            sk.data[i].co = co.copy()

    def make_blink(name, sides):
        sk = obj.shape_key_add(name=name, from_mix=False)
        act = [e for e in (EYE_R, EYE_L) if e["name"] in sides]
        for i, co in enumerate(base_cos):
            p = co.copy(); r = roles[i]; tv = lv_arr[i]
            # Separate 3D eyeballs (role 20) MUST NEVER be deformed or pushed backward!
            if r == 20:
                sk.data[i].co = p; continue
            if (r == 10 and "R" in sides) or (r == 14 and "L" in sides):
                eye = EYE_R if r == 10 else EYE_L
                xc = max(eye["x_min"]+1e-5, min(eye["x_max"]-1e-5, co.x)); zt, zb, ue = eye_curves(eye, xc)
                arch = broad_eyelid_arch(ue)
                p.z -= ((zt - zb) + 0.0008 + 0.0034 * (tv ** 1.15)) * arch
                p.y -= (0.0014 + 0.0005 * tv) * arch
                sk.data[i].co = p; continue
            if (r == 12 and "R" in sides) or (r == 16 and "L" in sides):
                eye = EYE_R if r == 12 else EYE_L
                xc = max(eye["x_min"]+1e-5, min(eye["x_max"]-1e-5, co.x)); zt, zb, ue = eye_curves(eye, xc)
                arch = broad_eyelid_arch(ue)
                p.z += 0.0014 * arch
                sk.data[i].co = p; continue
            if r == 0 and co.y < -0.055:
                for eye in act:
                    ex0 = eye["x_min"] - 0.0050; ex1 = eye["x_max"] + 0.0050
                    if ex0 <= co.x <= ex1:
                        xc = max(eye["x_min"]+1e-5, min(eye["x_max"]-1e-5, co.x)); zt, zb, ue = eye_curves(eye, xc)
                        upad = max(0.0, min(1.0, (co.x - ex0) / max(1e-6, ex1 - ex0)))
                        arch = broad_eyelid_arch(upad)
                        if arch < 0.01: continue
                        span = max(0.002, zt - zb)
                        lid_h = 0.0145
                        if zt - 0.0025 <= co.z <= zt + lid_h:
                            wv = ((1.0 - smoothstep(0.0, lid_h, co.z - zt)) ** 1.15) if co.z >= zt else (1.0 - smoothstep(0.0, 0.0025, zt - co.z))
                            w = wv * arch
                            p.z = co.z * (1.0 - w) + (zb - 0.0008 * arch) * w
                            # Drape smoothly OVER the eyeball front surface (convex dome, zero clipping!)
                            ref_y = (eye_front_y_map[eye["name"]] - 0.0016) if has_separate_eyeballs else (min(co.y, probe_eye_y(xc, 0.5*(zt+zb))) - 0.0018)
                            target_y = min(co.y, ref_y)
                            p.y = co.y * (1.0 - w * 0.85) + target_y * (w * 0.85)
                        elif (not has_separate_eyeballs) and (zb + 0.0010 < co.z < zt - 0.0025):
                            # Variant C invagination ONLY for monolithic painted-eye Tripo meshes!
                            wi = (math.sin(math.pi * max(0.0, min(1.0, (co.z - zb)/span))) ** 0.45) * arch
                            p.y += 0.0056 * wi; p.z = co.z * (1.0 - 0.50 * wi) + (zb + 0.0010) * (0.50 * wi)
                        elif zb - 0.0055 <= co.z <= zb + 0.0012:
                            wb = (1.0 - smoothstep(0.0, 0.0055, abs(co.z - zb))) * arch
                            p.z += 0.0016 * wb
                            if has_separate_eyeballs:
                                p.y = min(p.y, eye_front_y_map[eye["name"]] - 0.0012) * (wb * 0.6) + p.y * (1.0 - wb * 0.6)
                            else:
                                p.y -= 0.0004 * wb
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

    # Save debug blend (in meters) if requested, for rapid macro rendering before cm conversion
    if cfg.get("save_verify_blend", False):
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out_dir, "face_rig_verify_m.blend"))

    # CRITICAL UNREAL ENGINE SCALE CONVERSION (prevents root/head bone scale=(100,100,100) & giant sockets!):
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
