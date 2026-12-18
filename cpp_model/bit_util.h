#pragma once
// 位宽工具：所有 C++ 模型共用，保证与 RTL 的位宽语义一致
#include <cstdint>

namespace stream_model {

// W 位无符号掩码（W=32 时特殊处理避免移位未定义行为）
template <int W>
constexpr uint32_t mask() {
    return W >= 32 ? ~0u : ((1u << W) - 1u);
}

// 把 W 位位模式解释为有符号数（对应 SV 的 $signed）
template <int W>
constexpr int32_t sign_extend(uint32_t v) {
    v &= mask<W>();
    return (v & (1u << (W - 1))) ? static_cast<int32_t>(v | ~mask<W>())
                                 : static_cast<int32_t>(v);
}

} // namespace stream_model
