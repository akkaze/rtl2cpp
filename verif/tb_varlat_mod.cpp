// 步骤⑤ 对拍：varlat_mod（数据相关延迟 = bitwidth(din)+1）
// 激励覆盖全部位宽档位：0→1拍、1→2拍、2..3→3拍、4..7→4拍、8..15→5拍、…、0x8000→16拍
#include "Vvarlat_mod_wrap.h"
#include "verilated.h"
#include <random>
#include <utility>
#include <vector>
#include "varlat_mod_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    std::vector<uint32_t> stim = {
        0, 1, 2, 3, 4, 7, 8, 15, 16, 31, 255, 256, 1023, 0x8000, 0xFFFF
    };
    std::mt19937 rng(9);
    for (int i = 0; i < 60; ++i) stim.push_back(rng() & 0xFFFF);

    stream_model::varlat_mod_cpp<16> model;
    auto fn = [&](uint32_t x) {
        uint32_t y = 0;
        const int lat = model.compute(x, y);  // latency = bitwidth(x)+1，逐笔不同
        return std::make_pair(y, lat);
    };
    auto* dut = new Vvarlat_mod_wrap;
    tb::StreamEnv<Vvarlat_mod_wrap> env(dut);
    const int rc = env.run("varlat_mod", stim, fn);
    delete dut;
    return rc;
}
