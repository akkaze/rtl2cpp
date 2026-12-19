// 步骤⑧ 对拍：sink_mod（32-bit 逐位串行累加器，LAT = 32 + 1 = 33）
// Driver 遵守 in_ready；Monitor 在 resp = issue + LAT 拍采样 checksum_o；
// Scoreboard 判定累加序列与 latency，最后检查 done_o 与 checksum=120。
#include "Vsink_mod_wrap.h"
#include "verilated.h"
#include <cstdio>
#include <deque>
#include <tuple>
#include <utility>
#include <vector>
#include "sink_mod_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    auto* dut = new Vsink_mod_wrap;

    tb::ClockDriver<Vsink_mod_wrap>  clk(dut);
    tb::StreamDriver<Vsink_mod_wrap> drv(dut);
    auto mon = tb::MakeMonitor([&] {
        return std::tuple<uint32_t>{(uint32_t)dut->checksum_o};
    });
    tb::Scoreboard<uint32_t> sb("sink_mod");
    stream_model::sink_mod_cpp<16> model;

    std::vector<uint32_t> stim;
    for (uint32_t i = 0; i < 16; ++i) stim.push_back(i);  // sum(0..15) = 120

    dut->in_valid = 0; dut->in_data = 0;
    clk.reset(5);

    uint32_t acc = 0;
    size_t sent = 0, recv = 0;
    std::deque<std::pair<uint32_t, uint64_t>> pending;  // (期望 checksum, resp)

    while (recv < stim.size() && clk.cycle() < 100000) {
        const uint64_t cycle = clk.cycle();
        const bool has = (sent < stim.size());

        // Driver
        auto issue = drv.drive(has, has ? stim[sent] : 0, cycle);
        if (issue) {
            uint32_t acc_next = 0;
            const int lat = model.compute(acc, stim[sent], acc_next);
            sb.push_expected(std::tuple<uint32_t>{acc_next}, lat, *issue);
            pending.push_back({acc_next, *issue + lat});
            acc = acc_next;
            ++sent;
        }

        clk.tick();

        // Monitor：寄存器在 resp 拍可见
        if (!pending.empty() && pending.front().second == clk.cycle()) {
            if (auto out = mon.sample_if(true)) {
                sb.check(*out, clk.cycle());
                ++recv;
            }
            pending.pop_front();
        }
    }

    int errors = 0;
    if (!dut->done_o) {
        std::printf("[sink_mod] FAIL: 超时未收到 done_o\n");
        ++errors;
    }
    if (dut->checksum_o != 120u) {
        std::printf("[sink_mod] FAIL: checksum=%u 期望 120\n", dut->checksum_o);
        ++errors;
    }

    const int rc = sb.finish() | errors;
    delete dut;
    return rc;
}
