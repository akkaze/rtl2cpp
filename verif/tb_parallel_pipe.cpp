// 步骤⑩ 对拍：parallel_pipe（并行流水，LAT = max(支路A=3, 支路B=3) + 1 = 4）
#include "Vparallel_pipe_wrap.h"
#include "verilated.h"
#include <random>
#include <utility>
#include <vector>
#include "parallel_pipe_cpp.h"
#include "tb_env.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    std::vector<uint32_t> stim;
    for (uint32_t i = 0; i < 16; ++i) stim.push_back(i);
    std::mt19937 rng(11);
    for (int i = 0; i < 100; ++i) stim.push_back(rng() & 0xFFFF);

    stream_model::parallel_pipe_cpp<16> model;
    auto fn = [&](uint32_t x) {
        uint32_t y = 0;
        const int lat = model.compute(x, y);  // std::max 综合两条并行支路
        return std::make_pair(y, lat);
    };
    auto* dut = new Vparallel_pipe_wrap;
    tb::StreamEnv<Vparallel_pipe_wrap> env(dut);
    const int rc = env.run("parallel_pipe", stim, fn);
    delete dut;
    return rc;
}
