// 步骤③ 对拍：fir_mod（复合模块，LAT = 1+1+1+1 = 4）
// C++ 模型复用 shift_add_mul_cpp + 2×serial_adder_cpp；历史状态 x_d1/x_d2 由 Driver 侧维护
#include "Vfir_mod_wrap.h"
#include "verilated.h"
#include <random>
#include <utility>
#include <vector>
#include "fir_mod_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    std::vector<uint32_t> stim;
    for (uint32_t i = 0; i < 16; ++i) stim.push_back(i);  // 定向：top 同款序列
    std::mt19937 rng(7);
    for (int i = 0; i < 100; ++i) stim.push_back(rng() & 0xFFFF);

    stream_model::fir_mod_cpp<16> model;
    uint32_t x_d1 = 0, x_d2 = 0;  // 时序状态外置：仅在输入握手时移位
    auto fn = [&](uint32_t x) {
        uint32_t y = 0;
        const int lat = model.compute(x, x_d1, x_d2, y);
        x_d2 = x_d1;
        x_d1 = x;
        return std::make_pair(y, lat);
    };
    auto* dut = new Vfir_mod_wrap;
    tb::StreamEnv<Vfir_mod_wrap> env(dut);
    const int rc = env.run("fir_mod", stim, fn);
    delete dut;
    return rc;
}
