// 步骤⑧ 对拍：sink_mod（32-bit 累加器，LAT = 0(add32)+1 = 1）
// Driver 每拍一笔输入；Monitor 在 tick 后采样 checksum_o（上拍握手的累加值本拍可见）；
// Scoreboard 逐笔判定累加序列与 latency=1，最后检查 done_o 与 checksum=120。
#include "Vsink_mod_wrap.h"
#include "verilated.h"
#include <cstdio>
#include <tuple>
#include <vector>
#include "sink_mod_cpp.h"
#include "tb_common.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    auto* dut = new Vsink_mod_wrap;
    stream_model::sink_mod_cpp<16> model;
    tb::scoreboard<uint32_t> sb("sink_mod");

    std::vector<uint32_t> stim;
    for (uint32_t i = 0; i < 16; ++i) stim.push_back(i);  // sum(0..15) = 120

    dut->clk = 0; dut->rst_n = 0; dut->in_valid = 0; dut->in_data = 0;
    for (int i = 0; i < 5; ++i) tb::tick(dut);
    dut->rst_n = 1;

    uint32_t acc = 0;
    size_t sent = 0;
    uint64_t cycle = 0;
    int errors = 0;
    while (!dut->done_o && cycle < 1000) {
        ++cycle;
        dut->in_valid = (sent < stim.size()) ? 1 : 0;
        dut->in_data  = (sent < stim.size()) ? stim[sent] : 0;
        dut->eval();

        const bool hs = dut->in_valid && dut->in_ready;  // in_ready 恒 1
        if (hs) {
            uint32_t acc_next = 0;
            const int lat = model.compute(acc, stim[sent], acc_next);
            sb.push_expected(std::tuple<uint32_t>{acc_next}, lat, cycle);
            acc = acc_next;
            ++sent;
        }
        tb::tick(dut);
        // tick 后累加寄存器已更新：resp = issue + 1
        if (hs) sb.check(std::tuple<uint32_t>{dut->checksum_o}, cycle + 1);
    }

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
