#pragma once
// Driver / Monitor / Scoreboard 通用封装
//   ClockDriver     : 时钟 + 复位，维护全局拍号
//   StreamDriver    : valid/ready 输入握手
//   StartDoneDriver : start/busy/done 多拍运算启动
//   ReadyDriver     : 纯输出模块，只驱动 out_ready
//   StreamMonitor   : 单输出流模块的 out_valid/out_ready 采样
//   Monitor         : 自定义采样函数（多输出 / checksum 等）
//   StreamEnv       : 把 StreamDriver + StreamMonitor + Scoreboard 组合成环境
#include <cstdint>
#include <functional>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>
#include "tb_common.h"

namespace tb {

template <typename DUT>
class ClockDriver {
public:
    explicit ClockDriver(DUT* dut) : dut_(dut) {}

    void reset(int cycles = 5) {
        dut_->clk = 0;
        dut_->rst_n = 0;
        for (int i = 0; i < cycles; ++i) tb::tick(dut_);
        dut_->rst_n = 1;
        dut_->eval();
        cycle_ = 0;  // 复位拍不计入对拍拍号
    }

    void tick() {
        dut_->clk = 1; dut_->eval();
        if (half_tick) half_tick();
        dut_->clk = 0; dut_->eval();
        if (half_tick) half_tick();
        ++cycle_;
    }

    uint64_t cycle() const { return cycle_; }

    // 可选半拍回调（如 VCD dump）
    std::function<void()> half_tick;

private:
    DUT* dut_;
    uint64_t cycle_ = 0;
};

template <typename DUT>
class StreamDriver {
public:
    explicit StreamDriver(DUT* dut) : dut_(dut) {}

    // 驱动一笔输入；valid=1 且 in_ready=1 时返回 issue 拍号
    std::optional<uint64_t> drive(bool valid, uint32_t data, uint64_t cycle) {
        dut_->in_valid = valid ? 1 : 0;
        dut_->in_data  = data;
        dut_->eval();
        if (valid && dut_->in_ready) return cycle;
        return std::nullopt;
    }

private:
    DUT* dut_;
};

template <typename DUT>
class StartDoneDriver {
public:
    explicit StartDoneDriver(DUT* dut) : dut_(dut) {}

    bool ready() const { return !dut_->busy; }

    std::optional<uint64_t> start(uint64_t cycle) {
        if (dut_->busy) return std::nullopt;
        dut_->start = 1;
        dut_->eval();
        return cycle;
    }

    void clear() {
        dut_->start = 0;
        dut_->eval();
    }

    bool done() const { return dut_->done; }

private:
    DUT* dut_;
};

template <typename DUT>
class ReadyDriver {
public:
    explicit ReadyDriver(DUT* dut) : dut_(dut) {}
    void drive() {
        dut_->out_ready = 1;
        dut_->eval();
    }

private:
    DUT* dut_;
};

template <typename DUT>
class StreamMonitor {
public:
    explicit StreamMonitor(DUT* dut) : dut_(dut) {}

    std::optional<std::tuple<uint32_t>> sample_if(bool valid) {
        if (!valid) return std::nullopt;
        return std::tuple<uint32_t>{dut_->out_data};
    }

private:
    DUT* dut_;
};

// 自定义采样：SampleFn 返回输出元组，sample_if 为真时才采样
template <typename SampleFn>
class Monitor {
public:
    using value_type = decltype(std::declval<SampleFn>()());

    explicit Monitor(SampleFn fn) : fn_(std::move(fn)) {}

    std::optional<value_type> sample_if(bool valid) {
        if (!valid) return std::nullopt;
        return fn_();
    }

private:
    SampleFn fn_;
};

template <typename SampleFn>
Monitor<SampleFn> MakeMonitor(SampleFn fn) {
    return Monitor<SampleFn>(std::move(fn));
}

// 流式模块环境：Driver + Monitor + Scoreboard
template <typename DUT>
class StreamEnv {
public:
    explicit StreamEnv(DUT* dut) : dut_(dut), clk_(dut), drv_(dut), mon_(dut) {}

    template <typename ModelFn>
    int run(const char* name, const std::vector<uint32_t>& stimuli, ModelFn model_fn) {
        Scoreboard<uint32_t> sb(name);

        dut_->in_valid  = 0;
        dut_->in_data   = 0;
        dut_->out_ready = 1;
        clk_.reset(5);

        size_t sent = 0, recv = 0;
        while (recv < stimuli.size() && clk_.cycle() < 100000) {
            const uint64_t cycle = clk_.cycle();

            // Driver：按 ready 握手，成功则同一笔激励喂给 C++ 模型
            const bool has = (sent < stimuli.size());
            auto issue = drv_.drive(has, has ? stimuli[sent] : 0, cycle);
            if (issue) {
                const auto exp = model_fn(stimuli[sent]);
                sb.push_expected(std::tuple<uint32_t>{exp.first}, exp.second, *issue);
                ++sent;
            }

            // Monitor：out_valid && out_ready 拍采样
            if (auto out = mon_.sample_if(dut_->out_valid && dut_->out_ready)) {
                sb.check(*out, cycle);
                ++recv;
            }
            clk_.tick();
        }

        if (recv < stimuli.size()) {
            std::printf("[%s] FAIL: 超时 sent=%zu recv=%zu/%zu\n",
                        name, sent, recv, stimuli.size());
            return 1;
        }
        return sb.finish();
    }

private:
    DUT* dut_;
    ClockDriver<DUT> clk_;
    StreamDriver<DUT> drv_;
    StreamMonitor<DUT> mon_;
};

} // namespace tb
