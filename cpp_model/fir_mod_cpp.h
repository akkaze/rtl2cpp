#pragma once
// 改造步骤 3：第一个"由内往外"的复合模块
// 对应 rtl/stream_system.sv 中的 fir_mod
// 内部结构 = mul_cpp（2*x_d1）+ serial_adder_cpp×2（x + 2*x_d1 + x_d2）+ 输出寄存器
// 三个叶子均为多拍时序：B_W(mul) + W(add1) + W(add2) + 1(输出寄存) => LAT = 39
#include <cstdint>
#include "bit_util.h"
#include "serial_adder_cpp.h"
#include "shift_add_mul_cpp.h"

namespace stream_model {

template <int DATA_W = 16>
class fir_mod_cpp {
public:
    // 父模块延迟 = 串行子模块延迟之和 + 1 拍输出寄存
    static constexpr int LAT = shift_add_mul_cpp<DATA_W, 2, DATA_W + 1>::LAT
                             + 2 * serial_adder_cpp<DATA_W + 2>::LAT + 1;

    // 时序状态 x_d1/x_d2 显式外置为参数，compute 保持纯函数、const、可重入
    int compute(uint32_t x, uint32_t x_d1, uint32_t x_d2, uint32_t& y) const
    {
        int lat = 0;

        // 乘法器：2 * x_d1 → DATA_W+1 bit（B_W=2 拍）
        uint32_t two_xd1 = 0;
        lat += mul_.compute(x_d1, 2, two_xd1);

        // 进位加法器 #1：x + 2*x_d1 → DATA_W+2 bit（DATA_W+2 拍）
        uint32_t partial = 0, total = 0;
        bool c1 = false, c2 = false;
        lat += add1_.compute(x, two_xd1, false, partial, c1);

        // 进位加法器 #2：partial + x_d2 → DATA_W+2 bit（DATA_W+2 拍）
        lat += add2_.compute(partial, x_d2, false, total, c2);

        y = (total >> 2) & mask<DATA_W>();  // total[DATA_W+1:2]
        return lat + 1;                     // +1：输出寄存器一拍
    }

private:
    shift_add_mul_cpp<DATA_W, 2, DATA_W + 1> mul_;
    serial_adder_cpp<DATA_W + 2>     add1_, add2_;
};

} // namespace stream_model
