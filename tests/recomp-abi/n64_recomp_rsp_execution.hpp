#ifndef BOONTA_TESTS_RECOMP_ABI_N64_RECOMP_RSP_EXECUTION_HPP
#define BOONTA_TESTS_RECOMP_ABI_N64_RECOMP_RSP_EXECUTION_HPP

/*
 * Clean-room RSP worker fault boundary.
 *
 * The pinned RSP ucode ABI returns RspExitReason::Broke for normal completion.
 * A generated memory helper can fail and return from ucode early, however,
 * which may also surface as Broke. This scope records the first checked-memory
 * fault on the current native thread and gives it precedence over the ucode
 * exit reason. It never mutates the shared memory handle's last_error field.
 *
 * Install memory_fault_observer with fault_context equal to the opaque token
 * used by this worker. Scope nesting is supported; callbacks are routed to
 * the innermost active scope on the calling native thread.
 */
#include "n64_recomp_memory_api.h"

#include <cstddef>
#include <cstdint>
#include <utility>

enum class n64_recomp_rsp_execution_status : std::uint8_t {
    completed,
    ucode_exit,
    memory_fault
};

template <typename ExitReason>
struct n64_recomp_rsp_execution_result {
    n64_recomp_rsp_execution_status status;
    ExitReason ucode_reason;
    n64_segmented_result memory_result;
    std::uint64_t guest_address;
    std::size_t width;
    n64_segmented_access access;
};

class n64_recomp_rsp_fault_scope {
public:
    explicit n64_recomp_rsp_fault_scope(const std::uint8_t *token) noexcept
        : token_(token),
          previous_(active_scope_),
          faulted_(false),
          memory_result_(N64_SEGMENTED_OK),
          guest_address_(0),
          width_(0),
          access_(N64_SEGMENTED_ACCESS_READ)
    {
        active_scope_ = this;
    }

    n64_recomp_rsp_fault_scope(const n64_recomp_rsp_fault_scope &) = delete;
    n64_recomp_rsp_fault_scope &operator=(const n64_recomp_rsp_fault_scope &) = delete;

    ~n64_recomp_rsp_fault_scope()
    {
        if (active_scope_ == this) {
            active_scope_ = previous_;
        }
    }

    static void memory_fault_observer(
        void *context,
        n64_segmented_result result,
        std::uint64_t guest_address,
        std::size_t width,
        n64_segmented_access access) noexcept
    {
        n64_recomp_rsp_fault_scope *scope = active_scope_;
        if (scope == nullptr || context != static_cast<const void *>(scope->token_) || scope->faulted_) {
            return;
        }

        scope->faulted_ = true;
        scope->memory_result_ = result;
        scope->guest_address_ = guest_address;
        scope->width_ = width;
        scope->access_ = access;
    }

    template <typename ExitReason>
    n64_recomp_rsp_execution_result<ExitReason> finish(
        ExitReason ucode_reason,
        ExitReason normal_completion_reason) const noexcept
    {
        n64_recomp_rsp_execution_result<ExitReason> result{};
        result.ucode_reason = ucode_reason;
        result.memory_result = N64_SEGMENTED_OK;
        result.guest_address = 0;
        result.width = 0;
        result.access = N64_SEGMENTED_ACCESS_READ;

        /*
         * Memory failure has precedence even when the ucode returned the
         * ordinary Broke value after aborting its current generated function.
         */
        if (faulted_) {
            result.status = n64_recomp_rsp_execution_status::memory_fault;
            result.memory_result = memory_result_;
            result.guest_address = guest_address_;
            result.width = width_;
            result.access = access_;
        } else if (ucode_reason == normal_completion_reason) {
            result.status = n64_recomp_rsp_execution_status::completed;
        } else {
            result.status = n64_recomp_rsp_execution_status::ucode_exit;
        }
        return result;
    }

private:
    inline static thread_local n64_recomp_rsp_fault_scope *active_scope_ = nullptr;

    const std::uint8_t *token_;
    n64_recomp_rsp_fault_scope *previous_;
    bool faulted_;
    n64_segmented_result memory_result_;
    std::uint64_t guest_address_;
    std::size_t width_;
    n64_segmented_access access_;
};


/*
 * Execute one RSP ucode callback under a fault scope and classify its return.
 * This wrapper makes it harder for a worker integration to forget the
 * per-task observer frame or the post-ucode fault check.
 */
template <typename UcodeCallable>
auto n64_recomp_rsp_execute_with_fault_scope(
    const std::uint8_t *token,
    UcodeCallable &&ucode_callable,
    decltype(std::forward<UcodeCallable>(ucode_callable)()) normal_completion_reason)
    -> n64_recomp_rsp_execution_result<
        decltype(std::forward<UcodeCallable>(ucode_callable)())>
{
    using ExitReason =
        decltype(std::forward<UcodeCallable>(ucode_callable)());

    n64_recomp_rsp_fault_scope scope(token);
    const ExitReason ucode_reason =
        std::forward<UcodeCallable>(ucode_callable)();
    return scope.finish(ucode_reason, normal_completion_reason);
}

#endif
