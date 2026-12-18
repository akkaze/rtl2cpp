#pragma once
// 改造步骤 10：流水线复合模块 —— 并行支路的 latency 用 max 综合
// 对应 rtl/pipe_mod.sv
//   支路 A：mul_mod(x*3) + 1 拍寄存            → lat_a = 0 + 1 = 1
//   支路 B：carry_adder(x+7) + 2 拍寄存        → lat_b = 0 + 2 = 2
//   汇  聚：carry_adder(a+b)，组合              → lat_y = 0
// 整体 latency = max(lat_a, lat_b) + lat_y = 2
// 快支路 A 在 RTL 里插了 1 拍对齐寄存器 a_align 等慢支路，
// 对齐是"补齐到 max"，不是额外累加，因此综合规则是 max 而非 sum。
#include <algorithm>
#include <cstdint>
#include "bit_util.h"
#include "carry_adder_cpp.h"
#include "mul_mod_cpp.h"

namespace stream_model {

template <int DATA_W = 16>
class pipe_mod_cpp {
public:
    static constexpr int LAT = 2;  // max(1, 2) + 0

    // 纯函数：支路状态（寄存器）只影响延迟拍数，不影响当前输入到输出的映射
    int compute(uint32_t x, uint32_t& y) const
    {
        // 支路 A：乘法器组合 + 1 拍寄存
        uint32_t a = 0;
        const int lat_a = mul_a_.compute(x, 3, a) + 1;

        // 支路 B：加法器组合 + 2 拍寄存
        uint32_t b = 0;
        bool cb = false;
        const int lat_b = add_b_.compute(x, 7, false, b, cb) + 2;

        // 汇聚：a + b（组合）。快支路的对齐寄存不重复计入
        uint32_t sum = 0;
        bool cy = false;
        const int lat_y = add_y_.compute(a, b, false, sum, cy);

        y = sum & mask<DATA_W>();
        return std::max(lat_a, lat_b) + lat_y;  // 并行支路：max 综合
    }

private:
    mul_mod_cpp<DATA_W, 2, DATA_W + 1> mul_a_;
    carry_adder_cpp<DATA_W + 1>        add_b_;
    carry_adder_cpp<DATA_W + 2>        add_y_;
};

} // namespace stream_model
