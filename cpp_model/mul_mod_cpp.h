#pragma once
// 改造步骤 2：叶子模块
// 对应 rtl/mul_mod.sv —— 无符号乘法器（组合逻辑，LAT = 0）
#include <cstdint>
#include "bit_util.h"

namespace stream_model {

template <int A_W, int B_W, int OUT_W>
class mul_mod_cpp {
public:
    static constexpr int LAT = 0;

    // p = a * b，先零扩展到 OUT_W 再截断（与 SV 的 a_ext * b_ext 等价）
    int compute(uint32_t a, uint32_t b, uint32_t& p) const
    {
        const uint64_t a_ext = a & mask<A_W>();
        const uint64_t b_ext = b & mask<B_W>();
        p = static_cast<uint32_t>(a_ext * b_ext) & mask<OUT_W>();
        return LAT;
    }
};

} // namespace stream_model
