#pragma once
// 改造步骤 10：流水线复合模块 —— 并行支路的 latency 用 max 综合
// 对应 rtl/parallel_pipe.sv
//   支路 A：shift_add_mul(x*3)                          → lat_a = B_W = 2
//   支路 B：serial_adder(x+7)                      → lat_b = DATA_W+1 = 17
//   汇  聚：serial_adder(a+b) + 1 拍输出寄存       → lat_y = DATA_W+2 + 1
// 整体 latency = max(lat_a, lat_b) + lat_y = 17 + 19 = 36
// 两条支路并行推进，慢支路决定 max；对齐不需要额外寄存器，因此综合规则是 max 而非 sum。
#include <algorithm>
#include <cstdint>
#include "bit_util.h"
#include "serial_adder_cpp.h"
#include "shift_add_mul_cpp.h"

namespace stream_model {

template <int DATA_W = 16>
class parallel_pipe_cpp {
public:
    static constexpr int LAT =
        (shift_add_mul_cpp<DATA_W, 2, DATA_W + 1>::LAT > serial_adder_cpp<DATA_W + 1>::LAT
             ? shift_add_mul_cpp<DATA_W, 2, DATA_W + 1>::LAT
             : serial_adder_cpp<DATA_W + 1>::LAT)
        + serial_adder_cpp<DATA_W + 2>::LAT + 1;

    // 纯函数：支路状态（寄存器）只影响延迟拍数，不影响当前输入到输出的映射
    int compute(uint32_t x, uint32_t& y) const
    {
        // 支路 A：逐位乘法器
        uint32_t a = 0;
        const int lat_a = mul_a_.compute(x, 3, a);

        // 支路 B：逐位加法器
        uint32_t b = 0;
        bool cb = false;
        const int lat_b = add_b_.compute(x, 7, false, b, cb);

        // 汇聚：慢支路完成后启动逐位加法器，再寄存一拍输出
        uint32_t sum = 0;
        bool cy = false;
        const int lat_y = add_y_.compute(a, b, false, sum, cy) + 1;

        y = sum & mask<DATA_W>();
        return std::max(lat_a, lat_b) + lat_y;  // 并行支路：max 综合
    }

private:
    shift_add_mul_cpp<DATA_W, 2, DATA_W + 1> mul_a_;
    serial_adder_cpp<DATA_W + 1>        add_b_;
    serial_adder_cpp<DATA_W + 2>        add_y_;
};

} // namespace stream_model
