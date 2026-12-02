#include "n64_recomp_rsp_execution.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <thread>

enum class fake_rsp_exit_reason : std::uint8_t {
    invalid,
    broke,
    unsupported
};

static_assert(sizeof(fake_rsp_exit_reason) == sizeof(std::uint8_t),
              "Fake RSP exit type should remain a small enum");

struct worker_result {
    n64_recomp_rsp_execution_result<fake_rsp_exit_reason> execution{};
    n64_segmented_result access_result = N64_SEGMENTED_OK;
};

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
    std::uint8_t *token = n64_recomp_memory_token(&handle);
    n64_recomp_memory_handle_init(
        &handle, &memory,
        n64_recomp_rsp_fault_scope::memory_fault_observer, token);
    assert(handle.memory_snapshot_valid);

    /*
     * A normal Broke return without a memory fault is successful completion.
     */
    {
        n64_recomp_rsp_fault_scope scope(token);
        const auto result = scope.finish(
            fake_rsp_exit_reason::broke, fake_rsp_exit_reason::broke);
        assert(result.status == n64_recomp_rsp_execution_status::completed);
        assert(result.memory_result == N64_SEGMENTED_OK);
    }

    /*
     * A checked guest-memory failure followed by Broke must not be mistaken
     * for successful task completion.
     */
    {
        n64_recomp_rsp_fault_scope scope(token);
        std::uint8_t value = UINT8_C(0x5A);
        const n64_segmented_result access = n64_recomp_try_load_u8(
            token, n64_segmented_sign_extend(UINT32_C(0x80000100)), &value);
        assert(access == N64_SEGMENTED_UNMAPPED_ADDRESS);
        assert(value == UINT8_C(0x5A));

        /* The first fault wins even if later ucode paths encounter another. */
        assert(n64_recomp_try_store_u8(
                   token,
                   n64_segmented_sign_extend(UINT32_C(0xB0000000)),
                   UINT8_C(0xA5)) == N64_SEGMENTED_READ_ONLY);

        const auto result = scope.finish(
            fake_rsp_exit_reason::broke, fake_rsp_exit_reason::broke);
        assert(result.status == n64_recomp_rsp_execution_status::memory_fault);
        assert(result.ucode_reason == fake_rsp_exit_reason::broke);
        assert(result.memory_result == N64_SEGMENTED_UNMAPPED_ADDRESS);
        assert(result.guest_address ==
               n64_segmented_sign_extend(UINT32_C(0x80000100)));
        assert(result.width == 1);
        assert(result.access == N64_SEGMENTED_ACCESS_READ);
    }

    /*
     * A ucode error with no memory fault remains a ucode-exit result.
     */
    {
        n64_recomp_rsp_fault_scope scope(token);
        const auto result = scope.finish(
            fake_rsp_exit_reason::unsupported, fake_rsp_exit_reason::broke);
        assert(result.status == n64_recomp_rsp_execution_status::ucode_exit);
        assert(result.ucode_reason == fake_rsp_exit_reason::unsupported);
    }

    /*
     * Two RSP workers may share the same memory handle. Their fault observer
     * callbacks must latch into separate thread-local scopes and preserve the
     * first fault in each task.
     */
    handle.last_error = N64_SEGMENTED_CALLBACK_FAILED;
    const n64_segmented_result shared_error_sentinel = handle.last_error;
    worker_result read_worker;
    worker_result write_worker;

    std::thread read_thread([&] {
        n64_recomp_rsp_fault_scope scope(token);
        std::uint8_t value = 0;
        read_worker.access_result = n64_recomp_try_load_u8(
            token, n64_segmented_sign_extend(UINT32_C(0x80000100)), &value);
        read_worker.execution = scope.finish(
            fake_rsp_exit_reason::broke, fake_rsp_exit_reason::broke);
    });

    std::thread write_thread([&] {
        n64_recomp_rsp_fault_scope scope(token);
        write_worker.access_result = n64_recomp_try_store_u8(
            token, n64_segmented_sign_extend(UINT32_C(0xB0000000)),
            UINT8_C(0xA5));
        write_worker.execution = scope.finish(
            fake_rsp_exit_reason::broke, fake_rsp_exit_reason::broke);
    });

    read_thread.join();
    write_thread.join();

    assert(read_worker.access_result == N64_SEGMENTED_UNMAPPED_ADDRESS);
    assert(read_worker.execution.status ==
           n64_recomp_rsp_execution_status::memory_fault);
    assert(read_worker.execution.memory_result ==
           N64_SEGMENTED_UNMAPPED_ADDRESS);
    assert(read_worker.execution.guest_address ==
           n64_segmented_sign_extend(UINT32_C(0x80000100)));
    assert(read_worker.execution.access == N64_SEGMENTED_ACCESS_READ);

    assert(write_worker.access_result == N64_SEGMENTED_READ_ONLY);
    assert(write_worker.execution.status ==
           n64_recomp_rsp_execution_status::memory_fault);
    assert(write_worker.execution.memory_result == N64_SEGMENTED_READ_ONLY);
    assert(write_worker.execution.guest_address ==
           n64_segmented_sign_extend(UINT32_C(0xB0000000)));
    assert(write_worker.execution.access == N64_SEGMENTED_ACCESS_WRITE);

    assert(handle.last_error == shared_error_sentinel);

    /*
     * A nested scope receives its own fault and restores the outer scope after
     * destruction. Token matching also prevents unrelated handles from being
     * attributed to the active task.
     */
    alignas(16) std::uint8_t other_rdram[0x100]{};
    alignas(16) std::uint8_t other_extended[0x100]{};
    n64_segmented_memory other_memory{};
    n64_recomp_memory_handle other_handle{};
    other_memory.rdram = other_rdram;
    other_memory.rdram_size = sizeof(other_rdram);
    other_memory.extended = other_extended;
    other_memory.extended_size = sizeof(other_extended);
    n64_recomp_memory_handle_init(
        &other_handle, &other_memory,
        n64_recomp_rsp_fault_scope::memory_fault_observer,
        n64_recomp_memory_token(&other_handle));
    std::uint8_t *other_token = n64_recomp_memory_token(&other_handle);

    {
        n64_recomp_rsp_fault_scope outer(token);
        {
            n64_recomp_rsp_fault_scope inner(other_token);
            std::uint8_t value = 0;
            assert(n64_recomp_try_load_u8(
                       other_token,
                       n64_segmented_sign_extend(UINT32_C(0x80000100)),
                       &value) == N64_SEGMENTED_UNMAPPED_ADDRESS);
            const auto inner_result = inner.finish(
                fake_rsp_exit_reason::broke, fake_rsp_exit_reason::broke);
            assert(inner_result.status ==
                   n64_recomp_rsp_execution_status::memory_fault);
        }
        const auto outer_result = outer.finish(
            fake_rsp_exit_reason::broke, fake_rsp_exit_reason::broke);
        assert(outer_result.status == n64_recomp_rsp_execution_status::completed);
    }

    return 0;
}
