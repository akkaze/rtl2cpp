// 步骤⑥ 对拍：gen_mod（数据源，无输入端口）
// Driver 只驱动 out_ready=1；Monitor 每拍采样 out_valid/out_data；
// Scoreboard 判定数据序列 == 0..15（LAT=0），最后检查发完后 out_valid 撤销。
#include "Vgen_mod_wrap.h"
#include "verilated.h"
#include <cstdio>
#include <tuple>
#include "gen_mod_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    auto* dut = new Vgen_mod_wrap;

    tb::ClockDriver<Vgen_mod_wrap> clk(dut);
    tb::ReadyDriver<Vgen_mod_wrap> drv(dut);
    auto mon = tb::MakeMonitor([&] {
        return std::tuple<uint32_t>{dut->out_data};
    });
    tb::Scoreboard<uint32_t> sb("gen_mod");
    stream_model::gen_mod_cpp<16, 16> model;

    dut->out_ready = 1;
    clk.reset(5);

    int recv = 0;
    while (recv < 16 && clk.cycle() < 1000) {
        const uint64_t cycle = clk.cycle();
        drv.drive();
        if (auto out = mon.sample_if(dut->out_valid && dut->out_ready)) {
            uint32_t x = 0;
            const int lat = model.compute(recv, x);  // 期望数据 = 计数器序号
            sb.push_expected(std::tuple<uint32_t>{x}, lat, cycle);
            sb.check(*out, cycle);
            ++recv;
        }
        clk.tick();
    }

    int errors = 0;
    for (int k = 0; k < 3; ++k) {  // 发完后 out_valid 必须保持 0
        clk.tick();
        if (dut->out_valid) {
            std::printf("[gen_mod] FAIL: 16 笔发完后 out_valid 仍为 1\n");
            ++errors;
            break;
        }
    }

    const int rc = sb.finish() | errors;
    delete dut;
    return rc;
}
