#pragma once
// 改造步骤 8：数据接收 + 校验和（32-bit 累加器）
// 对应 rtl/stream_system.sv 中的 sink_mod
// 内部结构 = carry_adder_cpp<32>（acc + din）+ 累加寄存器 => LAT = 0+1 = 1
#include <cstdint>
#include "bit_util.h"
#include "carry_adder_cpp.h"

namespace stream_model {

template <int DATA_W = 16>
class sink_mod_cpp {
public:
    static constexpr int LAT = 1;

    // 累加器状态 acc 外置；acc_next = acc + zero_extend(din)
    int compute(uint32_t acc, uint32_t din, uint32_t& acc_next) const
    {
        bool cout = false;
        const int lat = acc_adder_.compute(acc, din & mask<DATA_W>(),
                                           false, acc_next, cout);
        return lat + 1;  // +1：累加寄存器一拍
    }

private:
    carry_adder_cpp<32> acc_adder_;
};

} // namespace stream_model
