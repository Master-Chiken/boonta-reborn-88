# Segmented memory integration audit

Date: 2026-11-25

This audit follows the host and Dolphin validation of the clean-room segmented address-space model in `tests/recomp-abi/n64_segmented_memory.h`. It records where the pinned runtime still assumes a single contiguous host `rdram` buffer and separates safe interception points from paths that bypass the memory macros.

## Latest reference-probe CI — 2026-12-03

Workflow [#47149954326](https://github.com/Master-Chiken/boonta-reborn-88/actions/runs/47149954326) passed all three jobs on `9f893bc6d66b374e67296abbc216d6c402a2b778`:

- Host tests passed, including the status-returning RSP DMA bridge across the adjacent logical RDRAM/extension boundary, the by-value RSP task queue ownership model, and the per-thread RSP memory-fault result classifier.
- The exact pinned N64Recomp header and `OSTask` queue-payload instantiation cross-compiled for GameCube and Wii. The resulting objects were ELF32, big-endian PowerPC.
- The standalone GameCube DOL linked and ran in Dolphin; GDB reached `probe_start_marker` then `probe_pass_marker`. Its RSP DMA checks cover mapped transfers plus unmapped read/write failure atomicity and unchanged legacy error state; the successful 8 MiB RDRAM-to-extension transfer in both directions is covered by the host test, not by this small DOL backing.

The same run confirms a workflow-only correction: the pinned runtime path is now re-established and SHA-verified in the separate cross-compile shell step. The previous run failed before compiler invocation because a shell variable did not survive between Actions steps. No upstream runtime source or generated Racer code was changed by that fix or by these tests.

The follow-up documentation commits were rechecked on current audit head `dd543b512e467f2915d7d08919a5888090440c6a` by workflow [#47151712057](https://github.com/Master-Chicken/boonta-reborn-88/actions/runs/47151712057): all three jobs passed again and the Dolphin DOL reached `probe_pass_marker`. This later run adds no new code coverage beyond the test commit above; it confirms the final documented branch head remains green.



## Source revisions inspected

- `dguillot-gh/N64Recomp` header: [`36286fb9a96f325a64b3c600131ba00af44654fc`](https://github.com/dguillot-gh/N64Recomp/blob/36286fb9a96f325a64b3c600131ba00af44654fc/include/recomp.h)
- `dguillot-gh/N64ModernRuntime`: [`63b808662fc8b604e09552f7c2c8cc7015e8313c`](https://github.com/dguillot-gh/N64ModernRuntime/tree/63b808662fc8b604e09552f7c2c8cc7015e8313c)
- `dguillot-gh/star-wars-racer-recomp`: [`68d3d2709cf71c07b5abed3627e01b03696cefd2`](https://github.com/dguillot-gh/star-wars-racer-recomp/tree/68d3d2709cf71c07b5abed3627e01b03696cefd2)

All observations below refer to these immutable revisions, not a moving branch.

## Confirmed contiguous-memory assumptions

### 1. libultra pointer conversion

[`ultramodern/include/ultramodern/ultra64.h`](https://github.com/dguillot-gh/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/ultramodern/include/ultramodern/ultra64.h#L23-L46) defines guest pointers as 32-bit integers and converts them using:

```c
#define PTR(x) int32_t
#define RDRAM_ARG uint8_t *rdram,
#define TO_PTR(type, var) ((type*)(&rdram[(uint64_t)var - 0xFFFFFFFF80000000]))
```

This is a direct base subtraction. It is used by the generic argument decoder in [`helpers.hpp`](https://github.com/dguillot-gh/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/include/librecomp/helpers.hpp#L9-L32), including pointer-typed arguments, and by libultra structures such as PI handles and thread/message-queue structures.

**Required change:** replace this conversion with a bounded guest-to-host lookup. The new `n64_segmented_host_pointer_for_guest()` helper now provides the reference behavior: it returns a pointer only when the complete range is inside one backed RAM segment; it refuses MMIO and ROM with `N64_SEGMENTED_NOT_RAM_BACKED`. Host tests and the Dolphin PPC probe now exercise this behavior. This helper is not wired into upstream `TO_PTR` yet.

### 2. Heap initialization and allocation

[`librecomp/src/heap.cpp`](https://github.com/dguillot-gh/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/heap.cpp#L9-L51):

- `get_heap()` uses `&rdram[heap_offset]`.
- `init_heap()` derives an offset from `0x80000000` and gives O1Heap the rest of the contiguous `recomp::mem_size` reservation.
- `recomp_alloc()` subtracts the same single `rdram` base from the host pointer to form the guest address.
- `recomp_free()` maps the guest pointer back through `TO_PTR`.

**Required change:** initialize the allocator on the dedicated heap backing buffer in the memory context. On allocation, reverse-map the returned host pointer to its N64 guest address. On free, use the checked guest-to-host mapper and reject pointers outside the heap allocation. Do not derive an offset by subtracting one RDRAM base.

### 3. Runtime reservation

[`librecomp/src/recomp.cpp`](https://github.com/dguillot-gh/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/recomp.cpp#L831-L850) reserves a 4 GiB virtual region and makes the first 512 MiB accessible. This is an implementation detail of the desktop runtime, not a Wii physical-memory budget. The Wii port must keep the 512 MiB guest logical window separate from the bounded MEM1/MEM2 buffers that actually back supported regions.

## Call sites already routed through the memory macros

These sites are structurally compatible with a future typed memory adapter, provided the generated load/store operations are changed where lvalue semantics currently bypass callbacks:

- Mod section loading, BSS clearing and MIPS relocation reads/writes in [`mods.cpp`](https://github.com/dguillot-gh/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/mods.cpp#L2241-L2285) use `MEM_B` and `MEM_W`.
- Patch payload writes in [`overlays.cpp`](https://github.com/dguillot-gh/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/overlays.cpp#L185-L188) use `MEM_B`.
- ROM DMA/PIO destination writes and save-buffer transfers in [`pi.cpp`](https://github.com/dguillot-gh/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/pi.cpp#L67-L88) use `MEM_B`. ROM source data is a host-side vector, so it does not need to be represented as a RAM pointer.

These paths can remain behind the N64 memory API once the memory macros are migrated to typed reads and writes. They should not be treated as proof that the memory abstraction is already integrated.

## Confirmed direct-memory bypasses in the Racer-specific layer

The pinned Racer app adds several direct accesses that bypass `MEM_*` and `TO_PTR`:

1. **Synthetic SI/PIF response:** [`src/main.cpp`](https://github.com/dguillot-gh/star-wars-racer-recomp/blob/68d3d2709cf71c07b5abed3627e01b03696cefd2/src/main.cpp#L94-L117) writes directly through `rdram + (addr - 0x80000000)` in `__osSiRawStartDma_recomp`.
2. **PI handle and libultra state setup:** [`on_game_init`](https://github.com/dguillot-gh/star-wars-racer-recomp/blob/68d3d2709cf71c07b5abed3627e01b03696cefd2/src/main.cpp#L582-L660) directly creates an `OSPiHandle*` at guest address `0x80800000`, uses `memset` on the resulting host pointer, writes N64 globals through a local `rdram + offset` lambda, and clears a VI-state block with `memset(rdram + offset, ...)`.
3. **Native boost-state query:** [JNI helper](https://github.com/dguillot-gh/star-wars-racer-recomp/blob/68d3d2709cf71c07b5abed3627e01b03696cefd2/src/main.cpp#L431-L444) reads game globals by directly adding `addr - 0x80000000` to a saved RDRAM host pointer.
4. **Crash address reporting:** [crash reporter](https://github.com/dguillot-gh/star-wars-racer-recomp/blob/68d3d2709cf71c07b5abed3627e01b03696cefd2/src/main.cpp#L740-L758) converts fault addresses back to guest addresses by subtracting the one saved `g_rdram_base`.

**Required change:** these platform and game callbacks must receive the memory context (or a narrow callback interface) and use bounded accessors. PI handle setup must request a RAM-backed host pointer for `0x80800000`; scalar global writes and SI data writes should use typed big-endian stores; block clearing should validate the whole range; crash reporting should use the reverse map rather than subtracting a single base. The native boost query must use the same accessor and stop assuming all guest addresses live in one host array.

## Critical macro/API design constraint

The pinned `recomp.h` has pointer-lvalue macros:

- `MEM_B/H/HU/BU/W(...)` expand to a host pointer dereference.
- `SD` calls the address hook once, then writes two raw 32-bit words through the returned pointer.
- `LD` reads two words through `MEM_W`.
- `do_swl/swr/sdl/sdr` use `MEM_W(...)=...` stores internally.

Returning a pointer from a hook is adequate for RAM-backed spans, but **cannot implement real MMIO callbacks**. A pointer-lvalue store cannot call a device callback at the moment of the write, and `SD` bypasses the scalar-width macros after obtaining its pointer. A scratch word is only a fallback sink; it is not PI/VI/AI/SI/SP/DP device behavior.

The production adapter therefore needs a coordinated change to the recompiled load/store surface, not just a replacement of `rdram_mmio_hook`:

1. Keep a fast RAM path for aligned and unaligned RAM-backed accesses, but route non-RAM reads and writes through typed device callbacks.
2. Change generated store operations and inline unaligned-store helpers to call explicit typed write helpers; preserve operation ordering and N64 big-endian semantics.
3. Make `SD` perform two checked 32-bit writes (or one checked 64-bit transaction when a device supports it); make `LD` perform checked reads.
4. Replace `TO_PTR` with the new RAM-only resolver for in-RAM structures. Non-RAM addresses must not become C pointers.
5. Change heap initialization/allocation/free to use the dedicated heap buffer and reverse mapping.
6. Update Racer-specific SI, PI-handle, VI-state, native boost and crash-reporting helpers to use the context API.
7. Audit every remaining helper that receives `uint8_t* rdram` or uses `RDRAM_ARG`; the list above covers the exact inspected call sites, not a claim that every file in the upstream runtime has been exhaustively rewritten.

## Concrete N64Recomp code-generation seam

The pinned C generator already separates memory loads from stores:

- `src/cgenerator.cpp` `setup_op()` maps `LW/LWU/LH/LHU/LB/LBU/LD` to value expressions such as `MEM_W`, `MEM_H`, `MEM_BU`, and `LD` ([lines 58–69](https://github.com/dguillot-gh/N64Recomp/blob/36286fb9a96f325a64b3c600131ba00af44654fc/src/cgenerator.cpp#L58-L69)).
- `CGenerator::process_store_op()` maps `SW/SH/SB/SWC1` to `StoreSyntax::Assignment`, which emits `MEM_W(...)=value`, `MEM_H(...)=value` or `MEM_B(...)=value`. It maps `SD/SDC1` to `SD(...)`, and `SWL/SWR/SDL/SDR` to helper calls that receive `rdram` ([lines 585–660](https://github.com/dguillot-gh/N64Recomp/blob/36286fb9a96f325a64b3c600131ba00af44654fc/src/cgenerator.cpp#L585-L660)).
- The store instruction classification is already centralized in `include/recompiler/operations.h` and `src/operations.cpp` ([operations.cpp](https://github.com/dguillot-gh/N64Recomp/blob/36286fb9a96f325a64b3c600131ba00af44654fc/src/operations.cpp#L182-L193)).

This is a tractable fork/patch point. The proposed change is to retain the existing load mappings as checked value-returning accessors, but make `process_store_op()` emit checked typed write calls instead of pointer-lvalue assignments:

| MIPS store | Current emission | Required typed emission |
|---|---|---|
| `SW` / `SWC1` | `MEM_W(offset, base) = value` | `n64_mem_write32(rdram, base + offset, value)` |
| `SH` | `MEM_H(offset, base) = value` | `n64_mem_write16(rdram, base + offset, value)` |
| `SB` | `MEM_B(offset, base) = value` | `n64_mem_write8(rdram, base + offset, value)` |
| `SD` / `SDC1` | `SD(value, offset, base)` | `n64_mem_write64(rdram, base + offset, value)` or two ordered 32-bit device writes |
| `SWL/SWR/SDL/SDR` | direct helper calls | helper implementations using checked read/modify/write operations |

The exact 64-bit device behavior must be defined per device: RAM can accept a big-endian 64-bit operation, while MMIO may require two ordered 32-bit writes or reject unsupported widths. It must not be implemented as an unchecked raw pointer store.

### Preserve the generated-function ABI without pretending the handle is RAM

Generated functions have the fixed signature `void(uint8_t* rdram, recomp_context* ctx)` in the pinned header. A practical migration can preserve that C ABI by treating the `rdram` argument as an **opaque pointer to a memory context**, not as the address of a contiguous byte array. Every consumer of that argument must then be audited:

- patched `MEM_*` and typed read/write helpers recover the context handle and resolve a guest address through the segmented map;
- `TO_PTR(type, guest)` uses the RAM-only resolver with a bounded object size; a `TO_PTR(void, guest)` specialization uses a one-byte validity check or a dedicated free-pointer lookup;
- `recomp_alloc/free` obtain the heap backing from the context and use host-to-guest reverse mapping;
- runtime thread, queue, PI, overlay, mod, save and Racer-specific helpers must stop treating the opaque argument as a raw `uint8_t[]`;
- no helper may perform `rdram + guest_offset` once the pointer becomes opaque.

This approach avoids changing every generated function signature at once, but it is safe only after the complete direct-access audit is implemented. Until then, the current code must continue to receive a real contiguous base pointer; do not pass a context object into the existing upstream runtime.

### Required helper migration

The current `do_swl/swr/sdl/sdr` helpers perform read/modify/write operations using `MEM_W` lvalues. They need to use value-returning reads and explicit writes, preserving the existing masks and sign-extension behavior. `SD` must stop obtaining one pointer and writing two raw words. Hand-written runtime stores in `mods.cpp`, `overlays.cpp`, and `pi.cpp` must be converted from `MEM_* = value` to the matching typed write API. Racer-specific `memset` and direct pointer writes identified above must use a checked bulk-fill or typed access function.

The reference model currently implements the translation and callback semantics, but not yet this production C API, the generator patch, a fault policy, or real PI/MMIO device models. Those remain separate engineering gates.

## Additional runtime consumers found in the pinned tree

The following files were inspected at the same immutable N64ModernRuntime revision after the first audit. These are further migration obligations; the previous list was not exhaustive.

### Mod configuration strings

`librecomp/src/mod_config_api.cpp`:
- `return_string()` calls `recomp::alloc(rdram, size)`, subtracts the returned host pointer from `rdram`, and adds the N64 base to synthesize a guest address.
- It copies the returned string through `MEM_B`.
- `recomp_free_config_string()` converts the guest pointer back into `rdram + offset` before calling `recomp::free`.

The pointer subtraction is invalid for an opaque context token. Use the allocator's host-to-guest reverse map, typed string writes (or a checked bulk write), and heap-only free validation.

### RSP DMEM scalar lane proof

The new reference adapter `tests/recomp-abi/rsp_dmem_endian.h` reproduces the current RSP DMEM scalar memory contract without modifying upstream. It separates the RSP's logical 4 KiB address from the host backing index:

- little-endian hosts use the current word-swizzled byte lane (`address ^ 3`);
- big-endian PowerPC hosts use the logical byte address unchanged;
- 16-bit host byte indices and the low-half store-source indices are selected independently, matching the current little-endian implementation's `(i + 2) ^ 3` operations.

Host run [#86](https://github.com/Master-Chiken/boonta-reborn-88/actions/runs/45689096458) passed DMEM 8/16/32-bit reads/writes, signed byte and halfword extension, low-half writes, address offsets, all byte lanes and 4 KiB wraparound. Its host lane-selector test also compiled the forced big-endian selection branch.

The same DOL then executed the DMEM vectors on big-endian PowerPC in Dolphin. GDB stopped at `probe_start_marker` (PC `0x80003494`) then `probe_pass_marker` (PC `0x800034a8`); `probe_fail_marker` was not reached. This validates the clean-room DMEM scalar adapter under Dolphin, not the upstream RSP vector engine or any RSP microcode.

### Pinned RSP DMEM helpers and DMA copy loops — run 45888134135

The workflow now extracts the exact scalar helper block and the original `dma_rdram_to_dmem` / `dma_dmem_to_rdram` definitions from pinned `N64ModernRuntime/librecomp/include/librecomp/rsp.hpp` at `63b808662fc8b604e09552f7c2c8cc7015e8313c`. It applies the BE lane adapter only to the ephemeral extracted test header, and the original DMA helpers use the patched `recomp.h` `MEM_B` path for RDRAM.

The GameCube DOL checks `RSP_MEM_B/BU`, word and halfword load/store helpers, signed halfword extension, the `0xFFF → 0x000` wrap, and four-byte RDRAM↔DMEM transfers in both directions, including the original inclusive length and 8-byte DRAM alignment. Host tests, GameCube/Wii cross-compilation, DOL linking and Dolphin execution passed in run [#45888134135](https://github.com/Master-Chiken/boonta-reborn-88/actions/runs/45888134135). The GDB harness reached `probe_pass_marker`.

This is still a bounded synthetic probe. It does not call `recomp::rsp::run_task`, load an `OSTask` end-to-end, migrate the opaque segmented-memory token into the runtime DMA path, execute vector instructions, or run the game's RSP microcode.

### Opaque segmented RDRAM DMA adapter — run 45891822170

The reference header `tests/recomp-abi/n64_recomp_rsp_dma.h` now adapts the pinned RSP DMEM byte accessor to the segmented memory API. Its RDRAM→DMEM path uses `n64_recomp_try_load_u8`; its DMEM→RDRAM path uses `n64_recomp_try_store_u8`. It never performs host pointer arithmetic on the opaque `uint8_t* rdram` token and no longer reads or writes the shared legacy `last_error` slot.

The Dolphin probe passes the token created by `run_segmented_probe` and uses the discontiguous `segmented_rdram` backing. It verifies both transfer directions, alignment to an 8-byte DRAM boundary, inclusive length, DMEM range rejection and an RDRAM read that crosses the physical backing boundary. In that historical run the bridge still used the legacy error slot, so the expected unmapped error was recorded in the handle. Host tests, GameCube/Wii cross-compilation, DOL linking and Dolphin all passed in run [#45891822170](https://github.com/Master-Chicken/boonta-reborn-88/actions/runs/45891822170).

This demonstrates a safe adapter contract, not an upstream runtime integration. The original `dma_rdram_to_dmem` / `dma_dmem_to_rdram` definitions still use `MEM_B` lvalue access and have only been separately tested on a contiguous synthetic RDRAM array. The runtime must replace or route those helpers through the checked adapter before the opaque token reaches `run_task`.

**Status-returning RSP DMA follow-up — 2026-12-02:** commit `240243829b73092df04de24affa5d0d6afb525ad` changes both adapter directions to `n64_recomp_try_load_u8` / `n64_recomp_try_store_u8`. It no longer reads or writes the shared legacy error slot. The PPC probe seeds a sentinel error state and checks that successful transfers and both read/write backing-boundary failures preserve it. A strict host test (`test_n64_recomp_rsp_dma.cpp`) has also been added and wired into CI. The earlier Dolphin runs cited above exercised the previous last-error-based implementation; the follow-up code is **not yet CI-validated** at this note's timestamp.
### RSP task loading, DMEM and IMEM

`librecomp/src/sp.cpp` and `librecomp/src/rsp.cpp` are a separate raw-memory path:
- `osSpTaskStartGo_recomp()` obtains `OSTask*` through `TO_PTR`, optionally dumps microcode by reading `rdram[i ^ 3]`, then calls `ultramodern::submit_rsp_task(rdram, task)`.
- `recomp::rsp::run_task()` copies the `OSTask` to the 4 KiB `dmem` array, then calls `dma_rdram_to_dmem(rdram, ...)` to copy microcode data into DMEM, and finally calls the recompiled RSP ucode with `rdram`.
- `librecomp/include/librecomp/rsp.hpp` defines DMA helpers that copy each byte through `MEM_B` lvalue reads/writes between RDRAM and DMEM.
- The same header defines `RSP_MEM_B/BU` with an unconditional `^ 3` lane transform, and constructs halfword/word operations by rearranging host byte addresses. `rsp_vu_impl.hpp` uses these primitives extensively for vector loads/stores.

The RSP adapter must read RDRAM via checked spans or a bounded copy API before the ucode is executed. The microcode dump must use the same path. It must not index the opaque token or assume all source bytes live in the first host buffer. DMEM/IMEM remain separate fixed-size RSP memory windows.

### Exact pinned RSP task call chain and opaque-memory blockers

Source inspection at `N64ModernRuntime@63b808662fc8b604e09552f7c2c8cc7015e8313c` confirms the call chain:

1. `librecomp/src/sp.cpp::osSpTaskStartGo_recomp(rdram, ctx)` obtains the `OSTask*` with `TO_PTR(OSTask, ctx->r4)`. Its optional `dump_frame` path reads an entire 8 MiB image using raw `rdram[i ^ 3]` byte indexing. It then calls `ultramodern::submit_rsp_task(rdram, ctx->r4)`.
2. `ultramodern/include/ultramodern/rsp.hpp` defines the callback as `bool(RDRAM_ARG const OSTask* task)`; `ultramodern/src/rsp.cpp::run_task` forwards the RDRAM argument and task pointer unchanged to the registered callback.
3. `librecomp/src/rsp.cpp::recomp::rsp::run_task(uint8_t* rdram, const OSTask* task)` copies the task into `dmem[0xFC0]`, calls `dma_rdram_to_dmem(rdram, 0x0000, task->t.ucode_data, 0xF80 - 1)`, then invokes `ucode_func(rdram, task->t.ucode)`.
4. The pinned `rsp.hpp` DMA functions use `MEM_B` lvalue reads/writes for the RDRAM side and `RSP_MEM_B` for DMEM. Their original loops have an isolated BE/Dolphin test on a bounded contiguous byte array (run #45888134135). A separate reference adapter now exercises both transfer directions through the opaque segmented-memory token and returns a checked error at the backing boundary (run #45891822170), but the upstream callback path has not yet been switched to it.

The follow-up DMA change now preflights every guest byte through the RAM-only checked pointer resolver before copying any byte. This preserves logical transfers across adjacent RDRAM/extension backings while ensuring a later unmapped byte cannot leave a partial destination update. Crossing-range host/PPC tests assert destination bytes remain unchanged on failure. This remains reference-adapter coverage; it does not change upstream RSP DMA.

### RSP worker fault classification reference — 2026-12-02

The pinned RSP ABI defines `RspExitReason::Broke` as normal completion, and `recomp::rsp::run_task()` treats every other exit reason as a failed ucode task. That alone is insufficient for checked guest-memory integration: a generated memory fault may cause the current ucode function to return early with the ordinary `Broke` value. The worker must check a per-task memory-fault frame before accepting that exit as successful.

`tests/recomp-abi/n64_recomp_rsp_execution.hpp` now supplies a clean-room per-native-thread fault scope. Its observer only records faults associated with the scope's opaque token, captures the first fault's result/address/width/access, supports nested scopes, and does not touch the shared `last_error`. `n64_recomp_rsp_execute_with_fault_scope(token, callable, normal_completion_reason)` opens the scope, invokes one ucode callable and classifies its return before leaving the scope. `finish(ucode_reason, normal_completion_reason)` gives a recorded memory fault precedence over the ucode exit value; only an un-faulted normal-completion reason becomes `completed`. The wrapper keeps this ordering together so a worker does not accidentally omit the post-ucode fault check.

`test_n64_recomp_rsp_execution.cpp` covers normal `Broke`, a failed guest load followed by `Broke`, an independent unsupported ucode exit, concurrent workers sharing one handle with different faults, sticky-error preservation, and nested scopes using different tokens. It uses a synthetic exit enum with the pinned `Broke` meaning; it does not call or patch the actual `recomp::rsp::run_task()` implementation.
### Asynchronous OSTask ownership in the pinned event queue

The exact `ultramodern/src/events.cpp::submit_rsp_task` implementation resolves the guest address again with `TO_PTR(OSTask, task_)`. It then has two different ownership policies:
- `M_GFXTASK` is copied by value into `SpTaskAction{ *task }` and placed on the graphics action queue.
- Every other task is enqueued as the raw host pointer with `sp_task_queue.enqueue(task)`; the SP task thread dequeues that `OSTask*` later and calls `ultramodern::rsp::run_task`.

That non-graphics pointer can outlive the synchronous `osSpTaskStartGo_recomp` call and refers directly into the guest-RDRAM backing. A checked resolution at enqueue time does not by itself prove pointer lifetime or prevent the guest task record from being overwritten before dequeue. The queue migration should snapshot the `OSTask` by value (matching the existing graphics path) or store a guest address plus an explicit backing lease. The snapshot should preserve guest addresses for ucode/data buffers; those ranges are resolved/copied through the opaque memory API only when the worker consumes the task.

The new Dolphin `OSTask` test proves only synchronous object resolution and full-object bounds. It does not exercise the asynchronous queue lifetime. This remains a separate integration gate.

**Clean-room queue ownership contract added to this PR:** `n64_recomp_rsp_task_queue_item.hpp` defines a trivially-copyable queue payload with either an `OSTask`-like record copied by value or an explicit stop sentinel. The host test `test_n64_recomp_rsp_task_snapshot.cpp` uses the pinned 64-byte task layout, queues a task, overwrites the producer's original task record, and then starts the consumer. It verifies that the task header and its 32-bit guest addresses remain intact, that the consumer reads the referenced ucode-data range through `n64_recomp_try_copy_from_guest()` at consumption time, and that shutdown is represented by a distinct stop item rather than a null host pointer. The GameCube/Wii compile probe also instantiates the same template with the actual pinned `OSTask` declaration and asserts its size, copyability and guest-address field type.

This test exercises the proposed ownership semantics only. The pinned upstream `events.cpp` has not been changed: its non-graphics queue still stores `OSTask*`. Integrating the queue item requires changing the queue element type, enqueue/dequeue paths and shutdown sentinel together; the RSP worker must pass the address of its local queued task snapshot to `run_task`. The task's referenced ucode/data buffers are not snapshotted by copying the task header and must be copied/resolved through the memory context when the worker consumes them.

This means a complete migration must cover the whole chain, not just change `RSP_MEM_B`:
- Resolve the guest `OSTask` address with a checked object-range lookup before dereferencing it.
- Replace the debug dump's raw 8 MiB indexing with a checked guest-memory copy; otherwise the opaque token would be read as an array.
- Preserve the opaque memory handle through `submit_rsp_task`, the `RDRAM_ARG` callback and `RspUcodeFunc` boundary.
- Replace the DMA helpers' `MEM_B` pointer-lvalue operations with a checked RDRAM-to-DMEM / DMEM-to-RDRAM range-copy interface that reports unmapped/MMIO access and handles region boundaries.
- Only after the source memory and task path is safe should the game RSP ucode be enabled; vector instruction and microcode semantics remain a separate validation gate.

There are now two deliberately separate DOL proofs:

- The pinned-helper probe compiles the extracted original `rsp.hpp` scalar accessors and DMA functions against a bounded contiguous `uint8_t rdram[]` test buffer. This checks the original helper arithmetic and endian adaptation, not opaque-context support.
- The original opaque-context probe used `tests/recomp-abi/n64_recomp_rsp_dma.h` to implement RDRAM↔DMEM byte transfers with the then-current `n64_recomp_load_u8/store_u8` helpers and the pinned BE-adapted `RSP_MEM_BU` accessor. `run_segmented_probe()` called `run_opaque_rsp_dma_probe(rdram_token)` with separate backing arrays (4 KiB RDRAM, 8 KiB extension, mod RAM and heap). That historical test verified aligned DRAM address, inclusive length, both directions, DMEM end-boundary rejection, a RDRAM transfer that crosses from mapped to unmapped backing, and the old shared-error propagation/clearing behavior. Final run [#45892145434](https://github.com/Master-Chicken/boonta-reborn-88/actions/runs/45892145434) reached GDB `probe_pass_marker`.

The second proof validates the adapter contract over a segmented memory context; it does not patch the pinned runtime or call its `recomp::rsp::run_task` / `ultramodern::submit_rsp_task` path. The original runtime still queues a raw `OSTask*` for non-graphics tasks and calls the original DMA helpers using `MEM_B` lvalue operations. The opaque adapter therefore remains a reference integration seam, not completed runtime migration.

**Remaining RSP gate:** the scalar `RSP_MEM_*` accessors and the two pinned RDRAM↔DMEM DMA helper functions now have isolated big-endian PPC/Dolphin test coverage. The extracted test copy applies natural BE lanes; the actual upstream runtime is not patched or integrated. Before enabling Racer RSP microcode, migrate task loading/DMA to checked memory-context spans, execute the full `run_task` setup and microcode path, and test vector instruction semantics plus VU state fields marked little-endian.

The shutdown path is part of this same change: `join_event_threads()` currently enqueues `nullptr` as the worker-exit sentinel, then joins the SP task thread. A value queue cannot preserve this sentinel as a null object pointer. Use an explicit queue item such as `SpTaskItem{kind = Task|Stop, task = ...}` (or `std::optional<OSTask>`) and enqueue `Stop` before joining. The task variant should own its copied `OSTask`; the address fields inside the structure remain N64 guest addresses and must be resolved when buffers are consumed.

### Checked guest byte spans and pinned OSTask resolution — run 45892729669

The opaque memory API provides legacy `n64_recomp_copy_from_guest` / `n64_recomp_copy_to_guest` helpers and status-returning `n64_recomp_try_copy_from_guest` / `n64_recomp_try_copy_to_guest` variants. All four resolve the complete byte range as RAM-backed before copying with `memmove`; they preserve byte order, reject MMIO/ROM and reject a range that crosses a backing-region boundary. The legacy helpers record faults in the shared `last_error` field; the `try_copy` variants return the per-call status and notify the optional fault observer without touching that field. Their observer and backing buffers still require a valid caller-managed lifetime/thread-safety contract.

The Dolphin DOL verifies both copy directions with exact byte patterns, MMIO/ROM rejection, backing-boundary rejection and recorded error state. The probe also includes the exact `OSTask` layout from the pinned `ultramodern/ultra64.h`, writes a synthetic task into guest RDRAM, resolves it using `N64_RECOMP_TO_PTR(OSTask, token, address)`, verifies its fields, and rejects a task beginning at the final physically backed byte. Run [#45892729669](https://github.com/Master-Chicken/boonta-reborn-88/actions/runs/45892729669) reached `probe_pass_marker`.

These tests give two directly reusable primitives for the real `osSpTaskStartGo_recomp` migration: bounded guest-object resolution and checked byte-span copies. They do not alter the upstream `TO_PTR` macro or prove every runtime object consumer has been migrated.
## RDRAM consumer lifetime inventory — pinned runtime

All source links below refer to the same immutable `N64ModernRuntime@63b808662fc8b604e09552f7c2c8cc7015e8313c` revision. This inventory separates short synchronous byte access from host pointers that escape the current call stack.

### 1. Raw-base ABI and guest-pointer conversion

[`ultra64.h`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/ultramodern/include/ultramodern/ultra64.h#L23-L43) defines the recomp ABI as `uint8_t* rdram` (`RDRAM_ARG`) and expands `TO_PTR(type, var)` into direct pointer arithmetic from that base. That is not a context handle: every function receiving the value can index it or turn a guest address into a host pointer without a checked region lookup.

[`helpers.hpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/include/librecomp/helpers.hpp#L8-L72) centralizes some conversions through `_arg<T*>`, but it still returns a raw `TO_PTR` pointer. `_arg_string` then scans with `MEM_B` until NUL without an explicit maximum length or a validated range. This should become a bounded guest-string copy (maximum bytes plus region/fault handling), not a returned pointer into guest RAM.

### 2. Host pointers that outlive a single operation

| Consumer | Pinned source behavior | Required migration |
|---|---|---|
| Thread scheduler | [`threads.cpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/ultramodern/src/threads.cpp#L149-L211) resolves guest `OSThread` addresses with `TO_PTR`; `thread_self` stores a guest pointer value and code uses resolved `OSThread*` around semaphore waits/resume. | Keep guest addresses/IDs in host scheduler state and resolve fields on each access, or hold an explicit pinned-span lease across the wait. Do not keep an unpinned pointer into movable/discontiguous backing. |
| RSP task queue | [`events.cpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/ultramodern/src/events.cpp#L45-L60) copies graphics `OSTask` values into `SpTaskAction`, but [the non-graphics queue stores `OSTask*`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/ultramodern/src/events.cpp#L182-L183). The task worker dequeues that pointer later and calls `rsp::run_task` ([lines 339–362](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/ultramodern/src/events.cpp#L339-L362)). | Queue an `OSTask` snapshot by value (as the graphics path already does); keep guest addresses for its buffers, and resolve/copy those ranges only when the task worker consumes them. The memory context must outlive the worker. |
| Renderer | The event system retains `events_context.rdram` and passes the raw base to `create_render_context` ([`events.cpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/ultramodern/src/events.cpp#L401-L406)); the callback interface accepts `uint8_t* rdram` ([`renderer_context.hpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/ultramodern/include/ultramodern/renderer_context.hpp#L98-L117)). | Replace the raw base with a long-lived memory-interface object. Renderer tasks should resolve framebuffer/display-list ranges through bounded read-only views or copy them into renderer-owned buffers; specify cache-coherency and lifetime explicitly. |
| Audio | [`audio.cpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/ultramodern/src/audio.cpp#L25-L35) calls `TO_PTR(int16_t, audio_data_)` then passes the pointer to `queue_samples`. The callback type is `void(int16_t*, size_t)` and has no stated copy/lifetime contract ([`ultramodern.hpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/ultramodern/include/ultramodern/ultramodern.hpp#L145-L158)). | Make the boundary copy audio samples into an owned queue packet, or define a strictly synchronous callback contract and enforce it in every platform backend. An asynchronous audio queue must not retain an unpinned guest-RAM pointer. |
| VI mode state | [`events.cpp::osViSetMode`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/ultramodern/src/events.cpp#L500-L505) converts the guest `OSViMode` address with `TO_PTR` and stores the resulting host `OSViMode*` in `ViState::mode`. The VI thread later dereferences that pointer in `ViState::update_vi()` while advancing the double-buffered VI state. | Store the guest `OSViMode` address in VI state and resolve/copy the complete structure through the checked memory API in the VI worker. A by-value snapshot is also possible only after confirming that callers do not mutate a mode structure after `osViSetMode`. Never retain the raw `TO_PTR` result in the long-lived VI state. |


**VI-specific validation gate:** test `osViSetMode` with a valid `OSViMode` in each supported RAM backing, reject an object that crosses a backing boundary, and verify the VI worker reads the same guest mode address after the double-buffered state transition. If the implementation chooses a value snapshot instead, add a compatibility test for mode-structure mutation after the call before accepting that semantic change.

### Additional raw-pointer lifetime across blocking waits

The previous table identifies the thread scheduler at a high level. Two more pinned runtime helpers have concrete local host pointers that survive a blocking wait and are then dereferenced:

- **Timer worker — `ultramodern/src/timer.cpp`:** `timer_thread()` stores the guest timer address and a timestamp snapshot in `ActiveTimer`, which is a good start. But it resolves `cur_timer_` to `OSTimer* cur_timer` before calling `timer_context.action_queue.wait_dequeue_timed(...)` (around lines 141–150). When the wait finishes, it reads `cur_timer->mq`, `cur_timer->msg` and `cur_timer->interval`, and may write `cur_timer->timestamp` (around lines 159–164). Keep the guest timer address across the wait and re-resolve the complete `OSTimer` range after waking, before reading or updating it. The timer object's guest-side lifetime must also be validated until expiry/cancellation.
- **Blocking message queues — `ultramodern/src/mesgqueue.cpp`:** `do_send()` and `do_recv()` resolve `OSMesgQueue* mq` before their blocking loops (around lines 94–108 and 134–145). A full/empty queue calls `run_next_thread_and_wait()`; after the scheduler resumes this guest thread, the functions continue to use the pre-wait `mq` pointer for queue fields and message-buffer access. Retain `mq_` as the guest address and re-resolve/revalidate the queue structure after every yield. Resolve the message buffer from its guest address for each checked operation; do not retain `OSMesgQueue*` or a message-buffer pointer across the wait.

**Required tests:** exercise a blocked send and a blocked receive with a scheduler yield between initial inspection and resumed access; test queue/message-buffer structures wholly inside a supported backing, crossing a backing boundary, and unmapped. For timers, wake the worker through an add/remove action while its timed wait is pending, then verify expiry and periodic reload use a fresh checked resolution. These tests validate pointer lifetime and bounds only; they do not establish exact N64 timing or device-interrupt parity.

### Guest thread queues, scheduler waits and controller structures

The guest-thread list is not a host-only container. In the pinned `ultramodern/src/threadqueue.cpp`, `queue_to_ptr()` returns a host pointer to either the native running-queue head or a guest-RAM `PTR(OSThread)` slot. The insert/pop/remove helpers then traverse `OSThread::next`, `OSThread::queue` and `OSThread::priority` through host pointers and pointer-to-pointer lvalues. A segmented-memory migration must keep the native running-queue head as native state, but represent every guest queue head/link as an N64 address and access each field through checked typed reads/writes. Do not return a host `PTR(OSThread)*` into guest backing.

There is also a separate **source-level queue-removal defect to reproduce before porting** in the pinned `thread_queue_remove()`. The function initializes `cur = queue_`, but every loop iteration reconstructs `cur_ptr = queue_to_ptr(PASS_RDRAM queue_)` from the original queue-head address; the advancing `cur` is never used to resolve the current link. For a non-empty queue whose head is not the target, the loop therefore keeps inspecting the same head and cannot reach a later target. For an empty queue, `cur` initially still equals the non-null guest address of the queue-head slot, so the loop enters even though `*cur_ptr` is null, then passes that null thread value to `TO_PTR`. On the successful head-removal path, it also does not clear the removed thread's `queue` field, unlike `thread_queue_pop()`. Treat this as a source-level defect in the pinned code, but add a minimal reproduction first; do not silently fold a speculative correction into the memory-port patch. Required tests: empty queue, head, middle, tail, absent target and single-entry removal, including a multi-node queue whose first node is not the target.

The pinned `threads.cpp::_thread_func()` resolves `OSThread* self` before the initial `wait_for_resumed()` and then reads `self->context` and `self->sp` after the wait. A checked resolver used only at function entry would leave this pointer-lifetime bug intact. Keep `self_` as a guest address and resolve the structure after the semaphore wait and before each later access. The creator side in `osCreateThread()` also retains `OSThread* t` across the initialization semaphore wait and should be re-resolved before its post-wait logging or state access. Scheduler host contexts/semaphores can remain native objects; the guest `OSThread` fields must not be cached as native pointers across waits.

The pinned `ultramodern/src/input.cpp` resolves the guest `OSContStatus[4]` array with `TO_PTR` in `osContInit()` and `osContGetQuery()`, then writes through native struct fields. This is synchronous, so it does not need a long-lived lease, but it still needs a checked four-element object range or field-level checked writes. Preserve libultra's exact partial-write behavior: for a disconnected controller the implementation updates `err_no` and intentionally leaves `type` and `status` untouched. A whole-array zero-fill/copy-out would change observable behavior. The `bitpattern` argument to `osContInit` is a host pointer supplied by the recomp wrapper, not the guest `data_` address; keep those two address domains distinct.

### Timer worker lifetime

The lifetime issue is confirmed across the startup/shutdown path, not just inside `timer.cpp`:

- [`ultramodern/src/ultrainit.cpp::preinit`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/ultramodern/src/ultrainit.cpp#L24-L30) calls `init_timers(PASS_RDRAM1)`, passing the live RDRAM pointer into the timer worker.
- [`ultramodern/src/timer.cpp::init_timers`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/ultramodern/src/timer.cpp#L174-L177) starts the worker and immediately detaches it. `timer_thread()` loops forever; it has no stop action or exit-condition check.
- [`librecomp/src/recomp.cpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/recomp.cpp#L887-L902) joins the game, event, thread-cleaner and saving workers, then frees/unmaps RDRAM. It does not stop or join the timer worker before releasing the memory argument.

If an active timer remains at shutdown, the detached worker can wake later and read the old `OSTimer*`/RDRAM; if the host supports another game start in the same process, the static queue/worker also has no per-run reset boundary. A dynamically owned segmented-memory handle therefore cannot be freed while this worker exists. Before runtime integration, add an explicit timer `Stop` action, wake an idle worker, and join it before freeing/replacing RDRAM; also re-resolve the guest `OSTimer` after each timed wait. This is a concrete lifetime gate, not evidence that the standalone probe exercises timer shutdown.

**Additional tests:** queue traversal and removal for head/middle/tail/absent entries; thread start/resume and destroy while suspended; controller status writes for connected and disconnected pads with guard bytes around the four-element array; and runtime shutdown with an active and an idle timer worker. These should be host unit tests first, then target-specific checks when a real Wii/GameCube build path is available.

### Limits of the current segmented-memory reference adapter

The existing `tests/recomp-abi/n64_recomp_memory_api.h` and `n64_segmented_memory.h` prove useful translation primitives, but they are not yet a production-safe generated-memory ABI. Four specific limits must be closed before wiring the token into recompiled functions:

1. **The legacy value-returning reads remain fail-open; status-returning load and store paths are now available in the probe.** `n64_recomp_load_unsigned()` and its convenience wrappers still return `0` on failure and are retained only for earlier synthetic probes. New `n64_recomp_try_load()` / typed variants and `n64_recomp_try_store()` / typed variants return `n64_segmented_result`; loads write their output only on success, and stores surface read-only, unmapped, cross-region and unsupported-width errors. Host tests cover valid-zero versus failed reads, unchanged output on failed reads, signed-byte load, null-output rejection (including signed 64-bit loads), successful store/readback and failed store cases. None of these helpers has yet been wired into pinned production N64Recomp/N64ModernRuntime.
2. **Status-returning operations avoid the shared sticky error slot.** The `try_load`, `try_store`, `try_copy_from_guest`, `try_copy_to_guest` and `try_to_host_pointer` helpers notify the optional fault observer and return per-call status without writing `handle->last_error`. The legacy value-returning loads, legacy stores, legacy copies and pointer resolvers still use that non-atomic field. The `try_to_host_pointer` API requires an explicit READ/WRITE access mode, validates the complete object range and optional type alignment, and assigns the output only on success. Host and PowerPC/Dolphin tests now seed a non-OK sticky error and verify that both successful and failed `try_copy` calls leave it unchanged; failed `copy_from` validation also leaves the caller's destination bytes untouched. A host pthread stress test now runs two simultaneous workers against one shared immutable handle and the same observer callback, using disjoint RDRAM spans. Each worker performs repeated checked scalar reads/writes, checked copies and aligned pointer resolution, then injects a different failure; the `_Thread_local` observer frame must capture the correct result/address/width/access independently, while shared `last_error` remains unchanged. This demonstrates concurrent checked access only for separate guest spans and a thread-local observer. It does not prove safety for overlapping guest writes, shared MMIO callbacks or callback contexts, legacy sticky-error APIs, buffer remapping, or the full generated runtime.
3. **Standalone helpers retain full validation; handle-bound helpers now use a validated snapshot.** `n64_segmented_read()`, `n64_segmented_write()` and `n64_segmented_host_pointer_for_guest()` still validate the complete map when called directly. `n64_recomp_memory_handle_init()` validates and shallow-copies the map into the handle; later `n64_recomp_*` operations use the corresponding `*_validated` primitives and skip repeated global configuration/host-range-overlap checks. `n64_segmented_resolve()` still runs for every access and enforces canonical addressing, region selection, access permissions and the complete requested range. This snapshot copies pointers, sizes and callback definitions, not the backing allocations: RDRAM/extension/mod/heap buffers and callback context must remain alive and stable for the handle lifetime. Reinitialize the handle after remapping. The PowerPC DOL now measures three read paths and three write paths over 98,304 timed accesses each: standalone full validation, the prevalidated core, and the checked handle API. Dolphin results from run [#46481494052](https://github.com/Master-Chiken/boonta-reborn-88/actions/runs/46481494052): reads took 1,449,998 / 557,069 / 581,645 time-base ticks (14.750 / 5.667 / 5.917 ticks/access), and writes took 1,237,002 / 335,883 / 360,459 ticks (12.583 / 3.417 / 3.667 ticks/access), respectively. The checked snapshot API measured 2.49x faster for reads and 3.43x for writes versus full validation in this run. This remains a bounded microbenchmark under Dolphin's GameCube emulation, not a physical-console result or a representative Racer workload.
4. **Typed object-pointer alignment is now checked in the reference adapter, but coverage is still selective.** The new status-returning `n64_recomp_try_to_host_pointer_aligned()` checks both guest and host alignment, returns the fault directly, and leaves its `void*` output unchanged on failure; `n64_recomp_try_to_host_pointer()` provides the alignment-1 form. Both require the caller to choose READ or WRITE access, do not mutate `last_error`, and refuse MMIO/ROM backing. The older pointer-returning helpers and `N64_RECOMP_TO_PTR` macros are retained for existing synthetic tests and still record errors through `last_error`. `N64_RECOMP_TO_PTR(type,...)` now routes through `n64_recomp_to_host_pointer_aligned()`, which checks both the guest address against `_Alignof(type)`/`alignof(type)` and the resolved host backing pointer against the same alignment. A misaligned object returns `N64_SEGMENTED_MISALIGNED_ADDRESS`; byte-oriented `N64_RECOMP_TO_PTR_VOID` intentionally retains alignment 1. Host tests reject misaligned guest addresses, misaligned backing buffers and invalid non-power-of-two alignment values. The PPC/Dolphin probe now resolves a synthetic native `OSTask`, dereferences and checks its fields, rejects a misaligned `uint32_t*`, and still checks a correctly aligned `OSTask` that crosses the backing boundary. `OSThread`, `OSMesgQueue`, `OSViMode` and the real game task path remain untested. Prefer copy-in/copy-out or typed field access where retaining a native pointer is unnecessary.

**Generator integration seam:** in the pinned N64Recomp revision, loads pass through the generic `process_binary_op()` expression path (`LW/LWU/LH/LHU/LB/LBU/LD` and `LWL/LWR/LDL/LDR`), while stores pass through `process_store_op()`. The latter currently emits pointer-lvalue assignments for `SB/SH/SW/SWC1`, an `SD` helper for `SD/SDC1`, and helper calls for `SWL/SWR/SDL/SDR` ([pinned generator source](https://github.com/N64Recomp/N64Recomp/blob/36286fb9a96f325a64b3c600131ba00af44654fc/src/cgenerator.cpp#L565-L665)). The generic load path emits `output = expression;`; each checked load instead needs a temporary output plus a consumed status. Each store needs its status consumed too. Unaligned operations must use checked read/modify/write semantics. The current reference API now supplies the per-access status, but no generated instruction uses it yet.

**Generated fault propagation design — proposed, not implemented:** the pinned generator emits every recompiled function with the existing `void(uint8_t* rdram, recomp_context* ctx)` signature and emits plain calls for direct, lookup, register-indirect, reference-symbol and named-function targets ([function ABI and call emitters](https://github.com/N64Recomp/N64Recomp/blob/36286fb9a96f325a64b3c600131ba00af44654fc/src/cgenerator.cpp#L388-L424)). The recompilation pass routes direct `jal`, `jalr`, reference-symbol and lookup calls through these emitters ([call-site generation](https://github.com/N64Recomp/N64Recomp/blob/36286fb9a96f325a64b3c600131ba00af44654fc/src/recompilation.cpp#L250-L350)). The least disruptive candidate that preserves this ABI is:

1. Keep a **per-native-thread execution fault frame** in the runtime, keyed by the opaque memory token. The token's fault observer records the first result/address/width/access in that thread-local frame, not in the shared `last_error` field. Reset it only at a root guest-entry boundary.
2. Have generated loads/stores call `n64_recomp_try_load/try_store`; on a non-OK result, latch/report the fault and immediately `return` from the current generated function before executing another guest instruction.
3. Have every generated call emitter append a check after the callee returns: if that native thread's fault frame is set for this token, return from the caller too. Apply this to all direct/lookup/register/reference/named calls and the event-trigger callback path. This propagates a fault out through nested generated functions without `longjmp` or changing every generated function's return type.
4. At host-to-guest entry points, begin the frame and inspect it after the generated call. The pinned runtime's `run_thread_function()` invokes the thread-create callback and then the resolved function ([runtime entry](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/recomp.cpp#L476-L493)); both calls need propagation checks. The initial game entry and any other root callback need the same treatment.
5. Keep RSP fault propagation separate: `recomp::rsp::run_task()` invokes an `RspUcodeFunc` that returns `RspExitReason` ([RSP dispatch](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/rsp.cpp#L42-L76)). It must translate a latched guest-memory fault into a distinct RSP failure, rather than accidentally treating it as normal `Broke` completion.

This is a design candidate, not proof that all runtime entry points or callbacks have been migrated. A host-only synthetic model test now exercises one important part of the contract: a per-thread frame captures the first failed guest load in a leaf function, then two void-style callers check the frame after return and skip their own continuations; a valid call chain runs all three continuations. This test is intentionally not produced by the generator and does not prove actual generated-code propagation or thread isolation under concurrency. The full design still requires an audit of every host-to-generated call path and tests for: a failing load in the current function; a failing callee followed by code that must not execute in its caller; direct and indirect calls; a fault in a MIPS delay slot before the callee is invoked; event callbacks; independent simultaneous guest threads sharing one memory token; and a root dispatch that reports/stops on the recorded fault. A partial implementation that only returns from the innermost function is not safe.

**Latest adapter and read/write snapshot benchmark — 2026-11-30:** workflow [#46481494052](https://github.com/Master-Chiken/boonta-reborn-88/actions/runs/46481494052) completed successfully on code commit `b5fee440af7b7444f43aac2fe9d257c3001c9644`. Host tests passed; the pinned headers cross-compiled for GameCube and Wii and the native GameCube DOL linked; Dolphin/GDB reached `RECOMP_PPC_MEMORY_PROBE:PASS` and read all six timing counters. Across 98,304 timed accesses per path, standalone full validation / prevalidated core / checked snapshot API measured: reads 1,449,998 / 557,069 / 581,645 ticks (14.750 / 5.667 / 5.917 ticks/access), writes 1,237,002 / 335,883 / 360,459 ticks (12.583 / 3.417 / 3.667 ticks/access). The checked API was 2.49x faster for reads and 3.43x for writes than full validation in this Dolphin run. The test cycles through 64 aligned u32 addresses in a 4 KiB synthetic RDRAM backing with three rotated timing rounds and one warm-up batch per path. It excludes unaligned accesses, MMIO, multiple threads, real Racer code, physical hardware and frame-time effects. This validates the reference adapter and benchmark harness only; it does not prove actual generated nested-call propagation, full runtime integration or original Racer compatibility.

**Adapter acceptance additions still open:** repeat representative read/write, unaligned, MMIO and concurrent-access benchmarks on physical GameCube/Wii hardware; add a multi-threaded test for concurrent reads/writes and fault observers under a race detector; extend aligned-structure coverage beyond `OSTask`; and integrate/test fault propagation in generated functions. The current Dolphin microbenchmark is restricted to aligned u32 accesses on a tiny synthetic backing and must not be used as a physical or whole-game performance claim.

### Downstream Racer backend behavior at the pinned project revision

The public runtime interfaces do not state callback pointer lifetimes. The pinned downstream project source at `star-wars-racer-recomp@68d3d2709cf71c07b5abed3627e01b03696cefd2` shows two different concrete behaviors:

- **Audio callback:** [`src/audio.cpp`](https://github.com/dguillot-gh/star-wars-racer-recomp/blob/68d3d2709cf71c07b5abed3627e01b03696cefd2/src/audio.cpp#L41-L65) reads the supplied `int16_t*` immediately and copies each sample pair into its own static `std::vector<int16_t>` before submitting that vector to SDL's queued-audio API. The callback does not store the caller's RDRAM pointer. This is a workable synchronous-copy contract to formalize at the runtime boundary; a future Wii audio backend should likewise copy samples into owned storage before returning.
- **RT64 renderer:** [`src/rt64_render_context.cpp`](https://github.com/dguillot-gh/star-wars-racer-recomp/blob/68d3d2709cf71c07b5abed3627e01b03696cefd2/src/rt64_render_context.cpp#L70-L100) stores `rdram_` for the renderer's full lifetime and assigns it to `RT64::Application::Core::RDRAM`. Its [`send_dl`](https://github.com/dguillot-gh/star-wars-racer-recomp/blob/68d3d2709cf71c07b5abed3627e01b03696cefd2/src/rt64_render_context.cpp#L208-L234) passes that same base to `processDisplayLists`; the debug [`dump_dl`](https://github.com/dguillot-gh/star-wars-racer-recomp/blob/68d3d2709cf71c07b5abed3627e01b03696cefd2/src/rt64_render_context.cpp#L238-L257) performs direct `rdram_ + a` reads. This backend therefore assumes one stable contiguous RDRAM base and is not directly compatible with an opaque/discontiguous handle. It is also an RT64/Vulkan/D3D12 HLE backend rather than a Wii GX renderer. The Wii renderer path needs its own display-list parser/command ownership and bounded guest-memory reads; merely changing the callback argument type is insufficient.

The audio and renderer paths should not be classified the same way: the former consumes/copies during the callback, while the latter deliberately retains the RDRAM base across the renderer lifetime.

A further graphics-queue nuance is important before changing ownership semantics. In pinned `events.cpp`, the graphics queue stores `SpTaskAction{ *task }` (an `OSTask` value), then the worker calls `sp_complete()` before `send_dl()` and `dp_complete()` after `send_dl()`. The source comment explicitly says games usually preserve RSP inputs until RDP completion. Thus, the graphics task record itself is already snapshotted; its referenced guest display-list/texture/framebuffer ranges remain guest addresses and must be read through a valid renderer memory interface until the backend has consumed them. The non-graphics RSP queue is different: it stores an unowned `OSTask*` and should be converted to a by-value task item with an explicit stop variant.

### 3. Contiguous allocator and reverse mapping assumptions

[`heap.cpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/heap.cpp#L7-L50) places `O1HeapInstance` at `&rdram[heap_offset]`, initializes O1Heap over the remaining contiguous RDRAM tail, returns a native pointer from `alloc`, and derives guest addresses by subtracting the RDRAM base. [`mod_config_api.cpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/mod_config_api.cpp#L38-L75) repeats the pointer-subtraction pattern for returned strings and reconstructs a host pointer for free.

A segmented implementation must choose one of two explicit designs:
- Keep the guest heap inside a stable contiguous RDRAM arena, with a guest-address allocator and bounds checks; or
- Make allocations return guest virtual addresses/handles and maintain a checked reverse map from guest allocation to backing storage. Free must validate the allocation identity; it must not subtract an opaque token or trust an arbitrary guest pointer.

The current O1Heap metadata and allocation headers must remain address-stable for the full lifetime of each allocation.

### 4. Synchronous consumers that can use checked copies

These paths copy or consume data before returning, so they should migrate to `try_copy_from_guest` / `try_copy_to_guest` (or the legacy copies only where shared `last_error` is deliberately acceptable) and typed scalar accessors rather than taking persistent host pointers:

- ROM/PI PIO loops in [`pi.cpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/pi.cpp#L67-L88).
- Save transfer loops: [`save_write`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/pi.cpp#L232-L247) copies guest data into the native save buffer before it signals the asynchronous disk writer; [`save_read`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/pi.cpp#L249-L260) copies in the other direction synchronously.
- Flash page writes copy guest bytes into the fixed `write_buffer` before queueing completion; Flash reads write from save storage synchronously ([`flash.cpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/flash.cpp#L140-L199)).
- Debug printing copies bytes into `to_print` before `fwrite` ([`print.cpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/print.cpp#L32-L45)).
- Mod sections/relocations and overlay patch data are written synchronously through `MEM_B/MEM_W` in [`mods.cpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/mods.cpp#L2241-L2291) and [`overlays.cpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/overlays.cpp#L185-L188).

These are good early migration targets once the typed API exists. They still need explicit range checks, correct endian widths, MMIO rejection/dispatch, and fault propagation.

### PI / save worker: synchronous guest copy, deferred native-buffer write

The pinned `librecomp/src/pi.cpp` confirms that the current PI path is synchronous despite a source comment `// TODO asynchronous transfer` inside `do_dma()`:

- ROM reads in `do_rom_read()` copy each byte from the ROM image to the guest destination with `MEM_B` before `do_dma()` enqueues the PI completion message and returns.
- SRAM reads/writes call `save_read()` / `save_write()` synchronously. `save_write()` reads guest RDRAM into the native `save_context.save_buffer` while holding the buffer mutex, then signals the saving thread. The saving worker waits on a semaphore and writes only the native save buffer to disk; it does not dereference the guest RDRAM address after the transfer returns. `save_read()` copies from that native buffer back into guest RDRAM before returning.
- `saving_thread_func(RDRAM_ARG1)` receives the raw RDRAM parameter for ABI convenience but the worker body does not use it. It only waits for save-buffer updates, writes the native vector, handles control-generation synchronization and exits when `exited` is set. `join_saving_thread()` joins this worker before the runtime frees RDRAM.
- The external message queue in `ultramodern/src/mesgqueue.cpp` stores the guest `PTR(OSMesgQueue)` value in `QueuedMessage`, not a resolved host `OSMesgQueue*`; it calls `do_send(PASS_RDRAM ...)` when the message is dequeued, so the queue structure is resolved at delivery time. This avoids retaining a raw host pointer in the queue, but the memory context and the guest queue storage must still remain valid until delivery; delayed messages should be rejected/cleared on a run-generation boundary if guest queue memory is being replaced.

This makes PI/save a reasonable early migration target for checked copies: replace the synchronous ROM/EEPROM/SRAM `MEM_B` loops with prevalidated byte-span or DMA copy helpers; keep the save worker operating only on its native snapshot buffer. Do not mark the PI device path implemented: ROM reads are a simple synchronous fixture, ROM writes are unimplemented, PI DMA alignment/interrupt semantics are marked TODO, and there is no real PI/MMIO register model. If PI DMA is later made asynchronous, it must copy the guest payload into owned storage or carry a guest address plus an explicit backing lease until transfer completion; it must not retain an unpinned host pointer.

### 5. Memory-window reservation

[`recomp.cpp`](https://github.com/N64Recomp/N64ModernRuntime/blob/63b808662fc8b604e09552f7c2c8cc7015e8313c/librecomp/src/recomp.cpp#L831-L856) reserves a large virtual address window, commits/protects `mem_size`, and relies on direct base-plus-offset addressing and protected pages to catch invalid accesses. A Wii implementation cannot assume desktop `mmap`/`VirtualAlloc` semantics. The target needs bounded MEM1/MEM2 backing, explicit guest-region translation, and distinct MMIO/ROM/invalid outcomes. The logical 512 MiB N64 KSEG0 range is not a request to allocate 512 MiB of physical memory.

### Migration order derived from this inventory

1. Establish the long-lived memory context and checked RAM/MMIO/ROM region classification, with read/write/copy operations and fault reporting.
2. Change generated `MEM_*` and unaligned load/store helpers from pointer-lvalue expressions to typed calls; this is necessary for region crossing and MMIO side effects.
3. Convert short synchronous readers/writers first: debug print, save/flash transfers, PI PIO/DMA, mod/overlay writes, and bounded strings.
4. Introduce a safe guest-object API: either a short-lived pinned lease with explicit ownership or copy-in/copy-out structures. Ban raw `TO_PTR` from escaping into queues or across waits.
5. Migrate heap allocation and free to stable guest addresses with validated reverse mapping.
6. Replace asynchronous interfaces (RSP task queue, renderer, audio, thread scheduler) with owned snapshots, guest addresses resolved at consumption time, or explicit reference-counted leases.
7. Only then port PI/MMIO device models, RSP task/IMEM/DMEM loading, microcode, GX and game-level execution.

## Wii GX architecture reference: DKR-R-WII

A separate Wii recompiler port, [`DKR-R-WII@0d8dc9c65563f3c7548f25a2fc73366043bfe94e`](https://github.com/Ch1nguya/DKR-R-WII/tree/0d8dc9c65563f3c7548f25a2fc73366043bfe94e), provides a useful architecture comparison, not a renderer to transplant unchanged:

- [`null_renderer.cpp`](https://github.com/Ch1nguya/DKR-R-WII/blob/0d8dc9c65563f3c7548f25a2fc73366043bfe94e/runtime-recomp/src/game/null_renderer.cpp#L70-L168) initializes the GX FIFO, GX viewport/scissor, vertex descriptors, TEV defaults and then includes the Wii renderer modules.
- [`wii_renderer_dlparse.inc`](https://github.com/Ch1nguya/DKR-R-WII/blob/0d8dc9c65563f3c7548f25a2fc73366043bfe94e/runtime-recomp/src/game/wii_renderer_dlparse.inc) implements a title-specific display-list parser with per-opcode handlers. It decodes N64 RDRAM data into GX state and geometry rather than asking RT64 to interpret the list.
- [`wii_renderer_geometry.inc`](https://github.com/Ch1nguya/DKR-R-WII/blob/0d8dc9c65563f3c7548f25a2fc73366043bfe94e/runtime-recomp/src/game/wii_renderer_geometry.inc) batches GX triangles and subdivides projected N64 geometry to improve perspective-correct texture appearance.
- [`wii_renderer_rdp_state.inc`](https://github.com/Ch1nguya/DKR-R-WII/blob/0d8dc9c65563f3c7548f25a2fc73366043bfe94e/runtime-recomp/src/game/wii_renderer_rdp_state.inc) tracks emulated RDP state and reads big-endian values from guest RDRAM. [`wii_textures.inc`](https://github.com/Ch1nguya/DKR-R-WII/blob/0d8dc9c65563f3c7548f25a2fc73366043bfe94e/runtime-recomp/src/game/wii_textures.inc) handles N64 texture memory/decoding and maps the color combiner to GX TEV stages.
- Its pinned Wii runtime patch explicitly avoids an 8 MiB snapshot per GFX task on GEKKO, because it measured that copy as too expensive. The graphics worker parses the live RDRAM-backed display list first, then sends SP completion and DP completion; the patch inserts a short delay between those completion edges. On non-GEKKO builds it instead snapshots 8 MiB per accepted graphics task and passes that immutable buffer to `send_dl`. This is a concrete alternative to always copying full RDRAM, but it depends on strict producer/consumer ordering and a stable contiguous backing.
- The same patch's `TO_PTR` for GEKKO uses the low 24-bit physical offset, and its `recomp::start` allocates a 16 MiB buffer for RDRAM plus the extended area. This illustrates a compact contiguous-memory strategy for that title.

**Memory-layout caveat before reusing the 16 MiB strategy:** the public Wii patch changes the GEKKO allocation to 16 MiB and adds a 24-bit physical-address mask to `TO_PTR`, but its visible `addresses.hpp` hunk changes integer types only; it does not show a reduced heap size or a relocated `mod_rdram_start`. In the separate N64ModernRuntime snapshot pinned by this audit (`63b808662fc8b604e09552f7c2c8cc7015e8313c`), the values are `mem_size = 512 MiB` and `mod_rdram_start = 0x81000000`; `init_heap()` derives `heap_offset = address - 0x80000000` and `heap_size = mem_size - heap_offset`. Applied literally, that would put the default heap start at offset 16 MiB and advertise a 496 MiB heap, which is not bounded by the 16 MiB allocation.

This is an **unresolved comparison, not proof of a bug in the DKR-R-WII binary**: the public DKR-R-WII tree at this revision has no `.gitmodules` file or gitlink for N64ModernRuntime, while its dependency patch script expects a `patches/manifest.json` that is not present in the published tree. The exact external runtime checkout used to build its release therefore cannot be independently established from this repository snapshot. Before copying the 16 MiB design, obtain the actual dependency checkout and confirm where `init_heap`, mod storage, PI handles and all RDRAM accesses are bounded.

For Star Wars Racer, the transferable lesson is the **GX pipeline shape** (display-list decode → N64 RDP state/texture emulation → GX TEV and geometry), not DKR's opcode handlers, texture assumptions, audio mixer, or task schedule. Racer's own GBI/microcode, display-list command set, texture formats, memory footprint and SP/DP completion contract must be audited before choosing either live-RDRAM synchronization or per-task snapshots.

## Star Wars Racer graphics/audio split versus DKR's GX renderer

The pinned public Racer runtime source at `star-wars-racer-recomp@68d3d2709cf71c07b5abed3627e01b03696cefd2` shows a different graphics/audio split from DKR:

- [`src/main.cpp`](https://github.com/dguillot-gh/star-wars-racer-recomp/blob/68d3d2709cf71c07b5abed3627e01b03696cefd2/src/main.cpp#L254-L281) says the RSP microcode callback is only reached for non-graphics tasks. It registers the audio `aspMain` ucode at `0x80099450`, recompiled by RSPRecomp from `aspMain.toml` into `rsp/aspMain.cpp`; unknown non-graphics ucode falls back to a no-op. Graphics tasks are routed to the renderer instead of running through this RSP callback.
- [`src/rt64_render_context.cpp`](https://github.com/dguillot-gh/star-wars-racer-recomp/blob/68d3d2709cf71c07b5abed3627e01b03696cefd2/src/rt64_render_context.cpp#L208-L234) passes the task's `ucode`, `ucode_data` and `data_ptr` to RT64: it loads the GBI with `loadUCodeGBI(ucode, ucode_data, true)`, resets RT64's HLE RSP state, then processes the display list from RDRAM. Its debug dump uses common F3DEX2 opcode names, but the runtime dynamically provides the ucode addresses to RT64; do not assume every Racer task uses the same static command table without checking the selected GBI.
- The same file documents RT64 as a Vulkan/D3D12 HLE renderer. This is the desktop graphics path that must be replaced by a Wii GX path; changing only the callback signature or endian lane helpers does not port it.

This changes the renderer-port estimate: DKR's `wii_renderer_dlparse.inc` is specifically a F3DDKR display-list implementation. It is useful as a GX technique reference (RDP state, N64 texture memory, TEV, geometry subdivision), but not as the command parser for Racer. A Racer GX renderer must implement the actual GBI that its RT64 setup selects from the Racer ucode task fields, preserve RT64-equivalent state/combiner behavior, and read all vertex/texture/display-list ranges through the runtime's memory-lifetime contract.

The audio path is a separate decision. Racer's current desktop setup reuses recompiled `aspMain`; DKR instead advertises a native PowerPC audio mixer replacing its sound microcode. For Racer, keep the RSPRecomp audio path only after full audio RSP instruction/DMEM/DMA semantics and output parity are verified, or qualify a native mixer as a separate project. The current scalar `RSP::r128`/DMEM tests do not validate `aspMain` execution.

### libultra / controller / flash helpers

- `librecomp/src/cont.cpp` resolves message queues, controller status and pad structures through `_arg<T*>`/ `TO_PTR`, and writes controller results through `MEM_H/MEM_B`. This should work with the RAM-only object resolver plus typed writes after the libultra structure helpers are migrated.
- `librecomp/src/flash.cpp` resolves `OSIoMesg*` through `TO_PTR`, reads/writes guest buffers through `MEM_B`, and forwards `rdram` to save read/write routines. Those save helpers need a context-aware range copy API and must not retain a raw byte-array assumption.
- `librecomp/src/ai.cpp` passes `rdram` and guest addresses to `ultramodern::queue_audio_buffer()`. That function and any deferred audio consumer must be checked to ensure it copies guest bytes while the memory context is valid, rather than retaining an opaque handle as a raw array.
- `librecomp/src/vi.cpp` forwards the memory argument to VI helpers. Their implementation and framebuffer pointer handling must use checked guest-to-host conversion where the framebuffer lies in RDRAM; device state itself must not be a raw MMIO pointer.

The current inspection is a targeted static audit of the named files, not a complete proof that every `rdram` consumer in all upstream translation units has been enumerated.

## Thread-safety boundary of the opaque memory adapter

The memory-map snapshot is a **shallow descriptor copy**. It captures the ROM/MMIO function pointers, `callback_context`, and backing-buffer pointers, but it does not clone, lock, or own the objects behind those pointers. The adapter contains no mutexes or other internal serialization.

The supported concurrency envelope is therefore deliberately narrow:

- Concurrent status-returning `n64_recomp_try_*` calls avoid the shared legacy `last_error` field. They are suitable for concurrent use only while the initialized map stays immutable, every referenced allocation and callback context remains alive, and the actual host-memory accesses are non-conflicting or externally synchronized.
- Writes to overlapping guest ranges, or a read concurrent with a write to the same bytes, require synchronization. A checked API reports bounds and permissions; it does not make guest data accesses atomic.
- `rom_read` and `mmio_access` may be entered concurrently by calls using the same handle. Their shared `callback_context` is not protected. Device callbacks must be thread-safe/reentrant or serialize themselves at the device layer. For stateful MMIO registers, that layer must also preserve the device's required access ordering.
- The configured fault observer is also invoked directly by the checked APIs. Its function and context must be safe for concurrent calls; a thread-local observer frame is one possible design, not a guarantee supplied by the adapter.
- Do not call handle initialization, remapping, legacy sticky-error helpers, or `n64_recomp_memory_clear_error()` concurrently with memory operations. The legacy error field is a shared non-atomic value.
- A pointer returned by a checked host-pointer resolver is only a validated address at the time of resolution. It does not pin the backing allocation, prevent remapping, or synchronize subsequent dereferences. The caller owns those lifetime and access guarantees.

### What the current pthread test actually proves

The host stress test starts two native threads against one initialized handle and one observer callback. Each thread performs 12,000 checked scalar load/store iterations, checked byte copies, and aligned pointer resolutions on **different, non-overlapping RDRAM spans**. Each thread then injects a different failure (unmapped read versus ROM write) and checks its own thread-local observer frame. The test also verifies that the shared legacy `last_error` value remains unchanged.

This is evidence for concurrent checked RAM-path use under those conditions. It is **not** evidence for concurrent MMIO register access, ROM callback access, shared mutable callback contexts, overlapping guest writes, raw-pointer lifetime, or the scheduler and generated runtime. Existing MMIO/ROM callback checks remain serial functional tests. Any production device model must define its own locking/dispatch policy and add device-specific concurrency tests before the opaque context is shared across runtime threads.

The worker-result helper and its strict host test have been committed, but the latest GitHub API query returned no workflow run and no check-runs for the new commit. The item remains unchecked until the host test is observed passing in CI.

## Next validation gates

- [x] Host tests for the logical 8 MiB RDRAM / 8 MiB extension ranges, aliases, bounds, callbacks and reverse mapping.
- [x] PPC/Dolphin probe of bounded discontiguous RDRAM, extension, mod, heap, MMIO, ROM and reverse-mapping behavior (run #59).
- [x] Host tests for the RAM-only `TO_PTR` replacement and opaque memory API: RDRAM, KSEG1, extension, mod and heap produce host pointers; MMIO/ROM are refused; typed scalar loads/stores and bounds/errors are checked. Error state clears after the next successful read/write.
- [x] Dolphin PPC execution of the opaque `uint8_t* rdram` context token, typed read/write API, RAM-only `TO_PTR` adapter and success-after-error recovery, alongside the segmented mapping tests (run [#65](https://github.com/Master-Chiken/boonta-reborn-88/actions/runs/45687258977) and [#66](https://github.com/Master-Chiken/boonta-reborn-88/actions/runs/45687846361)).
- [x] Add checked raw-byte span copies from/to the opaque token and verify both directions, MMIO/ROM refusal, backing-boundary rejection and error state. The same DOL resolves the exact pinned `OSTask` layout using `N64_RECOMP_TO_PTR`, verifies its fields and rejects an object crossing the backing boundary (run [#45892729669](https://github.com/Master-Chicken/boonta-reborn-88)).
- [ ] Integrate the opaque context into the runtime helpers; do not pass it into current upstream code before the raw-pointer consumers listed above are migrated.
- [ ] Migrate generated scalar/unaligned stores to callback-capable typed writes.
- [ ] Port the heap and Racer-specific direct-access call sites.
- [x] Add a clean-room RSP DMEM scalar lane adapter with little-/big-endian host selection and host/PPC tests for 8/16/32-bit access, low-half stores and 4 KiB wrap (run [#86](https://github.com/Master-Chicken/boonta-reborn-88/actions/runs/45689096458)).
- [x] Execute the pinned `rsp.hpp` `RSP_MEM_B/BU`, word/halfword load/store helpers plus original `dma_rdram_to_dmem` and `dma_dmem_to_rdram` definitions through the BE-adapted DOL copy; verify signed/unsigned scalar access, 4 KiB wrap, inclusive DMA lengths and both transfer directions on Dolphin (run [#45888134135](https://github.com/Master-Chicken/boonta-reborn-88/actions/runs/45888134135)). This is bounded synthetic RDRAM/DMEM execution, not `run_task`, IMEM or microcode validation.
- [x] Exercise the separate opaque-context DMA bridge `n64_recomp_rsp_dma.h` from `run_segmented_probe()` with non-contiguous RDRAM/extension/mod/heap backing; verify both transfer directions, alignment/inclusive length, DMEM bounds, mapped-to-unmapped RDRAM failure and legacy error clearing (Dolphin run [#45892145434](https://github.com/Master-Chicken/boonta-reborn-88/actions/runs/45892145434)). This validates the historical adapter behavior only; the upstream `rsp.hpp`/`run_task` call chain remains unmodified.
- [x] Migrate the clean-room RSP DMA bridge to `n64_recomp_try_load_u8/try_store_u8`; add a strict host test proving successful RDRAM↔extension transfers across the 8 MiB boundary in both directions, plus alignment/inclusive-length checks, unchanged shared `last_error`, and no partial mutation on unmapped spans. The PPC DOL validates unmapped read/write failure atomicity and unchanged shared error state. Workflow [#47149954326](https://github.com/Master-Chicken/boonta-reborn-88/actions/runs/47149954326) passes; upstream `rsp.hpp`/`run_task` remains unmodified.
- [x] Verify pinned `RSP::r128.byte/element/u8/s16/u16` scalar accessor lanes on big-endian PowerPC using the exact extracted union methods with BE index and `may_alias` adapters in the Dolphin DOL (run [#45888134135](https://github.com/Master-Chicken/boonta-reborn-88/actions/runs/45888134135)). This does not validate vector instruction semantics, VU state fields marked little-endian, or SIMD paths.

- [x] Add a host reference test for by-value asynchronous RSP task records, guest-address preservation, worker-time ucode-data resolution and an explicit stop sentinel; compile the generic queue payload against the exact pinned `OSTask` type for GameCube/Wii.
- [x] Validate the clean-room RSP worker result classifier in host CI: a checked-memory fault takes precedence over a normal `Broke` ucode return; tests cover concurrent per-thread frames, token routing, nested scopes, first-fault preservation and shared-error preservation. This is the reference wrapper only; actual `recomp::rsp::run_task()` integration remains pending (workflow [#47149954326](https://github.com/Master-Chicken/boonta-reborn-88/actions/runs/47149954326)).
- [ ] Integrate the owned RSP task queue item into upstream `events.cpp`; replace queued `OSTask*` values and the null-pointer shutdown sentinel as one change, then validate worker ordering and shutdown.
- [ ] Replace the real RSP microcode DMA and debug-dump raw-pointer paths with the checked adapter; the current opaque token must never be indexed as raw RDRAM.
- [ ] Add real PI/MMIO device models and integration tests.

No upstream repository has been modified. No Racer ROM, generated Racer source, assets, or other proprietary content is part of this audit.
