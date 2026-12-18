#pragma once
// 改造步骤 6：数据发生器（计数器）
// 对应 rtl/stream_system.sv 中的 gen_mod：out 数据 = 内部计数器，无输入
// 组合输出（data = cnt），LAT = 0
#include <cstdint>
#include "bit_util.h"

namespace stream_model {

template <int DATA_W = 16, int NUM = 16>
class gen_mod_cpp {
public:
    static constexpr int LAT = 0;

    // 计数器状态 cnt 外置；x = cnt（恒等映射），共 NUM 笔
    int compute(uint32_t cnt, uint32_t& x) const
    {
        x = cnt & mask<DATA_W>();
        return LAT;
    }
};

} // namespace stream_model
