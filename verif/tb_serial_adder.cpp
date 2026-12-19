// 步骤① 对拍：serial_adder（逐位串行，LAT=W=16）
// Driver 在空闲拍拉高 start 并给出 a/b/cin，等待 done；
// Monitor 在 done 拍采样 (sum,cout)；Scoreboard 判定功能与 resp-issue==W
#include "Vserial_adder.h"
#include "verilated.h"
#include <random>
#include <tuple>
#include "serial_adder_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    auto* dut = new Vserial_adder;

    tb::ClockDriver<Vserial_adder>                 clk(dut);
    tb::StartDoneDriver<Vserial_adder>            drv(dut);
    auto mon = tb::MakeMonitor([&] {
        return std::tuple<uint32_t, bool>{dut->sum, (bool)dut->cout};
    });
    tb::Scoreboard<uint32_t, bool> sb("serial_adder");
    stream_model::serial_adder_cpp<16> model;

    dut->start = 0; dut->a = 0; dut->b = 0; dut->cin = 0;
    clk.reset(3);

    std::mt19937 rng(42);
    const int N = 200;
    for (int i = 0; i < N; ++i) {
        uint32_t a, b;
        bool cin;
        if (i == 0)      { a = 0;      b = 0; cin = false; }  // 定向：全 0
        else if (i == 1) { a = 0xFFFF; b = 0; cin = true;  }  // 进位贯穿全链
        else if (i == 2) { a = 0xFFFF; b = 1; cin = false; }  // 溢出
        else { a = rng() & 0xFFFF; b = rng() & 0xFFFF; cin = (rng() & 1); }

        // Driver：等待空闲后启动
        while (!drv.ready()) clk.tick();
        dut->a = a; dut->b = b; dut->cin = cin;
        const auto issue = drv.start(clk.cycle());

        // 同一笔激励喂模型
        uint32_t sum = 0; bool cout = false;
        const int lat = model.compute(a, b, cin, sum, cout);
        sb.push_expected(std::tuple<uint32_t, bool>{sum, cout}, lat, *issue);

        clk.tick();
        drv.clear();

        // Monitor：done 拍采样
        while (!drv.done()) clk.tick();
        if (auto out = mon.sample_if(drv.done()))
            sb.check(*out, clk.cycle());
    }

    const int rc = sb.finish();
    delete dut;
    return rc;
}
