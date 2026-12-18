#pragma once
// 改造步骤 7：同步 FIFO（存储）
// 对应 rtl/stream_system.sv 中的 sync_fifo
// FIFO 不做数据变换：功能 = 恒等映射，语义 = 存储 + 排队
// 写入后下一拍可读 => LAT = 1；队列状态由调用方（顶层仿真器 / TB）持有
#include <cstdint>
#include "bit_util.h"

namespace stream_model {

template <int DATA_W = 16, int DEPTH = 8>
class sync_fifo_cpp {
public:
    static constexpr int LAT = 1;

    // 恒等映射：dout = din；存储/排队行为在外部队列中建模
    int compute(uint32_t din, uint32_t& dout) const
    {
        dout = din & mask<DATA_W>();
        return LAT;
    }
};

} // namespace stream_model
