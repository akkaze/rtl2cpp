// 步骤② 对拍：mul_mod（组合，LAT=0），默认参数 A_W=B_W=16, OUT_W=32
#include "Vmul_mod.h"
#include "verilated.h"
#include <random>
#include <tuple>
#include "mul_mod_cpp.h"
#include "tb_common.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    auto* dut = new Vmul_mod;
    stream_model::mul_mod_cpp<16, 16, 32> model;
    tb::scoreboard<uint32_t> sb("mul_mod");

    std::mt19937 rng(43);
    const int N = 200;
    for (int i = 0; i < N; ++i) {
        uint32_t a, b;
        if (i == 0)      { a = 0;      b = 12345; }  // 0×N
        else if (i == 1) { a = 0xFFFF; b = 0xFFFF; } // 最大乘积
        else if (i == 2) { a = 100;    b = 2;     }  // fir 的真实使用形态 2*x
        else { a = rng() & 0xFFFF; b = rng() & 0xFFFF; }

        dut->a = a; dut->b = b;
        dut->eval();

        uint32_t p = 0;
        const int lat = model.compute(a, b, p);
        sb.push_expected(std::tuple<uint32_t>{p}, lat, i);
        sb.check(std::tuple<uint32_t>{dut->p}, i);
    }

    const int rc = sb.finish();
    delete dut;
    return rc;
}
