// SPDX-License-Identifier: Apache-2.0
#pragma once
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif
#include <exception>
#include <memory>
#include <new>

// Free per-thread values on thread exit without static TLS segments.
namespace zx_host {
#ifdef _WIN32
template<class T> class ThreadSlot {
    DWORD key_;
    static void CALLBACK dispose(void* p) noexcept { delete static_cast<T*>(p); }
public:
    ThreadSlot() noexcept : key_(FlsAlloc(dispose)) {}
    ThreadSlot(const ThreadSlot&) = delete;
    ThreadSlot& operator=(const ThreadSlot&) = delete;
    ~ThreadSlot() { if (key_ != FLS_OUT_OF_INDEXES) FlsFree(key_); }
    T& get() const noexcept {
        if (key_ == FLS_OUT_OF_INDEXES) std::terminate();
        if (auto* value = static_cast<T*>(FlsGetValue(key_))) return *value;
        std::unique_ptr<T> value(new (std::nothrow) T{});
        if (!value || !FlsSetValue(key_, value.get())) std::terminate();
        return *value.release();
    }
};
#else
template<class T> class ThreadSlot {
    pthread_key_t key_{};
    bool valid_{false};
    static void dispose(void* p) noexcept { delete static_cast<T*>(p); }
public:
    ThreadSlot() noexcept : valid_(pthread_key_create(&key_, dispose) == 0) {}
    ThreadSlot(const ThreadSlot&) = delete;
    ThreadSlot& operator=(const ThreadSlot&) = delete;
    ~ThreadSlot() { if (valid_) pthread_key_delete(key_); }
    T& get() const noexcept {
        if (!valid_) std::terminate();
        if (auto* value = static_cast<T*>(pthread_getspecific(key_))) return *value;
        std::unique_ptr<T> value(new (std::nothrow) T{});
        if (!value || pthread_setspecific(key_, value.get()) != 0) std::terminate();
        return *value.release();
    }
};
#endif
}
