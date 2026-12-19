# 步骤 ⑧ · sink_mod（32-bit 逐位串行累加器）

> 对应 RTL：`rtl/stream_system.sv` 中 `sink_mod` · C++ 模型：`cpp_model/sink_mod_cpp.h`

第二个复合模块：**复用步骤①的 `serial_adder_cpp<32>`** 做逐位串行累加。
每笔输入启动一次 32 拍加法，结果回写 `acc`，再寄存一拍 ⇒ **LAT = 33**。
收到 `NUM` 笔后 `done_o` 拉高，`checksum_o` 即累加和。

## C++ 模型

```cpp
template <int DATA_W = 16>
class sink_mod_cpp {
public:
    static constexpr int LAT = serial_adder_cpp<32>::LAT + 1;  // 32 + 1

    int compute(uint32_t acc, uint32_t din, uint32_t& acc_next) const
    {
        bool cout = false;
        const int lat = acc_adder_.compute(acc, din & mask<DATA_W>(),
                                           false, acc_next, cout);
        return lat + 1;  // +1：结果回写 acc 的寄存拍
    }

private:
    serial_adder_cpp<32> acc_adder_;
};
```

与 `fir_mod` 同款套路：累加器状态 `acc` 外置为参数，latency 由子模块返回值 `+1` 推出。
**步骤①的一份加法器模型，至此已被 fir（2 处）与 sink（1 处）复用三次**——这就是"从内往外"的收益。

## latency 推导

`32(serial_adder 逐位) + 1(acc 回写寄存) = 33`：
拍 t 输入握手启动加法，拍 t+32 加法完成，拍 t+33 `checksum_o` 更新为 `acc+din`。

## Driver / Monitor / Scoreboard 对拍

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `StreamDriver` | 遵守 `in_ready`（累加期间为 0），握手拍记 `issue`，同拍调模型算出 `acc_next` 推期望 |
| Monitor | `Monitor`（按 `resp = issue+LAT` 采样） | 在 `checksum_o` 更新拍采样，记 `resp` |
| Scoreboard | `Scoreboard<uint32_t>` | 逐笔比较累加序列 `acc_i` 与 `lat == 33`；终值检查 `done_o == 1` 且 `checksum == 120` |

对拍结果见 [对拍结果汇总](../verification.md)。
