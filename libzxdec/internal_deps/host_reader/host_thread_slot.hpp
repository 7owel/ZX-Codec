// SPDX-License-Identifier: Apache-2.0
#pragma once
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif
#include <type_traits>
#include <memory>
#include <new>

// Free per-thread values on thread exit without static TLS segments.
namespace zx_host {
template<class T> class ThreadSlot {
#ifdef _WIN32
    DWORD key_;
    static void CALLBACK dispose(void* p) noexcept { delete static_cast<T*>(p); }
    bool valid() const noexcept { return key_ != FLS_OUT_OF_INDEXES; }
    bool store(T* p) const noexcept { return FlsSetValue(key_, p) != 0; }
public:
    ThreadSlot() noexcept : key_(FlsAlloc(dispose)) {}
    ~ThreadSlot() { if (valid()) FlsFree(key_); }
    T* peek() const noexcept { return valid() ? static_cast<T*>(FlsGetValue(key_)) : nullptr; }
#else
    pthread_key_t key_{};
    bool valid_;
    static void dispose(void* p) noexcept { delete static_cast<T*>(p); }
    bool valid() const noexcept { return valid_; }
    bool store(T* p) const noexcept { return pthread_setspecific(key_, p) == 0; }
public:
    ThreadSlot() noexcept : valid_(pthread_key_create(&key_, dispose) == 0) {}
    ~ThreadSlot() { if (valid()) pthread_key_delete(key_); }
    T* peek() const noexcept { return valid() ? static_cast<T*>(pthread_getspecific(key_)) : nullptr; }
#endif
    ThreadSlot(const ThreadSlot&) = delete;
    ThreadSlot& operator=(const ThreadSlot&) = delete;
    T* try_get() const noexcept {
        static_assert(std::is_nothrow_default_constructible_v<T>);
        if (auto* value = peek()) return value;
        if (!valid()) return nullptr;
        std::unique_ptr<T> value(new (std::nothrow) T{});
        if (!value || !store(value.get())) return nullptr;
        return value.release();
    }
};
}
