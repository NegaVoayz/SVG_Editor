#pragma once

#include <utility>

namespace svg_editor::interpreter::detail {

template<typename... Functions>
struct Overload : Functions... {
    using Functions::operator()...;
};

template<typename... Functions>
Overload(Functions...) -> Overload<Functions...>;

}  // namespace svg_editor::interpreter::detail
