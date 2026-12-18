#pragma once
// 通用流式模块对拍 runner：Driver / Monitor / Scoreboard 一体流程
// 适用于端口为 in_valid/in_ready/in_data + out_valid/out_ready/out_data 的 wrapper
// （fir_mod / sat_mod / varlat_mod / sync_fifo / pipe_mod 共用）
//
// Driver  ：每拍驱动一笔激励，out_ready 恒 1（无反压 ⇒ latency 严格可判）
//           输入握手拍记 issue_cycle，同一笔激励喂给 C++ 模型
// Monitor ：out_valid && out_ready 拍采样 out_data，记 resp_cycle
// Scoreboard：逐笔比较数据，并判定 resp - issue == compute() 返回的 latency
#include <cstdint>
#include <cstdio>
#include <utility>
#include <vector>
#include "tb_common.h"

namespace tb {

template <typename DUT, typename ModelFn>
int run_stream_tb(const char* name, const std::vector<uint32_t>& stimuli,
                  ModelFn model_fn) {
    auto* dut = new DUT;
    scoreboard<uint32_t> sb(name);

    // 复位
    dut->clk = 0; dut->rst_n = 0;
    dut->in_valid = 0; dut->in_data = 0; dut->out_ready = 1;
    for (int i = 0; i < 5; ++i) tick(dut);
    dut->rst_n = 1;

    size_t sent = 0, recv = 0;
    uint64_t cycle = 0;
    const uint64_t max_cycles = 100000;
    while (recv < stimuli.size() && cycle < max_cycles) {
        ++cycle;
        // ---- Driver：驱动本拍输入（clk 低相位，组合求值后采样握手）----
        dut->in_valid  = (sent < stimuli.size()) ? 1 : 0;
        dut->in_data   = (sent < stimuli.size()) ? stimuli[sent] : 0;
        dut->out_ready = 1;
        dut->eval();

        const bool in_hs  = dut->in_valid && dut->in_ready;
        const bool out_hs = dut->out_valid && dut->out_ready;
        const uint32_t out_data = dut->out_data;

        if (in_hs) {
            // 同一笔激励调 C++ 模型：exp = (期望数据, latency)
            const auto exp = model_fn(stimuli[sent]);
            sb.push_expected(std::tuple<uint32_t>{exp.first}, exp.second, cycle);
            ++sent;
        }
        if (out_hs) {
            sb.check(std::tuple<uint32_t>{out_data}, cycle);
            ++recv;
        }
        tick(dut);
    }

    if (recv < stimuli.size()) {
        std::printf("[%s] FAIL: 超时 sent=%zu recv=%zu/%zu\n",
                    name, sent, recv, stimuli.size());
        delete dut;
        return 1;
    }
    const int rc = sb.finish();
    delete dut;
    return rc;
}

} // namespace tb
