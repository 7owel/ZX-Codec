// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <mutex>
#include <memory>
#include <type_traits>

namespace zx_host {
// Publish immutable codec tables once without MSVC's module-local TLS epoch.
// The lambda type identifies its call site, including template instantiations.
template<class Make> struct ConstantStorage {
    static inline std::once_flag once;
    static inline std::unique_ptr<std::invoke_result_t<Make>> value;
};
template<class Make> const auto& constant(Make make) {
    using Store = ConstantStorage<Make>;
    std::call_once(Store::once, [&] { Store::value.reset(new std::invoke_result_t<Make>(make())); });
    return *Store::value;
}
}
