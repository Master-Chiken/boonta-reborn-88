#include "n64_recomp_rsp_task_queue_item.hpp"
#include "n64_recomp_memory_api.h"

#include <array>
#include <cassert>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <type_traits>
#include <utility>

/* Field-for-field host mirror of the pinned 32-bit recompiler OSTask ABI. */
struct synthetic_ostask_s {
    std::uint32_t type;
    std::uint32_t flags;
    std::uint32_t ucode_boot;
    std::uint32_t ucode_boot_size;
    std::uint32_t ucode;
    std::uint32_t ucode_size;
    std::uint32_t ucode_data;
    std::uint32_t ucode_data_size;
    std::uint32_t dram_stack;
    std::uint32_t dram_stack_size;
    std::uint32_t output_buff;
    std::uint32_t output_buff_size;
    std::uint32_t data_ptr;
    std::uint32_t data_size;
    std::uint32_t yield_data_ptr;
    std::uint32_t yield_data_size;
};

union synthetic_ostask {
    synthetic_ostask_s t;
    std::int64_t force_structure_alignment;
};

using task_item = n64_recomp_rsp_task_queue_item<synthetic_ostask>;

static_assert(sizeof(synthetic_ostask) == 64, "Pinned OSTask ABI mirror must be 64 bytes");
static_assert(std::is_trivially_copyable<synthetic_ostask>::value,
              "OSTask snapshots must be trivially copyable");
static_assert(std::is_trivially_copyable<task_item>::value,
              "Queue payload must be safe to copy into a concurrent queue");
static_assert(std::is_same<decltype(synthetic_ostask{}.t.ucode_data),
                           std::uint32_t>::value,
              "Task buffer references must remain 32-bit guest addresses");

template <typename Value>
class test_blocking_queue {
public:
    void enqueue(const Value& value)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            queue_.push_back(value);
        }
        ready_.notify_one();
    }

    Value wait_dequeue()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        ready_.wait(lock, [this] { return !queue_.empty(); });
        Value value = std::move(queue_.front());
        queue_.pop_front();
        return value;
    }

private:
    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<Value> queue_;
};

int main()
{
    alignas(16) std::uint8_t rdram[0x1000]{};
    alignas(16) std::uint8_t extended[0x1000]{};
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

    const std::uint32_t ucode_data_guest = UINT32_C(0x80000400);
    const std::array<std::uint8_t, 8> bytes_after_enqueue = {
        UINT8_C(0xA5), UINT8_C(0x5A), UINT8_C(0xC3), UINT8_C(0x3C),
        UINT8_C(0x96), UINT8_C(0x69), UINT8_C(0xF0), UINT8_C(0x0F)
    };
    std::memset(rdram + (ucode_data_guest - UINT32_C(0x80000000)),
                0x11, bytes_after_enqueue.size());

    synthetic_ostask source_task{};
    source_task.t.type = 2; /* Audio task in the pinned libultra ABI. */
    source_task.t.flags = UINT32_C(0x12345678);
    source_task.t.ucode = UINT32_C(0x80000100);
    source_task.t.ucode_data = ucode_data_guest;
    source_task.t.ucode_data_size = 8;
    source_task.t.data_ptr = UINT32_C(0x80000600);
    source_task.t.data_size = 0x40;

    test_blocking_queue<task_item> queue;
    queue.enqueue(task_item::make_task(source_task));

    /*
     * The producer returns and reuses both the original task record and the
     * source buffer before the asynchronous consumer starts. The queued task
     * header must remain intact, while buffer contents are resolved at consume
     * time through the guest address and memory context.
     */
    std::memset(&source_task, 0xCC, sizeof(source_task));
    std::memcpy(rdram + (ucode_data_guest - UINT32_C(0x80000000)),
                bytes_after_enqueue.data(), bytes_after_enqueue.size());
    queue.enqueue(task_item::make_stop());

    bool task_header_preserved = false;
    bool guest_buffer_resolved_at_consume = false;
    bool stop_sentinel_preserved = false;

    std::thread worker([&] {
        const task_item queued = queue.wait_dequeue();
        if (queued.has_task() && !queued.is_stop()) {
            const synthetic_ostask_s& task = queued.task.t;
            task_header_preserved =
                task.type == 2 &&
                task.flags == UINT32_C(0x12345678) &&
                task.ucode == UINT32_C(0x80000100) &&
                task.ucode_data == ucode_data_guest &&
                task.ucode_data_size == 8 &&
                task.data_ptr == UINT32_C(0x80000600) &&
                task.data_size == 0x40;

            std::array<std::uint8_t, 8> consumed_bytes{};
            const n64_segmented_result result = n64_recomp_try_copy_from_guest(
                token,
                n64_segmented_sign_extend(ucode_data_guest),
                consumed_bytes.data(),
                consumed_bytes.size());
            guest_buffer_resolved_at_consume =
                result == N64_SEGMENTED_OK &&
                consumed_bytes == bytes_after_enqueue;
        }

        const task_item stop = queue.wait_dequeue();
        stop_sentinel_preserved = stop.is_stop() && !stop.has_task();
    });

    worker.join();

    assert(task_header_preserved);
    assert(guest_buffer_resolved_at_consume);
    assert(stop_sentinel_preserved);
    assert(n64_recomp_memory_last_error(token) == N64_SEGMENTED_OK);
    return 0;
}
