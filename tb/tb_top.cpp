// 步骤⑨ 对拍：top 端到端（C++ 模型 vs Verilator RTL）
// Driver：时钟/复位驱动整个自启动系统
// Monitor：done_o 拉高拍采样 checksum_o
// Scoreboard：只比较 checksum；top_cpp 是纯函数，不预测握手/排队/done_cycle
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

    // ---- 纯 C++ 顶层模型：for 循环复用子模型，返回 checksum + 单笔 latency ----
    stream_model::top_cpp<> model;
    const auto exp = model.compute();
    std::printf("[CPP] checksum=%u, path latency=%d\n", exp.checksum, exp.latency);
    std::printf("[CPP]  i  varlat_lat    y\n");
    for (size_t i = 0; i < exp.y.size(); ++i)
        std::printf("[CPP] %2zu  %10d  %4u\n",
                    i, exp.varlat_lat[i], exp.y[i]);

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

    // ---- Scoreboard：只判 checksum；lat=-1 表示不预测端到端拍数 ----
    sb.push_expected(std::tuple<uint32_t>{exp.checksum}, -1, 0);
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
