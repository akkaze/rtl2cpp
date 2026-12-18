#pragma once
// 改造步骤 5：数据相关延迟单元
// 对应 rtl/varlat_mod.sv —— 延迟 = bitwidth(din) + 1，数据直通
//   din = 0     -> 1 拍
//   din = 1     -> 2 拍
//   din = 2..3  -> 3 拍
//   din = 4..7  -> 4 拍
//   din = 8..15 -> 5 拍
#include <cstdint>
#include "bit_util.h"

namespace stream_model {

template <int DATA_W = 16>
class varlat_mod_cpp {
public:
    // 没有固定 LAT 常量：延迟由输入数据决定，只能走返回值
    int compute(uint32_t din, uint32_t& dout) const
    {
        dout = din & mask<DATA_W>();  // 数据原样直通，只有延迟语义
        int bw = 0;
        for (int i = 0; i < DATA_W; ++i) {
            if ((din >> i) & 1u) bw = i + 1;  // 最高置位 bit 索引 + 1
        }
        return bw + 1;  // latency = bitwidth(din) + 1
    }
};

} // namespace stream_model
