// 步骤⑨ 对拍：top 端到端（C++ 模型 vs Verilator RTL）
// C++ top_cpp 先预测 done_cycle 与 checksum；RTL 跑完后 Scoreboard 判定：
//   功能：checksum 相等（且等于黄金值 105）
//   延迟：RTL done_cycle == C++ 预测的 done_cycle（issue=0, resp=done_cycle）
#include "Vtop.h"
#include "verilated.h"
#include "verilated_vcd_c.h"

#include <cstdio>
#include <tuple>
#include "top_cpp.h"
#include "tb_common.h"

static vluint64_t g_time = 0;
static VerilatedVcdC* g_vcd = nullptr;

static void tick_half(Vtop* dut) {
    dut->eval();
    if (g_vcd) g_vcd->dump(g_time);
    ++g_time;
}

static void tick(Vtop* dut) {
    dut->clk = 1; tick_half(dut);
    dut->clk = 0; tick_half(dut);
}

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    Verilated::traceEverOn(true);

    // ---- 纯 C++ 顶层模型：预测 done_cycle / checksum / 每笔延迟 ----
    stream_model::top_cpp<> model;
    const auto exp = model.run();
    std::printf("[CPP] done @ %d cycles, checksum=%u\n", exp.done_cycle, exp.checksum);
    std::printf("[CPP]  i  issue  resp  dwell  varlat_lat    y\n");
    for (size_t i = 0; i < exp.y.size(); ++i) {
        std::printf("[CPP] %2zu  %5d  %4d  %5d  %10d  %4u\n",
                    (unsigned)i, exp.issue_cycle[i], exp.resp_cycle[i],
                    exp.resp_cycle[i] - exp.issue_cycle[i],
                    exp.varlat_lat[i], exp.y[i]);
    }

    // ---- Verilator RTL ----
    auto* dut = new Vtop;

    g_vcd = new VerilatedVcdC;
    dut->trace(g_vcd, 99);
    g_vcd->open("tb_top.vcd");

    dut->clk   = 0;
    dut->rst_n = 0;
    for (int i = 0; i < 5; ++i) tick(dut);
    dut->rst_n = 1;

    const int MAX_CYCLES = 50000;
    int cycles = 0;
    while (!dut->done_o && cycles < MAX_CYCLES) {
        tick(dut);
        ++cycles;
    }

    // ---- Scoreboard：checksum + done_cycle 双判定 ----
    tb::scoreboard<uint32_t> sb("top");
    sb.push_expected(std::tuple<uint32_t>{exp.checksum}, exp.done_cycle, 0);
    if (dut->done_o) {
        std::printf("[RTL] done @ %d cycles, checksum=%u\n",
                    cycles, (unsigned)dut->checksum_o);
        sb.check(std::tuple<uint32_t>{(uint32_t)dut->checksum_o},
                 (uint64_t)cycles);
    } else {
        std::printf("[TB] FAIL: timeout after %d cycles (done_o=0)\n", cycles);
    }
    int rc = sb.finish();

    if (dut->checksum_o != 105u) {
        std::printf("[TB] FAIL: 黄金参考 checksum 应为 105，实际 %u\n",
                    (unsigned)dut->checksum_o);
        rc = 1;
    }

    if (g_vcd) { g_vcd->close(); delete g_vcd; }
    delete dut;
    return rc;
}
