# 步骤 ④ · sat_clamp（饱和限幅器）

> 对应 RTL：`rtl/sat_clamp.sv` · C++ 模型：`cpp_model/sat_clamp_cpp.h`

比较器 + 3:1 mux 的**单拍寄存**模块：把有符号输入夹到 `[-1000, +1000]`，输出寄存一拍。

## C++ 模型

```cpp
template <int DATA_W = 16, int SAT_MAX = 1000, int SAT_MIN = -1000>
class sat_clamp_cpp {
public:
    static constexpr int LAT = 1;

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

比较/选择逻辑后跟一拍输出寄存 ⇒ **LAT = 1**。
反压时 `in.ready = !valid_r || out.ready`，`out.valid = valid_r`，数据保持稳定。

## Driver / Monitor / Scoreboard 对拍

用模板化流环境 `tb::StreamEnv`（`tb_env.h`：StreamDriver + StreamMonitor + Scoreboard），`out_ready` 恒 1：

| 定向激励 | 位模式 | 期望输出 | 检查点 |
|---|---|---|---|
| 边界内 | 999 / 1000 | 原值 | 不饱和 |
| 正饱和 | 1001 / 2000 / 0x7FFF | 1000 | 上夹紧 |
| 负边界 | 0xFC18（-1000） | -1000 | 不饱和 |
| 负饱和 | 0xFC17（-1001）/ 0x8000 | -1000 | 下夹紧 |
| 随机 | 100 笔任意 16 位 | 模型值 | 下一拍输出，lat=1 |

寄存模块在流环境中：输入握手后下一拍 `out_valid` 拉高，`resp - issue == 1`。

对拍结果见 [对拍结果汇总](../verification.md)。
