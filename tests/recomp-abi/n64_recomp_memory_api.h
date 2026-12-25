#ifndef BOONTA_TESTS_RECOMP_ABI_N64_RECOMP_MEMORY_API_H
#define BOONTA_TESTS_RECOMP_ABI_N64_RECOMP_MEMORY_API_H

/*
 * Experimental C-compatible bridge from N64Recomp's historical uint8_t*
 * "rdram" argument to the segmented memory reference model.
 *
 * The pointer passed to generated functions is an opaque context token. It is
 * not a host pointer to a contiguous guest RAM image. Use read/write helpers
 * for scalar accesses and the RAM-only conversion for libultra TO_PTR.
 *
 * This file is a clean-room integration prototype. It is not patched into
 * upstream N64Recomp or N64ModernRuntime.
 */

#include "n64_segmented_memory.h"

#include <string.h>

typedef struct n64_recomp_memory_handle n64_recomp_memory_handle;

typedef void (*n64_recomp_memory_fault_fn)(
    void *context,
    n64_segmented_result result,
    uint64_t guest_address,
    size_t width,
    n64_segmented_access access);

/*
 * Thread-safety boundary:
 *
 * This adapter has no internal locks. After initialization, the validated map
 * descriptor must remain immutable and all backing buffers, callback state,
 * and observer state must remain alive. Concurrent checked try_* calls can be
 * used only when their backing-memory accesses do not conflict (or the caller
 * supplies synchronization), and every callback they may invoke is safe for
 * concurrent entry or externally serialized. Fault observers are callbacks
 * too, and have the same requirement.
 *
 * The legacy value-returning helpers and last_error/clear_error interface
 * mutate or inspect one shared non-atomic error slot. Do not mix them with
 * concurrent access. Do not reinitialize or remap a handle while it is in use.
 * A returned host pointer does not carry a lock or lifetime lease; callers
 * must keep its backing allocation alive and synchronize later raw accesses.
 */
struct n64_recomp_memory_handle {
    /* Keep the caller's source pointer for diagnostics/invalid-map fallback. */
    n64_segmented_memory *memory;
    /*
     * Validated copy used by guest accesses after initialization. The caller's
     * source map may be changed or go out of scope without changing the map
     * behind this handle; reinitialize the handle to publish a new map.
     */
    n64_segmented_memory memory_snapshot;
    int memory_snapshot_valid;
    n64_segmented_result last_error;
    n64_recomp_memory_fault_fn fault;
    void *fault_context;
};

static inline void n64_recomp_memory_handle_init(
    n64_recomp_memory_handle *handle,
    n64_segmented_memory *memory,
    n64_recomp_memory_fault_fn fault,
    void *fault_context)
{
    n64_segmented_result validation = N64_SEGMENTED_INVALID_ARGUMENT;

    if (handle == NULL) return;
    handle->memory = memory;
    handle->memory_snapshot_valid = 0;
    handle->last_error = N64_SEGMENTED_INVALID_ARGUMENT;
    handle->fault = fault;
    handle->fault_context = fault_context;

    if (memory != NULL) {
        validation = n64_segmented_memory_validate(memory);
        if (validation == N64_SEGMENTED_OK) {
            handle->memory_snapshot = *memory;
            handle->memory_snapshot_valid = 1;
            handle->memory = NULL; /* The validated snapshot now owns the map. */
        }
    }
    handle->last_error = validation;
}

static inline const n64_segmented_memory *n64_recomp_memory_map(
    const n64_recomp_memory_handle *handle)
{
    if (handle == NULL) return NULL;
    if (handle->memory_snapshot_valid) return &handle->memory_snapshot;
    return handle->memory;
}

/* Validated handles skip full-map validation but retain per-access resolution. */
static inline n64_segmented_result n64_recomp_memory_read(
    n64_recomp_memory_handle *handle,
    uint64_t address,
    size_t width,
    uint64_t *value)
{
    const n64_segmented_memory *memory = n64_recomp_memory_map(handle);
    if (memory == NULL) return N64_SEGMENTED_INVALID_ARGUMENT;
    return handle->memory_snapshot_valid
        ? n64_segmented_read_validated(memory, address, width, value)
        : n64_segmented_read(memory, address, width, value);
}

static inline n64_segmented_result n64_recomp_memory_write(
    n64_recomp_memory_handle *handle,
    uint64_t address,
    size_t width,
    uint64_t value)
{
    const n64_segmented_memory *memory = n64_recomp_memory_map(handle);
    if (memory == NULL) return N64_SEGMENTED_INVALID_ARGUMENT;
    return handle->memory_snapshot_valid
        ? n64_segmented_write_validated(memory, address, width, value)
        : n64_segmented_write(memory, address, width, value);
}

static inline n64_segmented_result n64_recomp_memory_host_pointer(
    n64_recomp_memory_handle *handle,
    uint64_t address,
    size_t length,
    n64_segmented_access access,
    uint8_t **host_pointer)
{
    const n64_segmented_memory *memory = n64_recomp_memory_map(handle);
    if (memory == NULL) return N64_SEGMENTED_INVALID_ARGUMENT;
    return handle->memory_snapshot_valid
        ? n64_segmented_host_pointer_for_guest_validated(
              memory, address, length, access, host_pointer)
        : n64_segmented_host_pointer_for_guest(
              memory, address, length, access, host_pointer);
}

static inline uint8_t *n64_recomp_memory_token(n64_recomp_memory_handle *handle)
{
    /* The generated ABI still says uint8_t*, but the value is opaque. */
    return (uint8_t *)(void *)handle;
}

static inline n64_recomp_memory_handle *n64_recomp_memory_from_token(
    const uint8_t *token)
{
    return (n64_recomp_memory_handle *)(void *)token;
}

static inline void n64_recomp_memory_record_fault(
    n64_recomp_memory_handle *handle,
    n64_segmented_result result,
    uint64_t guest_address,
    size_t width,
    n64_segmented_access access)
{
    if (handle == NULL) return;
    handle->last_error = result;
    if (handle->fault != NULL) {
        handle->fault(handle->fault_context, result, guest_address, width, access);
    }
}

/*
 * Report a fault without touching the legacy shared last_error slot.
 * Status-returning production callers receive the error directly from the
 * operation; this avoids introducing a data race on last_error when separate
 * guest threads access the same memory context concurrently.
 */
static inline void n64_recomp_memory_notify_fault(
    n64_recomp_memory_handle *handle,
    n64_segmented_result result,
    uint64_t guest_address,
    size_t width,
    n64_segmented_access access)
{
    if (handle != NULL && handle->fault != NULL) {
        handle->fault(handle->fault_context, result, guest_address, width, access);
    }
}

static inline n64_segmented_result n64_recomp_memory_last_error(
    const uint8_t *token)
{
    n64_recomp_memory_handle *handle = n64_recomp_memory_from_token(token);
    return handle == NULL ? N64_SEGMENTED_INVALID_ARGUMENT : handle->last_error;
}

static inline void n64_recomp_memory_clear_error(uint8_t *token)
{
    n64_recomp_memory_handle *handle = n64_recomp_memory_from_token(token);
    if (handle != NULL) handle->last_error = N64_SEGMENTED_OK;
}

/*
 * Status-returning read API for future generated-code integration.
 *
 * Unlike the legacy value-returning helpers below, this contract distinguishes
 * a legitimate zero loaded from guest RAM from a failed access. The output is
 * only modified after a successful access. Generated code must branch to its
 * memory-fault path whenever the returned status is not N64_SEGMENTED_OK.
 */
static inline n64_segmented_result n64_recomp_try_load(
    uint8_t *token,
    uint64_t guest_address,
    size_t width,
    uint64_t *output)
{
    n64_recomp_memory_handle *handle = n64_recomp_memory_from_token(token);
    uint64_t value = 0;
    n64_segmented_result result;

    if (handle == NULL || n64_recomp_memory_map(handle) == NULL || output == NULL) {
        result = N64_SEGMENTED_INVALID_ARGUMENT;
    } else {
        result = n64_recomp_memory_read(
            handle, guest_address, width, &value);
    }

    if (result != N64_SEGMENTED_OK) {
        n64_recomp_memory_notify_fault(
            handle, result, guest_address, width, N64_SEGMENTED_ACCESS_READ);
        return result;
    }

    *output = value;
    /* No shared sticky error write: the return value is the per-call status. */
    return N64_SEGMENTED_OK;
}

static inline n64_segmented_result n64_recomp_try_load_u8(
    uint8_t *token, uint64_t address, uint8_t *output)
{
    if (output == NULL) {
        return n64_recomp_try_load(token, address, 1, NULL);
    }
    uint64_t value;
    n64_segmented_result result =
        n64_recomp_try_load(token, address, 1, &value);
    if (result == N64_SEGMENTED_OK) *output = (uint8_t)value;
    return result;
}

static inline n64_segmented_result n64_recomp_try_load_u16(
    uint8_t *token, uint64_t address, uint16_t *output)
{
    if (output == NULL) {
        return n64_recomp_try_load(token, address, 2, NULL);
    }
    uint64_t value;
    n64_segmented_result result =
        n64_recomp_try_load(token, address, 2, &value);
    if (result == N64_SEGMENTED_OK) *output = (uint16_t)value;
    return result;
}

static inline n64_segmented_result n64_recomp_try_load_u32(
    uint8_t *token, uint64_t address, uint32_t *output)
{
    if (output == NULL) {
        return n64_recomp_try_load(token, address, 4, NULL);
    }
    uint64_t value;
    n64_segmented_result result =
        n64_recomp_try_load(token, address, 4, &value);
    if (result == N64_SEGMENTED_OK) *output = (uint32_t)value;
    return result;
}

static inline n64_segmented_result n64_recomp_try_load_u64(
    uint8_t *token, uint64_t address, uint64_t *output)
{
    return n64_recomp_try_load(token, address, 8, output);
}

static inline n64_segmented_result n64_recomp_try_load_s8(
    uint8_t *token, uint64_t address, int8_t *output)
{
    if (output == NULL) {
        return n64_recomp_try_load(token, address, 1, NULL);
    }
    uint64_t value;
    n64_segmented_result result =
        n64_recomp_try_load(token, address, 1, &value);
    if (result == N64_SEGMENTED_OK) *output = (int8_t)value;
    return result;
}

static inline n64_segmented_result n64_recomp_try_load_s16(
    uint8_t *token, uint64_t address, int16_t *output)
{
    if (output == NULL) {
        return n64_recomp_try_load(token, address, 2, NULL);
    }
    uint64_t value;
    n64_segmented_result result =
        n64_recomp_try_load(token, address, 2, &value);
    if (result == N64_SEGMENTED_OK) *output = (int16_t)value;
    return result;
}

static inline n64_segmented_result n64_recomp_try_load_s32(
    uint8_t *token, uint64_t address, int32_t *output)
{
    if (output == NULL) {
        return n64_recomp_try_load(token, address, 4, NULL);
    }
    uint64_t value;
    n64_segmented_result result =
        n64_recomp_try_load(token, address, 4, &value);
    if (result == N64_SEGMENTED_OK) *output = (int32_t)value;
    return result;
}

static inline n64_segmented_result n64_recomp_try_load_s64(
    uint8_t *token, uint64_t address, int64_t *output)
{
    if (output == NULL) {
        return n64_recomp_try_load(token, address, 8, NULL);
    }
    uint64_t value;
    n64_segmented_result result =
        n64_recomp_try_load(token, address, 8, &value);
    if (result == N64_SEGMENTED_OK) *output = (int64_t)value;
    return result;
}

/*
 * Status-returning stores mirror n64_recomp_try_load(): they do not touch the
 * legacy shared last_error slot. Generated code must consume the result before
 * proceeding to the next guest instruction.
 */
static inline n64_segmented_result n64_recomp_try_store(
    uint8_t *token,
    uint64_t guest_address,
    size_t width,
    uint64_t value)
{
    n64_recomp_memory_handle *handle = n64_recomp_memory_from_token(token);
    n64_segmented_result result;

    if (handle == NULL || n64_recomp_memory_map(handle) == NULL) {
        result = N64_SEGMENTED_INVALID_ARGUMENT;
    } else {
        result = n64_recomp_memory_write(
            handle, guest_address, width, value);
    }

    if (result != N64_SEGMENTED_OK) {
        n64_recomp_memory_notify_fault(
            handle, result, guest_address, width, N64_SEGMENTED_ACCESS_WRITE);
    }
    return result;
}

static inline n64_segmented_result n64_recomp_try_store_u8(
    uint8_t *token, uint64_t address, uint8_t value)
{
    return n64_recomp_try_store(token, address, 1, value);
}

static inline n64_segmented_result n64_recomp_try_store_u16(
    uint8_t *token, uint64_t address, uint16_t value)
{
    return n64_recomp_try_store(token, address, 2, value);
}

static inline n64_segmented_result n64_recomp_try_store_u32(
    uint8_t *token, uint64_t address, uint32_t value)
{
    return n64_recomp_try_store(token, address, 4, value);
}

static inline n64_segmented_result n64_recomp_try_store_u64(
    uint8_t *token, uint64_t address, uint64_t value)
{
    return n64_recomp_try_store(token, address, 8, value);
}

/*
 * Legacy convenience reads below keep the original value-returning probe
 * interface. They set last_error and return zero on failure; generated
 * production code must use n64_recomp_try_load() instead.
 */
static inline uint64_t n64_recomp_load_unsigned(
    uint8_t *token, uint64_t guest_address, size_t width)
{
    n64_recomp_memory_handle *handle = n64_recomp_memory_from_token(token);
    uint64_t value = 0;
    n64_segmented_result result;

    if (handle == NULL || n64_recomp_memory_map(handle) == NULL) {
        n64_recomp_memory_record_fault(
            handle, N64_SEGMENTED_INVALID_ARGUMENT, guest_address, width,
            N64_SEGMENTED_ACCESS_READ);
        return 0;
    }

    result = n64_recomp_memory_read(handle, guest_address, width, &value);
    if (result != N64_SEGMENTED_OK) {
        n64_recomp_memory_record_fault(
            handle, result, guest_address, width, N64_SEGMENTED_ACCESS_READ);
        return 0;
    }

    handle->last_error = N64_SEGMENTED_OK;
    return value;
}

static inline uint64_t n64_recomp_load_s8(uint8_t *token, uint64_t address)
{
    return (uint64_t)(int64_t)(int8_t)n64_recomp_load_unsigned(token, address, 1);
}

static inline uint64_t n64_recomp_load_u8(uint8_t *token, uint64_t address)
{
    return n64_recomp_load_unsigned(token, address, 1);
}

static inline uint64_t n64_recomp_load_s16(uint8_t *token, uint64_t address)
{
    return (uint64_t)(int64_t)(int16_t)n64_recomp_load_unsigned(token, address, 2);
}

static inline uint64_t n64_recomp_load_u16(uint8_t *token, uint64_t address)
{
    return n64_recomp_load_unsigned(token, address, 2);
}

static inline uint64_t n64_recomp_load_s32(uint8_t *token, uint64_t address)
{
    return (uint64_t)(int64_t)(int32_t)n64_recomp_load_unsigned(token, address, 4);
}

static inline uint64_t n64_recomp_load_u32(uint8_t *token, uint64_t address)
{
    return n64_recomp_load_unsigned(token, address, 4);
}

static inline uint64_t n64_recomp_load_u64(uint8_t *token, uint64_t address)
{
    return n64_recomp_load_unsigned(token, address, 8);
}

static inline n64_segmented_result n64_recomp_store(
    uint8_t *token, uint64_t guest_address, size_t width, uint64_t value)
{
    n64_recomp_memory_handle *handle = n64_recomp_memory_from_token(token);
    n64_segmented_result result;

    if (handle == NULL || n64_recomp_memory_map(handle) == NULL) {
        result = N64_SEGMENTED_INVALID_ARGUMENT;
    } else {
        result = n64_recomp_memory_write(handle, guest_address, width, value);
    }

    if (result != N64_SEGMENTED_OK) {
        n64_recomp_memory_record_fault(
            handle, result, guest_address, width, N64_SEGMENTED_ACCESS_WRITE);
    } else if (handle != NULL) {
        handle->last_error = N64_SEGMENTED_OK;
    }
    return result;
}

static inline n64_segmented_result n64_recomp_store_u8(
    uint8_t *token, uint64_t address, uint8_t value)
{
    return n64_recomp_store(token, address, 1, value);
}

static inline n64_segmented_result n64_recomp_store_u16(
    uint8_t *token, uint64_t address, uint16_t value)
{
    return n64_recomp_store(token, address, 2, value);
}

static inline n64_segmented_result n64_recomp_store_u32(
    uint8_t *token, uint64_t address, uint32_t value)
{
    return n64_recomp_store(token, address, 4, value);
}

static inline n64_segmented_result n64_recomp_store_u64(
    uint8_t *token, uint64_t address, uint64_t value)
{
    return n64_recomp_store(token, address, 8, value);
}

/*
 * Copy raw guest bytes through a checked, RAM-only span. The guest range must
 * fit in one backing region; callers that cross a region boundary must split
 * the request deliberately. This preserves the guest byte sequence rather
 * than converting it to a host numeric integer.
 */
static inline n64_segmented_result n64_recomp_copy_from_guest(
    uint8_t *token,
    uint64_t guest_address,
    void *destination,
    size_t length)
{
    n64_recomp_memory_handle *handle = n64_recomp_memory_from_token(token);
    uint8_t *source = NULL;
    n64_segmented_result result;

    if (handle == NULL || n64_recomp_memory_map(handle) == NULL ||
        destination == NULL || length == 0) {
        result = N64_SEGMENTED_INVALID_ARGUMENT;
    } else {
        result = n64_recomp_memory_host_pointer(
            handle, guest_address, length,
            N64_SEGMENTED_ACCESS_READ, &source);
    }

    if (result != N64_SEGMENTED_OK) {
        n64_recomp_memory_record_fault(
            handle, result, guest_address, length, N64_SEGMENTED_ACCESS_READ);
        return result;
    }

    memmove(destination, source, length);
    handle->last_error = N64_SEGMENTED_OK;
    return N64_SEGMENTED_OK;
}

static inline n64_segmented_result n64_recomp_copy_to_guest(
    uint8_t *token,
    uint64_t guest_address,
    const void *source,
    size_t length)
{
    n64_recomp_memory_handle *handle = n64_recomp_memory_from_token(token);
    uint8_t *destination = NULL;
    n64_segmented_result result;

    if (handle == NULL || n64_recomp_memory_map(handle) == NULL ||
        source == NULL || length == 0) {
        result = N64_SEGMENTED_INVALID_ARGUMENT;
    } else {
        result = n64_recomp_memory_host_pointer(
            handle, guest_address, length,
            N64_SEGMENTED_ACCESS_WRITE, &destination);
    }

    if (result != N64_SEGMENTED_OK) {
        n64_recomp_memory_record_fault(
            handle, result, guest_address, length, N64_SEGMENTED_ACCESS_WRITE);
        return result;
    }

    memmove(destination, source, length);
    handle->last_error = N64_SEGMENTED_OK;
    return N64_SEGMENTED_OK;
}

/*
 * Status-returning raw-span copies for callers that may share a memory handle
 * across guest threads. These functions return each access result directly
 * and notify the configured fault observer without writing the legacy shared
 * last_error field. The observer and backing buffers must themselves obey the
 * caller's thread-safety/lifetime contract.
 *
 * The complete span is resolved before memmove, so a failed range check leaves
 * the destination (for copy-from) or guest backing (for copy-to) untouched.
 */
static inline n64_segmented_result n64_recomp_try_copy_from_guest(
    uint8_t *token,
    uint64_t guest_address,
    void *destination,
    size_t length)
{
    n64_recomp_memory_handle *handle = n64_recomp_memory_from_token(token);
    uint8_t *source = NULL;
    n64_segmented_result result;

    if (handle == NULL || n64_recomp_memory_map(handle) == NULL ||
        destination == NULL || length == 0) {
        result = N64_SEGMENTED_INVALID_ARGUMENT;
    } else {
        result = n64_recomp_memory_host_pointer(
            handle, guest_address, length,
            N64_SEGMENTED_ACCESS_READ, &source);
    }

    if (result != N64_SEGMENTED_OK) {
        n64_recomp_memory_notify_fault(
            handle, result, guest_address, length, N64_SEGMENTED_ACCESS_READ);
        return result;
    }

    memmove(destination, source, length);
    return N64_SEGMENTED_OK;
}

static inline n64_segmented_result n64_recomp_try_copy_to_guest(
    uint8_t *token,
    uint64_t guest_address,
    const void *source,
    size_t length)
{
    n64_recomp_memory_handle *handle = n64_recomp_memory_from_token(token);
    uint8_t *destination = NULL;
    n64_segmented_result result;

    if (handle == NULL || n64_recomp_memory_map(handle) == NULL ||
        source == NULL || length == 0) {
        result = N64_SEGMENTED_INVALID_ARGUMENT;
    } else {
        result = n64_recomp_memory_host_pointer(
            handle, guest_address, length,
            N64_SEGMENTED_ACCESS_WRITE, &destination);
    }

    if (result != N64_SEGMENTED_OK) {
        n64_recomp_memory_notify_fault(
            handle, result, guest_address, length, N64_SEGMENTED_ACCESS_WRITE);
        return result;
    }

    memmove(destination, source, length);
    return N64_SEGMENTED_OK;
}

/*
 * Status-returning guest-object resolution. The caller chooses READ or WRITE
 * permission explicitly. The output pointer is assigned only after the whole
 * object range and both guest/host alignment constraints have been validated.
 * Failures are returned per call and reported to the observer without touching
 * the legacy shared last_error field.
 */
static inline n64_segmented_result n64_recomp_try_to_host_pointer_aligned(
    uint8_t *token,
    uint64_t guest_address,
    size_t object_size,
    size_t alignment,
    n64_segmented_access access,
    void **output)
{
    n64_recomp_memory_handle *handle = n64_recomp_memory_from_token(token);
    uint8_t *host_pointer = NULL;
    n64_segmented_result result;

    if (handle == NULL || n64_recomp_memory_map(handle) == NULL ||
        output == NULL || alignment == 0 ||
        (alignment & (alignment - 1)) != 0) {
        result = N64_SEGMENTED_INVALID_ARGUMENT;
    } else if ((guest_address & (uint64_t)(alignment - 1)) != 0) {
        result = N64_SEGMENTED_MISALIGNED_ADDRESS;
    } else {
        result = n64_recomp_memory_host_pointer(
            handle, guest_address, object_size, access, &host_pointer);
        if (result == N64_SEGMENTED_OK &&
            ((uintptr_t)host_pointer & (uintptr_t)(alignment - 1)) != 0) {
            host_pointer = NULL;
            result = N64_SEGMENTED_MISALIGNED_ADDRESS;
        }
    }

    if (result != N64_SEGMENTED_OK) {
        n64_recomp_memory_notify_fault(
            handle, result, guest_address, object_size, access);
        return result;
    }

    *output = host_pointer;
    return N64_SEGMENTED_OK;
}

static inline n64_segmented_result n64_recomp_try_to_host_pointer(
    uint8_t *token,
    uint64_t guest_address,
    size_t object_size,
    n64_segmented_access access,
    void **output)
{
    return n64_recomp_try_to_host_pointer_aligned(
        token, guest_address, object_size, 1, access, output);
}

/*
 * RAM-only equivalent of TO_PTR. The caller must supply the complete object
 * size. The void form is intentionally separate because sizeof(void) is not
 * portable and callers such as free() only need to validate the first byte.
 */
static inline void *n64_recomp_to_host_pointer(
    uint8_t *token, uint64_t guest_address, size_t object_size)
{
    n64_recomp_memory_handle *handle = n64_recomp_memory_from_token(token);
    uint8_t *host_pointer = NULL;
    n64_segmented_result result;

    if (handle == NULL || n64_recomp_memory_map(handle) == NULL) {
        result = N64_SEGMENTED_INVALID_ARGUMENT;
    } else {
        result = n64_recomp_memory_host_pointer(
            handle, guest_address, object_size,
            N64_SEGMENTED_ACCESS_READ, &host_pointer);
    }

    if (result != N64_SEGMENTED_OK) {
        n64_recomp_memory_record_fault(
            handle, result, guest_address, object_size,
            N64_SEGMENTED_ACCESS_READ);
        return NULL;
    }
    handle->last_error = N64_SEGMENTED_OK;
    return host_pointer;
}

/*
 * Typed object resolution must satisfy both the guest ABI alignment and the
 * alignment of the host backing pointer. The latter matters when segmented
 * regions are backed by separately allocated MEM1/MEM2 buffers.
 */
static inline void *n64_recomp_to_host_pointer_aligned(
    uint8_t *token,
    uint64_t guest_address,
    size_t object_size,
    size_t alignment)
{
    n64_recomp_memory_handle *handle = n64_recomp_memory_from_token(token);
    uint8_t *host_pointer = NULL;
    n64_segmented_result result;

    if (handle == NULL || n64_recomp_memory_map(handle) == NULL ||
        alignment == 0 || (alignment & (alignment - 1)) != 0) {
        result = N64_SEGMENTED_INVALID_ARGUMENT;
    } else if ((guest_address & (uint64_t)(alignment - 1)) != 0) {
        result = N64_SEGMENTED_MISALIGNED_ADDRESS;
    } else {
        result = n64_recomp_memory_host_pointer(
            handle, guest_address, object_size,
            N64_SEGMENTED_ACCESS_READ, &host_pointer);
        if (result == N64_SEGMENTED_OK &&
            ((uintptr_t)host_pointer & (uintptr_t)(alignment - 1)) != 0) {
            host_pointer = NULL;
            result = N64_SEGMENTED_MISALIGNED_ADDRESS;
        }
    }

    if (result != N64_SEGMENTED_OK) {
        n64_recomp_memory_record_fault(
            handle, result, guest_address, object_size,
            N64_SEGMENTED_ACCESS_READ);
        return NULL;
    }

    handle->last_error = N64_SEGMENTED_OK;
    return host_pointer;
}

#if defined(__cplusplus)
#define N64_RECOMP_ALIGNOF(type) alignof(type)
#else
#define N64_RECOMP_ALIGNOF(type) _Alignof(type)
#endif

#define N64_RECOMP_TO_PTR(type, token, guest_address) \
    ((type *)n64_recomp_to_host_pointer_aligned( \
        (token), (guest_address), sizeof(type), N64_RECOMP_ALIGNOF(type)))

#define N64_RECOMP_TO_PTR_VOID(token, guest_address) \
    ((void *)n64_recomp_to_host_pointer((token), (guest_address), 1))

#endif
