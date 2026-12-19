#pragma once
// 改造步骤 9：顶层集成 —— 对应 rtl/top.sv 中的 top
// C++ 侧只负责调用子模型做测试，不替代 RTL 的顶层实现
// 与其它模块一致：纯函数 compute()，for 循环复用全部子模型算功能，
// 返回值只带单笔链路的 latency 注解；不模拟握手、反压、FIFO 排队和逐拍状态。
//   gen_mod → sync_fifo → fir_mod → varlat_mod → sat_clamp → sink_mod
#include <cstdint>
#include <vector>
#include "bit_util.h"
#include "gen_mod_cpp.h"
#include "sync_fifo_cpp.h"
#include "fir_mod_cpp.h"
#include "varlat_mod_cpp.h"
#include "sat_clamp_cpp.h"
#include "sink_mod_cpp.h"

namespace stream_model {

template <int DATA_W = 16, int NUM = 16, int DEPTH = 8>
class top_cpp {
public:
    struct result {
        uint32_t checksum = 0;            // 16 笔数据的累加和
        int latency = 0;                  // 单笔数据走完整条链的 latency 注解
        std::vector<int> varlat_lat;      // 每笔数据在 varlat_mod 的 latency
        std::vector<uint32_t> y;          // 每笔数据进入 sink_mod 的值
    };

    // 纯函数：按输入顺序串行复用子模型，不模拟任何握手/排队细节
    result compute() const
    {
        result r;
        uint32_t x_d1 = 0, x_d2 = 0;
        uint32_t acc = 0;

        for (int i = 0; i < NUM; ++i) {
            int lat = 0;

            // 数据源 + FIFO（FIFO 只做恒等映射，不建模队列深度）
            uint32_t x = 0, f = 0;
            lat += gen_.compute(static_cast<uint32_t>(i), x);
            lat += fifo_.compute(x, f);

            // FIR：x_d1/x_d2 是外部历史状态
            uint32_t y = 0;
            lat += fir_.compute(f, x_d1, x_d2, y);
            x_d2 = x_d1;
            x_d1 = f;

            // 变延迟单元；latency 由 compute 返回值给出
            uint32_t v = 0;
            const int vl = varlat_.compute(y, v);
            lat += vl;
            r.varlat_lat.push_back(vl);

            // 饱和限幅 + 累加
            uint32_t s = 0;
            lat += sat_.compute(v, s);

            uint32_t acc_next = 0;
            lat += sink_.compute(acc, s, acc_next);
            acc = acc_next;

            r.y.push_back(s);
            r.latency = lat;  // 最后一笔的链路 latency
        }

        r.checksum = acc;
        return r;
    }

private:
    gen_mod_cpp<DATA_W, NUM>     gen_;
    sync_fifo_cpp<DATA_W, DEPTH> fifo_;
    fir_mod_cpp<DATA_W>          fir_;
    varlat_mod_cpp<DATA_W>       varlat_;
    sat_clamp_cpp<DATA_W>        sat_;
    sink_mod_cpp<DATA_W>         sink_;
};

} // namespace stream_model
