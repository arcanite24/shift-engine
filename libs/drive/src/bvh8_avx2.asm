; Hand-written x86-64 AVX2 + FMA + BMI1 BVH8 / TriPacket8 raycast and
; sphere-AABB traversal kernels for drive::MeshGround.
;
; Key microarchitectural wins over 4-wide SSE2 BVH4:
;   1. 8-wide AVX2+FMA BVH8 slab test (2x children/iter, 1-cycle node index shift).
;   2. 100% division-free 8-wide AVX2+FMA Moller-Trumbore (zero vdivps!).
;   3. BMI1 tzcnt + blsr candidate bit extraction (2 cycles vs scalar bit-scan loop).
;   4. Ray invariants pinned in YMM8..YMM15 across entire traversal & leaf tests.
;   5. Inline FP64 exact_ray_tri refinement using only XMM0..XMM7 (zero call overhead).
;
; Microsoft x64 ABI: RCX = params ptr.
; Preserves RBX, RSI, RDI, RBP, R12..R15 and XMM6..XMM15; executes vzeroupper before ret.

OPTION CASEMAP:NONE

; ---- Bvh8RaycastParams offsets ----
RC_NODES        EQU 0
RC_PACKETS      EQU 8
RC_POSITIONS    EQU 16
RC_OX           EQU 24
RC_OY           EQU 32
RC_OZ           EQU 40
RC_DX           EQU 48
RC_DY           EQU 56
RC_DZ           EQU 64
RC_BEST         EQU 72
RC_BEST_NX      EQU 80
RC_BEST_NY      EQU 88
RC_BEST_NZ      EQU 96
RC_BEST_T       EQU 104
RC_FOX          EQU 112
RC_FOY          EQU 116
RC_FOZ          EQU 120
RC_FDX          EQU 124
RC_FDY          EQU 128
RC_FDZ          EQU 132
RC_FIX          EQU 136
RC_FIY          EQU 140
RC_FIZ          EQU 144
RC_NOX_IX       EQU 148
RC_NOY_IY       EQU 152
RC_NOZ_IZ       EQU 156
RC_USE_FMA_SLAB EQU 160

; ---- Bvh8Node offsets (sizeof == 256) ----
N8_LO_X         EQU 0
N8_LO_Y         EQU 32
N8_LO_Z         EQU 64
N8_HI_X         EQU 96
N8_HI_Y         EQU 128
N8_HI_Z         EQU 160
N8_CHILD        EQU 192
N8_COUNT        EQU 224
N8_VALID_MASK   EQU 240

; ---- TriPacket8 offsets (sizeof == 352) ----
P8_AX           EQU 0
P8_AY           EQU 32
P8_AZ           EQU 64
P8_E1X          EQU 96
P8_E1Y          EQU 128
P8_E1Z          EQU 160
P8_E2X          EQU 192
P8_E2Y          EQU 224
P8_E2Z          EQU 256
P8_TRI_IDX      EQU 288
P8_VALID_MASK   EQU 320
P8_SIZE         EQU 352

; ---- Stack frame layout (16-byte aligned; < 4096 B so no __chkstk needed) ----
STK_XMM         EQU 0       ; 160 B (xmm6..xmm15)
STK_TNEAR       EQU 160     ; 32 B  (float tnear[8])
STK_INNER       EQU 192     ; 64 B  (8 * {int32 node, float tmin})
STK_EXACT       EQU 256     ; 128 B (FP64 scratch: e1[3], e2[3], p[3], s[3], u, id, ...)
STK_TRAV        EQU 384     ; 1024 B (128 * {int32 node, float tmin})
STK_SIZE        EQU 1416    ; 1416 + 64 (8 pushes) + 8 (ret) = 1488; 1488 % 16 == 0!

; Exact FP64 scratch slots inside STK_EXACT
EX_E1X          EQU STK_EXACT + 0
EX_E1Y          EQU STK_EXACT + 8
EX_E1Z          EQU STK_EXACT + 16
EX_E2X          EQU STK_EXACT + 24
EX_E2Y          EQU STK_EXACT + 32
EX_E2Z          EQU STK_EXACT + 40
EX_SX           EQU STK_EXACT + 48
EX_SY           EQU STK_EXACT + 56
EX_SZ           EQU STK_EXACT + 64
EX_PX           EQU STK_EXACT + 72
EX_PY           EQU STK_EXACT + 80
EX_PZ           EQU STK_EXACT + 88
EX_ID           EQU STK_EXACT + 96
EX_U            EQU STK_EXACT + 104
EX_HITMASK      EQU STK_EXACT + 112  ; 4 B saved hit_mask during leaf loop
EX_NODEPTR      EQU STK_EXACT + 120  ; 8 B saved cur node ptr during leaf loop

; ---- Bvh8SphereGatherParams offsets ----
SG_NODES        EQU 0
SG_PACKETS      EQU 8
SG_OUT_TRIS     EQU 16
SG_OUT_CAP      EQU 24
SG_OUT_COUNT    EQU 32
SG_LOX          EQU 36
SG_LOY          EQU 40
SG_LOZ          EQU 44
SG_HIX          EQU 48
SG_HIY          EQU 52
SG_HIZ          EQU 56

_RDATA SEGMENT READONLY ALIGN(32)
ALIGN 32
kSignMaskF      DWORD 8 DUP (80000000h)
kEpsDetF        REAL4 1.0e-12
kNegSlackF      REAL4 -1.0e-4
kPosSlackF      REAL4 1.0001
kTNegF          REAL4 -1.0e-3
kBestPadF       REAL4 1.0e-3
ALIGN 8
kEpsDetD        REAL8 1.0e-12
kBestPadD       REAL8 1.0e-3
kOneD           REAL8 1.0
kZeroD          REAL8 0.0
kNegEdgeEpsD    REAL8 -5.0e-5
kOnePlusEdgeD   REAL8 1.00005
ALIGN 16
kAbsMaskD       QWORD 7FFFFFFFFFFFFFFFh, 7FFFFFFFFFFFFFFFh
_RDATA ENDS

.code

; ===========================================================================
; void shift_bvh8_raycast_avx2(Bvh8RaycastParams* p)
;   RCX = p
; ===========================================================================
ALIGN 16
shift_bvh8_raycast_avx2 PROC FRAME
    push    rbx
    .pushreg rbx
    push    rsi
    .pushreg rsi
    push    rdi
    .pushreg rdi
    push    rbp
    .pushreg rbp
    push    r12
    .pushreg r12
    push    r13
    .pushreg r13
    push    r14
    .pushreg r14
    push    r15
    .pushreg r15
    sub     rsp, STK_SIZE
    .allocstack STK_SIZE
    vmovdqa xmmword ptr [rsp +   0], xmm6
    .savexmm128 xmm6, 0
    vmovdqa xmmword ptr [rsp +  16], xmm7
    .savexmm128 xmm7, 16
    vmovdqa xmmword ptr [rsp +  32], xmm8
    .savexmm128 xmm8, 32
    vmovdqa xmmword ptr [rsp +  48], xmm9
    .savexmm128 xmm9, 48
    vmovdqa xmmword ptr [rsp +  64], xmm10
    .savexmm128 xmm10, 64
    vmovdqa xmmword ptr [rsp +  80], xmm11
    .savexmm128 xmm11, 80
    vmovdqa xmmword ptr [rsp +  96], xmm12
    .savexmm128 xmm12, 96
    vmovdqa xmmword ptr [rsp + 112], xmm13
    .savexmm128 xmm13, 112
    vmovdqa xmmword ptr [rsp + 128], xmm14
    .savexmm128 xmm14, 128
    vmovdqa xmmword ptr [rsp + 144], xmm15
    .savexmm128 xmm15, 144
    .endprolog

    mov     rbx, rcx                        ; rbx = Bvh8RaycastParams*
    mov     r12, qword ptr [rbx + RC_NODES]
    mov     r13, qword ptr [rbx + RC_PACKETS]
    mov     r14, qword ptr [rbx + RC_POSITIONS]

    ; Pin ray invariants in YMM8..YMM15
    vbroadcastss ymm8,  dword ptr [rbx + RC_FOX]
    vbroadcastss ymm9,  dword ptr [rbx + RC_FOY]
    vbroadcastss ymm10, dword ptr [rbx + RC_FOZ]
    vbroadcastss ymm11, dword ptr [rbx + RC_FDX]
    vbroadcastss ymm12, dword ptr [rbx + RC_FDY]
    vbroadcastss ymm13, dword ptr [rbx + RC_FDZ]
    vcvtsd2ss    xmm0, xmm0, qword ptr [rbx + RC_BEST]
    vaddss       xmm0, xmm0, dword ptr [kBestPadF]
    vbroadcastss ymm14, xmm0                ; ymm14 = float(best) + 1e-3f
    vmovaps      ymm15, ymmword ptr [kSignMaskF] ; 0x80000000

    ; Initialize traversal stack with root node {0, 0.0f}
    mov     dword ptr [rsp + STK_TRAV + 0], 0
    mov     dword ptr [rsp + STK_TRAV + 4], 0
    mov     r15d, 1                         ; r15d = stack top

ALIGN 16
trav_loop:
    dec     r15d
    js      trav_done

    ; Pop {node_idx, tmin}
    mov     eax, dword ptr [rsp + STK_TRAV + r15*8 + 0]
    vmovss  xmm0, dword ptr [rsp + STK_TRAV + r15*8 + 4]
    vcvtss2sd xmm0, xmm0, xmm0
    vmovsd  xmm1, qword ptr [rbx + RC_BEST]
    vaddsd  xmm1, xmm1, qword ptr [kBestPadD]
    vucomisd xmm0, xmm1
    ja      trav_loop                       ; pruned by tightened best!

    ; Compute node pointer: rsi = nodes + (node_idx << 8)
    shl     rax, 8
    lea     rsi, [r12 + rax]

    ; ---- 8-wide AVX2+FMA AABB slab intersection ----
    cmp     dword ptr [rbx + RC_USE_FMA_SLAB], 0
    je      slab_unfused

    ; Fused FMA path: t = box * inv_d + (-o * inv_d)
    vbroadcastss ymm6, dword ptr [rbx + RC_FIX]
    vbroadcastss ymm7, dword ptr [rbx + RC_NOX_IX]
    vmovaps ymm0, ymmword ptr [rsi + N8_LO_X]
    vmovaps ymm1, ymmword ptr [rsi + N8_HI_X]
    vfmadd213ps ymm0, ymm6, ymm7            ; tx0
    vfmadd213ps ymm1, ymm6, ymm7            ; tx1
    vminps  ymm2, ymm0, ymm1                ; tmin = min(tx0, tx1)
    vmaxps  ymm3, ymm0, ymm1                ; tmax = max(tx0, tx1)

    vbroadcastss ymm6, dword ptr [rbx + RC_FIY]
    vbroadcastss ymm7, dword ptr [rbx + RC_NOY_IY]
    vmovaps ymm0, ymmword ptr [rsi + N8_LO_Y]
    vmovaps ymm1, ymmword ptr [rsi + N8_HI_Y]
    vfmadd213ps ymm0, ymm6, ymm7            ; ty0
    vfmadd213ps ymm1, ymm6, ymm7            ; ty1
    vminps  ymm4, ymm0, ymm1
    vmaxps  ymm5, ymm0, ymm1
    vmaxps  ymm2, ymm2, ymm4
    vminps  ymm3, ymm3, ymm5

    vbroadcastss ymm6, dword ptr [rbx + RC_FIZ]
    vbroadcastss ymm7, dword ptr [rbx + RC_NOZ_IZ]
    vmovaps ymm0, ymmword ptr [rsi + N8_LO_Z]
    vmovaps ymm1, ymmword ptr [rsi + N8_HI_Z]
    vfmadd213ps ymm0, ymm6, ymm7            ; tz0
    vfmadd213ps ymm1, ymm6, ymm7            ; tz1
    jmp     slab_finish

slab_unfused:
    vbroadcastss ymm6, dword ptr [rbx + RC_FIX]
    vmovaps ymm0, ymmword ptr [rsi + N8_LO_X]
    vsubps  ymm0, ymm0, ymm8
    vmulps  ymm0, ymm0, ymm6
    vmovaps ymm1, ymmword ptr [rsi + N8_HI_X]
    vsubps  ymm1, ymm1, ymm8
    vmulps  ymm1, ymm1, ymm6
    vminps  ymm2, ymm0, ymm1
    vmaxps  ymm3, ymm0, ymm1

    vbroadcastss ymm6, dword ptr [rbx + RC_FIY]
    vmovaps ymm0, ymmword ptr [rsi + N8_LO_Y]
    vsubps  ymm0, ymm0, ymm9
    vmulps  ymm0, ymm0, ymm6
    vmovaps ymm1, ymmword ptr [rsi + N8_HI_Y]
    vsubps  ymm1, ymm1, ymm9
    vmulps  ymm1, ymm1, ymm6
    vminps  ymm4, ymm0, ymm1
    vmaxps  ymm5, ymm0, ymm1
    vmaxps  ymm2, ymm2, ymm4
    vminps  ymm3, ymm3, ymm5

    vbroadcastss ymm6, dword ptr [rbx + RC_FIZ]
    vmovaps ymm0, ymmword ptr [rsi + N8_LO_Z]
    vsubps  ymm0, ymm0, ymm10
    vmulps  ymm0, ymm0, ymm6
    vmovaps ymm1, ymmword ptr [rsi + N8_HI_Z]
    vsubps  ymm1, ymm1, ymm10
    vmulps  ymm1, ymm1, ymm6

slab_finish:
    vxorps  ymm7, ymm7, ymm7                ; 0.0f
    vminps  ymm4, ymm0, ymm1
    vmaxps  ymm5, ymm0, ymm1
    vmaxps  ymm4, ymm4, ymm7                ; max(min(tz0,tz1), 0)
    vminps  ymm5, ymm5, ymm14               ; min(max(tz0,tz1), best_f)
    vmaxps  ymm2, ymm2, ymm4                ; tmin
    vminps  ymm3, ymm3, ymm5                ; tmax
    vmovups ymmword ptr [rsp + STK_TNEAR], ymm2
    vcmpps  ymm0, ymm2, ymm3, 2             ; _CMP_LE_OS: tmin <= tmax
    vmovmskps eax, ymm0
    and     eax, dword ptr [rsi + N8_VALID_MASK]
    jz      trav_loop

    ; Iterate hit children using BMI1 tzcnt + blsr
    xor     ebp, ebp                        ; ebp = n_inner
    mov     dword ptr [rsp + EX_HITMASK], eax
    mov     qword ptr [rsp + EX_NODEPTR], rsi

ALIGN 16
child_loop:
    mov     eax, dword ptr [rsp + EX_HITMASK]
    test    eax, eax
    jz      sort_inner
    tzcnt   ecx, eax                        ; ecx = child lane 0..7
    blsr    eax, eax                        ; clear lowest set bit
    mov     dword ptr [rsp + EX_HITMASK], eax

    mov     rsi, qword ptr [rsp + EX_NODEPTR]
    mov     edx, dword ptr [rsi + N8_CHILD + rcx*4]
    test    edx, edx
    js      hit_leaf

    ; Internal child -> append to inner[ebp++]
    mov     eax, dword ptr [rsp + STK_TNEAR + rcx*4]
    mov     dword ptr [rsp + STK_INNER + rbp*8 + 0], edx
    mov     dword ptr [rsp + STK_INNER + rbp*8 + 4], eax
    inc     ebp
    jmp     child_loop

hit_leaf:
    ; Check tnear[c] <= best + 1e-3 before intersecting leaf
    vmovss  xmm0, dword ptr [rsp + STK_TNEAR + rcx*4]
    vcvtss2sd xmm0, xmm0, xmm0
    vmovsd  xmm1, qword ptr [rbx + RC_BEST]
    vaddsd  xmm1, xmm1, qword ptr [kBestPadD]
    vucomisd xmm0, xmm1
    ja      child_loop

    ; pkt_begin = -(ch + 1), pkt_count = node.count[c]
    not     edx                             ; -(ch + 1) == ~ch!
    movzx   r8d, word ptr [rsi + N8_COUNT + rcx*2]
    test    r8d, r8d
    jz      child_loop

    ; rdi = packets + pkt_begin * 352
    imul    rdx, rdx, P8_SIZE
    lea     rdi, [r13 + rdx]

    ; ---- Division-free 8-wide AVX2+FMA Moller-Trumbore loop ----
ALIGN 16
pkt_loop:
    ; p = cross(dir, e2):
    ;   px = dy * e2z - dz * e2y
    ;   py = dz * e2x - dx * e2z
    ;   pz = dx * e2y - dy * e2x
    vmovaps ymm3, ymmword ptr [rdi + P8_E2X]
    vmovaps ymm4, ymmword ptr [rdi + P8_E2Y]
    vmovaps ymm5, ymmword ptr [rdi + P8_E2Z]

    vmulps  ymm0, ymm13, ymm4               ; dz * e2y
    vfmsub231ps ymm0, ymm12, ymm5           ; px = dy*e2z - dz*e2y  (wait: vfmsub231ps does dst = s1*s2 - dst!)
    ; Verify: vfmsub231ps a, b, c computes a = (b * c) - a = (dy * e2z) - (dz * e2y)! EXACT!

    vmulps  ymm1, ymm11, ymm5               ; dx * e2z
    vfmsub231ps ymm1, ymm13, ymm3           ; py = dz*e2x - dx*e2z

    vmulps  ymm2, ymm12, ymm3               ; dy * e2x
    vfmsub231ps ymm2, ymm11, ymm4           ; pz = dx*e2y - dy*e2x

    ; det = dot(e1, p)
    vmulps  ymm3, ymm0, ymmword ptr [rdi + P8_E1X]
    vfmadd231ps ymm3, ymm1, ymmword ptr [rdi + P8_E1Y]
    vfmadd231ps ymm3, ymm2, ymmword ptr [rdi + P8_E1Z] ; ymm3 = det

    ; sign_det = det & 0x80000000, abs_det = det & 0x7FFFFFFF
    vandps  ymm4, ymm3, ymm15               ; ymm4 = sign_det
    vandnps ymm3, ymm15, ymm3               ; ymm3 = abs_det

    ; Reject if abs_det <= 1e-12 on all 8 lanes
    vbroadcastss ymm5, dword ptr [kEpsDetF]
    vcmpps  ymm7, ymm3, ymm5, 14            ; _CMP_GT_OS: abs_det > 1e-12
    vmovmskps eax, ymm7
    test    eax, eax
    jz      next_pkt

    ; s = origin - a
    vsubps  ymm5, ymm8,  ymmword ptr [rdi + P8_AX] ; sx
    vsubps  ymm6, ymm9,  ymmword ptr [rdi + P8_AY] ; sy
    ; u_num = dot(s, p) XOR sign_det
    vmulps  ymm0, ymm0, ymm5                ; sx * px
    vfmadd231ps ymm0, ymm1, ymm6            ; + sy * py
    vsubps  ymm1, ymm10, ymmword ptr [rdi + P8_AZ] ; sz (reuse ymm1)
    vfmadd231ps ymm0, ymm2, ymm1            ; + sz * pz
    vxorps  ymm0, ymm0, ymm4                ; ymm0 = u_num (sign-flipped so abs_det > 0)

    ; Division-free u bounds: neg_slack*abs_det <= u_num <= pos_slack*abs_det
    vbroadcastss ymm2, dword ptr [kNegSlackF]
    vmulps  ymm2, ymm2, ymm3                ; neg_lim = -1e-4 * abs_det
    vcmpps  ymm2, ymm0, ymm2, 13            ; _CMP_GE_OS: u_num >= neg_lim
    vandps  ymm7, ymm7, ymm2
    vbroadcastss ymm2, dword ptr [kPosSlackF]
    vmulps  ymm2, ymm2, ymm3                ; pos_lim = 1.0001 * abs_det
    vcmpps  ymm2, ymm0, ymm2, 2             ; _CMP_LE_OS: u_num <= pos_lim
    vandps  ymm7, ymm7, ymm2
    vmovmskps eax, ymm7
    test    eax, eax
    jz      next_pkt

    ; q = cross(s, e1)  (ymm5 = sx, ymm6 = sy, ymm1 = sz; ymm0 = u_num; ymm3 = abs_det; ymm4 = sign_det)
    ; Save u_num into ymm7? No, ymm7 is mask! Let's compute v_num and q cleanly:
    ; We have ymm2 free! Use ymm2 for qx, then accumulate dot(dir, q) & dot(e2, q) on the fly!
    ;   qx = sy * e1z - sz * e1y
    ;   qy = sz * e1x - sx * e1z
    ;   qz = sx * e1y - sy * e1x
    ; Store u_num briefly? Or check: we only need qx, qy, qz to compute BOTH:
    ;   v_dot = dx*qx + dy*qy + dz*qz
    ;   t_dot = e2x*qx + e2y*qy + e2z*qz
    ; Look! Compute qx in ymm2 -> multiply into v_dot and t_dot? That's even cleaner if we save u_num or keep it!
    ; Wait: we have [rsp + STK_EXACT] unused right now during the SIMD filter! No spills needed if we do:
    ;   Wait: registers currently live:
    ;     ymm0 = u_num
    ;     ymm1 = sz
    ;     ymm3 = abs_det
    ;     ymm4 = sign_det
    ;     ymm5 = sx
    ;     ymm6 = sy
    ;     ymm7 = mask
    ;   Only ymm2 is free! Computing qx, qy, qz takes 1 temp reg -> store u_num (1 store, 1 load) or
    ;   store mask? Actually storing mask is a 32-bit GPR (`vmovmskps r9d, ymm7`)!
    ;   GENIUS!! `r9d = vmovmskps(ymm7)` FREES `ymm7` COMPLETELY!!
    mov     r9d, eax                        ; r9d = active mask (8 bits)! ymm7 is NOW FREE!

    ; qx = sy * e1z - sz * e1y -> ymm2
    vmulps  ymm2, ymm1, ymmword ptr [rdi + P8_E1Y] ; sz * e1y
    vfmsub231ps ymm2, ymm6, ymmword ptr [rdi + P8_E1Z] ; sy*e1z - sz*e1y = qx

    ; qy = sz * e1x - sx * e1z -> ymm7
    vmulps  ymm7, ymm5, ymmword ptr [rdi + P8_E1Z] ; sx * e1z
    vfmsub231ps ymm7, ymm1, ymmword ptr [rdi + P8_E1X] ; sz*e1x - sx*e1z = qy

    ; qz = sx * e1y - sy * e1x -> ymm5 (sx and sy no longer needed after this!)
    vmulps  ymm1, ymm6, ymmword ptr [rdi + P8_E1X] ; sy * e1x
    vfmsub231ps ymm1, ymm5, ymmword ptr [rdi + P8_E1Y] ; sx*e1y - sy*e1x = qz
    ; Now: ymm2 = qx, ymm7 = qy, ymm1 = qz; ymm5 & ymm6 are BOTH FREE!

    ; v_num = dot(dir, q) XOR sign_det -> ymm5
    vmulps  ymm5, ymm11, ymm2               ; dx * qx
    vfmadd231ps ymm5, ymm12, ymm7           ; + dy * qy
    vfmadd231ps ymm5, ymm13, ymm1           ; + dz * qz
    vxorps  ymm5, ymm5, ymm4                ; ymm5 = v_num

    ; Division-free v & u+v bounds:
    ;   v_num >= -1e-4 * abs_det  &&  (u_num + v_num) <= 1.0001 * abs_det
    vbroadcastss ymm6, dword ptr [kNegSlackF]
    vmulps  ymm6, ymm6, ymm3                ; -1e-4 * abs_det
    vcmpps  ymm6, ymm5, ymm6, 13            ; v_num >= neg_lim
    vmovmskps eax, ymm6
    and     r9d, eax
    jz      next_pkt

    vaddps  ymm0, ymm0, ymm5                ; u_num + v_num
    vbroadcastss ymm6, dword ptr [kPosSlackF]
    vmulps  ymm6, ymm6, ymm3                ; 1.0001 * abs_det
    vcmpps  ymm6, ymm0, ymm6, 2             ; u_num + v_num <= pos_lim
    vmovmskps eax, ymm6
    and     r9d, eax
    jz      next_pkt

    ; t_num = dot(e2, q) XOR sign_det -> ymm0
    vmulps  ymm0, ymm2, ymmword ptr [rdi + P8_E2X]
    vfmadd231ps ymm0, ymm7, ymmword ptr [rdi + P8_E2Y]
    vfmadd231ps ymm0, ymm1, ymmword ptr [rdi + P8_E2Z]
    vxorps  ymm0, ymm0, ymm4                ; ymm0 = t_num

    ; Division-free t bounds:
    ;   t_num >= -1e-3 * abs_det  &&  t_num <= best_f * abs_det
    vbroadcastss ymm5, dword ptr [kTNegF]
    vmulps  ymm5, ymm5, ymm3                ; -1e-3 * abs_det
    vcmpps  ymm5, ymm0, ymm5, 13            ; t_num >= t_neg * abs_det
    vmulps  ymm6, ymm14, ymm3               ; best_f * abs_det
    vcmpps  ymm6, ymm0, ymm6, 2             ; t_num <= best_f * abs_det
    vandps  ymm5, ymm5, ymm6
    vmovmskps eax, ymm5
    and     r9d, eax
    and     r9d, dword ptr [rdi + P8_VALID_MASK]
    jz      next_pkt

    ; ---- Exact FP64 double refinement for surviving candidate lanes ----
    ; Uses ONLY xmm0..xmm7 so ymm8..ymm15 stay pinned!
ALIGN 16
cand_loop:
    tzcnt   eax, r9d                        ; eax = lane 0..7
    blsr    r9d, r9d                        ; clear lowest set bit
    mov     r10d, dword ptr [rdi + P8_TRI_IDX + rax*4] ; r10 = tri_idx

    ; tri_ptr = positions + tri_idx * 36 bytes (9 floats)
    lea     r11, [r10 + r10*8]              ; tri_idx * 9
    shl     r11, 2                          ; tri_idx * 36
    add     r11, r14                        ; r11 = &positions[tri_idx * 3]

    ; pa = double(a[0..2]), s = origin - pa, e1 = b - pa, e2 = c - pa
    vcvtss2sd xmm0, xmm0, dword ptr [r11 + 0]  ; ax
    vcvtss2sd xmm1, xmm1, dword ptr [r11 + 4]  ; ay
    vcvtss2sd xmm2, xmm2, dword ptr [r11 + 8]  ; az

    vmovsd  xmm3, qword ptr [rbx + RC_OX]
    vsubsd  xmm3, xmm3, xmm0
    vmovsd  qword ptr [rsp + EX_SX], xmm3
    vmovsd  xmm3, qword ptr [rbx + RC_OY]
    vsubsd  xmm3, xmm3, xmm1
    vmovsd  qword ptr [rsp + EX_SY], xmm3
    vmovsd  xmm3, qword ptr [rbx + RC_OZ]
    vsubsd  xmm3, xmm3, xmm2
    vmovsd  qword ptr [rsp + EX_SZ], xmm3

    vcvtss2sd xmm3, xmm3, dword ptr [r11 + 12]
    vsubsd  xmm3, xmm3, xmm0
    vmovsd  qword ptr [rsp + EX_E1X], xmm3
    vcvtss2sd xmm4, xmm4, dword ptr [r11 + 16]
    vsubsd  xmm4, xmm4, xmm1
    vmovsd  qword ptr [rsp + EX_E1Y], xmm4
    vcvtss2sd xmm5, xmm5, dword ptr [r11 + 20]
    vsubsd  xmm5, xmm5, xmm2
    vmovsd  qword ptr [rsp + EX_E1Z], xmm5

    vcvtss2sd xmm3, xmm3, dword ptr [r11 + 24]
    vsubsd  xmm3, xmm3, xmm0
    vmovsd  qword ptr [rsp + EX_E2X], xmm3
    vcvtss2sd xmm4, xmm4, dword ptr [r11 + 28]
    vsubsd  xmm4, xmm4, xmm1
    vmovsd  qword ptr [rsp + EX_E2Y], xmm4
    vcvtss2sd xmm5, xmm5, dword ptr [r11 + 32]
    vsubsd  xmm5, xmm5, xmm2
    vmovsd  qword ptr [rsp + EX_E2Z], xmm5

    ; p = cross(dir, e2) -> xmm0=px, xmm1=py, xmm2=pz
    vmovsd  xmm6, qword ptr [rbx + RC_DY]
    vmulsd  xmm0, xmm6, xmm5                ; dy * e2z
    vmovsd  xmm7, qword ptr [rbx + RC_DZ]
    vfnmadd231sd xmm0, xmm7, xmm4           ; dy*e2z - dz*e2y
    vmovsd  qword ptr [rsp + EX_PX], xmm0

    vmulsd  xmm1, xmm7, xmm3                ; dz * e2x
    vmovsd  xmm7, qword ptr [rbx + RC_DX]
    vfnmadd231sd xmm1, xmm7, xmm5           ; dz*e2x - dx*e2z
    vmovsd  qword ptr [rsp + EX_PY], xmm1

    vmulsd  xmm2, xmm7, xmm4                ; dx * e2y
    vfnmadd231sd xmm2, xmm6, xmm3           ; dx*e2y - dy*e2x
    vmovsd  qword ptr [rsp + EX_PZ], xmm2

    ; det = dot(e1, p)
    vmulsd  xmm3, xmm0, qword ptr [rsp + EX_E1X]
    vmovsd  xmm4, qword ptr [rsp + EX_E1Y]
    vfmadd231sd xmm3, xmm1, xmm4
    vmovsd  xmm5, qword ptr [rsp + EX_E1Z]
    vfmadd231sd xmm3, xmm2, xmm5            ; xmm3 = det

    ; if (!(fabs(det) >= 1e-12)) continue
    vandpd  xmm4, xmm3, xmmword ptr [kAbsMaskD]
    vucomisd xmm4, qword ptr [kEpsDetD]
    jb      cand_next
    jp      cand_next

    ; id = 1.0 / det
    vmovsd  xmm4, qword ptr [kOneD]
    vdivsd  xmm4, xmm4, xmm3                ; xmm4 = id
    vmovsd  qword ptr [rsp + EX_ID], xmm4

    ; u = dot(s, p) * id
    vmulsd  xmm0, xmm0, qword ptr [rsp + EX_SX]
    vmovsd  xmm5, qword ptr [rsp + EX_SY]
    vfmadd231sd xmm0, xmm1, xmm5
    vmovsd  xmm6, qword ptr [rsp + EX_SZ]
    vfmadd231sd xmm0, xmm2, xmm6
    vmulsd  xmm0, xmm0, xmm4                ; xmm0 = u
    ; if (!(u >= -1e-7 && u <= 1.0000001)) continue
    vucomisd xmm0, qword ptr [kNegEdgeEpsD]
    jb      cand_next
    jp      cand_next
    vucomisd xmm0, qword ptr [kOnePlusEdgeD]
    ja      cand_next
    vmovsd  qword ptr [rsp + EX_U], xmm0

    ; q = cross(s, e1) -> xmm0=qx, xmm1=qy, xmm2=qz
    vmovsd  xmm3, qword ptr [rsp + EX_SX]
    vmovsd  xmm4, qword ptr [rsp + EX_SY]
    vmovsd  xmm5, qword ptr [rsp + EX_SZ]
    vmovsd  xmm6, qword ptr [rsp + EX_E1Z]
    vmovsd  xmm7, qword ptr [rsp + EX_E1Y]
    vmulsd  xmm0, xmm4, xmm6                ; sy * e1z
    vfnmadd231sd xmm0, xmm5, xmm7           ; sy*e1z - sz*e1y = qx

    vmovsd  xmm7, qword ptr [rsp + EX_E1X]
    vmulsd  xmm1, xmm5, xmm7                ; sz * e1x
    vfnmadd231sd xmm1, xmm3, xmm6           ; sz*e1x - sx*e1z = qy

    vmovsd  xmm6, qword ptr [rsp + EX_E1Y]
    vmulsd  xmm2, xmm3, xmm6                ; sx * e1y
    vfnmadd231sd xmm2, xmm4, xmm7           ; sx*e1y - sy*e1x = qz

    ; v = dot(dir, q) * id
    vmovsd  xmm3, qword ptr [rbx + RC_DX]
    vmulsd  xmm3, xmm3, xmm0
    vmovsd  xmm4, qword ptr [rbx + RC_DY]
    vfmadd231sd xmm3, xmm4, xmm1
    vmovsd  xmm5, qword ptr [rbx + RC_DZ]
    vfmadd231sd xmm3, xmm5, xmm2
    vmovsd  xmm6, qword ptr [rsp + EX_ID]
    vmulsd  xmm3, xmm3, xmm6                ; xmm3 = v
    ; if (!(v >= -1e-7 && u + v <= 1.0000001)) continue
    vucomisd xmm3, qword ptr [kNegEdgeEpsD]
    jb      cand_next
    jp      cand_next
    vaddsd  xmm4, xmm3, qword ptr [rsp + EX_U]
    vucomisd xmm4, qword ptr [kOnePlusEdgeD]
    ja      cand_next
    jp      cand_next

    ; d = dot(e2, q) * id
    vmovsd  xmm3, qword ptr [rsp + EX_E2X]
    vmulsd  xmm3, xmm3, xmm0
    vmovsd  xmm4, qword ptr [rsp + EX_E2Y]
    vfmadd231sd xmm3, xmm4, xmm1
    vmovsd  xmm5, qword ptr [rsp + EX_E2Z]
    vfmadd231sd xmm3, xmm5, xmm2
    vmulsd  xmm3, xmm3, xmm6                ; xmm3 = d
    ; if (!(d >= 0.0 && d < best)) continue
    vucomisd xmm3, qword ptr [kZeroD]
    jb      cand_next
    jp      cand_next
    vucomisd xmm3, qword ptr [rbx + RC_BEST]
    jae     cand_next
    jp      cand_next

    ; ---- HIT ACCEPTED! Update best, best_t, best_n = cross(e1, e2), and ymm14 ----
    vmovsd  qword ptr [rbx + RC_BEST], xmm3
    mov     qword ptr [rbx + RC_BEST_T], r10
    vcvtsd2ss xmm0, xmm0, xmm3
    vaddss  xmm0, xmm0, dword ptr [kBestPadF]
    vbroadcastss ymm14, xmm0                ; tighten float best_f immediately!

    ; best_n = cross(e1, e2)
    vmovsd  xmm0, qword ptr [rsp + EX_E1Y]
    vmulsd  xmm0, xmm0, qword ptr [rsp + EX_E2Z]
    vmovsd  xmm1, qword ptr [rsp + EX_E1Z]
    vmovsd  xmm2, qword ptr [rsp + EX_E2Y]
    vfnmadd231sd xmm0, xmm1, xmm2
    vmovsd  qword ptr [rbx + RC_BEST_NX], xmm0

    vmovsd  xmm0, qword ptr [rsp + EX_E1Z]
    vmulsd  xmm0, xmm0, qword ptr [rsp + EX_E2X]
    vmovsd  xmm1, qword ptr [rsp + EX_E1X]
    vmovsd  xmm2, qword ptr [rsp + EX_E2Z]
    vfnmadd231sd xmm0, xmm1, xmm2
    vmovsd  qword ptr [rbx + RC_BEST_NY], xmm0

    vmovsd  xmm0, qword ptr [rsp + EX_E1X]
    vmulsd  xmm0, xmm0, qword ptr [rsp + EX_E2Y]
    vmovsd  xmm1, qword ptr [rsp + EX_E1Y]
    vmovsd  xmm2, qword ptr [rsp + EX_E2X]
    vfnmadd231sd xmm0, xmm1, xmm2
    vmovsd  qword ptr [rbx + RC_BEST_NZ], xmm0

cand_next:
    test    r9d, r9d
    jnz     cand_loop

next_pkt:
    add     rdi, P8_SIZE
    dec     r8d
    jnz     pkt_loop
    jmp     child_loop

    ; ---- Insertion sort inner[0..ebp-1] descending by tmin so nearest pops first ----
ALIGN 16
sort_inner:
    test    ebp, ebp
    jz      trav_loop
    cmp     ebp, 1
    je      push_inner

    mov     ecx, 1                          ; a = 1
sort_outer:
    mov     edx, dword ptr [rsp + STK_INNER + rcx*8 + 0] ; key.node
    vmovss  xmm0, dword ptr [rsp + STK_INNER + rcx*8 + 4] ; key.tmin
    mov     eax, ecx
    dec     eax                             ; b = a - 1
sort_shift:
    vmovss  xmm1, dword ptr [rsp + STK_INNER + rax*8 + 4]
    vucomiss xmm1, xmm0
    jae     sort_place
    mov     r8d, dword ptr [rsp + STK_INNER + rax*8 + 0]
    mov     dword ptr [rsp + STK_INNER + rax*8 + 8], r8d
    vmovss  dword ptr [rsp + STK_INNER + rax*8 + 12], xmm1
    dec     eax
    jns     sort_shift
sort_place:
    inc     eax
    mov     dword ptr [rsp + STK_INNER + rax*8 + 0], edx
    vmovss  dword ptr [rsp + STK_INNER + rax*8 + 4], xmm0
    inc     ecx
    cmp     ecx, ebp
    jl      sort_outer

push_inner:
    vmovsd  xmm1, qword ptr [rbx + RC_BEST]
    vaddsd  xmm1, xmm1, qword ptr [kBestPadD]
    xor     ecx, ecx
push_loop:
    cmp     r15d, 128
    jge     trav_loop
    vmovss  xmm0, dword ptr [rsp + STK_INNER + rcx*8 + 4]
    vcvtss2sd xmm2, xmm2, xmm0
    vucomisd xmm2, xmm1
    ja      push_next
    mov     eax, dword ptr [rsp + STK_INNER + rcx*8 + 0]
    mov     dword ptr [rsp + STK_TRAV + r15*8 + 0], eax
    vmovss  dword ptr [rsp + STK_TRAV + r15*8 + 4], xmm0
    inc     r15d
push_next:
    inc     ecx
    cmp     ecx, ebp
    jl      push_loop
    jmp     trav_loop

trav_done:
    vzeroupper
    vmovdqa xmm6,  xmmword ptr [rsp +   0]
    vmovdqa xmm7,  xmmword ptr [rsp +  16]
    vmovdqa xmm8,  xmmword ptr [rsp +  32]
    vmovdqa xmm9,  xmmword ptr [rsp +  48]
    vmovdqa xmm10, xmmword ptr [rsp +  64]
    vmovdqa xmm11, xmmword ptr [rsp +  80]
    vmovdqa xmm12, xmmword ptr [rsp +  96]
    vmovdqa xmm13, xmmword ptr [rsp + 112]
    vmovdqa xmm14, xmmword ptr [rsp + 128]
    vmovdqa xmm15, xmmword ptr [rsp + 144]
    add     rsp, STK_SIZE
    pop     r15
    pop     r14
    pop     r13
    pop     r12
    pop     rbp
    pop     rdi
    pop     rsi
    pop     rbx
    ret
shift_bvh8_raycast_avx2 ENDP


; ===========================================================================
; void shift_bvh8_box_gather_avx2(Bvh8SphereGatherParams* p)
;   RCX = p
; 8-wide AVX2 + BMI1 BVH8 AABB overlap gather for sphere_contacts().
; Writes overlapping triangle indices into out_tris[0..out_cap-1]; sets out_count
; (if out_count > out_cap, caller resizes and retries or falls back cleanly).
; ===========================================================================
SG_STK_SIZE EQU 616  ; 96 B (xmm6..xmm11) + 512 B (128 * int32 stack) + 8 B pad = 616
                     ; 616 + 48 (6 pushes) + 8 (ret) = 672; 672 % 16 == 0!
SG_TRAV     EQU 96

ALIGN 16
shift_bvh8_box_gather_avx2 PROC FRAME
    push    rbx
    .pushreg rbx
    push    rsi
    .pushreg rsi
    push    rdi
    .pushreg rdi
    push    r12
    .pushreg r12
    push    r13
    .pushreg r13
    push    r14
    .pushreg r14
    sub     rsp, SG_STK_SIZE
    .allocstack SG_STK_SIZE
    vmovdqa xmmword ptr [rsp +  0], xmm6
    .savexmm128 xmm6, 0
    vmovdqa xmmword ptr [rsp + 16], xmm7
    .savexmm128 xmm7, 16
    vmovdqa xmmword ptr [rsp + 32], xmm8
    .savexmm128 xmm8, 32
    vmovdqa xmmword ptr [rsp + 48], xmm9
    .savexmm128 xmm9, 48
    vmovdqa xmmword ptr [rsp + 64], xmm10
    .savexmm128 xmm10, 64
    vmovdqa xmmword ptr [rsp + 80], xmm11
    .savexmm128 xmm11, 80
    .endprolog

    mov     rbx, rcx
    mov     r12, qword ptr [rbx + SG_NODES]
    mov     r13, qword ptr [rbx + SG_PACKETS]
    mov     rdi, qword ptr [rbx + SG_OUT_TRIS]
    mov     r14d, dword ptr [rbx + SG_OUT_CAP]
    xor     r8d, r8d                        ; r8d = out_count

    vbroadcastss ymm6,  dword ptr [rbx + SG_LOX]
    vbroadcastss ymm7,  dword ptr [rbx + SG_LOY]
    vbroadcastss ymm8,  dword ptr [rbx + SG_LOZ]
    vbroadcastss ymm9,  dword ptr [rbx + SG_HIX]
    vbroadcastss ymm10, dword ptr [rbx + SG_HIY]
    vbroadcastss ymm11, dword ptr [rbx + SG_HIZ]

    mov     dword ptr [rsp + SG_TRAV], 0
    mov     r9d, 1                          ; r9d = stack top

ALIGN 16
sg_loop:
    dec     r9d
    js      sg_done
    mov     eax, dword ptr [rsp + SG_TRAV + r9*4]
    shl     rax, 8
    lea     rsi, [r12 + rax]

    ; 8-wide AABB overlap: lo_x <= hix && hi_x >= lox && ...
    vcmpps  ymm0, ymm9,  ymmword ptr [rsi + N8_LO_X], 13 ; hix >= lo_x
    vcmpps  ymm1, ymm6,  ymmword ptr [rsi + N8_HI_X], 2  ; lox <= hi_x
    vandps  ymm0, ymm0, ymm1
    vcmpps  ymm2, ymm10, ymmword ptr [rsi + N8_LO_Y], 13
    vcmpps  ymm3, ymm7,  ymmword ptr [rsi + N8_HI_Y], 2
    vandps  ymm2, ymm2, ymm3
    vandps  ymm0, ymm0, ymm2
    vcmpps  ymm4, ymm11, ymmword ptr [rsi + N8_LO_Z], 13
    vcmpps  ymm5, ymm8,  ymmword ptr [rsi + N8_HI_Z], 2
    vandps  ymm4, ymm4, ymm5
    vandps  ymm0, ymm0, ymm4
    vmovmskps eax, ymm0
    and     eax, dword ptr [rsi + N8_VALID_MASK]
    jz      sg_loop

ALIGN 16
sg_child:
    tzcnt   ecx, eax
    blsr    eax, eax
    mov     edx, dword ptr [rsi + N8_CHILD + rcx*4]
    test    edx, edx
    js      sg_leaf
    cmp     r9d, 128
    jge     sg_child_next
    mov     dword ptr [rsp + SG_TRAV + r9*4], edx
    inc     r9d
    jmp     sg_child_next

sg_leaf:
    not     edx                             ; pkt_begin
    movzx   r10d, word ptr [rsi + N8_COUNT + rcx*2]
    test    r10d, r10d
    jz      sg_child_next
    imul    rdx, rdx, P8_SIZE
    lea     r11, [r13 + rdx]
sg_pkt:
    mov     ecx, dword ptr [r11 + P8_VALID_MASK]
    test    ecx, ecx
    jz      sg_pkt_next
sg_lane:
    tzcnt   edx, ecx
    blsr    ecx, ecx
    cmp     r8d, r14d
    jae     sg_count_only
    mov     edx, dword ptr [r11 + P8_TRI_IDX + rdx*4]
    mov     dword ptr [rdi + r8*4], edx
sg_count_only:
    inc     r8d
    test    ecx, ecx
    jnz     sg_lane
sg_pkt_next:
    add     r11, P8_SIZE
    dec     r10d
    jnz     sg_pkt

sg_child_next:
    test    eax, eax
    jnz     sg_child
    jmp     sg_loop

sg_done:
    mov     dword ptr [rbx + SG_OUT_COUNT], r8d
    vzeroupper
    vmovdqa xmm6,  xmmword ptr [rsp +  0]
    vmovdqa xmm7,  xmmword ptr [rsp + 16]
    vmovdqa xmm8,  xmmword ptr [rsp + 32]
    vmovdqa xmm9,  xmmword ptr [rsp + 48]
    vmovdqa xmm10, xmmword ptr [rsp + 64]
    vmovdqa xmm11, xmmword ptr [rsp + 80]
    add     rsp, SG_STK_SIZE
    pop     r14
    pop     r13
    pop     r12
    pop     rdi
    pop     rsi
    pop     rbx
    ret
shift_bvh8_box_gather_avx2 ENDP

END
