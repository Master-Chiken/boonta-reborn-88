#include <cstddef>
#include <cstdint>

static std::uint8_t test_dmem[0x1000];
#define RSP_MEM_BU(offset, address) \
    (test_dmem[(static_cast<std::uint32_t>(offset) + \
                static_cast<std::uint32_t>(address)) & UINT32_C(0x0FFF)])

#include "n64_recomp_rsp_dma.h"

#include <array>
#include <cassert>
#include <vector>
static_assert(sizeof(test_dmem) == 0x1000, "RSP DMEM must be 4 KiB");

int main()
{
    alignas(16) std::uint8_t rdram[0x100]{};
    alignas(16) std::uint8_t extended[0x100]{};
    n64_segmented_memory memory{};
    n64_recomp_memory_handle handle{};

    memory.rdram = rdram;
    memory.rdram_size = sizeof(rdram);
    memory.extended = extended;
    memory.extended_size = sizeof(extended);
    assert(n64_segmented_memory_validate(&memory) == N64_SEGMENTED_OK);
    n64_recomp_memory_handle_init(&handle, &memory, nullptr, nullptr);
    assert(handle.memory_snapshot_valid);
    std::uint8_t* token = n64_recomp_memory_token(&handle);

    rdram[8] = UINT8_C(0x10);
    rdram[9] = UINT8_C(0x21);
    rdram[10] = UINT8_C(0x32);
    rdram[11] = UINT8_C(0x43);

    handle.last_error = N64_SEGMENTED_CALLBACK_FAILED;
    const n64_segmented_result sticky = handle.last_error;

    assert(n64_recomp_rsp_dma_rdram_to_dmem(token, 0x100, 0x0B, 3) ==
           N64_SEGMENTED_OK);
    const std::array<std::uint8_t, 4> expected_read = {
        UINT8_C(0x10), UINT8_C(0x21), UINT8_C(0x32), UINT8_C(0x43)
    };
    for (std::size_t i = 0; i < expected_read.size(); ++i) {
        assert(RSP_MEM_BU(i, 0x100) == expected_read[i]);
    }
    assert(handle.last_error == sticky);

    const std::array<std::uint8_t, 4> expected_write = {
        UINT8_C(0xA0), UINT8_C(0xB1), UINT8_C(0xC2), UINT8_C(0xD3)
    };
    for (std::size_t i = 0; i < expected_write.size(); ++i) {
        RSP_MEM_BU(i, 0x110) = expected_write[i];
    }
    assert(n64_recomp_rsp_dma_dmem_to_rdram(token, 0x110, 0x0F, 3) ==
           N64_SEGMENTED_OK);
    for (std::size_t i = 0; i < expected_write.size(); ++i) {
        assert(rdram[8 + i] == expected_write[i]);
    }
    assert(handle.last_error == sticky);

    assert(n64_recomp_rsp_dma_rdram_to_dmem(token, 0xFFF, 0, 1) ==
           N64_SEGMENTED_RANGE_CROSSES_REGION);
    assert(handle.last_error == sticky);

    for (std::uint32_t i = 0; i < 9; ++i) {
        RSP_MEM_BU(i, 0x200) = UINT8_C(0x5A);
    }
    const n64_segmented_result read_failure =
        n64_recomp_rsp_dma_rdram_to_dmem(token, 0x200, 0xFF, 8);
    assert(read_failure == N64_SEGMENTED_UNMAPPED_ADDRESS);
    for (std::uint32_t i = 0; i < 9; ++i) {
        assert(RSP_MEM_BU(i, 0x200) == UINT8_C(0x5A));
    }
    assert(handle.last_error == sticky);

    const uint64_t last_guest_byte =
        n64_segmented_sign_extend(UINT32_C(0x800000FF));
    assert(n64_recomp_try_store_u8(token, last_guest_byte, UINT8_C(0x6B)) ==
           N64_SEGMENTED_OK);
    for (std::uint32_t i = 0; i < 9; ++i) {
        RSP_MEM_BU(i, 0x300) = static_cast<std::uint8_t>(i + 1);
    }
    const n64_segmented_result write_failure =
        n64_recomp_rsp_dma_dmem_to_rdram(token, 0x300, 0xFF, 8);
    assert(write_failure == N64_SEGMENTED_UNMAPPED_ADDRESS);
    std::uint8_t last_byte = 0;
    assert(n64_recomp_try_load_u8(token, last_guest_byte, &last_byte) ==
           N64_SEGMENTED_OK);
    assert(last_byte == UINT8_C(0x6B));
    assert(handle.last_error == sticky);

    assert(n64_recomp_rsp_dma_rdram_to_dmem(
               token, 0, 0, UINT32_MAX) == N64_SEGMENTED_INVALID_ARGUMENT);
    assert(handle.last_error == sticky);

    /*
     * A valid logical DMA may cross from the 8 MiB RDRAM backing into the
     * adjacent extended window, whose host storage is a separate allocation.
     */
    std::vector<std::uint8_t> full_rdram(N64_SEGMENTED_RDRAM_SIZE, 0);
    std::array<std::uint8_t, 16> full_extended{};
    n64_segmented_memory extended_memory{};
    n64_recomp_memory_handle extended_handle{};
    extended_memory.rdram = full_rdram.data();
    extended_memory.rdram_size = full_rdram.size();
    extended_memory.extended = full_extended.data();
    extended_memory.extended_size = full_extended.size();
    assert(n64_segmented_memory_validate(&extended_memory) == N64_SEGMENTED_OK);
    n64_recomp_memory_handle_init(
        &extended_handle, &extended_memory, nullptr, nullptr);
    assert(extended_handle.memory_snapshot_valid);
    std::uint8_t *extended_token =
        n64_recomp_memory_token(&extended_handle);

    std::array<std::uint8_t, 12> boundary_expected_read{};
    for (std::size_t i = 0; i < 8; ++i) {
        full_rdram[N64_SEGMENTED_RDRAM_SIZE - 8 + i] =
            static_cast<std::uint8_t>(UINT8_C(0x10) + i);
        boundary_expected_read[i] = static_cast<std::uint8_t>(UINT8_C(0x10) + i);
    }
    for (std::size_t i = 0; i < 4; ++i) {
        full_extended[i] = static_cast<std::uint8_t>(UINT8_C(0x20) + i);
        boundary_expected_read[8 + i] =
            static_cast<std::uint8_t>(UINT8_C(0x20) + i);
    }

    extended_handle.last_error = N64_SEGMENTED_CALLBACK_FAILED;
    const n64_segmented_result extended_sticky = extended_handle.last_error;
    assert(n64_recomp_rsp_dma_rdram_to_dmem(
               extended_token, 0x400, UINT32_C(0x007FFFFB), 11) ==
           N64_SEGMENTED_OK);
    for (std::size_t i = 0; i < boundary_expected_read.size(); ++i) {
        assert(RSP_MEM_BU(i, 0x400) == boundary_expected_read[i]);
    }
    assert(extended_handle.last_error == extended_sticky);

    for (std::size_t i = 0; i < 12; ++i) {
        RSP_MEM_BU(i, 0x420) = static_cast<std::uint8_t>(UINT8_C(0xA0) + i);
    }
    assert(n64_recomp_rsp_dma_dmem_to_rdram(
               extended_token, 0x420, UINT32_C(0x007FFFFF), 11) ==
           N64_SEGMENTED_OK);
    for (std::size_t i = 0; i < 8; ++i) {
        assert(full_rdram[N64_SEGMENTED_RDRAM_SIZE - 8 + i] ==
               static_cast<std::uint8_t>(UINT8_C(0xA0) + i));
    }
    for (std::size_t i = 0; i < 4; ++i) {
        assert(full_extended[i] ==
               static_cast<std::uint8_t>(UINT8_C(0xA8) + i));
    }
    assert(extended_handle.last_error == extended_sticky);

    return 0;
}
