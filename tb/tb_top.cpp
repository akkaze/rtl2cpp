// 步骤⑨ 对拍：top 端到端（C++ 模型 vs Verilator RTL）
// Driver：时钟/复位驱动整个自启动系统
// Monitor：done_o 拉高拍采样 checksum_o
// Scoreboard：checksum 相等，且 RTL done_cycle == C++ 预测 done_cycle
#include "Vtop.h"
#include "verilated.h"
#include "verilated_vcd_c.h"

#include <cstdio>
#include <tuple>
#include "top_cpp.h"
#include "tb_env.h"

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

    tb::ClockDriver<Vtop> clk(dut);
    auto mon = tb::MakeMonitor([&] {
        return std::tuple<uint32_t>{(uint32_t)dut->checksum_o};
    });
    tb::Scoreboard<uint32_t> sb("top");

    auto* vcd = new VerilatedVcdC;
    vluint64_t vcd_time = 0;
    dut->trace(vcd, 99);
    vcd->open("tb_top.vcd");
    clk.half_tick = [&] { vcd->dump(vcd_time++); };

    clk.reset(5);

    const int MAX_CYCLES = 50000;
    while (!dut->done_o && clk.cycle() < MAX_CYCLES) clk.tick();

    // ---- Scoreboard：checksum + done_cycle 双判定 ----
    sb.push_expected(std::tuple<uint32_t>{exp.checksum}, exp.done_cycle, 0);
    if (dut->done_o) {
        std::printf("[RTL] done @ %llu cycles, checksum=%u\n",
                    (unsigned long long)clk.cycle(), (unsigned)dut->checksum_o);
        if (auto out = mon.sample_if(true))
            sb.check(*out, clk.cycle());
    } else {
        std::printf("[TB] FAIL: timeout after %llu cycles (done_o=0)\n",
                    (unsigned long long)clk.cycle());
    }
    int rc = sb.finish();

    if (dut->checksum_o != 105u) {
        std::printf("[TB] FAIL: 黄金参考 checksum 应为 105，实际 %u\n",
                    (unsigned)dut->checksum_o);
        rc = 1;
    }

    vcd->close();
    delete vcd;
    delete dut;
    return rc;
}
