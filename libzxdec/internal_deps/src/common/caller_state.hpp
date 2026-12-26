// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <array>
#include <cstdio>
#include <new>
#ifdef _WIN32
#include <windows.h>
#elif !defined(ZX_WASM_SINGLE_THREAD)
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <pthread.h>
#include <sched.h>
#include <utility>
#endif

namespace zx_state {
#if !defined(_WIN32) && !defined(ZX_WASM_SINGLE_THREAD)
namespace caller_detail {
struct Registration {
    Registration* next = nullptr;
    void* owner;
    void (*release)(void*) noexcept;
    void (*destroy_node)(void*) noexcept;
    void* (*take)(void*, uintptr_t, pthread_t) noexcept;
};

// The registry outlives C++ static destructors and is private to this image.
__attribute__((visibility("hidden"))) inline pthread_mutex_t registry_lock = PTHREAD_MUTEX_INITIALIZER;
__attribute__((visibility("hidden"))) inline Registration* registrations = nullptr;
__attribute__((visibility("hidden"))) inline std::atomic<bool> unloading{false};
__attribute__((visibility("hidden"))) inline std::atomic<size_t> active_destructors{0};

struct __attribute__((visibility("hidden"))) RegistryLock {
    RegistryLock() noexcept { pthread_mutex_lock(&registry_lock); }
    ~RegistryLock() { pthread_mutex_unlock(&registry_lock); }
};

struct __attribute__((visibility("hidden"))) ActiveDestructorGuard {
    ActiveDestructorGuard() noexcept { active_destructors.fetch_add(1, std::memory_order_acq_rel); }
    ~ActiveDestructorGuard() { active_destructors.fetch_sub(1, std::memory_order_release); }
};

__attribute__((visibility("hidden"))) inline void destroy(void* value) noexcept {
    ActiveDestructorGuard guard;
    // Look up the address without dereferencing it. A callback may already
    // have read its key when release_all detached and freed the node.
    const auto address = reinterpret_cast<uintptr_t>(value);
    const auto thread = pthread_self();
    void* node = nullptr;
    void (*destroy_node)(void*) noexcept = nullptr;
    {
        RegistryLock lock;
        for (auto* entry = registrations; entry; entry = entry->next) {
            node = entry->take(entry->owner, address, thread);
            if (node) {
                destroy_node = entry->destroy_node;
                break;
            }
        }
    }
    if (node) destroy_node(node);
}

// POSIX host unload contract: pthread_key_delete() does not synchronize with
// a thread exiting concurrently into a DSO-local TSD callback. Callers using
// dlclose() must quiesce first (join transient caller threads or keep host
// worker pools parked across dlclose()). During process teardown (atexit),
// release_all() and release_module_callers() remain idempotent in either order.
__attribute__((destructor, visibility("hidden"))) inline void release_module_callers() noexcept {
    unloading.store(true, std::memory_order_release);
    for (;;) {
        Registration* entry;
        {
            RegistryLock lock;
            entry = registrations;
            if (!entry) break;
            registrations = entry->next;
        }
        entry->release(entry->owner);
    }
    while (active_destructors.load(std::memory_order_acquire) != 0) sched_yield();
}
} // namespace caller_detail
#endif

// Windows releases an FLS value when its execution context exits. FlsFree also
// releases outstanding values at module detach, including callers owned by a host.
template<class T, class Tag> struct PerCaller {
#ifdef _WIN32
    static void CALLBACK destroy(void* value) noexcept { delete static_cast<T*>(value); }
    DWORD index = FlsAlloc(destroy);
    ~PerCaller() { if (index != FLS_OUT_OF_INDEXES) FlsFree(index); }
    T* try_get() noexcept {
        if (index == FLS_OUT_OF_INDEXES) return nullptr;
        auto* value = static_cast<T*>(FlsGetValue(index));
        if (!value) {
            value = new(std::nothrow) T{};
            if (value && !FlsSetValue(index, value)) { delete value; return nullptr; }
        }
        return value;
    }
#elif defined(ZX_WASM_SINGLE_THREAD)
    T* try_get() noexcept { static T value{}; return &value; }
#else
private:
    static void destroy_node(void* node) noexcept {
        auto* typed = static_cast<Node*>(node);
        if ((typed->refs.fetch_or(Node::kRetired, std::memory_order_acq_rel) & ~Node::kRetired) == 0) {
            delete typed;
        }
    }

    struct Node {
        static constexpr uint32_t kRetired = 0x80000000u;
        PerCaller* owner;
        pthread_t thread;
        Node* prev = nullptr;
        Node* next = nullptr;
        std::atomic<uint32_t> refs{0};
        T value{};
    };

    pthread_key_t key_{};
    std::mutex mutex_;
    Node* head_ = nullptr;
    bool valid_ = false;
    bool released_ = false;
    caller_detail::Registration entry_{
        nullptr, this,
        [](void* owner) noexcept { static_cast<PerCaller*>(owner)->release_all(); },
        destroy_node,
        [](void* owner, uintptr_t address, pthread_t thread) noexcept -> void* {
            return static_cast<PerCaller*>(owner)->take(address,thread);
        }
    };

    Node* take(uintptr_t address, pthread_t thread) noexcept {
        std::lock_guard lock(mutex_);
        auto* node = head_;
        while (node && reinterpret_cast<uintptr_t>(node) != address) node = node->next;
        if (!node) return nullptr;
        // A different thread may have reused the retired allocation.
        if (!pthread_equal(node->thread,thread)) return nullptr;
        if (node->prev) node->prev->next = node->next;
        else node->owner->head_ = node->next;
        if (node->next) node->next->prev = node->prev;
        return node;
    }

public:
    class Lease {
        Node* node_ = nullptr;
        friend struct PerCaller;
        explicit Lease(Node* node) noexcept : node_(node) {}
    public:
        Lease() noexcept = default;
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        Lease(Lease&& other) noexcept : node_(std::exchange(other.node_, nullptr)) {}
        Lease& operator=(Lease&& other) noexcept {
            if (this != &other) {
                reset();
                node_ = std::exchange(other.node_, nullptr);
            }
            return *this;
        }
        ~Lease() { reset(); }
        void reset() noexcept {
            if (auto* node = std::exchange(node_, nullptr)) {
                if (node->refs.fetch_sub(1, std::memory_order_acq_rel) == (1u | Node::kRetired)) {
                    delete node;
                }
            }
        }
        T* get() const noexcept { return node_ ? &node_->value : nullptr; }
        T& operator*() const noexcept { return node_->value; }
        T* operator->() const noexcept { return &node_->value; }
        explicit operator bool() const noexcept { return node_ != nullptr; }
    };

    PerCaller() noexcept {
        caller_detail::RegistryLock lock;
        if (caller_detail::unloading.load(std::memory_order_acquire)) return;
        valid_ = pthread_key_create(&key_, caller_detail::destroy) == 0;
        if (valid_) {
            entry_.next = caller_detail::registrations;
            caller_detail::registrations = &entry_;
        }
    }
    PerCaller(const PerCaller&) = delete;
    PerCaller& operator=(const PerCaller&) = delete;
    ~PerCaller() {
        {
            caller_detail::RegistryLock lock;
            auto** entry = &caller_detail::registrations;
            while (*entry && *entry != &entry_) entry = &(*entry)->next;
            if (*entry) *entry = entry_.next;
        }
        release_all();
    }
    void release_all() noexcept {
        Node* nodes;
        bool delete_key;
        {
            std::lock_guard lock(mutex_);
            if (released_) return;
            released_ = true;
            nodes = std::exchange(head_, nullptr);
            delete_key = std::exchange(valid_, false);
        }
        if (delete_key) pthread_key_delete(key_);
        while (nodes) {
            auto* node = nodes;
            nodes = node->next;
            node->next = nullptr;
            node->prev = nullptr;
            node->owner = nullptr;
            destroy_node(node);
        }
    }
    Lease try_lease() noexcept {
        {
            std::lock_guard lock(mutex_);
            if (!valid_ || caller_detail::unloading.load(std::memory_order_acquire)) return {};
            if (auto* node = static_cast<Node*>(pthread_getspecific(key_))) {
                node->refs.fetch_add(1, std::memory_order_relaxed);
                return Lease{node};
            }
        }
        std::unique_ptr<Node> node(new(std::nothrow) Node{this, pthread_self()});
        if (!node) return {};
        std::lock_guard lock(mutex_);
        if (!valid_ || caller_detail::unloading.load(std::memory_order_acquire) ||
            pthread_setspecific(key_, node.get()) != 0) return {};
        node->refs.store(1, std::memory_order_relaxed);
        node->next = head_;
        if (head_) head_->prev = node.get();
        head_ = node.release();
        return Lease{head_};
    }
    Lease lease() {
        if (auto guard = try_lease()) return guard;
        throw std::bad_alloc();
    }
    T* try_get() noexcept {
        {
            std::lock_guard lock(mutex_);
            if (!valid_ || caller_detail::unloading.load(std::memory_order_acquire)) return nullptr;
            if (auto* node = static_cast<Node*>(pthread_getspecific(key_))) return &node->value;
        }
        std::unique_ptr<Node> node(new(std::nothrow) Node{this, pthread_self()});
        if (!node) return nullptr;
        std::lock_guard lock(mutex_);
        if (!valid_ || caller_detail::unloading.load(std::memory_order_acquire) ||
            pthread_setspecific(key_, node.get()) != 0) return nullptr;
        node->next = head_;
        if (head_) head_->prev = node.get();
        head_ = node.release();
        return &head_->value;
    }
    struct PeekResult {
        T* ptr = nullptr;
        bool unloading = false;
    };
    PeekResult try_peek() noexcept {
        std::lock_guard lock(mutex_);
        if (!valid_ || caller_detail::unloading.load(std::memory_order_acquire)) return {nullptr, true};
        if (auto* node = static_cast<Node*>(pthread_getspecific(key_))) return {&node->value, false};
        return {nullptr, false};
    }
#endif
#if defined(_WIN32) || defined(ZX_WASM_SINGLE_THREAD)
    struct Lease {
        T* ptr = nullptr;
        T* get() const noexcept { return ptr; }
        T& operator*() const noexcept { return *ptr; }
        T* operator->() const noexcept { return ptr; }
        explicit operator bool() const noexcept { return ptr != nullptr; }
    };
    Lease try_lease() noexcept { return Lease{try_get()}; }
    Lease lease() { return Lease{&get()}; }
    struct PeekResult {
        T* ptr = nullptr;
        bool unloading = false;
    };
    PeekResult try_peek() noexcept {
#ifdef _WIN32
        if (index == FLS_OUT_OF_INDEXES) return {nullptr, true};
        return {static_cast<T*>(FlsGetValue(index)), false};
#else
        return {try_get(), false};
#endif
    }
#endif
#if defined(ZX_WASM_SINGLE_THREAD) && !defined(_WIN32)
    // The single-worker reactor always returns static storage and disables exceptions.
    T& get() noexcept { return *try_get(); }
#elif defined(_WIN32)
    T& get() { if (auto* p=try_get()) return *p; throw std::bad_alloc(); }
#endif
};
template<size_t N, class Tag> struct ErrorBuffer {
    PerCaller<std::array<char,N>, Tag> storage;
    void set(const char* message) noexcept {
        if (!message) message = "";
        if (!message[0]) {
            if (auto seen = storage.try_peek(); !seen.ptr) return;
        }
        if (auto p=storage.try_lease()) std::snprintf(p->data(),p->size(),"%s",message);
    }
    const char* get() noexcept {
        const auto seen = storage.try_peek();
        if (seen.unloading) return "Error storage unavailable";
        return seen.ptr ? seen.ptr->data() : "";
    }
};
}
