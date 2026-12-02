/*
 * Executes scalar RSP DMEM helpers extracted from the exact pinned
 * N64ModernRuntime rsp.hpp, with the BE lane adapter applied by the extractor.
 */
#include <recomp.h>
#include <ultramodern/ultra64.h>
#include "pinned_rsp_dmem_accessors.hpp"
#include "../n64_recomp_rsp_dma.h"

#include <stdint.h>
#include <string.h>

uint8_t dmem[0x1000];

extern "C" int run_pinned_rsp_dmem_accessor_probe(void) {
    memset(dmem, 0, sizeof(dmem));

    dmem[0x100] = 0x11;
    dmem[0x101] = 0x22;
    dmem[0x102] = 0x33;
    dmem[0x103] = 0x44;
    if (RSP_MEM_BU(0, 0x100) != 0x11 ||
        RSP_MEM_BU(0, 0x103) != 0x44 ||
        RSP_MEM_B(0, 0x100) != 0x11) {
        return 1;
    }
    if (RSP_MEM_W_LOAD(0, 0x100) != UINT32_C(0x11223344) ||
        RSP_MEM_HU_LOAD(0, 0x100) != UINT32_C(0x1122) ||
        RSP_MEM_HU_LOAD(2, 0x100) != UINT32_C(0x3344)) {
        return 2;
    }

    dmem[0x110] = 0x80;
    dmem[0x111] = 0x01;
    if (RSP_MEM_H_LOAD(0, 0x110) != UINT32_C(0xFFFF8001)) {
        return 3;
    }

    RSP_MEM_W_STORE(0, 0x120, UINT32_C(0xA1B2C3D4));
    if (dmem[0x120] != 0xA1 || dmem[0x121] != 0xB2 ||
        dmem[0x122] != 0xC3 || dmem[0x123] != 0xD4 ||
        RSP_MEM_W_LOAD(0, 0x120) != UINT32_C(0xA1B2C3D4)) {
        return 4;
    }

    RSP_MEM_H_STORE(0, 0x130, UINT32_C(0xDEADBEEF));
    if (dmem[0x130] != 0xBE || dmem[0x131] != 0xEF ||
        RSP_MEM_HU_LOAD(0, 0x130) != UINT32_C(0xBEEF)) {
        return 5;
    }

    RSP_MEM_BU(0, 0xFFF) = UINT8_C(0x5A);
    RSP_MEM_BU(0, 0x000) = UINT8_C(0xA5);
    if (RSP_MEM_BU(1, 0xFFF) != UINT8_C(0xA5)) {
        return 6;
    }

    /* Exercise the exact pinned RDRAM<->DMEM DMA helpers through patched MEM_B. */
    uint8_t rdram[0x1000] = {};
    rdram[0x100] = 0x10;
    rdram[0x101] = 0x21;
    rdram[0x102] = 0x32;
    rdram[0x103] = 0x43;
    dma_rdram_to_dmem(rdram, 0x200, 0x103, 3); /* inclusive length; address aligns to 8 */
    if (dmem[0x200] != 0x10 || dmem[0x201] != 0x21 ||
        dmem[0x202] != 0x32 || dmem[0x203] != 0x43) {
        return 7;
    }

    dmem[0x210] = 0xA0;
    dmem[0x211] = 0xB1;
    dmem[0x212] = 0xC2;
    dmem[0x213] = 0xD3;
    dma_dmem_to_rdram(rdram, 0x210, 0x107, 3);
    if (rdram[0x100] != 0xA0 || rdram[0x101] != 0xB1 ||
        rdram[0x102] != 0xC2 || rdram[0x103] != 0xD3) {
        return 8;
    }

    return 0;
}

extern "C" int run_opaque_rsp_dma_probe(uint8_t *rdram_token) {
    static const uint8_t expected_read[4] = {0x10, 0x21, 0x32, 0x43};
    static const uint8_t expected_write[4] = {0xA0, 0xB1, 0xC2, 0xD3};

    n64_recomp_memory_handle *handle =
        n64_recomp_memory_from_token(rdram_token);
    if (handle == nullptr) {
        return 1;
    }

    /* Every DMA result must be per-call; preserve this shared sentinel. */
    const n64_segmented_result saved_error = handle->last_error;
    handle->last_error = N64_SEGMENTED_CALLBACK_FAILED;
    const n64_segmented_result sticky_sentinel = handle->last_error;

    const n64_segmented_result read_result =
        n64_recomp_rsp_dma_rdram_to_dmem(rdram_token, 0x300, 0x185, 3);
    if (read_result != N64_SEGMENTED_OK ||
        handle->last_error != sticky_sentinel) {
        handle->last_error = saved_error;
        return 2;
    }
    for (uint32_t i = 0; i < 4; ++i) {
        if (RSP_MEM_BU(i, 0x300) != expected_read[i]) {
            handle->last_error = saved_error;
            return 3;
        }
    }

    for (uint32_t i = 0; i < 4; ++i) {
        RSP_MEM_BU(i, 0x310) = expected_write[i];
    }
    const n64_segmented_result write_result =
        n64_recomp_rsp_dma_dmem_to_rdram(rdram_token, 0x310, 0x187, 3);
    if (write_result != N64_SEGMENTED_OK ||
        handle->last_error != sticky_sentinel) {
        handle->last_error = saved_error;
        return 4;
    }
    for (uint32_t i = 0; i < 4; ++i) {
        const uint32_t guest = UINT32_C(0x80000180) + i;
        uint8_t value = 0;
        if (n64_recomp_try_load_u8(
                rdram_token, n64_segmented_sign_extend(guest), &value) !=
                N64_SEGMENTED_OK ||
            value != expected_write[i]) {
            handle->last_error = saved_error;
            return 5;
        }
    }

    if (n64_recomp_rsp_dma_rdram_to_dmem(
            rdram_token, 0xFFF, 0x180, 1) !=
            N64_SEGMENTED_RANGE_CROSSES_REGION ||
        handle->last_error != sticky_sentinel) {
        handle->last_error = saved_error;
        return 6;
    }

    for (uint32_t i = 0; i < 9; ++i) {
        RSP_MEM_BU(i, 0x400) = UINT8_C(0x5A);
    }
    const n64_segmented_result crossing_read =
        n64_recomp_rsp_dma_rdram_to_dmem(rdram_token, 0x400, 0xFFF, 8);
    if (crossing_read != N64_SEGMENTED_RANGE_CROSSES_REGION ||
        handle->last_error != sticky_sentinel) {
        handle->last_error = saved_error;
        return 7;
    }
    for (uint32_t i = 0; i < 9; ++i) {
        if (RSP_MEM_BU(i, 0x400) != UINT8_C(0x5A)) {
            handle->last_error = saved_error;
            return 8;
        }
    }

    if (n64_recomp_try_store_u8(
            rdram_token,
            n64_segmented_sign_extend(UINT32_C(0x80000FFF)),
            UINT8_C(0x6B)) != N64_SEGMENTED_OK) {
        handle->last_error = saved_error;
        return 9;
    }
    for (uint32_t i = 0; i < 9; ++i) {
        RSP_MEM_BU(i, 0x500) = (uint8_t)(i + 1);
    }
    const n64_segmented_result crossing_write =
        n64_recomp_rsp_dma_dmem_to_rdram(rdram_token, 0x500, 0xFFF, 8);
    uint8_t last_guest_byte = 0;
    if (crossing_write != N64_SEGMENTED_RANGE_CROSSES_REGION ||
        n64_recomp_try_load_u8(
            rdram_token,
            n64_segmented_sign_extend(UINT32_C(0x80000FFF)),
            &last_guest_byte) != N64_SEGMENTED_OK ||
        last_guest_byte != UINT8_C(0x6B) ||
        handle->last_error != sticky_sentinel) {
        handle->last_error = saved_error;
        return 10;
    }

    handle->last_error = saved_error;
    return handle->last_error == saved_error ? 0 : 9;
}

extern "C" int run_opaque_ostask_resolve_probe(uint8_t *rdram_token) {
    constexpr uint64_t task_address = UINT64_C(0xFFFFFFFF80000300);
    OSTask source_task{};
    source_task.t.type = M_GFXTASK;
    source_task.t.ucode_data = INT32_C(0x180);
    source_task.t.ucode = INT32_C(0x240);
    source_task.t.data_ptr = INT32_C(0x360);

    if (n64_recomp_copy_to_guest(
            rdram_token, task_address, &source_task, sizeof(source_task)) !=
        N64_SEGMENTED_OK) {
        return 1;
    }

    OSTask *resolved_task = N64_RECOMP_TO_PTR(OSTask, rdram_token, task_address);
    if (resolved_task == nullptr ||
        resolved_task->t.type != M_GFXTASK ||
        resolved_task->t.ucode_data != INT32_C(0x180) ||
        resolved_task->t.ucode != INT32_C(0x240) ||
        resolved_task->t.data_ptr != INT32_C(0x360)) {
        return 2;
    }

    /* The entire OSTask object must fit; a valid first byte is insufficient. */
    OSTask *crossing_task = N64_RECOMP_TO_PTR(
        OSTask, rdram_token, UINT64_C(0xFFFFFFFF80000FF8));
    if (crossing_task != nullptr ||
        n64_recomp_memory_last_error(rdram_token) !=
            N64_SEGMENTED_RANGE_CROSSES_REGION) {
        return 3;
    }

    n64_recomp_memory_clear_error(rdram_token);
    return n64_recomp_memory_last_error(rdram_token) == N64_SEGMENTED_OK
        ? 0 : 4;
}
