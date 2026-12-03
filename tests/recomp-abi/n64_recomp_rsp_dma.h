#ifndef BOONTA_TESTS_RECOMP_ABI_N64_RECOMP_RSP_DMA_H
#define BOONTA_TESTS_RECOMP_ABI_N64_RECOMP_RSP_DMA_H

/*
 * Reference adapter for moving RSP DMEM bytes through the opaque segmented
 * RDRAM context. This is deliberately separate from upstream rsp.hpp:
 *   - DMEM lane access uses the pinned RSP_MEM_BU accessor supplied by the
 *     caller's target-adapted test header;
 *   - the entire RAM-backed guest span is resolved with the status-returning
 *     n64_recomp_try_to_host_pointer API before either side is modified;
 *   - the resolved backing pointer is used only synchronously inside this
 *     helper; the opaque context token is never treated as a host array;
 *   - a failed preflight leaves the full destination transfer untouched and
 *     never reads or writes the shared legacy last_error.
 *
 * The address alignment, inclusive length and 4 KiB DMEM bounds match the
 * pinned N64ModernRuntime DMA helpers. Runtime integration remains pending.
 */
#include "n64_recomp_memory_api.h"

#ifndef RSP_MEM_BU
#error "Include the target-adapted pinned RSP DMEM accessor before this header"
#endif

static inline n64_segmented_result n64_recomp_rsp_dma_preflight_guest_span(
    uint8_t *rdram_token,
    uint32_t guest_address,
    uint32_t byte_count,
    n64_segmented_access access)
{
    /*
     * A DMA can legitimately span adjacent logical RDRAM/extension backings.
     * Resolve each byte first so the entire operation is known to be RAM-backed
     * before its destination is modified. No resolved pointer escapes.
     */
    for (uint32_t i = 0; i < byte_count; ++i) {
        void *host_byte = NULL;
        const n64_segmented_result result = n64_recomp_try_to_host_pointer(
            rdram_token,
            n64_segmented_sign_extend(guest_address + i),
            1,
            access,
            &host_byte);
        if (result != N64_SEGMENTED_OK) {
            return result;
        }
    }
    return N64_SEGMENTED_OK;
}

static inline n64_segmented_result n64_recomp_rsp_dma_rdram_to_dmem(
    uint8_t *rdram_token,
    uint32_t dmem_address,
    uint32_t dram_address,
    uint32_t inclusive_length)
{
    uint32_t byte_count;
    uint32_t aligned_dram_address;

    if (inclusive_length == UINT32_MAX) {
        return N64_SEGMENTED_INVALID_ARGUMENT;
    }
    byte_count = inclusive_length + 1;
    if (dmem_address > UINT32_C(0x1000) ||
        byte_count > UINT32_C(0x1000) - dmem_address) {
        return N64_SEGMENTED_RANGE_CROSSES_REGION;
    }

    aligned_dram_address = dram_address & UINT32_C(0xFFFFF8);
    const uint32_t guest_address =
        UINT32_C(0x80000000) + aligned_dram_address;
    const n64_segmented_result preflight =
        n64_recomp_rsp_dma_preflight_guest_span(
            rdram_token, guest_address, byte_count, N64_SEGMENTED_ACCESS_READ);
    if (preflight != N64_SEGMENTED_OK) {
        return preflight;
    }

    /*
     * Every guest byte was validated before touching DMEM. With the memory
     * snapshot/backings held stable for this synchronous helper, these reads
     * cannot fail after preflight.
     */
    for (uint32_t i = 0; i < byte_count; ++i) {
        uint8_t value = 0;
        const n64_segmented_result result = n64_recomp_try_load_u8(
            rdram_token, n64_segmented_sign_extend(guest_address + i), &value);
        if (result != N64_SEGMENTED_OK) {
            return result;
        }
        RSP_MEM_BU(i, dmem_address) = value;
    }
    return N64_SEGMENTED_OK;
}

static inline n64_segmented_result n64_recomp_rsp_dma_dmem_to_rdram(
    uint8_t *rdram_token,
    uint32_t dmem_address,
    uint32_t dram_address,
    uint32_t inclusive_length)
{
    uint32_t byte_count;
    uint32_t aligned_dram_address;

    if (inclusive_length == UINT32_MAX) {
        return N64_SEGMENTED_INVALID_ARGUMENT;
    }
    byte_count = inclusive_length + 1;
    if (dmem_address > UINT32_C(0x1000) ||
        byte_count > UINT32_C(0x1000) - dmem_address) {
        return N64_SEGMENTED_RANGE_CROSSES_REGION;
    }

    aligned_dram_address = dram_address & UINT32_C(0xFFFFF8);
    const uint32_t guest_address =
        UINT32_C(0x80000000) + aligned_dram_address;
    const n64_segmented_result preflight =
        n64_recomp_rsp_dma_preflight_guest_span(
            rdram_token, guest_address, byte_count, N64_SEGMENTED_ACCESS_WRITE);
    if (preflight != N64_SEGMENTED_OK) {
        return preflight;
    }

    /*
     * Every destination byte was validated before the first RDRAM write.
     * Re-resolving during the copy keeps the token opaque and uses the same
     * typed byte accessor as the preflight contract.
     */
    for (uint32_t i = 0; i < byte_count; ++i) {
        const n64_segmented_result result = n64_recomp_try_store_u8(
            rdram_token,
            n64_segmented_sign_extend(guest_address + i),
            RSP_MEM_BU(i, dmem_address));
        if (result != N64_SEGMENTED_OK) {
            return result;
        }
    }
    return N64_SEGMENTED_OK;
}

#endif
