// 步骤② 对拍：shift_add_mul（逐位移位相加，LAT=B_W=16）
// Driver 在空闲拍拉高 start 并给出 a/b，等待 done；
// Monitor 在 done 拍采样 p；Scoreboard 判定功能与 resp-issue==B_W
#include "Vshift_add_mul.h"
#include "verilated.h"
#include <random>
#include <tuple>
#include "shift_add_mul_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    auto* dut = new Vshift_add_mul;

    tb::ClockDriver<Vshift_add_mul>      clk(dut);
    tb::StartDoneDriver<Vshift_add_mul> drv(dut);
    auto mon = tb::MakeMonitor([&] {
        return std::tuple<uint32_t>{dut->p};
    });
    tb::Scoreboard<uint32_t> sb("shift_add_mul");
    stream_model::shift_add_mul_cpp<16, 16, 32> model;

    dut->start = 0; dut->a = 0; dut->b = 0;
    clk.reset(3);

    std::mt19937 rng(43);
    const int N = 200;
    for (int i = 0; i < N; ++i) {
        uint32_t a, b;
        if (i == 0)      { a = 0;      b = 12345; }  // 0×N
        else if (i == 1) { a = 0xFFFF; b = 0xFFFF; } // 最大乘积
        else if (i == 2) { a = 100;    b = 2;     }  // fir 的真实使用形态 2*x
        else { a = rng() & 0xFFFF; b = rng() & 0xFFFF; }

        while (!drv.ready()) clk.tick();
        dut->a = a; dut->b = b;
        const auto issue = drv.start(clk.cycle());

        uint32_t p = 0;
        const int lat = model.compute(a, b, p);
        sb.push_expected(std::tuple<uint32_t>{p}, lat, *issue);

        clk.tick();
        drv.clear();

        while (!drv.done()) clk.tick();
        if (auto out = mon.sample_if(drv.done()))
            sb.check(*out, clk.cycle());
    }

    const int rc = sb.finish();
    delete dut;
    return rc;
}
