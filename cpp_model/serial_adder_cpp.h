#pragma once
// 改造步骤 1：最内层叶子模块
// 对应 rtl/serial_adder.sv —— 逐位串行行波进位加法器（每拍 1 bit，LAT = W）
// 被 fir_mod 实例化 2 次、sink_mod 实例化 1 次，因此最先改写
#include <cstdint>
#include "bit_util.h"

namespace stream_model {

template <int W>
class serial_adder_cpp {
public:
    // 逐位串行：每拍算 1 bit，W 拍后输出有效
    static constexpr int LAT = W;

    // 纯计算：返回值 = latency，功能输出走引用
    // const、无状态、可重入；与 SV 逐 bit 的行波进位一一对应
    int compute(uint32_t a, uint32_t b, bool cin,
                uint32_t& sum, bool& cout) const
    {
        a &= mask<W>();
        b &= mask<W>();
        sum = 0;
        uint32_t c = cin ? 1u : 0u;
        for (int i = 0; i < W; ++i) {
            const uint32_t ai = (a >> i) & 1u;
            const uint32_t bi = (b >> i) & 1u;
            sum |= ((ai ^ bi ^ c) << i);
            c = (ai & bi) | (ai & c) | (bi & c);
        }
        cout = (c != 0);
        return LAT;
    }
};

} // namespace stream_model
