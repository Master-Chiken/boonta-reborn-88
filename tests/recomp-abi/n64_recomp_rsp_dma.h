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
    void *host_source = NULL;
    const n64_segmented_result result = n64_recomp_try_to_host_pointer(
        rdram_token, n64_segmented_sign_extend(guest_address), byte_count,
        N64_SEGMENTED_ACCESS_READ, &host_source);
    if (result != N64_SEGMENTED_OK) {
        return result;
    }

    /*
     * The complete guest span is validated before touching DMEM. The map and
     * backing allocation must remain stable for this synchronous byte loop.
     */
    const uint8_t *source = (const uint8_t *)host_source;
    for (uint32_t i = 0; i < byte_count; ++i) {
        RSP_MEM_BU(i, dmem_address) = source[i];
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
    void *host_destination = NULL;
    const n64_segmented_result result = n64_recomp_try_to_host_pointer(
        rdram_token, n64_segmented_sign_extend(guest_address), byte_count,
        N64_SEGMENTED_ACCESS_WRITE, &host_destination);
    if (result != N64_SEGMENTED_OK) {
        return result;
    }

    /*
     * The complete destination span is validated before the first RDRAM byte
     * is changed. The host pointer is never retained after this call returns.
     */
    uint8_t *destination = (uint8_t *)host_destination;
    for (uint32_t i = 0; i < byte_count; ++i) {
        destination[i] = RSP_MEM_BU(i, dmem_address);
    }
    return N64_SEGMENTED_OK;
}

#endif
