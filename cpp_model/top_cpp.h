#pragma once
// 改造步骤 9：顶层集成 —— 对应 rtl/stream_system.sv 中的 top
// 复用全部已验证子模型，做端到端逐拍仿真：
//   gen_mod → sync_fifo → fir_mod → varlat_mod → sat_mod → sink_mod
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
#include "sat_mod_cpp.h"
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
        // ---- fir_mod 状态 ----
        uint32_t x_d1 = 0, x_d2 = 0, y_reg = 0;
        bool valid_r = false;
        // ---- varlat_mod 状态 ----
        enum { idle, wait, done } vstate = idle;
        uint32_t data_r = 0;
        int vcnt = 0;
        // ---- sink_mod 状态 ----
        uint32_t acc = 0;
        int sink_cnt = 0;
        bool done_o = false;

        int cycle = 0;
        while (!done_o && cycle < max_cycles) {
            ++cycle;  // 进入第 cycle 拍

            // ================= 组合求值（上升沿前） =================
            const bool varlat_in_ready = (vstate == idle);
            const bool fir_in_ready    = !valid_r || varlat_in_ready;
            const bool fifo_in_ready   = (q.size() < static_cast<size_t>(DEPTH));

            const bool gen_valid  = !gen_done;
            uint32_t gen_data = 0;
            gen_.compute(gen_cnt, gen_data);

            const bool fifo_valid = !q.empty();
            const uint32_t fifo_data = fifo_valid ? q.front() : 0;

            const bool fir_valid = valid_r;
            const uint32_t fir_data = y_reg;

            const bool varlat_valid = (vstate == done);
            // sat_mod 组合直通、sink_mod ready 恒 1 ⇒ varlat.out.ready 恒 1
            uint32_t sat_data = 0;
            sat_.compute(data_r, sat_data);

            // ================= 握手事件 =================
            const bool gen_hs       = gen_valid && fifo_in_ready;
            const bool fifo_rd      = fifo_valid && fir_in_ready;
            const bool varlat_hs_in = fir_valid && varlat_in_ready;
            const bool sink_hs      = varlat_valid && !done_o;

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
            // fir_mod：输入握手优先，否则下游 ready 时清 valid_r
            if (fifo_rd) {
                uint32_t y_next = 0;
                fir_.compute(fifo_data, x_d1, x_d2, y_next);
                y_reg   = y_next;
                x_d2    = x_d1;
                x_d1    = fifo_data;
                valid_r = true;
            } else if (varlat_in_ready) {
                valid_r = false;
            }
            // varlat_mod：IDLE/WAIT/DONE 状态机，latency 来自 compute 返回值
            switch (vstate) {
                case idle:
                    if (varlat_hs_in) {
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
                    vstate = idle;  // out.ready 恒 1，当拍必传出
                    break;
            }
            // sink_mod：累加寄存一拍，cnt==NUM-1 时 done_o 拉高
            if (sink_hs && sink_cnt < NUM) {
                uint32_t acc_next = 0;
                sink_.compute(acc, sat_data, acc_next);
                acc = acc_next;
                r.resp_cycle.push_back(cycle);
                r.y.push_back(sat_data);
                if (sink_cnt == NUM - 1) done_o = true;
                ++sink_cnt;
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
    sat_mod_cpp<DATA_W>         sat_;
    sink_mod_cpp<DATA_W>        sink_;
};

} // namespace stream_model
