# 步骤 ④ · sat_mod（饱和限幅器）

> 对应 RTL：`rtl/sat_mod.sv` · C++ 模型：`cpp_model/sat_mod_cpp.h`

比较器 + 3:1 mux 的**组合直通**模块：把有符号输入夹到 `[-1000, +1000]`。

## C++ 模型

```cpp
template <int DATA_W = 16, int SAT_MAX = 1000, int SAT_MIN = -1000>
class sat_mod_cpp {
public:
    static constexpr int LAT = 0;

    int compute(uint32_t din, uint32_t& dout) const
    {
        int32_t s = sign_extend<DATA_W>(din);   // 复刻 SV 的 $signed
        if (s > SAT_MAX)      s = SAT_MAX;
        else if (s < SAT_MIN) s = SAT_MIN;
        dout = static_cast<uint32_t>(s) & mask<DATA_W>();
        return LAT;
    }
};
```

关键点：**输入是位模式不是整数**。`0xFC17` 必须先按 `sign_extend<16>` 解释成 `-1001` 再比较，
输出同样转回 16 位位模式。位宽语义集中在 `bit_util.h`，不散落在各模型里。

## latency 推导

纯组合、无寄存 ⇒ **LAT = 0**。ready/valid 双向直通（`in.ready = out.ready`、`out.valid = in.valid`），
在流上不引入任何拍延迟。

## Driver / Monitor / Scoreboard 对拍

用通用流 runner（`stream_tb.h`），`out_ready` 恒 1：

| 定向激励 | 位模式 | 期望输出 | 检查点 |
|---|---|---|---|
| 边界内 | 999 / 1000 | 原值 | 不饱和 |
| 正饱和 | 1001 / 2000 / 0x7FFF | 1000 | 上夹紧 |
| 负边界 | 0xFC18（-1000） | -1000 | 不饱和 |
| 负饱和 | 0xFC17（-1001）/ 0x8000 | -1000 | 下夹紧 |
| 随机 | 100 笔任意 16 位 | 模型值 | 同拍输出，lat=0 |

组合直通模块在流 runner 中：`in_hs` 与 `out_hs` 发生在**同一拍**，`resp - issue == 0` 自动成立。

对拍结果见 [对拍结果汇总](../verification.md)。
