# 步骤 ⑧ · sink_mod（32-bit 累加器）

> 对应 RTL：`rtl/stream_system.sv` 中 `sink_mod` · C++ 模型：`cpp_model/sink_mod_cpp.h`

第二个复合模块：**复用步骤①的 `carry_adder_cpp<32>`** 做累加，再加一拍累加寄存器。
收到 `NUM` 笔后 `done_o` 拉高，`checksum_o` 即累加和。

## C++ 模型

```cpp
template <int DATA_W = 16>
class sink_mod_cpp {
public:
    static constexpr int LAT = 1;

    int compute(uint32_t acc, uint32_t din, uint32_t& acc_next) const
    {
        bool cout = false;
        const int lat = acc_adder_.compute(acc, din & mask<DATA_W>(),
                                           false, acc_next, cout);
        return lat + 1;  // 0(add32) + 1(累加寄存)
    }

private:
    carry_adder_cpp<32> acc_adder_;
};
```

与 `fir_mod` 同款套路：累加器状态 `acc` 外置为参数，latency 由子模块返回值 `+1` 推出。
**步骤①的一份加法器模型，至此已被 fir（2 处）与 sink（1 处）复用三次**——这就是"从内往外"的收益。

## latency 推导

`0(carry_adder) + 1(acc 寄存) = 1`：拍 t 输入握手，拍 t+1 `checksum_o` 更新为 `acc+din`。

## Driver / Monitor / Scoreboard 对拍

| 角色 | 行为 |
|---|---|
| Driver | 每拍驱动一笔 `0..15`（in_ready 恒 1），握手拍记 `issue`，同拍调模型算出 `acc_next` 推期望 |
| Monitor | **tick 之后**采样 `checksum_o`：上拍握手的累加值本拍可见，`resp = issue + 1` |
| Scoreboard | 逐笔比较累加序列 `acc_i` 与 `lat == 1`；终值检查 `done_o == 1` 且 `checksum == sum(0..15) = 120` |

对拍结果见 [对拍结果汇总](../verification.md)。
