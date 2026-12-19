// 步骤④ 对拍：sat_clamp（输出寄存一拍，LAT=1）
// 定向用例覆盖：正饱和、负饱和、边界、最小负数，另加随机
#include "Vsat_clamp_wrap.h"
#include "verilated.h"
#include <random>
#include <utility>
#include <vector>
#include "sat_clamp_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    std::vector<uint32_t> stim = {
        0, 999, 1000, 1001, 2000, 0x7FFF,          // 0 / 边界 / 正饱和
        0xFC18, 0xFC17, 0x8000, 0xFFFF,            // -1000 / -1001 / -32768 / -1
        14, 105, 5000
    };
    std::mt19937 rng(8);
    for (int i = 0; i < 100; ++i) stim.push_back(rng() & 0xFFFF);

    stream_model::sat_clamp_cpp<16> model;
    auto fn = [&](uint32_t x) {
        uint32_t y = 0;
        const int lat = model.compute(x, y);
        return std::make_pair(y, lat);
    };
    auto* dut = new Vsat_clamp_wrap;
    tb::StreamEnv<Vsat_clamp_wrap> env(dut);
    const int rc = env.run("sat_clamp", stim, fn);
    delete dut;
    return rc;
}
