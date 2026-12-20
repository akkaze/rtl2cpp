#pragma once
// 改造步骤 9：顶层集成 —— 对应 rtl/top.sv 中的 top
// C++ 侧只调用已验证的子模型：for 循环算功能，并用各 compute() 返回的
// latency 做事务级事件递推，严格预测 done_o 拉高拍；不展开逐拍握手细节。
//   gen_mod → sync_fifo → fir_mod → varlat_mod → sat_clamp → sink_mod
#include <algorithm>
#include <cstdint>
#include <vector>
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
        uint32_t checksum = 0;            // NUM 笔数据的累加和
        int done_cycle = -1;              // done_o 拉高拍（复位后第 N 拍）
        std::vector<int> varlat_lat;      // 每笔数据在 varlat_mod 的 latency
        std::vector<uint32_t> y;          // 每笔数据进入 sink_mod 的值
    };

    result compute() const
    {
        result r;
        uint32_t x_d1 = 0, x_d2 = 0;
        uint32_t acc = 0;

        // 各事件均使用“握手发生的拍号”：输入在第 T 拍握手，固定延迟 L 后，
        // 下游最早在第 T+L 拍看到其输出。下游忙时用 max 延后，不逐拍模拟。
        int prev_fir_out = 0;   // 上一笔 fir → varlat 的握手拍
        int prev_var_out = 0;   // 上一笔 varlat → sat 的握手拍
        int prev_sink_in = 0;   // 上一笔 sat → sink 的握手拍

        for (int i = 0; i < NUM; ++i) {
            uint32_t x = 0, f = 0;
            const int gen_lat = gen_.compute(static_cast<uint32_t>(i), x);
            const int fifo_lat = fifo_.compute(x, f);

            uint32_t y = 0;
            const int fir_lat = fir_.compute(f, x_d1, x_d2, y);
            x_d2 = x_d1;
            x_d1 = f;

            uint32_t v = 0;
            const int varlat_lat = varlat_.compute(y, v);
            r.varlat_lat.push_back(varlat_lat);

            uint32_t s = 0;
            const int sat_lat = sat_.compute(v, s);

            uint32_t acc_next = 0;
            const int sink_lat = sink_.compute(acc, s, acc_next);
            acc = acc_next;
            r.y.push_back(s);

            // gen 首笔在第 1 拍写入 FIFO，再经 fifo_lat 拍供 fir 读取。
            // fir 是单笔事务：上一笔输出被 varlat 接收后，下一拍才能接收输入。
            const int data_ready = i + 1 + gen_lat + fifo_lat;
            const int fir_in = (i == 0)
                ? data_ready
                : std::max(data_ready, prev_fir_out + 1);
            const int fir_out = fir_in + fir_lat;

            // varlat 输出交给 sat 后才回 IDLE；sat 被 sink 取走当拍即可替换。
            const int var_in = (i == 0)
                ? fir_out
                : std::max(fir_out, prev_var_out + 1);
            const int var_done = var_in + varlat_lat;
            const int sat_in = (i == 0)
                ? var_done
                : std::max(var_done, prev_sink_in);
            const int sink_in = (i == 0)
                ? sat_in + sat_lat
                : std::max(sat_in + sat_lat, prev_sink_in + sink_lat);

            prev_fir_out = var_in;
            prev_var_out = sat_in;
            prev_sink_in = sink_in;
        }

        // sink 在最后一笔输入握手后再执行 sink_lat-1 拍，done_o 与 acc 同拍更新。
        r.done_cycle = (NUM > 0) ? prev_sink_in + sink_.LAT - 1 : 0;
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
