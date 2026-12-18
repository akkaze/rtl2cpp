// 步骤⑦ 对拍：sync_fifo（存储，LAT=1）
// out_ready 恒 1 时每笔数据写入后下一拍即被读出 ⇒ 逐笔 resp-issue==1
#include "Vsync_fifo_wrap.h"
#include "verilated.h"
#include <random>
#include <utility>
#include <vector>
#include "sync_fifo_cpp.h"
#include "stream_tb.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);

    std::vector<uint32_t> stim;
    for (uint32_t i = 0; i < 16; ++i) stim.push_back(i);
    std::mt19937 rng(10);
    for (int i = 0; i < 100; ++i) stim.push_back(rng() & 0xFFFF);

    stream_model::sync_fifo_cpp<16, 8> model;
    auto fn = [&](uint32_t x) {
        uint32_t y = 0;
        const int lat = model.compute(x, y);  // 恒等映射，LAT=1
        return std::make_pair(y, lat);
    };
    return tb::run_stream_tb<Vsync_fifo_wrap>("sync_fifo", stim, fn);
}
