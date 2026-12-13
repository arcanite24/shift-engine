// Hand-written AArch64 NEON/FMA BVH8 / TriPacket8 raycast and sphere AABB
// gather kernels tuned for Apple Silicon (M1-M4) and ARM64 Linux/Android.
//
// Key Apple Silicon microarchitectural wins:
//   1. All 16 ray/slab/MT constants pinned in v16..v31; d8..d15 saved once so
//      MT_HALF4 has 14 live scratch NEON regs (v0..v13) -> ZERO spills and
//      ZERO redundant loads of e1/e2!
//   2. 8-wide BVH8 slab test uses ldp q,q + FMA + fminnm/fmaxnm and merges
//      all 8 child hit bits into ONE single addv+fmov transfer.
//   3. Branchless 100% division-free Moller-Trumbore merges all 8 triangle
//      candidate bits across both halves into ONE single addv+fmov (cutting
//      6 cross-domain NEON->GPR stalls down to 1!).
//   4. Direct float32 s28 (best_f) pruning in trav/leaf/push loops eliminates
//      per-node FP64 conversions and memory loads.
//
// AAPCS64 ABI: x0 = params ptr. Never touches x18.

#include "fh1data/arm64_asm_macros.inc"

// ---- Bvh8RaycastParams offsets ----
#define RC_NODES        0
#define RC_PACKETS      8
#define RC_POSITIONS    16
#define RC_OX           24
#define RC_OY           32
#define RC_OZ           40
#define RC_DX           48
#define RC_DY           56
#define RC_DZ           64
#define RC_BEST         72
#define RC_BEST_NX      80
#define RC_BEST_NY      88
#define RC_BEST_NZ      96
#define RC_BEST_T       104
#define RC_FOX          112
#define RC_FOY          116
#define RC_FOZ          120
#define RC_FDX          124
#define RC_FDY          128
#define RC_FDZ          132
#define RC_FIX          136
#define RC_FIY          140
#define RC_FIZ          144
#define RC_NOX_IX       148
#define RC_NOY_IY       152
#define RC_NOZ_IZ       156
#define RC_USE_FMA_SLAB 160

// ---- Bvh8Node offsets (sizeof == 256) ----
#define N8_LO_X         0
#define N8_LO_Y         32
#define N8_LO_Z         64
#define N8_HI_X         96
#define N8_HI_Y         128
#define N8_HI_Z         160
#define N8_CHILD        192
#define N8_COUNT        224
#define N8_VALID_MASK   240

// ---- TriPacket8 offsets (sizeof == 352) ----
#define P8_AX           0
#define P8_AY           32
#define P8_AZ           64
#define P8_E1X          96
#define P8_E1Y          128
#define P8_E1Z          160
#define P8_E2X          192
#define P8_E2Y          224
#define P8_E2Z          256
#define P8_TRI_IDX      288
#define P8_VALID_MASK   320
#define P8_SIZE         352

// ---- Stack layout (16-byte aligned) ----
//   [sp +    0 ..   79] : saved x19..x28 (80 B)
//   [sp +   80 ..  143] : saved d8..d15  (64 B)
//   [sp +  144 ..  175] : tnear[8]       (32 B)
//   [sp +  176 ..  239] : inner[8]       (64 B: {int32 node, float tmin})
//   [sp +  240 ..  351] : FP64 exact_ray_tri scratch (112 B)
//   [sp +  352 .. 1375] : traversal stack[128] (1024 B)
#define STK_D8          80
#define STK_TNEAR       144
#define STK_INNER       176
#define STK_EXACT       240
#define STK_TRAV        352
#define STK_SIZE        1376

#define EX_E1X          (STK_EXACT + 0)
#define EX_E1Y          (STK_EXACT + 8)
#define EX_E1Z          (STK_EXACT + 16)
#define EX_E2X          (STK_EXACT + 24)
#define EX_E2Y          (STK_EXACT + 32)
#define EX_E2Z          (STK_EXACT + 40)
#define EX_SX           (STK_EXACT + 48)
#define EX_SY           (STK_EXACT + 56)
#define EX_SZ           (STK_EXACT + 64)
#define EX_ID           (STK_EXACT + 72)
#define EX_U            (STK_EXACT + 80)

// ---- Bvh8SphereGatherParams offsets ----
#define SG_NODES        0
#define SG_PACKETS      8
#define SG_OUT_TRIS     16
#define SG_OUT_CAP      24
#define SG_OUT_COUNT    32
#define SG_LOX          36
#define SG_LOY          40
#define SG_LOZ          44
#define SG_HIX          48
#define SG_HIY          52
#define SG_HIZ          56

// ===========================================================================
// Zero-spill, zero-branch, division-free 4-lane NEON Moller-Trumbore macro
// Input:  x25 = TriPacket8*, half_off = 0 or 16
// Output: \out_mask (4s lane mask: 0xFFFFFFFF if candidate, else 0)
// Clobbers: v0..v13 ONLY (preserves v14, v15, v16..v31!).
// ===========================================================================
.macro MT_HALF4_FAST half_off, out_mask
    // Load e2 once -> v0=e2x, v1=e2y, v2=e2z (kept live until dot(e2, q)!)
    ldr     q0, [x25, #(P8_E2X + \half_off)]
    ldr     q1, [x25, #(P8_E2Y + \half_off)]
    ldr     q2, [x25, #(P8_E2Z + \half_off)]

    // p = cross(dir, e2) -> v3=px, v4=py, v5=pz
    fmul    v3.4s, v20.4s, v2.4s            // dy * e2z
    fmls    v3.4s, v21.4s, v1.4s            // px = dy*e2z - dz*e2y
    fmul    v4.4s, v21.4s, v0.4s            // dz * e2x
    fmls    v4.4s, v19.4s, v2.4s            // py = dz*e2x - dx*e2z
    fmul    v5.4s, v19.4s, v1.4s            // dx * e2y
    fmls    v5.4s, v20.4s, v0.4s            // pz = dx*e2y - dy*e2x

    // Load e1 once -> v6=e1x, v7=e1y, v8=e1z (kept live until cross(s, e1)!)
    ldr     q6, [x25, #(P8_E1X + \half_off)]
    ldr     q7, [x25, #(P8_E1Y + \half_off)]
    ldr     q8, [x25, #(P8_E1Z + \half_off)]

    // det = dot(e1, p) -> v9=abs_det, v10=sign_det
    fmul    v9.4s, v6.4s, v3.4s
    fmla    v9.4s, v7.4s, v4.4s
    fmla    v9.4s, v8.4s, v5.4s
    and     v10.16b, v9.16b, v29.16b        // sign_det
    fabs    v9.4s, v9.4s                    // abs_det

    // mask = (abs_det > 1e-12) -> v11
    dup     v12.4s, v30.s[0]
    fcmgt   v11.4s, v9.4s, v12.4s

    // s = origin - a -> v12=sx, v13=sy, v4=sz (reusing dead py/pz!)
    // u_num = dot(s, p) XOR sign_det -> v3
    ldr     q12, [x25, #(P8_AX + \half_off)]
    ldr     q13, [x25, #(P8_AY + \half_off)]
    fsub    v12.4s, v16.4s, v12.4s          // sx
    fsub    v13.4s, v17.4s, v13.4s          // sy
    fmul    v3.4s, v3.4s, v12.4s
    fmla    v3.4s, v4.4s, v13.4s
    ldr     q4, [x25, #(P8_AZ + \half_off)]
    fsub    v4.4s, v18.4s, v4.4s            // sz
    fmla    v3.4s, v5.4s, v4.4s
    eor     v3.16b, v3.16b, v10.16b         // v3 = u_num

    // q = cross(s, e1) -> v5=qx, v4=qy, v8=qz (zero spills, zero e1 reloads!)
    fmul    v5.4s, v13.4s, v8.4s            // sy * e1z
    fmls    v5.4s, v4.4s, v7.4s             // qx = sy*e1z - sz*e1y
    fmul    v4.4s, v4.4s, v6.4s             // sz * e1x
    fmls    v4.4s, v12.4s, v8.4s            // qy = sz*e1x - sx*e1z
    fmul    v8.4s, v12.4s, v7.4s            // sx * e1y
    fmls    v8.4s, v13.4s, v6.4s            // qz = sx*e1y - sy*e1x

    // v_num = dot(dir, q) XOR sign_det -> v6
    fmul    v6.4s, v19.4s, v5.4s
    fmla    v6.4s, v20.4s, v4.4s
    fmla    v6.4s, v21.4s, v8.4s
    eor     v6.16b, v6.16b, v10.16b         // v6 = v_num

    // t_num = dot(e2, q) XOR sign_det -> v7 (e2 still in v0,v1,v2!)
    fmul    v7.4s, v0.4s, v5.4s
    fmla    v7.4s, v1.4s, v4.4s
    fmla    v7.4s, v2.4s, v8.4s
    eor     v7.16b, v7.16b, v10.16b         // v7 = t_num

    // Division-free bounds (all independent, fills all 4 NEON pipes on M4!)
    fmul    v12.4s, v9.4s, v30.s[1]         // -1e-4 * abs_det
    fmul    v13.4s, v9.4s, v30.s[2]         // 1.0001 * abs_det
    fadd    v0.4s, v3.4s, v6.4s             // u_num + v_num
    fmul    v1.4s, v9.4s, v30.s[3]          // -1e-3 * abs_det
    fmul    v2.4s, v9.4s, v28.4s            // best_f * abs_det

    fcmge   v4.4s, v3.4s, v12.4s            // u_num >= neg
    fcmge   v5.4s, v13.4s, v3.4s            // u_num <= pos
    fcmge   v8.4s, v6.4s, v12.4s            // v_num >= neg
    fcmge   v0.4s, v13.4s, v0.4s            // u+v <= pos
    fcmge   v1.4s, v7.4s, v1.4s             // t_num >= t_neg
    fcmge   v2.4s, v2.4s, v7.4s             // t_num <= best_f*abs_det

    and     v4.16b, v4.16b, v5.16b
    and     v8.16b, v8.16b, v0.16b
    and     v1.16b, v1.16b, v2.16b
    and     v4.16b, v4.16b, v8.16b
    and     v1.16b, v1.16b, v11.16b
    and     \out_mask\().16b, v4.16b, v1.16b
.endm

// ===========================================================================
// void shift_bvh8_raycast_neon(Bvh8RaycastParams* p)
//   x0 = p
// ===========================================================================
ASM_FUNC_BEGIN(shift_bvh8_raycast_neon)
    sub     sp, sp, #STK_SIZE
    stp     x19, x20, [sp, #0]
    stp     x21, x22, [sp, #16]
    stp     x23, x24, [sp, #32]
    stp     x25, x26, [sp, #48]
    stp     x27, x28, [sp, #64]
    stp     d8,  d9,  [sp, #(STK_D8 + 0)]
    stp     d10, d11, [sp, #(STK_D8 + 16)]
    stp     d12, d13, [sp, #(STK_D8 + 32)]
    stp     d14, d15, [sp, #(STK_D8 + 48)]

    mov     x19, x0                         // x19 = Bvh8RaycastParams*
    ldr     x20, [x19, #RC_NODES]           // x20 = nodes
    ldr     x21, [x19, #RC_PACKETS]         // x21 = packets
    ldr     x22, [x19, #RC_POSITIONS]       // x22 = positions
    ldr     w27, [x19, #RC_USE_FMA_SLAB]    // w27 = use_fma_slab

    // Pin ALL ray/slab/MT constants in v15..v31!
    ldr     s0, [x19, #RC_FOX]
    dup     v16.4s, v0.s[0]
    ldr     s0, [x19, #RC_FOY]
    dup     v17.4s, v0.s[0]
    ldr     s0, [x19, #RC_FOZ]
    dup     v18.4s, v0.s[0]
    ldr     s0, [x19, #RC_FDX]
    dup     v19.4s, v0.s[0]
    ldr     s0, [x19, #RC_FDY]
    dup     v20.4s, v0.s[0]
    ldr     s0, [x19, #RC_FDZ]
    dup     v21.4s, v0.s[0]
    ldr     s0, [x19, #RC_FIX]
    dup     v22.4s, v0.s[0]
    ldr     s0, [x19, #RC_FIY]
    dup     v23.4s, v0.s[0]
    ldr     s0, [x19, #RC_FIZ]
    dup     v24.4s, v0.s[0]
    ldr     s0, [x19, #RC_NOX_IX]
    dup     v25.4s, v0.s[0]
    ldr     s0, [x19, #RC_NOY_IY]
    dup     v26.4s, v0.s[0]
    ldr     s0, [x19, #RC_NOZ_IZ]
    dup     v27.4s, v0.s[0]

    ldr     d0, [x19, #RC_BEST]
    fcvt    s0, d0
    ldr     s1, L_b8_best_pad_f
    fadd    s0, s0, s1
    dup     v28.4s, v0.s[0]                 // v28 / s28 = float(best) + 1e-3f
    ldr     q29, L_b8_sign_mask             // 0x80000000
    ldr     q30, L_b8_mt_consts             // [1e-12, -1e-4, 1.0001, -1e-3]
    ldr     q31, L_b8_lane_bits_lo          // [1, 2, 4, 8]
    ldr     q15, L_b8_lane_bits_hi          // [16, 32, 64, 128]

    // Push root {0, 0.0f} onto traversal stack
    add     x28, sp, #STK_TRAV
    str     xzr, [x28]
    mov     w23, #1                         // w23 = stack top

.p2align 4
L_b8_trav:
    subs    w23, w23, #1
    b.lt    L_b8_done

    add     x1, x28, x23, lsl #3
    ldr     w2, [x1, #0]                    // node_idx
    ldr     s0, [x1, #4]                    // tmin
    fcmp    s0, s28                         // tmin > float(best) + 1e-3f?
    b.gt    L_b8_trav

    // x24 = &nodes[node_idx] (node_idx << 8)
    add     x24, x20, x2, lsl #8

    // ---- 8-wide NEON+FMA AABB slab test (all ldp q,q + dual-issue!) ----
    cbz     w27, L_b8_slab_unfused

    // X axis (8 children simultaneously)
    ldp     q0, q1, [x24, #N8_LO_X]
    ldp     q2, q3, [x24, #N8_HI_X]
    mov     v4.16b, v25.16b
    mov     v5.16b, v25.16b
    mov     v6.16b, v25.16b
    mov     v7.16b, v25.16b
    fmla    v4.4s, v0.4s, v22.4s            // tx0_lo
    fmla    v5.4s, v1.4s, v22.4s            // tx0_hi
    fmla    v6.4s, v2.4s, v22.4s            // tx1_lo
    fmla    v7.4s, v3.4s, v22.4s            // tx1_hi
    fminnm  v0.4s, v4.4s, v6.4s             // tmin_lo
    fmaxnm  v2.4s, v4.4s, v6.4s             // tmax_lo
    fminnm  v1.4s, v5.4s, v7.4s             // tmin_hi
    fmaxnm  v3.4s, v5.4s, v7.4s             // tmax_hi

    // Y axis (ldp q,q for BOTH lo and hi in parallel!)
    ldp     q8, q9, [x24, #N8_LO_Y]
    ldp     q10, q11, [x24, #N8_HI_Y]
    mov     v4.16b, v26.16b
    mov     v5.16b, v26.16b
    mov     v6.16b, v26.16b
    mov     v7.16b, v26.16b
    fmla    v4.4s, v8.4s, v23.4s            // ty0_lo
    fmla    v5.4s, v9.4s, v23.4s            // ty0_hi
    fmla    v6.4s, v10.4s, v23.4s           // ty1_lo
    fmla    v7.4s, v11.4s, v23.4s           // ty1_hi
    fminnm  v8.4s, v4.4s, v6.4s
    fmaxnm  v10.4s, v4.4s, v6.4s
    fminnm  v9.4s, v5.4s, v7.4s
    fmaxnm  v11.4s, v5.4s, v7.4s
    fmaxnm  v0.4s, v0.4s, v8.4s
    fminnm  v2.4s, v2.4s, v10.4s
    fmaxnm  v1.4s, v1.4s, v9.4s
    fminnm  v3.4s, v3.4s, v11.4s

    // Z axis (ldp q,q for BOTH lo and hi in parallel!)
    ldp     q8, q9, [x24, #N8_LO_Z]
    ldp     q10, q11, [x24, #N8_HI_Z]
    mov     v4.16b, v27.16b
    mov     v5.16b, v27.16b
    mov     v6.16b, v27.16b
    mov     v7.16b, v27.16b
    fmla    v4.4s, v8.4s, v24.4s            // tz0_lo
    fmla    v5.4s, v9.4s, v24.4s            // tz0_hi
    fmla    v6.4s, v10.4s, v24.4s           // tz1_lo
    fmla    v7.4s, v11.4s, v24.4s           // tz1_hi
    fminnm  v8.4s, v4.4s, v6.4s
    fmaxnm  v10.4s, v4.4s, v6.4s
    fminnm  v9.4s, v5.4s, v7.4s
    fmaxnm  v11.4s, v5.4s, v7.4s
    fmaxnm  v0.4s, v0.4s, v8.4s
    fminnm  v2.4s, v2.4s, v10.4s
    fmaxnm  v1.4s, v1.4s, v9.4s
    fminnm  v3.4s, v3.4s, v11.4s
    b       L_b8_slab_finish

L_b8_slab_unfused:
    // Fallback unfused (box - o) * inv_d when -o*inv_d is non-finite
    ldp     q4, q5, [x24, #N8_LO_X]
    ldp     q6, q7, [x24, #N8_HI_X]
    fsub    v4.4s, v4.4s, v16.4s
    fsub    v5.4s, v5.4s, v16.4s
    fsub    v6.4s, v6.4s, v16.4s
    fsub    v7.4s, v7.4s, v16.4s
    fmul    v4.4s, v4.4s, v22.4s
    fmul    v5.4s, v5.4s, v22.4s
    fmul    v6.4s, v6.4s, v22.4s
    fmul    v7.4s, v7.4s, v22.4s
    fminnm  v0.4s, v4.4s, v6.4s
    fmaxnm  v2.4s, v4.4s, v6.4s
    fminnm  v1.4s, v5.4s, v7.4s
    fmaxnm  v3.4s, v5.4s, v7.4s

    ldp     q4, q5, [x24, #N8_LO_Y]
    ldp     q6, q7, [x24, #N8_HI_Y]
    fsub    v4.4s, v4.4s, v17.4s
    fsub    v5.4s, v5.4s, v17.4s
    fsub    v6.4s, v6.4s, v17.4s
    fsub    v7.4s, v7.4s, v17.4s
    fmul    v4.4s, v4.4s, v23.4s
    fmul    v5.4s, v5.4s, v23.4s
    fmul    v6.4s, v6.4s, v23.4s
    fmul    v7.4s, v7.4s, v23.4s
    fminnm  v8.4s, v4.4s, v6.4s
    fmaxnm  v10.4s, v4.4s, v6.4s
    fminnm  v9.4s, v5.4s, v7.4s
    fmaxnm  v11.4s, v5.4s, v7.4s
    fmaxnm  v0.4s, v0.4s, v8.4s
    fminnm  v2.4s, v2.4s, v10.4s
    fmaxnm  v1.4s, v1.4s, v9.4s
    fminnm  v3.4s, v3.4s, v11.4s

    ldp     q4, q5, [x24, #N8_LO_Z]
    ldp     q6, q7, [x24, #N8_HI_Z]
    fsub    v4.4s, v4.4s, v18.4s
    fsub    v5.4s, v5.4s, v18.4s
    fsub    v6.4s, v6.4s, v18.4s
    fsub    v7.4s, v7.4s, v18.4s
    fmul    v4.4s, v4.4s, v24.4s
    fmul    v5.4s, v5.4s, v24.4s
    fmul    v6.4s, v6.4s, v24.4s
    fmul    v7.4s, v7.4s, v24.4s
    fminnm  v8.4s, v4.4s, v6.4s
    fmaxnm  v10.4s, v4.4s, v6.4s
    fminnm  v9.4s, v5.4s, v7.4s
    fmaxnm  v11.4s, v5.4s, v7.4s
    fmaxnm  v0.4s, v0.4s, v8.4s
    fminnm  v2.4s, v2.4s, v10.4s
    fmaxnm  v1.4s, v1.4s, v9.4s
    fminnm  v3.4s, v3.4s, v11.4s

L_b8_slab_finish:
    movi    v4.4s, #0
    fmaxnm  v0.4s, v0.4s, v4.4s             // tmin_lo = max(tmin_lo, 0)
    fmaxnm  v1.4s, v1.4s, v4.4s             // tmin_hi = max(tmin_hi, 0)
    fminnm  v2.4s, v2.4s, v28.4s            // tmax_lo = min(tmax_lo, best_f)
    fminnm  v3.4s, v3.4s, v28.4s            // tmax_hi = min(tmax_hi, best_f)
    stp     q0, q1, [sp, #STK_TNEAR]

    // Merge all 8 child hit bits into ONE addv + ONE fmov!
    fcmge   v2.4s, v2.4s, v0.4s
    fcmge   v3.4s, v3.4s, v1.4s
    and     v2.16b, v2.16b, v31.16b         // {1,2,4,8}
    and     v3.16b, v3.16b, v15.16b         // {16,32,64,128}
    orr     v2.16b, v2.16b, v3.16b
    addv    s2, v2.4s
    fmov    w26, s2                         // 8-bit hit_mask
    ldr     w3, [x24, #N8_VALID_MASK]
    ands    w26, w26, w3
    b.eq    L_b8_trav

    // Iterate hit children via rbit + clz; w14 = n_inner
    mov     w14, #0
    add     x15, sp, #STK_INNER

.p2align 4
L_b8_child_loop:
    cbz     w26, L_b8_sort_inner
    rbit    w1, w26
    clz     w1, w1                          // w1 = child lane 0..7
    sub     w2, w26, #1
    and     w26, w26, w2                    // clear lowest set bit

    add     x3, x24, #N8_CHILD
    ldr     w4, [x3, x1, lsl #2]            // ch = node.child[c]
    tbnz    w4, #31, L_b8_hit_leaf          // ch < 0 => leaf!

    // Internal child -> inner[w14++] = {ch, tnear[c]}
    add     x5, sp, #STK_TNEAR
    ldr     w6, [x5, x1, lsl #2]
    add     x7, x15, x14, lsl #3
    str     w4, [x7, #0]
    str     w6, [x7, #4]
    add     w14, w14, #1
    b       L_b8_child_loop

L_b8_hit_leaf:
    // Fast float32 leaf prune against s28 (best_f)
    add     x5, sp, #STK_TNEAR
    ldr     s0, [x5, x1, lsl #2]
    fcmp    s0, s28
    b.gt    L_b8_child_loop

    // pkt_begin = ~ch, pkt_count = node.count[c]
    mvn     w4, w4
    add     x3, x24, #N8_COUNT
    ldrh    w12, [x3, x1, lsl #1]           // w12 = pkt_count
    cbz     w12, L_b8_child_loop

    mov     w5, #P8_SIZE
    umull   x6, w4, w5
    add     x25, x21, x6                    // x25 = &packets[pkt_begin]

.p2align 4
L_b8_pkt_loop:
    // Zero-spill, zero-branch 8-wide division-free Moller-Trumbore:
    // Skip upper 4 lanes completely when packet holds <= 4 triangles!
    ldr     w1, [x25, #P8_VALID_MASK]
    MT_HALF4_FAST 0, v14
    and     v14.16b, v14.16b, v31.16b       // {1,2,4,8}
    tst     w1, #0xF0
    b.eq    L_b8_pkt_lo_only
    MT_HALF4_FAST 16, v11
    and     v11.16b, v11.16b, v15.16b       // {16,32,64,128}
    orr     v14.16b, v14.16b, v11.16b
L_b8_pkt_lo_only:
    addv    s14, v14.4s
    fmov    w13, s14                        // 8-bit candidate mask
    ands    w13, w13, w1
    b.eq    L_b8_next_pkt

    // ---- Exact FP64 double refinement (uses only d0..d7, preserves v15..v31!) ----
.p2align 4
L_b8_cand_loop:
    rbit    w1, w13
    clz     w1, w1                          // lane 0..7
    sub     w2, w13, #1
    and     w13, w13, w2

    add     x3, x25, #P8_TRI_IDX
    ldr     w9, [x3, x1, lsl #2]            // x9 = tri_idx (zero-extended)
    add     x3, x9, x9, lsl #3              // tri_idx * 9
    add     x3, x22, x3, lsl #2             // &positions[tri_idx * 3]

    // pa = double(a[0..2]), s = origin - pa, e1 = b - pa, e2 = c - pa
    ldr     s0, [x3, #0]
    fcvt    d0, s0
    ldr     s1, [x3, #4]
    fcvt    d1, s1
    ldr     s2, [x3, #8]
    fcvt    d2, s2

    ldr     d3, [x19, #RC_OX]
    fsub    d3, d3, d0
    str     d3, [sp, #EX_SX]
    ldr     d3, [x19, #RC_OY]
    fsub    d3, d3, d1
    str     d3, [sp, #EX_SY]
    ldr     d3, [x19, #RC_OZ]
    fsub    d3, d3, d2
    str     d3, [sp, #EX_SZ]

    ldr     s3, [x3, #12]
    fcvt    d3, s3
    fsub    d3, d3, d0
    str     d3, [sp, #EX_E1X]
    ldr     s4, [x3, #16]
    fcvt    d4, s4
    fsub    d4, d4, d1
    str     d4, [sp, #EX_E1Y]
    ldr     s5, [x3, #20]
    fcvt    d5, s5
    fsub    d5, d5, d2
    str     d5, [sp, #EX_E1Z]

    ldr     s3, [x3, #24]
    fcvt    d3, s3
    fsub    d3, d3, d0
    str     d3, [sp, #EX_E2X]
    ldr     s4, [x3, #28]
    fcvt    d4, s4
    fsub    d4, d4, d1
    str     d4, [sp, #EX_E2Y]
    ldr     s5, [x3, #32]
    fcvt    d5, s5
    fsub    d5, d5, d2
    str     d5, [sp, #EX_E2Z]

    // p = cross(dir, e2) -> d0=px, d1=py, d2=pz (d3=e2x, d4=e2y, d5=e2z)
    ldr     d6, [x19, #RC_DY]
    ldr     d7, [x19, #RC_DZ]
    fmul    d0, d6, d5
    fmsub   d0, d7, d4, d0
    fmul    d1, d7, d3
    ldr     d7, [x19, #RC_DX]
    fmsub   d1, d7, d5, d1
    fmul    d2, d7, d4
    fmsub   d2, d6, d3, d2

    // det = dot(e1, p)
    ldr     d3, [sp, #EX_E1X]
    ldr     d4, [sp, #EX_E1Y]
    ldr     d5, [sp, #EX_E1Z]
    fmul    d3, d3, d0
    fmadd   d3, d4, d1, d3
    fmadd   d3, d5, d2, d3

    fabs    d4, d3
    ldr     d5, L_b8_eps_d
    fcmp    d4, d5
    b.ge    L_b8_det_ok
    b       L_b8_cand_next
L_b8_det_ok:

    // id = 1.0 / det
    fmov    d4, #1.0
    fdiv    d4, d4, d3
    str     d4, [sp, #EX_ID]

    // u = dot(s, p) * id
    ldr     d5, [sp, #EX_SX]
    ldr     d6, [sp, #EX_SY]
    ldr     d7, [sp, #EX_SZ]
    fmul    d0, d0, d5
    fmadd   d0, d1, d6, d0
    fmadd   d0, d2, d7, d0
    fmul    d0, d0, d4
    ldr     d1, L_b8_neg_edge_d
    fcmp    d0, d1
    b.ge    L_b8_u_ge0
    b       L_b8_cand_next
L_b8_u_ge0:
    ldr     d1, L_b8_one_edge_d
    fcmp    d0, d1
    b.le    L_b8_u_le1
    b       L_b8_cand_next
L_b8_u_le1:
    str     d0, [sp, #EX_U]

    // q = cross(s, e1) -> d0=qx, d1=qy, d2=qz
    ldr     d3, [sp, #EX_E1Z]
    ldr     d4, [sp, #EX_E1Y]
    fmul    d0, d6, d3
    fmsub   d0, d7, d4, d0
    ldr     d4, [sp, #EX_E1X]
    fmul    d1, d7, d4
    fmsub   d1, d5, d3, d1
    ldr     d3, [sp, #EX_E1Y]
    fmul    d2, d5, d3
    fmsub   d2, d6, d4, d2

    // v = dot(dir, q) * id
    ldr     d3, [x19, #RC_DX]
    ldr     d4, [x19, #RC_DY]
    ldr     d5, [x19, #RC_DZ]
    ldr     d6, [sp, #EX_ID]
    fmul    d3, d3, d0
    fmadd   d3, d4, d1, d3
    fmadd   d3, d5, d2, d3
    fmul    d3, d3, d6
    ldr     d4, L_b8_neg_edge_d
    fcmp    d3, d4
    b.ge    L_b8_v_ge0
    b       L_b8_cand_next
L_b8_v_ge0:
    ldr     d4, [sp, #EX_U]
    fadd    d4, d4, d3
    ldr     d5, L_b8_one_edge_d
    fcmp    d4, d5
    b.le    L_b8_uv_le1
    b       L_b8_cand_next
L_b8_uv_le1:

    // d = dot(e2, q) * id
    ldr     d3, [sp, #EX_E2X]
    ldr     d4, [sp, #EX_E2Y]
    ldr     d5, [sp, #EX_E2Z]
    fmul    d3, d3, d0
    fmadd   d3, d4, d1, d3
    fmadd   d3, d5, d2, d3
    fmul    d3, d3, d6
    fcmp    d3, #0.0
    b.ge    L_b8_d_ge0
    b       L_b8_cand_next
L_b8_d_ge0:
    ldr     d4, [x19, #RC_BEST]
    fcmp    d3, d4
    b.mi    L_b8_hit_accept
    b       L_b8_cand_next

L_b8_hit_accept:
    str     d3, [x19, #RC_BEST]
    str     x9, [x19, #RC_BEST_T]
    fcvt    s0, d3
    ldr     s1, L_b8_best_pad_f
    fadd    s0, s0, s1
    dup     v28.4s, v0.s[0]                 // tighten s28 / v28 immediately!

    // best_n = cross(e1, e2)
    ldr     d0, [sp, #EX_E1X]
    ldr     d1, [sp, #EX_E1Y]
    ldr     d2, [sp, #EX_E1Z]
    ldr     d3, [sp, #EX_E2X]
    ldr     d4, [sp, #EX_E2Y]
    ldr     d5, [sp, #EX_E2Z]
    fmul    d6, d1, d5
    fmsub   d6, d2, d4, d6
    str     d6, [x19, #RC_BEST_NX]
    fmul    d6, d2, d3
    fmsub   d6, d0, d5, d6
    str     d6, [x19, #RC_BEST_NY]
    fmul    d6, d0, d4
    fmsub   d6, d1, d3, d6
    str     d6, [x19, #RC_BEST_NZ]

L_b8_cand_next:
    cbnz    w13, L_b8_cand_loop

L_b8_next_pkt:
    add     x25, x25, #P8_SIZE
    subs    w12, w12, #1
    b.ne    L_b8_pkt_loop
    b       L_b8_child_loop

    // ---- Insertion sort inner[0..w14-1] descending by tmin ----
.p2align 4
L_b8_sort_inner:
    cbz     w14, L_b8_trav
    cmp     w14, #1
    b.eq    L_b8_push_inner

    mov     w1, #1                          // a = 1
L_b8_sort_outer:
    add     x2, x15, x1, lsl #3
    ldr     w3, [x2, #0]                    // key.node
    ldr     s0, [x2, #4]                    // key.tmin
    sub     w4, w1, #1                      // b = a - 1
L_b8_sort_shift:
    add     x5, x15, x4, lsl #3
    ldr     s1, [x5, #4]
    fcmp    s1, s0
    b.ge    L_b8_sort_place
    ldr     w6, [x5, #0]
    str     w6, [x5, #8]
    str     s1, [x5, #12]
    subs    w4, w4, #1
    b.ge    L_b8_sort_shift
L_b8_sort_place:
    add     w4, w4, #1
    add     x5, x15, x4, lsl #3
    str     w3, [x5, #0]
    str     s0, [x5, #4]
    add     w1, w1, #1
    cmp     w1, w14
    b.lt    L_b8_sort_outer

L_b8_push_inner:
    mov     w1, #0
L_b8_push_loop:
    cmp     w23, #128
    b.ge    L_b8_trav
    add     x2, x15, x1, lsl #3
    ldr     s0, [x2, #4]
    fcmp    s0, s28                         // tmin > float(best) + 1e-3f?
    b.gt    L_b8_push_next
    ldr     w3, [x2, #0]
    add     x4, x28, x23, lsl #3
    str     w3, [x4, #0]
    str     s0, [x4, #4]
    add     w23, w23, #1
L_b8_push_next:
    add     w1, w1, #1
    cmp     w1, w14
    b.lt    L_b8_push_loop
    b       L_b8_trav

L_b8_done:
    ldp     d14, d15, [sp, #(STK_D8 + 48)]
    ldp     d12, d13, [sp, #(STK_D8 + 32)]
    ldp     d10, d11, [sp, #(STK_D8 + 16)]
    ldp     d8,  d9,  [sp, #(STK_D8 + 0)]
    ldp     x27, x28, [sp, #64]
    ldp     x25, x26, [sp, #48]
    ldp     x23, x24, [sp, #32]
    ldp     x21, x22, [sp, #16]
    ldp     x19, x20, [sp, #0]
    add     sp, sp, #STK_SIZE
    ret
ASM_FUNC_END(shift_bvh8_raycast_neon)


// ===========================================================================
// void shift_bvh8_box_gather_neon(Bvh8SphereGatherParams* p)
//   x0 = p
// 8-wide NEON BVH8 AABB overlap gather for sphere_contacts().
// ===========================================================================
#define SG_STK_SIZE 560  // 48 B (x19..x24) + 512 B (128 * int32 stack)
#define SG_TRAV     48

ASM_FUNC_BEGIN(shift_bvh8_box_gather_neon)
    sub     sp, sp, #SG_STK_SIZE
    stp     x19, x20, [sp, #0]
    stp     x21, x22, [sp, #16]
    stp     x23, x24, [sp, #32]

    ldr     x19, [x0, #SG_NODES]
    ldr     x20, [x0, #SG_PACKETS]
    ldr     x21, [x0, #SG_OUT_TRIS]
    ldr     w22, [x0, #SG_OUT_CAP]
    mov     w23, #0                         // out_count

    ldr     s0, [x0, #SG_LOX]
    dup     v16.4s, v0.s[0]
    ldr     s0, [x0, #SG_LOY]
    dup     v17.4s, v0.s[0]
    ldr     s0, [x0, #SG_LOZ]
    dup     v18.4s, v0.s[0]
    ldr     s0, [x0, #SG_HIX]
    dup     v19.4s, v0.s[0]
    ldr     s0, [x0, #SG_HIY]
    dup     v20.4s, v0.s[0]
    ldr     s0, [x0, #SG_HIZ]
    dup     v21.4s, v0.s[0]
    ldr     q31, L_b8_lane_bits_lo
    ldr     q30, L_b8_lane_bits_hi

    add     x24, sp, #SG_TRAV
    str     wzr, [x24]
    mov     w1, #1                          // stack top

.p2align 4
L_sg_loop:
    subs    w1, w1, #1
    b.lt    L_sg_done
    ldr     w2, [x24, x1, lsl #2]
    add     x3, x19, x2, lsl #8             // &nodes[node]

    // 8-wide AABB overlap: lo <= hi_q && hi >= lo_q
    ldp     q0, q1, [x3, #N8_LO_X]
    ldp     q2, q3, [x3, #N8_HI_X]
    fcmge   v0.4s, v19.4s, v0.4s
    fcmge   v1.4s, v19.4s, v1.4s
    fcmge   v2.4s, v2.4s, v16.4s
    fcmge   v3.4s, v3.4s, v16.4s
    and     v0.16b, v0.16b, v2.16b
    and     v1.16b, v1.16b, v3.16b

    ldp     q4, q5, [x3, #N8_LO_Y]
    ldp     q6, q7, [x3, #N8_HI_Y]
    fcmge   v4.4s, v20.4s, v4.4s
    fcmge   v5.4s, v20.4s, v5.4s
    fcmge   v6.4s, v6.4s, v17.4s
    fcmge   v7.4s, v7.4s, v17.4s
    and     v4.16b, v4.16b, v6.16b
    and     v5.16b, v5.16b, v7.16b
    and     v0.16b, v0.16b, v4.16b
    and     v1.16b, v1.16b, v5.16b

    ldp     q4, q5, [x3, #N8_LO_Z]
    ldp     q6, q7, [x3, #N8_HI_Z]
    fcmge   v4.4s, v21.4s, v4.4s
    fcmge   v5.4s, v21.4s, v5.4s
    fcmge   v6.4s, v6.4s, v18.4s
    fcmge   v7.4s, v7.4s, v18.4s
    and     v4.16b, v4.16b, v6.16b
    and     v5.16b, v5.16b, v7.16b
    and     v0.16b, v0.16b, v4.16b
    and     v1.16b, v1.16b, v5.16b

    and     v0.16b, v0.16b, v31.16b
    and     v1.16b, v1.16b, v30.16b
    orr     v0.16b, v0.16b, v1.16b
    addv    s0, v0.4s
    fmov    w4, s0
    ldr     w5, [x3, #N8_VALID_MASK]
    ands    w4, w4, w5
    b.eq    L_sg_loop

L_sg_child:
    rbit    w5, w4
    clz     w5, w5
    sub     w6, w4, #1
    and     w4, w4, w6
    add     x7, x3, #N8_CHILD
    ldr     w8, [x7, x5, lsl #2]
    tbnz    w8, #31, L_sg_leaf
    cmp     w1, #128
    b.ge    L_sg_child_next
    str     w8, [x24, x1, lsl #2]
    add     w1, w1, #1
    b       L_sg_child_next

L_sg_leaf:
    mvn     w8, w8                          // pkt_begin
    add     x7, x3, #N8_COUNT
    ldrh    w9, [x7, x5, lsl #1]            // pkt_count
    cbz     w9, L_sg_child_next
    mov     w10, #P8_SIZE
    umull   x11, w8, w10
    add     x11, x20, x11
L_sg_pkt:
    ldr     w12, [x11, #P8_VALID_MASK]
    cbz     w12, L_sg_pkt_next
    add     x13, x11, #P8_TRI_IDX
L_sg_lane:
    rbit    w14, w12
    clz     w14, w14
    sub     w15, w12, #1
    and     w12, w12, w15
    cmp     w23, w22
    b.hs    L_sg_cnt_only
    ldr     w15, [x13, x14, lsl #2]
    str     w15, [x21, x23, lsl #2]
L_sg_cnt_only:
    add     w23, w23, #1
    cbnz    w12, L_sg_lane
L_sg_pkt_next:
    add     x11, x11, #P8_SIZE
    subs    w9, w9, #1
    b.ne    L_sg_pkt

L_sg_child_next:
    cbnz    w4, L_sg_child
    b       L_sg_loop

L_sg_done:
    str     w23, [x0, #SG_OUT_COUNT]
    ldp     x23, x24, [sp, #32]
    ldp     x21, x22, [sp, #16]
    ldp     x19, x20, [sp, #0]
    add     sp, sp, #SG_STK_SIZE
    ret
ASM_FUNC_END(shift_bvh8_box_gather_neon)

.p2align 4
L_b8_sign_mask:
    .word 0x80000000, 0x80000000, 0x80000000, 0x80000000
L_b8_mt_consts:
    .float 1.0e-12, -1.0e-4, 1.0001, -1.0e-3
L_b8_lane_bits_lo:
    .word 1, 2, 4, 8
L_b8_lane_bits_hi:
    .word 16, 32, 64, 128
L_b8_best_pad_f:
    .float 1.0e-3
.p2align 3
L_b8_eps_d:
    .double 1.0e-12
L_b8_neg_edge_d:
    .double -5.0e-5
L_b8_one_edge_d:
    .double 1.00005
