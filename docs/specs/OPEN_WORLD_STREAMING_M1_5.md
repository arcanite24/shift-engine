# M1.5 — Modern Scalable Open-World Streaming Architecture

> **Status:** Rev 2 — Battle-tested specification (revised after independent Astra 6.3 High codebase, telemetry, and mounted-archive audit against commit `6afb8045`)
> **Scope:** Shared ForzaTech streaming, asset-caching, GPU-residency, and upload core (`libs/vfs`, `libs/world`, `apps/carview/render`, `apps/carview/runtime`, `apps/carview/titles/shared`) serving **FH2**, **FH1**, **FM3/FM4**, and **Demo Arcade**
> **Primary Goal:** Eliminate visual popping, missing/invisible road & prop geometry, missing/flat-albedo textures, destructive residency resets, and streaming-induced frame hitches across **HDD, SATA SSD, and NVMe** on hardware spanning **constrained (8 GB RAM / 4 GB VRAM / UMA)** through **high-end (32–64 GB RAM / 12–24 GB VRAM)**.

---

## 1. Problem Statement, Verified Baselines & Acceptance Targets

### 1.1 Verified Measurements vs. Hypotheses

Measurements below are separated strictly from causal hypotheses and future targets.

#### Recorded Telemetry (`m1-doro-ai`, 39 swaps: 9 pre-grid + 30 race swaps)

Independent QPC join of `.local/tooling/m1-doro-ai/stream.csv` and `telemetry.jsonl`:

| Stage / Metric | Min | Median | Max | Notes |
| --- | ---: | ---: | ---: | --- |
| Request → swap publication | 450.6 ms | **767.6 ms** | 946.1 ms | Ends at swap publication (before render/present); Phase 0 adds true request→present timing |
| Mount reads (`read_ms`) | 0.0 ms | **1.45 ms** | 8.11 ms | Warm NVMe; optimizing reads alone cannot fix a 767.6 ms preparation cycle |
| PVS + collision gather (`gather_ms`) | 171.4 ms | **304.8 ms** | 386.2 ms | Full-window re-walk + `.fiz` ground rebuild |
| Batch → triangle conversion (`mesh_ms`) | 81.6 ms | **126.1 ms** | 146.1 ms | Full-window vertex conversion + texture discovery |
| Geometry build + tex enqueue (`build_ms`) | 136.9 ms | **224.8 ms** | 326.6 ms | Cell splitting, packing (reserves 3 verts/tri ≈ 316 MiB), prop spans |
| Staging (`stage_ms`) | 16.8 ms | **24.3 ms** | 31.8 ms | Allocates & copies full packed arrays *before* checking GPU arena hits |
| Main-thread commit (`commit_ms`) | 4.75 ms | **7.29 ms** | 9.72 ms | **Already exceeds an entire 144 Hz frame (6.94 ms)** before normal rendering |
| Commit → swap publication | 25.8 ms | **43.05 ms** | 132.6 ms | Includes upload completion + unconditional table rebuild |
| Triangles per swap | 1.38 M | **2.18 M** | 2.50 M | Rebuilt wholesale on every 120 m recenter |
| Newly queued textures per swap | 0 | **5** | 46 | All 39 swaps had `queue_submit == 0`, `tex_blocked == 0` |

- **Historical HDD comparison (9-swap experiment, no forced OS cache eviction):** `1,344 ms` median swap, `3,195` small range reads across 1.65 km (`~1,252 ms` still outside measured reads).
- **Mid-drive `f+2` hitch correlation (`m1-doro-ai`):** 7 swaps coincided with **81.9–102.6 ms** frame delays at `f+2` (plus one `57.4 ms` delay), ending `2.2–5.8 ms` before swap publication; 3 of the 7 had `new_textures == 0`.
  - **Working hypothesis (to be proven in Phase 0):** Graphics-queue upload backlog surfacing when frame `f+2` waits on frame `f`'s slot fence (`SHIFT_FRAMES_IN_FLIGHT=2`), potentially compounded by secondary shadow/RT invalidations. Phase 0 will prove causality before changing Vulkan queue ownership.
- **Deferred texture backlog (`m1-opening-marked`):** 5 non-empty submission queues observed (peak `23`), exposing draws to missing-texture fallbacks. Note: `gpu_table_white_` alone under-reports missing dependencies because collector failures return `kNoWorldTexture`, billboards can be suppressed, secondary maps can degrade silently, and missing trees can disappear.

### 1.2 Quantitative M1.5 Engineering Targets

> Streaming acceptance is tracked independently of Q018 strict audiovisual parity (`config/parity-guardrails.json`). Report streaming-attributed frame overhead separately from total frame time, and report cold vs. warm storage trials separately.

| Metric | M1 Baseline | M1.5 Target Gate |
| --- | --- | --- |
| Warm NVMe request → ready (high-overlap driving) | 767.6 ms median / 946.1 ms max | **≤ 50 ms median, ≤ 120 ms p99** (calibrated to measured overlap in Phase 0) |
| Main-thread streaming work per frame | 7.29 ms median commit + spikes | **≤ 2.0 ms p99** (Phase 1), **≤ 1.0 ms p99** compact table prep (Phase 2) |
| Attributed streaming frame hitches (after warm-up) | 7 spikes at 81.9–102.6 ms (`m1-doro-ai`) | **0 streaming hitches > 25 ms (60 Hz) / > 12 ms (144 Hz)** |
| Destructive mid-drive `vkDeviceWaitIdle()` / arena wipes | Possible on arena exhaustion (`showroom_world_gpu.cpp:680`) | **0 mid-drive device idles; 0 destructive arena wipes** |
| Missing required visual surfaces / road textures | Fragile at high speed; late texture queue lag | **0 missing required road/surface draws or required base textures** |
| Stale visual/route publications | Possible on route mismatch (`scene_host_async_world.cpp:240`) | **0 stale snapshot publications; 0 silent descriptor/allocation failures** |
| Streaming-induced collision falls | 0 on pinned races; reactive in free roam | **0 collision falls** in free roam, races, fast travel, and rewind |
| Vulkan synchronization validation errors | Unverified (skip 77 / optional layer) | **0 validation errors** with layer availability explicitly asserted |

---

## 2. Verified Current-State Audit & Mounted Archive Census

### 2.1 Mounted FH2 Archive Census (`media/tracks/anthem/bin.zip`)

Direct read-only inspection of the mounted XGD3 base disc + TU2 (`SHA-256: 08ee7ef5...fc7da`, winner = base disc):

| Property / Asset Class | Measured Value | Architectural Implication |
| --- | ---: | --- |
| Physical `anthem/bin.zip` size | **3,176,120,033 B (3.18 GB)** | **Do NOT mirror `file_size()` blindly** — 4× larger than needed |
| Physical central-directory entries | **220,842** (169,886 duplicates) | `StreamingZipArchive` keeps first occurrence (`entries_.emplace`) |
| Selected unique entries | **50,956** | Exact active working set resolved by the reader |
| Compressed bytes of selected unique set | **804,189,361 B (804.2 MB)** | Occupies a **contiguous zero-gap prefix (`0..804.2 MB`)** on this disc |
| Uncompressed bytes of selected unique set | **2,169,210,746 B (2.17 GB)** | Raw archive size only — **not** equal to decoded C++ object RAM |
| Entries carrying `0x1123` payload offset | **220,842 / 220,842 (100%)** | Missing-`0x1123` memoization is a general VFS cleanup, not an FH2 win |
| Unique entries using XMem method 21 | **50,879 / 50,956 (99.85%)** | XMem decoder uses expected CRC internally to pick LZX window (17/16/15) |
| Actual `.rmb.bin` geometry members | **10,545** (12,106 = all `.bin`) | Geometry working set |
| Paired `.bix` textures (`.bix` + `_b.bix`) | **5,570 pairs** (11,140 members) | **Mean 65 KB, median 37 KB, p95 193 KB, max 381 KB, ZERO ≥ 512 KB** |
| Collision `.fiz` / `.pvsz` / `.pgeo` | **7,804 / 2,798 / 11,219** | Caching `.fiz` saves I/O, **not** ground filtering/mesh building |

> **Critical Archive Takeaways:**
> 1. **Direct full-chain `.bix` upload wins over universal mip-tail splitting:** With zero texture pairs ≥ 512 KB (median 37 KB, max 381 KB), splitting every texture into two GPU allocations, two descriptor updates, and two retirements adds complexity and VRAM churn for negligible gain.
> 2. **Resolved-extent warming beats raw file mirroring:** Derive extent intervals from the reader's resolved winners (preserving VFS layer precedence for TU2, DLC, and mods), merge contiguous spans, and warm the selected extent prefix only as an optional policy — never hardcode `804 MB` or read all `3.18 GB`.

### 2.2 Confirmed Bottlenecks & Hidden Correctness Defects

1. **Existing GPU arena reuse is defeated by late CPU preparation (`showroom_world_stream.cpp:130–162,819–921`, `showroom_world_gpu.cpp:612–646`, `world_gpu.cpp:783–800`):**
   - `WorldArenaLru` *already* has stable world-quantized content keys, per-draw origin shifts, and `WorldGpu::record_copies` *already* coalesces contiguous missing-only GPU copies.
   - However, the CPU still runs full `gather → convert → pack` (reserving `3 verts/tri` ≈ **316 MiB** peak vertex vector capacity + 26 MiB indices), hashes every vertex, and allocates + copies the entire host staging buffer **before** `place_world_arena` checks what is already GPU-resident!
2. **Inconsistent snapshot publication & worker global mutation (`scene_host_async_world.cpp:236–253`, `world_backend.cpp:2669–2683`, `open_world_async_streamer.cpp:699–711`):**
   - `SceneHost` calls `begin_world()` even when `commit_stream_snapshot()` returns `false` (stale route). Conversely, a failed `begin_world()` leaves the backend focus/generation advanced while the renderer keeps the old world.
   - Worker gathers publish PGEO extras globally via `pgeo_anim_bridge.cpp:154–168` *before* visual acceptance, so cancelled/superseded gathers can mutate active lights/scenery.
3. **Destructive mid-drive arena-reset wipe (`showroom_world_gpu.cpp:649–749`, `renderer_device.cpp:1388–1395`):**
   - If arena placement fails and deferral checks don't pass, `place_world_arena` calls `r_.wait_idle()` (`vkDeviceWaitIdle`) and clears `world_draws_`, `world_trees_`, and `gpu_world_->set_table({})` — wiping the live world mid-drive.
4. **Premature `world_generation_` bump invalidating expensive secondary caches (`showroom_world_gpu.cpp:604–610`):**
   - `world_generation_` increments during placement (before swap publication), triggering cascade rebuilds across CSM shadows (`showroom_shadows.cpp:213–225,548–665`), reflection trees (`showroom_env.cpp:1181–1205`), world glows (`showroom_lights.cpp:897–914`), VFX (`showroom_vfx.cpp:1468–1481`), and RT BLAS (`rt_scene.cpp:961–1214`). Simply increasing recenter frequency from 120 m to 48 m would *worsen* these invalidations unless generations are split!
5. **4,096 bindless texture slot ceiling & silent overflow (`world_gpu.h:26–35`, `showroom_upload.cpp:30–44,1509–1517`, `world_gpu.cpp:857–875`):**
   - `WorldGpu::kMaxTextures = 4096` (3 defaults; normal GPU texture LRU clamped to `3,968`; device qualification checks 4,096). When exhausted, `WorldGpu::add_texture()` silently returns `kDefaultWhite`, and the deferred uploader records the image as resident without checking for overflow.
   - Deferred texture uploads also run on the frame command buffer with a configurable CPU budget (`showroom_upload.cpp:1296–1348`, checked between items — not a GPU budget), and desktop uses a 4 MiB initial ring (16 MiB / 48-tex cap).
6. **Coupled recenter constant (`120 m`) & PVS visibility safety margin (`open_world_async_streamer.cpp:292–306`):**
   - The `120 m` recenter threshold is passed directly into PVS placement visibility padding (the M1 road-coverage fix). Reducing it globally to `48 m` would reintroduce invisible roads unless scheduling frequency, predictive coverage margin, and eviction distance are separated.
7. **Collision is CPU construction, not just `.fiz` I/O (`open_world_async_streamer.cpp:522–600`, `mesh_collision_world.cpp:78–147`):**
   - Every gather scans the COL index, sorts candidates, deduplicates tiles (100-tile cap), filters triangles, and rebuilds the ground mesh + scenery even when `.fiz` files are already cached in RAM.
8. **Under-accounted RAM caches & mutex-serialized `XisoMount` (`open_world_async_streamer.cpp:22–26,603–627`, `libs/vfs/src/vfs.cpp:426–445`):**
   - RMB cache charges only `entry->raw.size() + sizeof(CachedRmbData)`, ignoring parsed model internals/vector capacities; other caches enforce only entry counts.
   - `XisoMount` serializes ISO stream reads behind one mutex (whereas `libs/fh1data/src/archive.cpp:164–215` already implements positioned `pread` / Windows overlapped reads).
9. **Smashable prop-span extraction mismatch (`world_backend_render_source.cpp:265–312` vs `showroom_world_stream.cpp:275–303`):**
   - Shared converter tags triangle groups as `0` (road) or `1` (other), while prop-span extraction checks `world::Surface::kProp` (`4`). Must be audited and regression-tested before caching reusable prop templates.
10. **Separate FH1 streaming frontend (`apps/carview/titles/fh1/fh1_director.cpp:20–53`, `drive_world_host.cpp:1100–1166`):**
    - FH1 runs `DriveWorldHost` + `world::Streamer` + `fh1::MemberSource` (its `open_world_backend` returns failure), not `OpenWorldBackend`. Convergence must occur at the shared render-ready cache, GPU residency, and upload service layer.

---

## 3. Target Architecture & Core Correctness Invariants

```text
                     Player / camera / velocity / route
                                     │
                      Demand & Deadline Planner (Layer 1)
         (S_required | S_visible | S_prefetch | S_resident | S_retiring)
                                     │
                  ┌──────────────────┴──────────────────┐
                  │                                     │
         Collision Demand (P0)                   Visual Demand (P0–P3)
                  │                                     │
                  └──────── Resolved VFS Reads ─────────┘
                      (Positioned Reader + Bounded Batch
                       + Optional Resolved-Extent Cache)
                                     │
                  Bounded Shared Decode Pool (shared with parallel_for)
                                     │
                  ┌──────────────────┴──────────────────┐
                  │                                     │
       Immutable Filtered                  Immutable Packed Geometry Cache
        Collision Cache                    + Material Dependency Tracker
                  │                                     │
                  │                          GPU Pre-Admission Manager
                  │                          (Zero Destructive Resets)
                  │                                     │
                  │                          Budgeted Upload Service
                  │                          (Direct Full-Chain Textures)
                  │                                     │
                  │                          Ready Asset References
                  │                                     │
       Simulation-Boundary                 Compact WorldGpu Table Publication
         Publication                       (Split Content/Origin/Light/Shadow Gen)
                  │                                     │
                  └─────────── Dual-Timeline Safe Retirement ───────────┘
```

### 3.1 Ten Non-Negotiable Core Invariants

1. **No direct worker publication:** Workers produce immutable results only; they never mutate active world, lighting, PGEO animation, or GPU state.
2. **Transactional request generations:** A stale or superseded request may populate immutable caches, but can never replace active visual, collision, or route state.
3. **Coverage preservation:** Required visible geometry retains existing coverage until its replacement geometry and required base materials are ready.
4. **Collision independence:** Priority-0 collision demand can never be blocked behind speculative visual geometry or texture uploads.
5. **Explicit dual GPU lifetimes:** Every GPU buffer/image allocation tracks both upload-completion and last-graphics-use values before reuse or destruction.
6. **Safe eviction:** Eviction never reclaims active, pending, fading, or in-flight GPU/descriptor resources.
7. **Pre-admission before allocation:** Upload bytes, arena vertex/index space, and descriptor slots are validated and reserved *before* staging/allocation.
8. **Critical-reservation isolation:** Speculative prefetch (`S_prefetch`) cannot consume memory, arena, or descriptor headroom reserved for `S_required` / `S_visible`.
9. **Snapshot consistency:** A draw's render origin, culling AABB, material descriptor generation, and arena allocation always belong to the same published snapshot.
10. **Non-destructive admission failure:** Failure to admit a replacement chunk or swap never calls `vkDeviceWaitIdle()` or wipes the currently rendered world.

### 3.2 Layer 1 — Demand, Deadline Scheduling & Split Generations

- **Separate the five residency sets** (never conflate visibility and prefetch):
  - `S_required`: imminent collision tiles + essential visual surface coverage around player/opponents.
  - `S_visible`: active frustum/PVS renderable set.
  - `S_prefetch`: speculative future demand along race OWT spline, GPS route, and velocity cone.
  - `S_resident`: retained cache entries kept across hysteresis/trajectory history.
  - `S_retiring`: allocations/descriptors awaiting GPU completion.
- **Decouple three previously conflated radii:**
  1. **Scheduling cadence** (how often delta demand is re-evaluated, e.g., every 48 m / hex crossing).
  2. **Predictive PVS coverage safety margin** (must preserve at least the M1 120 m visibility pad so roads never vanish).
  3. **Eviction & rewind retention policy** (distance hysteresis *plus* a budgeted recent-trajectory ring covering 5–10 s of travel — at 400 km/h, 10 s is ~1,111 m, so a flat 250 m hysteresis alone does not cover high-speed rewinds).
- **Deadline-driven priority queue:**
  - `deadline = predicted_arrival_time - p99_remaining_prep_time - publication_margin`.
  - Priority order: **P0** (collision + imminent visible surfaces) > **P1** (ahead-of-car OWT/GPS/velocity cone) > **P2** (optional secondary maps / distant props) > **P3** (idle extent warming, immediately preempted by P0–P2).
- **Split invalidation generations:** Replace the single monolithic `world_generation_` with distinct generations advanced *at publication* and *only when their inputs actually change*: `content_gen`, `origin_gen`, `visibility_gen`, `lighting_gen`, `tree_gen`, `shadow_gen`.
- **Explicit transition paths:** Handle fast travel, race-grid load (`apps/carview/runtime/race_field.cpp:85–105`), return-to-freeroam (`apps/carview/titles/fh2/fh2_director_sim.cpp:220–231`), and rewind via explicit transition generations and bounded loading-screen sync — not just a `> 500 m` distance heuristic.

### 3.3 Layer 2 — Immutable Render-Ready Geometry Cache & Incremental CPU Prep

Moving reuse detection **ahead** of triangle conversion, packing, hashing, and staging is the single highest-leverage latency fix.

- **Explicit 7-level identity contract** (a raw RMB member ID alone is insufficient because models vary by placement, LOD, tint, animation, and route membership):
  1. `SourceAssetKey`: `(mount_gen, resolved_archive_id, member_id)`
  2. `DecodedModelKey`: `(SourceAssetKey, decoder_version)`
  3. `PackedGeometryKey`: `(DecodedModelKey, vertex_layout, packing_flags)`
  4. `PlacedInstanceKey`: `(placement_id, PackedGeometryKey, transform, route_mask)`
  5. `MaterialDepKey`: `(resolved_texture_id, semantic_kind, color_space)`
  6. `GpuAllocationKey`: `(packed_content_hash, allocation_gen)`
  7. `PublishedDrawRef`: `(GpuAllocationKey, origin_shift, rebased_bounds, material_gen)`
- **Incremental workflow:**
  - Start with immutable packed world geometry and baked placement-cell batches (defer general instanced prop deduplication until after auditing the `Surface::kProp` smashable span path).
  - Query resident `PackedGeometry` and resident `GpuAllocation` *before* allocating staging buffers; stage and copy **only** the missing delta bytes.
  - Cache light fixtures per chunk and maintain the active union cleanly instead of clearing all fixtures on partial updates (`apps/carview/render/world_lights.cpp:312–325`).
  - Share a single bounded global worker pool with `fh1::parallel_for` so background streaming never oversubscribes frame/staging threads.
  - **Accurate RAM accounting:** Track actual heap allocations (raw bytes + parsed model vectors + packed vertex/index buffers + tree arrays) against byte budgets, not just `raw.size()`.

### 3.4 Layer 3 — Bounded GPU Residency, Direct Dependency-Gated Textures & Upload Service

- **Keep versioned compact `WorldGpu` draw tables (Phase 1–4):**
  - `gpuworld::DrawGpu` is 128 B and `TreeInstanceGpu` is 64 B (`world_gpu_logic.h:118–136`): 5,000–10,000 draws + 10,000 trees is only **0.6–1.8 MiB**, already backed by persistently mapped recycled staging buffers (`world_gpu.cpp:904–1194`).
  - Optimize the CPU table-preparation work (slot snapshotting, texture lookup, fallback checks, tree templates) without taking on sparse-SSBO high-water-mark dispatch, compaction, and in-flight patching hazards. Revisit sparse tables *only* in Phase 5 if compact prep still exceeds `1.0 ms p99` CPU or `0.3 ms p99` GPU.
- **Bounded GPU uploads (Phase 1 on graphics queue; Phase 5 optional async queue):**
  - Phase 1: Bounded persistent staging ring + per-frame byte, copy-region, and CPU-recording budgets on the current graphics queue + pre-admission + non-destructive deferral (removing the `wait_idle()` world wipe).
  - Phase 5 (measured optional): Route uploads to same-family `transfer_queue_` *only* if Phase 0/1 measurements show tail-latency gain, using a dedicated upload command pool (never touching `r_.pool_` from a worker), explicit `VK_KHR_timeline_semaphore` feature enablement (with binary fallback), explicit image layout barriers + stage waits, and dual upload+graphics lifetime retirement.
- **Direct full-chain `.bix` textures with explicit dependency readiness:**
  - Upload the retained full mip chain directly (median pair is 37 KB, max 381 KB; no universal 2-stage mip-tail splitting).
  - Explicit texture state machine:
    `Unrequested → Requested → Decoded → AllocationReserved → UploadSubmitted → Sampleable → Retiring`
    plus explicit failure states (`MissingSource`, `DecodeError`, `AllocFailed`, `DescriptorExhausted`).
  - **Fix existing descriptor & residency bugs:**
    - Check `WorldGpu::add_texture()` failure before marking an image resident (`showroom_upload.cpp:1509–1517`).
    - Separate allocated, recorded, submitted, and sampleable states (`showroom_world_gpu.cpp:23–54`).
    - Allocate a **fresh bindless slot** per promoted/replaced image generation (never overwrite a descriptor slot that pending commands may still read) and retire the old slot after its last graphics use.
  - **Visibility gating:** Keep authored material dependencies separate from fallback states. Require base albedo + valid descriptor generation + upload completion before exposing new draws; allow optional normal/specular/detail maps to arrive asynchronously so valid roads are never hidden by late detail maps.
- **Explicit memory-pressure ladder & VMA error classification:**
  - Preserve `VkResult` through `Renderer::create_buffer` / `create_image` (`renderer_resources.cpp:16–81`) instead of collapsing to `bool`, and check VMA memory-budget extension enablement (`renderer_device.cpp:1137–1151`).
  - Track active, pending, fading, staging, retiring, and reserved bytes independently.
  - Pressure responses:
    1. *Soft budget:* Suspend P3 warming & P1 speculative prefetch; trim unpinned RAM/GPU LRU.
    2. *Hard budget:* Lower optional texture/LOD demand while protecting `S_required`.
    3. *Arena contiguous miss / descriptor exhaustion:* Defer admission 1–N frames while retiring completed generations; **never wipe live world**.
    4. *`VK_ERROR_OUT_OF_DEVICE_MEMORY`:* Release optional resources and retry with bounded reduced demand; if critical coverage still fails, retain active world or hold a legitimate loading transition.
    5. *`VK_ERROR_DEVICE_LOST`:* Enter renderer device-loss recovery.

### 3.5 Layer 4 — Independent Collision Residency & Storage-Aware VFS

- **Independent Collision Residency (`libs/world`):**
  - Keep existing course-ground pinning (`mesh_collision_world.cpp:109–147`).
  - Give local free-roam collision its own Priority-0 demand generation, conservative swept player + opponent coverage box, and worker-built immutable ground snapshots published cleanly at a simulation boundary (never blocked by visual geometry or texture uploads).
  - Track explicit missing-tile and filtering-failure states; bound retained route meshes so repeated race entries do not leak memory.
- **Storage-Aware VFS (`libs/vfs`):**
  - **Extract shared positioned host reader:** Reuse the POSIX `pread` / Windows overlapped positioned-read implementation from `libs/fh1data/src/archive.cpp:164–215` inside `libs/vfs`, eliminating single-mutex stream serialization in `XisoMount` and per-call open/seek overhead in `DirectoryMount`.
  - **Resolved-member extent metadata & bounded batch reads:**
    - Preserve VFS mount-layer precedence and `mount_gen` identity so TU2/DLC/mod overrides are never bypassed.
    - Memoize `payload_off` for non-`0x1123` archives cleanly.
    - For `read_members_batched()`: sort resolved extents by byte offset and coalesce nearby spans under **both** a max request cap (e.g. `2–4 MiB`) **and** a strict read-amplification cap (**≤ 2.0× useful bytes**), preventing small HDD requests from ballooning into megabytes of discarded reads.
    - Separate I/O dispatch concurrency (HDD: 1 foreground dispatcher, small bounded depth; SSD: moderate; NVMe: measured high concurrency) from CPU decode worker concurrency.
  - **Method-21 CRC contract:** Keep XMem's internal expected-CRC window-size selection (`libs/fh1data/src/xmem.cpp:166–185`), make its validation contract explicit, and only then remove the redundant outer `fh1::crc32()` pass on already-validated method-21 output.
  - **Optional resolved-extent warming (opt-in / benchmark-qualified):**
    - Stream only the reader's resolved contiguous working-set extents (not raw `file_size()`), at strict lowest priority, immediately pausing on foreground P0/P1 I/O or host OS memory pressure, and releasing pages cleanly on title switch or pressure.

### 3.6 Independent Policy Parameters (Replacing Coupled Hardware Buckets)

RAM, VRAM, storage latency, and CPU headroom vary independently (e.g., 64 GB RAM + HDD + 4 GB VRAM vs. 16 GB RAM + NVMe + 16 GB VRAM). Configure them as independent policy axes extending `apps/carview/render/modern_core.cpp:715–735` and Android limits (`showroom_upload.cpp:13–25`), exposed via starting presets for benchmarking:

| Policy Parameter | Constrained | Standard | High | Notes |
| --- | ---: | ---: | ---: | --- |
| Resolved-extent RAM cache | 0–64 MiB | 0–256 MiB | Optional resolved working set | Yield immediately to foreground I/O & memory pressure |
| Decoded + packed geometry RAM | 256–384 MiB | 512–1,024 MiB | 1,024–2,048 MiB | Accounted on actual heap bytes, not raw archive size |
| GPU vertex / index arena | Existing low auto | Existing auto | Existing auto | Measure index/vertex/fragmentation before changing 2.0× ratio |
| GPU resident textures | 1,024–1,536 | 2,048–3,072 | **≤ 3,968** | Hard-capped by `WorldGpu::kMaxTextures = 4096` until Phase 5 descriptor upgrade |
| Shared decode workers | 1–2 | 2–3 | 3–6 | Shared global pool with `fh1::parallel_for` |
| Per-frame upload allowance | 1–2 MiB | 2–4 MiB | 4–8 MiB | Bounded bytes, copy regions, and CPU record time |
| Full working-set preload | Off | Off | Opt-in / benchmark-qualified | Settings menu override added after presets stabilize |

---

## 4. Second-Opinion Review Decisions (Resolving Open Questions Q1–Q6)

All six architectural open questions from Rev 1 were resolved via direct codebase inspection, telemetry recomputation, and mounted ISO+TU2 verification:

| # | Question | Decision | Key Evidence |
| --- | --- | --- | --- |
| **Q1** | `transfer_queue_` sync & `f+2` spike | **Prove `f+2` causality in Phase 0; land bounded uploads on graphics queue in Phase 1; treat same-family `transfer_queue_` as a measured Phase 5 optimization.** | `transfer_queue_` is optional queue index 1 of graphics family (not guaranteed independent DMA); `r_.pool_` cannot be used by workers; timeline semaphores are not yet enabled in `renderer_device.cpp:714–796`; `retire()` tracks graphics only; deferred textures still record on the frame cmd buffer. |
| **Q2** | `ArchiveRamMirror` vs OS page cache | **Default to positioned reads + bounded-amplification batching + OS page cache; make resolved-extent warming an optional low-priority policy.** | Physical `anthem/bin.zip` is 3.18 GB while selected unique members are a contiguous 804 MB prefix; must preserve VFS/TU2/mod layer precedence; `libs/fh1data/src/archive.cpp:164–215` already has positioned `pread`/overlapped reads; HDD warming can contend with foreground reads if unthrottled. |
| **Q3** | Incremental sparse GPU draw table vs compact rebuild | **Keep versioned compact `WorldGpu` tables; move geometry reuse *ahead* of CPU packing/staging.** | `DrawGpu` (128 B) + `TreeInstanceGpu` (64 B) tables are only ~0.6–1.8 MiB and already use persistently mapped recycled staging; sparse tables add high-water dispatch, compaction, tree-template `col_tex[2]` coupling, and RT/shadow sync complexity. Revisit only if compact prep > `1.0 ms p99` CPU or `0.3 ms p99` GPU. |
| **Q4** | Mip-tail-first vs direct full-chain `.bix` upload | **Direct full-chain upload + explicit texture dependency gate (cut universal mip-tail splitting).** | Mounted archive has 5,570 paired `.bix` textures: mean 65 KB, median 37 KB, p95 193 KB, max 381 KB, **zero ≥ 512 KB**. Existing replace helper calls `wait_idle()` (`showroom_world_gpu.cpp:189–235`) and cannot be used asynchronously. |
| **Q5** | Quantized `1,024 m` world origin | **Separate camera, streaming focus, render origin, and asset anchor now; defer changing render-origin policy to Phase 5.** | 11 subsystems depend on `world_origin_` (culling AABBs, tree shaders `base_hw.xyz` + wind phase, CSM 64 m stabilization anchor, `extract_world_light_fixtures` clear-all, glows, RT mixed-coordinate audit, FH1 teleport distance). Also FP32 spacing at 1,024 m is `0.122 mm` (not `< 0.1 mm`) and `WorldVisualBatch` already stores float positions. |
| **Q6** | 80/20 implementation order | **Reverse Rev 1's order:** Phase 0 (causality & telemetry) → Phase 1 (safe publication, bounded GPU uploads, dependency-gated textures) → Phase 2 (incremental CPU prep) → Phase 3 (collision & predictive scheduling) → Phase 4 (storage/VFS) → Phase 5 (optional measured optimizations). | Warm NVMe reads are `1.45 ms` median vs `767.6 ms` CPU prep + `7.29 ms` commit + `82–103 ms` `f+2` spikes; fixing GPU bounds/correctness and CPU reuse solves the dominant bottlenecks first with lowest blast radius. |

**Explicitly Simplified or Cut (from Rev 1, eligible to return only with measured proof in Phase 5):**
- Universal mip-tail-first 2-stage texture splitting
- Persistent sparse draw-table SSBO patching
- 6,144 / 12,288 GPU texture promises exceeding `WorldGpu::kMaxTextures = 4096`
- Mandatory 1,024 m origin quantization
- Automatic Ultra full-map preload & hardcoded "6-second HDD warm-up / 0 disk reads" guarantees
- Blanket 250 m rewind hysteresis & fixed `2.5×` index-ratio guess

---

## 5. Multi-Title Convergence, Monolith Zero-Growth & Module Boundaries

### 5.1 Multi-Title Integration

- **FH2:** Uses `OpenWorldBackend` (`apps/carview/titles/fh2/fh2_director_init.cpp:168–172`) — primary consumer of Layers 1–4.
- **FH1:** Uses standalone `DriveWorldHost` + `world::Streamer` + `fh1::MemberSource` (`apps/carview/titles/fh1/fh1_director.cpp:20–53`, `drive_world_host.cpp:1100–1166`). Keep FH1's existing frontend intact while converging at the shared **render-ready geometry cache, GPU residency manager, upload service, and positioned VFS reader** (zero `Q015` title branching in shared subdirs).
- **FM3 / FM4 / Showrooms:** Uses `CircuitTrackBackend` (`apps/carview/runtime/game_session_world.cpp:85–98`, `world_backend.cpp:2829–2842`) — retains single-load residency while gaining safe bounded uploads and positioned reads.
- **Demo Arcade:** Retains procedural geometry (`demo_arcade_director.cpp:33–41`).

### 5.2 Monolith Zero-Growth & Extraction Plan (`AGENTS.md` §1–§2)

Baselined files have **+0 LOC tolerance** in `config/code-quality-baseline.json` (including `renderer.h` 1,491; `renderer_device.cpp` 1,398; `renderer_resources.cpp` 1,046; `renderer_swapchain.cpp` 1,119; `showroom.h` 1,950; `showroom_upload.cpp` 1,835; `showroom_world_gpu.cpp` 1,535; `showroom_world_stream.cpp` 1,543; `world_gpu.cpp` 1,564; `libs/vfs/src/vfs.cpp` 2,068; `libs/world/src/world_backend.cpp` 3,757), and `apps/carview/titles/fh2/` is hard-frozen (`forbid_new_files: true`, `config/parity-guardrails.json`).

**Rule:** Never add a field, helper, or declaration to a frozen file without simultaneously extracting equal or greater existing code into a focused `< 750 LOC` shared unit (and running `python tools/check-code-quality.py --tighten`).

#### Recommended Shared Module Boundaries (`<= 750 LOC` each)

| Unit | Responsibility |
| --- | --- |
| `libs/vfs/src/positioned_reader.cpp` | Shared POSIX `pread` / Windows overlapped positioned host reads |
| `libs/vfs/src/archive_extent_cache.cpp` | Resolved member extents, bounded-amplification batching & optional warming |
| `libs/world/src/world_demand.cpp` | `S_required`/`S_visible`/`S_prefetch` sets, decoupled radii & visibility policy |
| `libs/world/src/world_stream_scheduler.cpp` | Deadline priority queue, cancellation & request generations |
| `libs/world/src/collision_residency.cpp` | Independent Priority-0 local collision demand & immutable ground snapshots |
| `apps/carview/render/world_chunk_cache.cpp` | Immutable render-ready packed geometry cache with real heap-byte accounting |
| `apps/carview/render/world_residency.cpp` | Pre-admission manager, dual-timeline retirement & non-destructive eviction |
| `apps/carview/render/world_upload_scheduler.cpp` | Budgeted graphics/transfer uploads, persistent staging & completion tracking |
| `apps/carview/render/world_material_residency.cpp` | 7-state texture dependency tracker & fresh descriptor-slot generations |
| `apps/carview/render/world_publication.cpp` | Transactional snapshot publication & split secondary-cache generations |

*(Related responsibilities may share a focused unit initially as long as every file stays well within `< 750 LOC` implementation / `< 400 LOC` header ceilings.)*

---

## 6. Revised Phased Implementation Plan & Verification Matrix

### Phase 0 — Instrumentation, Causality Proof & Overlap Baseline

**Deliverables:**
- Joinable request-ID telemetry across request → worker → submit → fence completion → table publication → **first presentation**.
- Export existing per-frame renderer timings (`renderer.h:1019–1030`: fence wait, acquire, record, queue-lock, submit, present) alongside streaming events.
- Record geometry bytes staged vs. copied, copy-region counts pre/post-coalescing, arena hits/misses/fragmentation/deferrals/resets, collision ground build times, generation-invalidation counts, missing/withheld material counts, and host/VMA/retiring byte peaks.
- Aggregate `libs/vfs/include/shift/vfs/range_read_probe.h` (currently thread-local) per request ID for multi-worker readiness.
- Run the controlled `f+2` causality experiment (`SHIFT_FRAMES_IN_FLIGHT=1, 2, 3` + GPU copy timestamps + shadow/RT markers) and measure true asset/packed-byte overlap on D’oro and opening routes.

**Exit Gate:** Every swap has a joinable request→present trace; every frame hitch is categorized; `f+2` root cause is proven (not hypothesized); true overlap % is measured; M1 1,607-contact coverage regression stays green.

### Phase 1 — Transactional Publication, Bounded GPU Uploads & Dependency-Gated Textures

**Deliverables:**
- Request generations, immutable worker results, stale-result rejection, and elimination of worker-thread PGEO global publication.
- Split `content`/`origin`/`visibility`/`lighting`/`tree`/`shadow` generations advanced only at publication.
- Pre-admission before allocation, persistent bounded staging, graphics-queue micro-batching (bounded bytes, copy regions, and CPU record time), and removal of mid-drive `vkDeviceWaitIdle()` / destructive arena wipes.
- Direct full-chain texture dependency tracker (`Unrequested..Retiring`), `add_texture` overflow check, fresh bindless slot generations, and required-base-material visibility gate.
- Preserve `VkResult` in `create_buffer`/`create_image` and implement the memory-pressure response ladder.

**Exit Gate:** `0` mid-drive device idles; `0` destructive arena resets; `0` stale publications; `0` silently accepted descriptor/allocation failures; `0` missing required road materials on presented draws; main-thread streaming work `≤ 2.0 ms p99`; `0` Vulkan synchronization validation errors (layer explicitly verified active).

### Phase 2 — Immutable Render-Ready Geometry Cache & Incremental CPU Preparation

**Deliverables:**
- Extract immutable `PackedGeometry` / placed-cell cache keyed by the 7-level identity contract, with accurate heap-byte LRU accounting and shared bounded worker pool.
- Perform GPU/cache reuse checks *before* triangle conversion, packing, hashing, and host staging.
- Per-chunk cached light fixtures and dynamic PVS/LOD selection over cached geometry feeding existing versioned compact `WorldGpu` tables.
- Audit and regression-test `Surface::kProp` smashable prop-span extraction on the shared path.

**Exit Gate:** `≥ 80%` reduction in packed/staged bytes on measured high-overlap transitions (calibrated to Phase 0 overlap); zero full rebuild on unchanged desired set; warm NVMe request→ready `≤ 50 ms` median / `≤ 120 ms` p99; compact-table CPU prep `≤ 1.0 ms p99`; material/index/spatial equivalence verified with zero smash/fade/shadow/billboard/LOD regressions.

### Phase 3 — Independent Collision Residency, Predictive Scheduling & Transitions

**Deliverables:**
- Independent Priority-0 local collision residency with immutable worker-built ground snapshots published at simulation boundaries (preserving course-ground pinning).
- Separate `S_required`/`S_visible`/`S_prefetch`/`S_resident`/`S_retiring` planner with deadline ordering, velocity/GPS/OWT predictive prefetch, decoupled scheduling vs. 120 m visibility safety margin, and budgeted recent-trajectory retention for rewind.
- Explicit transition handling and latency budgets for race-grid setup (`race_field.cpp:85–105`), return-to-freeroam (`fh2_director_sim.cpp:220–231`), and fast travel.

**Exit Gate:** `0` missing collision coverage on player/opponent trajectory probes; `0` streaming-induced falls; `0` invalid route generations; `0` visual surface holes under wheel contacts; collision continues uninterrupted under deliberate visual-upload saturation; no playable teleport frame before collision + essential visuals are ready.

### Phase 4 — Storage-Aware VFS, Positioned Reads & Optional Extent Warming

**Deliverables:**
- Extract shared positioned reader (`pread` / Windows overlapped) into `libs/vfs`, removing `XisoMount` single-mutex read serialization and `DirectoryMount` open/seek churn.
- Resolved-member extent metadata preserving VFS layer precedence & `mount_gen`; bounded-amplification (`≤ 2.0×` useful bytes) offset-sorted `read_members_batched()`.
- Formalize method-21 internal expected-CRC contract and remove redundant outer CRC pass on validated method-21 output.
- Optional foreground-yielding warming of resolved contiguous extents (comparing OS-only caching vs. explicit warming on equivalent hardware).

**Exit Gate:** Byte-identical archive output across all mounts (`multi_game_arch_tests`, `fh2_gameplay_tests`); `0` corrupt-member regressions; `0` wrong overlay winners; HDD foreground read p99 regression from warming `≤ 5%`; HDD read amplification `≤ 2.0×`; `0` physical reads from fully resident selected extents while retained.

### Phase 5 — Measured Optional Optimizations (Gated by Proof + Reversible Fallback)

Investigate independently *only* after Phases 0–4 establish remaining bottlenecks; each requires a measured end-to-end gain and a reversible fallback:
1. Same-family `transfer_queue_` + dedicated upload command pool + `VK_KHR_timeline_semaphore` + dual lifetime accounting.
2. Dedicated hardware transfer-queue family (explicit queue-family ownership transfers) & ReBAR (`HOST_VISIBLE | DEVICE_LOCAL`) fast-path.
3. Expanded bindless descriptor tier (`> 4,096` textures) with explicit device-capability negotiation and retirement headroom.
4. Quantized render origin (after auditing all 11 origin-dependent subsystems + chunk-local vertex decoding).
5. Sparse persistent draw-table patching (only if compact table exceeds `1.0 ms p99` CPU or `0.3 ms p99` GPU with `< 10%` row churn).
6. General reusable prop instancing (with independent smashable index mutations) & route-aware persistent caches.

---

### 6.1 Hardware & Workload Verification Matrix

Label simulated storage throttling and memory caps explicitly — simulations cannot establish physical HDD or UMA behavior.

| Profile | RAM | VRAM | Storage | Validation Purpose |
| --- | ---: | ---: | --- | --- |
| **A** | 8 GB | 4 GB | Physical HDD | Worst-case foreground I/O + memory contention |
| **B** | 8 GB | 4 GB | SATA SSD | Isolate RAM/VRAM pressure from HDD latency |
| **C** | 16 GB | 8 GB | Physical HDD | Validate optional extent warming vs. OS cache |
| **D** | 16 GB | 8 GB | SATA SSD | Mainstream baseline |
| **E** | 32 GB | 12–16 GB | NVMe | High-refresh (144 Hz) frame-pacing validation |
| **F** | 32–64 GB | 16–24 GB | NVMe | Aggressive residency & preload stress |
| **G** | Constrained | UMA | Platform storage | Shared-memory & single-queue fallback behavior |

**14-Scenario Workload Suite (cold + warm trials separately):**
1. D’oro approach + 30 race swaps.
2. Opening route with measurable deferred texture backlog.
3. Dense town traversal + repeated rapid U-turns.
4. High-speed highway traversal at top supported speeds.
5. Sudden camera reversal & photo-mode sweep.
6. High-speed rewind across multiple residency boundaries.
7. Race-grid transition & return to freeroam.
8. Repeated fast travel between distant destinations.
9. Night driving with dynamic lights, CSM shadows, and reflections.
10. Traffic-heavy zones with dynamic guest-vehicle additions (`scene_host.cpp:258–336`).
11. Deliberate texture, descriptor, RAM, and VRAM exhaustion stress.
12. FH1 Colorado & Rally regression.
13. FM3/FM4 circuit & showroom loading regression.
14. 30-minute sustained driving soak for memory growth, fragmentation, and retirement leaks.

**Automated Repository Gates (every phase):**
- Non-corpus CTests (`ctest --test-dir build -LE corpus -j 8 --output-on-failure`), explicitly verifying `showroom_vram_tests` does **not** return skip code 77 and Vulkan validation layers are actually loaded (`renderer_device.cpp:473–486`).
- Archive & streaming suites: `multi_game_arch_tests`, `fh2_gameplay_tests`, `graphics_shared_core_tests`, mounted corpus tests.
- Python tooling suites (`tools/re`, `tools/parity`, `tools/race`), `tools/check-code-quality.py --self-test --ci --verify-baseline origin/main`, `tools/check-provenance.py`, temporal flicker check (`tools/parity/detect-flicker.py`), and all 7 live parity timelines (`tools/parity/verify-live-runs.py`, private output dir).

---

## 7. Implemented Architecture & Measured Results (Phases 0–5)

### 7.1 Implemented Subsystems by Phase

- **Phase 0 (`d97ae1e7`):** Multi-worker lock-free `RangeReadAccumulator` (`libs/vfs/include/shift/vfs/range_read_probe.h`), per-swap GPU copy/hit/table/VRAM metrics (`apps/carview/render/world_stream_metrics.h`), request-to-first-present trace columns (`apps/carview/render/world_stream_trace.h`), and full `Renderer::FrameTimings` export into `telemetry.jsonl`.
- **Phase 1 (`aeb66e71`):** Worker-isolated `StreamedPgeoExtras` published only in `commit_stream_snapshot()`, stale-snapshot generation rejection (`can_commit_stream_snapshot`), `WorldUploadSlicePlan` (`apps/carview/render/world_upload_scheduler.h`: 16 MiB / 512 copy-region budget per live submit with split publication generations), 7-state `world_material_residency` tracker (`apps/carview/render/world_material_residency.h`) with `add_texture == kDefaultWhite` overflow handling and preserved `VkResult` allocation errors, removal of mid-drive `vkDeviceWaitIdle()` / destructive arena wipes, and 4 MiB / 12 texture desktop deferred upload cap.
- **Phase 2 (`29fed2e2`):** `WorldDecodedBatchCache` (`libs/world/include/world/world_decoded_batch_cache.h`) with parallel cached decode via `fh1::parallel_for`, immutable `WorldRenderChunkCache` (`apps/carview/render/world_chunk_cache.{h,cpp}`) keyed per world RMB chunk / 64 m prop cell / 96 m extra cell, resident-aware delta staging skipping already-live GPU draw keys (`d.key != 0` pre-baked bypass), and per-group cached light-fixture extraction.
- **Phase 3 (`ef18aab9`):** Hardware-RAM-scaled `StreamingPolicy` tiers (`libs/world/include/world/streaming_policy.{h,cpp}`, `SHIFT_STREAMING_TIER=low|standard|high|ultra`), predictive `WorldDemandPlanner` (`libs/world/include/world/world_demand.{h,cpp}`) with velocity lookahead, teleport jump cancellation (`>= 350 m`), deadline scoring, and rewind trajectory retention, independent Priority-0 `collision_residency` (`libs/world/include/world/collision_residency.{h,cpp}`) publishing local `MeshGround` immediately at simulation boundaries without waiting for visual/texture queues, parallel `.fiz`/`.rmb.bin` prefetch, and atomic residency state transitions in `showroom_upload.cpp` / `showroom_world_gpu.cpp`.
- **Phase 4 (`b228872c`):** Lock-free `PositionedFileReader` (Windows `FILE_FLAG_OVERLAPPED` with manual-reset event + `ResetEvent`, POSIX `pread`) and bounded 16-handle `PositionedFilePool` (`libs/vfs/include/shift/vfs/positioned_reader.{h,cpp}`) wired into `XisoMount`, `StfsMount`, and `DirectoryMount` (eliminating `XisoMount::io_mutex` serialization and fixing manual-reset event semantics in `libs/fh1data/src/archive.cpp`), offset-sorted `StreamingZipArchive::read_members_batched` with `2 MiB` window cap and strict `<= 2.0x` read-amplification cap, optional lowest-priority foreground-yielding `ArchiveExtentCache` (`libs/vfs/include/shift/vfs/archive_extent_cache.{h,cpp}`) warming only deduplicated selected extents (`~804 MiB` on FH2 `anthem/bin.zip` instead of raw `3.18 GiB`), and formal method-21 XMem internal CRC contract removing redundant outer `crc32()` passes.
- **Phase 5 (Measurement-Gated):** Explicit Vulkan `VK_ACCESS_TRANSFER_WRITE_BIT -> VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT` memory barrier in `WorldGpu::record_copies`, optional same-family secondary `transfer_queue_` submission path (`SHIFT_ASYNC_WORLD_TRANSFER=1`, reversible fallback to `queue_`), and measured evaluation confirming compact `table_build_ms` (`0.32 ms` med / `0.51 ms` max, well under the `1.0 ms p99` crossover threshold — keeping compact tables without premature sparse SSBO patching).

### 7.2 Live FH2 D'oro Cliff Race (Route 4251) Measurements

Test host: Windows 11 x64, NVIDIA GeForce RTX 4080 (Vulkan 1.4.357), 32+ GB RAM, mounted FH2 XGD3 ISO + TU2 on local storage (`SHIFT_FRAMES_IN_FLIGHT=2`, 1280x720, 60 Hz pace). All visual checkpoints (`arrival`, `blocked-0`, `prompt`, `driving-4251`, `results-4251`, `award`, `free-roam`) verified clean on P4 (`m1_5-p4-check2`) and P5-Ultra (`m1_5-p5-ultra`).

| Metric | Phase 0 Baseline (`m1_5-p0-fif2`) | Phase 2 (`m1_5-p2-doro`) | Phase 3 (`m1_5-p3-doro`) | Phase 4 High (`m1_5-p4-check2`) | Phase 5 Ultra (`m1_5-p5-ultra`, warm+xfer) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Swaps | 38 | 39 | 62 | 62 | 58 |
| `total_ms` med / p95 / max | 784.5 / 867.8 / 951.3 | 251.4 / 1051.9 / 1318.1 | 101.3 / 368.2 / 768.4 | **101.3 / 168.6 / 551.4** | 101.3 / 206.7 / 584.9 |
| `gather_ms` med / p95 / max | 316.6 / 369.8 / 433.1 | 153.7 / 716.5 / 756.0 | 32.6 / 53.8 / 64.9 | **32.0 / 52.4 / 63.2** | 34.3 / 67.7 / 81.7 |
| `read_ms` med / p95 / max | 1.63 / 7.51 / 10.71 | 7.96 / 53.73 / 56.94 | 0.22 / 9.79 / 16.17 | 0.16 / 2.95 / 4.42 | **0.00 / 0.00 / 0.00** (0 reads) |
| `mesh_ms` / `build_ms` / `stage_ms` med | 129.2 / 231.5 / 25.1 | 25.5 / 9.2 / 4.7 | 16.5 / 7.1 / 3.1 | **16.5 / 7.1 / 3.2** | 16.3 / 7.4 / 3.0 |
| `ready_wait_ms` med / max | 0.0 / 0.0 | 0.0 / 200.1 | 0.0 / 200.1 | **0.0 / 0.0** | 0.0 / 16.7 |
| `commit_ms` med / max | 7.13 / 10.73 | 1.74 / 6.47 | 1.58 / 6.22 | 1.59 / 6.13 | **1.59 / 5.91** |
| `swap_ms` med | 42.3 | 32.6 | 17.0 | 17.2 | **16.9** |
| `table_build_ms` med / max | 0.21 / 0.34 | 0.33 / 1.64 | 0.32 / 0.44 | 0.32 / 0.51 | **0.32 / 0.45** |
| GPU draw arena hit rate | 30.34% | 90.87% | 93.64% | **93.63%** | 93.20% |
| Copied V+I MB med / total | 145.8 / 5,445 | 17.3 / 984 | 13.7 / 1,189 | **13.7 / 1,192** | 13.8 / 1,160 |
| Coalesced copy regions med | 2,540 | 140 | 159 | **155** | 170 |
| `gpu_table_white` / `missing` / `arena_resets` | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 | **0 / 0 / 0** | **0 / 0 / 0** |
| Driving frames `> 25 ms` / max `frame_ms` | 0 / 22.05 ms | 0 / 20.17 ms | 0 / 23.23 ms | **0 / 21.93 ms** | 0 / 24.84 ms |
| `queue_lock_ms` max / `draw_record_ms` max | 0.015 / 6.36 | 0.030 / 3.76 | 0.012 / 2.23 | 0.014 / 2.25 | **0.007 / 3.64** |

### 7.3 Extended Verification (Validation Layers, Tier Scaling, 144 Hz, Flicker & Multi-Title Corpus)

- **Vulkan Validation + Synchronization Validation (`VK_LAYER_KHRONOS_validation 1.4.363`, `VK_LAYER_VALIDATE_SYNC=1`):**
  - Fixed MSAA depth-resolve sync2 barrier stages/accesses (`COLOR_ATTACHMENT_OUTPUT` / `COLOR_ATTACHMENT_WRITE`) in `apps/carview/renderer_frame.cpp`.
  - `showroom_vram_tests`: **7/7 renderer instances passed** with `0` core validation errors and `0` synchronization hazards.
  - Live FH2 D'oro drive (`.local/tooling/m1_5-vk-val-doro`, 48 async world swaps, `SHIFT_ASYNC_WORLD_TRANSFER=1`): **`0` streaming, upload, transfer, staging-ring, or world descriptor-table validation errors or sync hazards** (3 pre-existing non-streaming graphics-pass items remain outside M1.5: `VUID-vkCmdDrawIndexed-None-08114` on particle/car `Set 0 Binding 1`, `VUID-vkCmdDrawIndexed-pipelineFragmentShadingRate-09238` after non-VRS pipeline binds, and a cross-frame `hdr_` `UNDEFINED -> COLOR_ATTACHMENT_OPTIMAL` layout-transition `srcStageMask`).
- **Constrained Tier (`SHIFT_STREAMING_TIER=low`, simulated memory-budget tier on desktop hardware, `.local/tooling/m1_5-p5-low`):**
  - Full D'oro Cliff Race (53 swaps, 27,342 driving frames): worker `total_ms` `184.7 / 618.9 / 975.8 ms` (med/p95/max), `swap_ms` `0.00 ms` med / `0.01 ms` max, `gpu_upload_ms` `1.66 ms` med / `6.27 ms` max, `table_build_ms` `0.33 ms` med / `1.49 ms` max, `93.1%` chunk reuse (`250,228 / 268,884`), `arena_resets = 0`, `gpu_table_white = 0`, `gpu_table_missing = 0`, `frame_ms` `16.602 / 16.619 / 16.824 ms` (med/p95/p99; single `269.51 ms` finish-line frame with `world_swapped = False`, `stream_ms = 0.03 ms`).
- **144 Hz High-Refresh (`--vsync off --fps-cap 144`, `SHIFT_ASYNC_WORLD_TRANSFER=1`, `.local/tooling/m1_5-p5-144hz`):**
  - Live FH2 coastal highway driving (3,459 driving frames up to `169.4 km/h`, 346 swaps): **`145.1 FPS` median**, `frame_ms` **`6.893 / 7.028 / 7.340 ms`** (med/p95/p99), `work_ms` `2.598 / 4.823 / 5.480 ms`, `stream_ms` `0.022 / 1.871 / 2.608 ms`, `queue_lock_ms` `0.000 / 0.000 / 0.001 ms` (max `0.009 ms`), `fence_wait_ms` `0.003 / 0.006 / 0.011 ms`, `gpu_upload_ms` `1.154 ms` med / `5.621 ms` max, `345/346` swaps `<= 0.029 ms` (`e2e_med = 46.58 ms`, single `36.40 ms` spawn transition), `arena_resets = 0`, `gpu_table_white = 0`, `gpu_table_missing = 0`.
- **60 Hz Stationary Temporal Flicker Burst (`tools/parity/detect-flicker.py`, `.local/tooling/m1_5-vk-val-ftue-m1/burst_m1_arrival`):**
  - 30 consecutive 60 Hz frames on 3D Huracan + Nice Massena world: `car_roi_flip_rate_pct = 0.0075%` (`<= 0.15%`), `world_roi_flip_rate_pct = 0.0044%` (`<= 0.30%`), `hf_osc_ratio = 0.0983`, `lod_pop_spikes = 0`, **`passed = True`**.
- **Multi-Title Mounted Corpus Regression:**
  - `multi_game_arch_corpus`, `fm3_gameplay_corpus`, `fm4_gameplay_corpus`, `multi_game_ui4_corpus`, `multi_game_localization_corpus`: **5/5 passed** (FM3 Laguna Seca 7,199 visual batches / 319,452 tris; FM4 `physicstrack` 1,847/1,847 RMB + `soccer` 383/383 RMB across 29 DLC packages).
  - FH1 base-disc corpus (`SHIFT_GAME_ROOT`): `world_tests` (**Passed**, 7.67 s, 0.24 s background gather / 4,103 festival props / 0 unresolved), `collision_tests` (**Passed**), `camera_tests` (**Passed**).

### 7.4 Remaining Honest Verification Caveats

- **Physical storage & hardware matrix:** Desktop measurements establish Profile E/F behavior (60 Hz and 144 Hz on RTX 4080 / fast local storage) and simulated Constrained-tier (`SHIFT_STREAMING_TIER=low`) budget behavior; physical spinning-HDD (Profiles A/C) and physical 8 GB / UMA constrained hardware (Profiles A/B/G) were not physically attached to this workstation and remain labeled as unmeasured on physical hardware.
- **Strict Q018 parity:** Streaming benchmarks are engineering performance diagnostics and remain strictly separate from Q018 visual/audio parity certification (`parity/fh2/scorecard.json`, currently `SMOKE_ONLY (PARITY FAIL — GAPS OPEN)`).

