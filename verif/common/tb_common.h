#pragma once
// 对拍公共组件：时钟推进 + 通用 Scoreboard
// 输出用 std::tuple 统一表达，Expect 里只有一个输出字段：
//   单输出模块（fir/sat/varlat/...）：std::tuple<uint32_t>
//   双输出模块（serial_adder）     ：std::tuple<uint32_t, bool> = (sum, cout)
// 判定不变：功能 = 输出元组整体相等；延迟 = resp_cycle - issue_cycle == compute() 返回值
#include <cstdint>
#include <cstdio>
#include <deque>
#include <tuple>

namespace tb {

// 全拍推进：上升沿 eval + 下降沿 eval
template <typename DUT>
void tick(DUT* dut) {
    dut->clk = 1; dut->eval();
    dut->clk = 0; dut->eval();
}

namespace detail {
// 输出元组日志打印（元素需可显式转换为整型）
template <typename Tuple>
void log_outputs(const Tuple& t) {
    std::printf("(");
    std::apply([](const auto&... xs) {
        int n = 0;
        ((std::printf("%s%llu", (n++ ? "," : ""), (unsigned long long)xs)), ...);
    }, t);
    std::printf(")");
}
} // namespace detail

// 期望事务：输出元组是唯一输出字段，元素个数由模块决定
// 对拍契约：resp_cycle - issue_cycle - stall == compute() 返回值
template <typename... OUTS>
struct Expect {
    std::tuple<OUTS...> outputs;  // 单输出 1 元，双输出 2 元，以此类推
    int                 latency;  // compute() 返回的期望 latency
    uint64_t            issue;    // 输入握手拍（start 或 valid&&ready 拍）
};

template <typename... OUTS>
class Scoreboard {
public:
    explicit Scoreboard(const char* name) : name_(name) {}

    // lat >= 0：同时校验 latency；lat = -1：只校验功能（如 top 不预测握手/排队）
    void push_expected(std::tuple<OUTS...> outs, int lat, uint64_t issue) {
        q_.push_back({outs, lat, issue});
        if (lat >= 0) latency_checked_ = true;
    }

    // stall：该事务在输出侧被反压的拍数；无反压时为 0
    void check(std::tuple<OUTS...> outs, uint64_t resp, uint64_t stall = 0) {
        ++total_;
        if (q_.empty()) {
            std::printf("[%s/SB] FAIL: 期望队列为空却收到输出 @%llu\n",
                        name_, (unsigned long long)resp);
            ++errors_;
            return;
        }
        const Expect<OUTS...> e = q_.front();
        q_.pop_front();
        const bool func_ok = (outs == e.outputs);
        const uint64_t actual = resp - e.issue;
        const bool lat_ok = (e.latency < 0) ||
                            ((actual >= stall) &&
                             (actual - stall == static_cast<uint64_t>(e.latency)));
        if (!func_ok || !lat_ok) {
            std::printf("[%s/SB] FAIL: 实际", name_);
            detail::log_outputs(outs);
            std::printf(" 期望");
            detail::log_outputs(e.outputs);
            std::printf(" | resp-issue=%llu stall=%llu lat=%llu(期望%d) issue=%llu resp=%llu\n",
                        (unsigned long long)actual, (unsigned long long)stall,
                        (unsigned long long)(actual - stall), e.latency,
                        (unsigned long long)e.issue, (unsigned long long)resp);
            ++errors_;
        }
    }

    // 收尾：期望队列必须清空、零错误
    int finish() {
        if (!q_.empty()) {
            std::printf("[%s/SB] FAIL: 仍有 %zu 笔期望未收到输出\n", name_, q_.size());
            return 1;
        }
        if (errors_ > 0) {
            std::printf("[%s] FAIL: %d 处错误 / 共 %llu 笔\n",
                        name_, errors_, (unsigned long long)total_);
            return 1;
        }
        if (latency_checked_)
            std::printf("[%s] PASS: %llu 笔输出全部一致（功能 + latency）\n",
                        name_, (unsigned long long)total_);
        else
            std::printf("[%s] PASS: %llu 笔输出功能一致（latency 未预测）\n",
                        name_, (unsigned long long)total_);
        return 0;
    }

private:
    const char* name_;
    std::deque<Expect<OUTS...>> q_;
    uint64_t total_ = 0;
    int errors_ = 0;
    bool latency_checked_ = false;
};

} // namespace tb
