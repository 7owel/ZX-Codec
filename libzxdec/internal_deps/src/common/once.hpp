// SPDX-License-Identifier: Apache-2.0
#pragma once
#if !defined(ZX_WASM_SINGLE_THREAD)
#include <mutex>
#endif
#include <type_traits>
namespace zx_state {
// A distinct factory type identifies each immutable table. Construction is
// synchronized on first use without MSVC's per-thread static guard epoch.
template<class T, class Key> struct Cell {
    T* value=nullptr;
#if !defined(ZX_WASM_SINGLE_THREAD)
    std::once_flag guard;
#endif
    ~Cell(){delete value;}
};
template<class T,class Key> inline constinit Cell<T,Key> cell{};
template<class Factory>
const auto& once(Factory factory) {
    using T=std::decay_t<decltype(factory())>;
    auto& item=cell<T,Factory>;
#if defined(ZX_WASM_SINGLE_THREAD)
    if(!item.value) item.value=new T(factory());
#else
    std::call_once(item.guard,[&]{item.value=new T(factory());});
#endif
    return *item.value;
}
}
