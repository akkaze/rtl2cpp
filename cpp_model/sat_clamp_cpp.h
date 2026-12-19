#pragma once
// 改造步骤 4：叶子模块
// 对应 rtl/sat_clamp.sv —— 饱和限幅器（比较器 + mux，输出寄存一拍，LAT = 1）
#include <cstdint>
#include "bit_util.h"

namespace stream_model {

template <int DATA_W = 16, int SAT_MAX = 1000, int SAT_MIN = -1000>
class sat_clamp_cpp {
public:
    static constexpr int LAT = 1;

    // 输入是 DATA_W 位位模式，先 $signed 解释，夹到 [SAT_MIN, SAT_MAX]
    int compute(uint32_t din, uint32_t& dout) const
    {
        int32_t s = sign_extend<DATA_W>(din);
        if (s > SAT_MAX)      s = SAT_MAX;
        else if (s < SAT_MIN) s = SAT_MIN;
        dout = static_cast<uint32_t>(s) & mask<DATA_W>();
        return LAT;
    }
};

} // namespace stream_model
