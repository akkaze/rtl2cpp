// 步骤⑩ 对拍：pipe_mod（并行流水，LAT = max(支路A=1, 支路B=2) + 0 = 2）
#include "Vpipe_mod_wrap.h"
#include "verilated.h"
#include <random>
#include <utility>
#include <vector>
#include "pipe_mod_cpp.h"
#include "stream_tb.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    std::vector<uint32_t> stim;
    for (uint32_t i = 0; i < 16; ++i) stim.push_back(i);
    std::mt19937 rng(11);
    for (int i = 0; i < 100; ++i) stim.push_back(rng() & 0xFFFF);

    stream_model::pipe_mod_cpp<16> model;
    auto fn = [&](uint32_t x) {
        uint32_t y = 0;
        const int lat = model.compute(x, y);  // std::max 综合两条并行支路
        return std::make_pair(y, lat);
    };
    return tb::run_stream_tb<Vpipe_mod_wrap>("pipe_mod", stim, fn);
}
