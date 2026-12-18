// 步骤⑥ 对拍：gen_mod（数据源，无输入端口）
// Driver 只负责 out_ready=1；Monitor 每拍采样输出；
// Scoreboard 判定数据序列 == 0..15 且当拍供数（issue=resp ⇒ LAT=0），
// 最后检查 16 笔发完后 out_valid 撤销。
#include "Vgen_mod_wrap.h"
#include "verilated.h"
#include <cstdio>
#include <tuple>
#include "gen_mod_cpp.h"
#include "tb_common.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    auto* dut = new Vgen_mod_wrap;
    stream_model::gen_mod_cpp<16, 16> model;
    tb::scoreboard<uint32_t> sb("gen_mod");

    dut->clk = 0; dut->rst_n = 0; dut->out_ready = 1;
    for (int i = 0; i < 5; ++i) tb::tick(dut);
    dut->rst_n = 1;

    int recv = 0;
    uint64_t cycle = 0;
    int errors = 0;
    while (recv < 16 && cycle < 1000) {
        ++cycle;
        dut->out_ready = 1;
        dut->eval();
        if (dut->out_valid && dut->out_ready) {
            uint32_t x = 0;
            const int lat = model.compute(recv, x);  // 期望数据 = 计数器序号
            sb.push_expected(std::tuple<uint32_t>{x}, lat, cycle);
            sb.check(std::tuple<uint32_t>{dut->out_data}, cycle);
            ++recv;
        }
        tb::tick(dut);
    }

    for (int k = 0; k < 3; ++k) {  // 发完后 out_valid 必须保持 0
        tb::tick(dut);
        dut->eval();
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
