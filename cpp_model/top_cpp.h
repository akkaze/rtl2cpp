#pragma once
// 改造步骤 9：顶层集成 —— 对应 rtl/stream_system.sv 中的 top
// 复用全部已验证子模型，做端到端逐拍仿真：
//   gen_mod → sync_fifo → fir_mod → varlat_mod → sat_clamp → sink_mod
// 功能输出：checksum / 每笔数据的 issue、resp 拍号
// 延迟输出：done_cycle（done_o 拉高拍），与 Verilator TB 的 cycles 计数严格对齐
#include <cstdint>
#include <deque>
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
        uint32_t checksum = 0;
        int done_cycle = -1;              // done_o 拉高的拍号（复位后第 N 拍）
        std::vector<int> issue_cycle;     // 每笔数据在 gen_mod 握手的拍号
        std::vector<int> resp_cycle;      // 每笔数据在 sink_mod 被接收的拍号
        std::vector<int> varlat_lat;      // 每笔数据在 varlat_mod 的 latency
        std::vector<uint32_t> y;          // 每笔数据进入 sink_mod 的值
    };

    // 逐拍仿真：先按当前状态求组合信号，再统一做状态更新（模拟 NBA 语义）
    result run(int max_cycles = 50000) const
    {
        result r;

        // ---- gen_mod 状态 ----
        uint32_t gen_cnt = 0;
        bool gen_done = false;
        // ---- sync_fifo 状态（队列外置，与 sync_fifo_cpp 的恒等语义配合）----
        std::deque<uint32_t> q;
        // ---- fir_mod 状态：单笔事务，mul → add1 → add2 → 输出寄存 ----
        bool     fir_busy = false;
        bool     fir_out  = false;
        int      fir_cnt  = 0;
        uint32_t fir_y    = 0;
        uint32_t x_d1 = 0, x_d2 = 0;
        // ---- sink_mod 状态：单笔事务，逐位累加 ----
        bool     sink_busy = false;
        int      sink_cnt  = 0;
        uint32_t sink_acc_next = 0;
        int      sink_done_cnt = 0;
        // ---- varlat_mod 状态 ----
        enum { idle, wait, done } vstate = idle;
        uint32_t data_r = 0;
        int vcnt = 0;
        // ---- sat_clamp 状态：输出寄存一拍 ----
        uint32_t sat_data_r = 0;
        bool     sat_vld_r  = false;
        // ---- sink_mod 累加结果 ----
        uint32_t acc = 0;
        bool done_o = false;

        int cycle = 0;
        while (!done_o && cycle < max_cycles) {
            ++cycle;  // 进入第 cycle 拍

            // ================= 组合求值（上升沿前） =================
            const bool var_in_ready  = (vstate == idle);
            // fir 单笔事务：空闲且无待取输出时才接收新输入
            const bool fir_in_ready  = !fir_busy && !fir_out;
            const bool fifo_in_ready = (q.size() < static_cast<size_t>(DEPTH));
            // sink 单笔事务：逐位累加期间不接收新数据
            const bool sink_in_ready = !sink_busy && !done_o;
            // sat 的 in.ready = !valid_r || out.ready
            const bool sat_in_ready  = !sat_vld_r || sink_in_ready;

            const bool gen_valid  = !gen_done;
            uint32_t gen_data = 0;
            gen_.compute(gen_cnt, gen_data);

            const bool fifo_valid = !q.empty();
            const uint32_t fifo_data = fifo_valid ? q.front() : 0;

            const bool fir_valid = fir_out;
            const uint32_t fir_data = fir_y;

            const bool var_valid = (vstate == done);

            // ================= 握手事件 =================
            const bool gen_hs       = gen_valid && fifo_in_ready;
            const bool fifo_rd      = fifo_valid && fir_in_ready;
            const bool var_hs_in    = fir_valid && var_in_ready;
            const bool sat_hs_in    = var_valid && sat_in_ready;
            const bool sink_hs      = sat_vld_r && sink_in_ready;

            // ================= 状态更新（拍末） =================
            // gen_mod
            if (gen_hs) {
                r.issue_cycle.push_back(cycle);
                if (gen_cnt == static_cast<uint32_t>(NUM - 1)) gen_done = true;
                else ++gen_cnt;
            }
            // sync_fifo：先 pop 后 push，同拍读写与 RTL 一致
            if (fifo_rd) q.pop_front();
            if (gen_hs) {
                uint32_t stored = 0;
                fifo_.compute(gen_data, stored);  // 恒等映射 + LAT=1
                q.push_back(stored);
            }
            // fir_mod：mul → add1 → add2 → y_reg，单笔 39 拍
            constexpr int FIR_LAT = fir_.LAT;
            if (fifo_rd) {
                uint32_t y_next = 0;
                fir_.compute(fifo_data, x_d1, x_d2, y_next);
                fir_y    = y_next;
                fir_busy = true;
                fir_cnt  = FIR_LAT - 1;
                x_d2 = x_d1;
                x_d1 = fifo_data;
            } else if (fir_busy) {
                if (fir_cnt == 1) {
                    fir_busy = false;
                    fir_out  = true;
                } else {
                    --fir_cnt;
                }
            }
            if (fir_valid && var_in_ready)
                fir_out = false;  // 只消费本拍开始时已存在的输出
            // varlat_mod：IDLE/WAIT/DONE 状态机，latency 来自 compute 返回值
            switch (vstate) {
                case idle:
                    if (var_hs_in) {
                        uint32_t pass = 0;
                        const int lat = varlat_.compute(fir_data, pass);
                        data_r = pass;
                        vcnt   = lat - 1;
                        vstate = (lat > 1) ? wait : done;
                        r.varlat_lat.push_back(lat);
                    }
                    break;
                case wait:
                    if (vcnt > 1) --vcnt;
                    else vstate = done;
                    break;
                case done:
                    if (sat_in_ready) vstate = idle;  // 传给 sat，回 IDLE
                    break;
            }
            // sat_clamp：输入握手寄存一拍，输出与 sink 握手
            if (sat_hs_in) {
                uint32_t sat_out = 0;
                sat_.compute(data_r, sat_out);
                sat_data_r = sat_out;
                sat_vld_r  = true;
            } else if (sink_in_ready) {
                sat_vld_r = false;
            }
            // sink_mod：逐位累加 32 拍 + 1 拍结果寄存
            constexpr int SINK_LAT = sink_.LAT;
            if (sink_hs) {
                sink_.compute(acc, sat_data_r, sink_acc_next);
                sink_busy = true;
                sink_cnt  = SINK_LAT - 1;
                r.resp_cycle.push_back(cycle);
                r.y.push_back(sat_data_r);
            } else if (sink_busy) {
                if (sink_cnt == 1) {
                    acc       = sink_acc_next;
                    sink_busy = false;
                    ++sink_done_cnt;
                    if (sink_done_cnt == NUM) done_o = true;
                } else {
                    --sink_cnt;
                }
            }
        }

        r.done_cycle = done_o ? cycle : -1;
        r.checksum   = acc;
        return r;
    }

private:
    gen_mod_cpp<DATA_W, NUM>    gen_;
    sync_fifo_cpp<DATA_W, DEPTH> fifo_;
    fir_mod_cpp<DATA_W>         fir_;
    varlat_mod_cpp<DATA_W>      varlat_;
    sat_clamp_cpp<DATA_W>         sat_;
    sink_mod_cpp<DATA_W>        sink_;
};

} // namespace stream_model
