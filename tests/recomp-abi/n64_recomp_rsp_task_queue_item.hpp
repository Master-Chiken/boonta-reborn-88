#ifndef BOONTA_TESTS_RECOMP_ABI_N64_RECOMP_RSP_TASK_QUEUE_ITEM_HPP
#define BOONTA_TESTS_RECOMP_ABI_N64_RECOMP_RSP_TASK_QUEUE_ITEM_HPP

/*
 * Reference queue payload for an asynchronous RSP worker.
 *
 * The task record is copied into the queue item by value. Its fields remain
 * guest virtual addresses (for example ucode_data and data_ptr), not retained
 * host pointers into guest RDRAM. The worker must resolve/copy those ranges
 * through its memory context when it consumes the item.
 *
 * This header is a clean-room integration seam. It does not patch the pinned
 * N64ModernRuntime queue or establish the lifetime of the referenced guest
 * buffers.
 */
#include <cstdint>
#include <type_traits>

template <typename Task>
struct n64_recomp_rsp_task_queue_item {
    static_assert(
        std::is_trivially_copyable<Task>::value,
        "An RSP task queue payload must be a trivially copyable task record");

    enum class kind : std::uint8_t {
        task,
        stop
    };

    kind item_kind;
    Task task;

    static n64_recomp_rsp_task_queue_item make_task(const Task& source) noexcept
    {
        n64_recomp_rsp_task_queue_item item{};
        item.item_kind = kind::task;
        item.task = source;
        return item;
    }

    static n64_recomp_rsp_task_queue_item make_stop() noexcept
    {
        n64_recomp_rsp_task_queue_item item{};
        item.item_kind = kind::stop;
        return item;
    }

    bool has_task() const noexcept
    {
        return item_kind == kind::task;
    }

    bool is_stop() const noexcept
    {
        return item_kind == kind::stop;
    }
};

#endif
