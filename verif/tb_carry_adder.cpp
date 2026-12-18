// 步骤① 对拍：carry_adder（组合，LAT=0）
// Driver 每拍施加 a/b/cin（当拍即 issue），Monitor 同拍采样 (sum,cout)，
// Scoreboard 用二元 tuple 比较双输出，延迟判定 resp-issue==0
#include "Vcarry_adder.h"
#include "verilated.h"
#include <random>
#include <tuple>
#include "carry_adder_cpp.h"
#include "tb_common.h"

int main(int argc, char** argv) {
    Verilated::commandArgs(argc, argv);
    auto* dut = new Vcarry_adder;
    stream_model::carry_adder_cpp<16> model;
    tb::scoreboard<uint32_t, bool> sb("carry_adder");

    std::mt19937 rng(42);
    const int N = 200;
    for (int i = 0; i < N; ++i) {
        uint32_t a, b;
        bool cin;
        if (i == 0)      { a = 0;      b = 0; cin = false; }  // 定向：全 0
        else if (i == 1) { a = 0xFFFF; b = 0; cin = true;  }  // 进位贯穿全链
        else if (i == 2) { a = 0xFFFF; b = 1; cin = false; }  // 溢出
        else { a = rng() & 0xFFFF; b = rng() & 0xFFFF; cin = (rng() & 1); }

        // Driver：施加输入（组合模块无 clk，当拍 eval 即有效）
        dut->a = a; dut->b = b; dut->cin = cin;
        dut->eval();

        // C++ 模型：latency 走返回值，功能输出走引用
        uint32_t sum = 0; bool cout = false;
        const int lat = model.compute(a, b, cin, sum, cout);
        sb.push_expected(std::tuple<uint32_t, bool>{sum, cout}, lat, i);

        // Monitor：同拍采样，resp == issue ⇒ latency 必须为 0
        sb.check(std::tuple<uint32_t, bool>{dut->sum, (bool)dut->cout}, i);
    }

    const int rc = sb.finish();
    delete dut;
    return rc;
}
