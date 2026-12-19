#pragma once
// 改造步骤 8：数据接收 + 校验和（32-bit 累加器）
// 对应 rtl/stream_system.sv 中的 sink_mod
// 内部结构 = serial_adder_cpp<32>（逐位串行 32 拍）+ 1 拍结果寄存 => LAT = 33
#include <cstdint>
#include "bit_util.h"
#include "serial_adder_cpp.h"

namespace stream_model {

template <int DATA_W = 16>
class sink_mod_cpp {
public:
    static constexpr int LAT = serial_adder_cpp<32>::LAT + 1;

    // 累加器状态 acc 外置；acc_next = acc + zero_extend(din)
    int compute(uint32_t acc, uint32_t din, uint32_t& acc_next) const
    {
        bool cout = false;
        const int lat = acc_adder_.compute(acc, din & mask<DATA_W>(),
                                           false, acc_next, cout);
        return lat + 1;  // +1：结果回写 acc 的寄存拍
    }

private:
    serial_adder_cpp<32> acc_adder_;
};

} // namespace stream_model
