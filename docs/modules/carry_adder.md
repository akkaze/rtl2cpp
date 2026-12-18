# 步骤 ① · carry_adder（行波进位加法器）

> 对应 RTL：`rtl/carry_adder.sv` · C++ 模型：`cpp_model/carry_adder_cpp.h`

**为什么最先改它**：全工程被复用最多的叶子模块——`fir_mod` 实例化 2 次（18-bit）、
`sink_mod` 实例化 1 次（32-bit）。改写一次，三处直接受益。

## RTL 功能与端口

`sum = a + b + cin`，`cout` 为最高位进位。逐 bit 行波进位：

```text
sum[i] = a[i] ^ b[i] ^ c[i]
c[i+1] = (a[i]&b[i]) | (a[i]&c[i]) | (b[i]&c[i])
```

## C++ 模型

```cpp
template <int W>
class carry_adder_cpp {
public:
    static constexpr int LAT = 0;          // 纯组合

    int compute(uint32_t a, uint32_t b, bool cin,
                uint32_t& sum, bool& cout) const
    {
        a &= mask<W>(); b &= mask<W>();
        sum = 0;
        uint32_t c = cin ? 1u : 0u;
        for (int i = 0; i < W; ++i) {
            const uint32_t ai = (a >> i) & 1u;
            const uint32_t bi = (b >> i) & 1u;
            sum |= ((ai ^ bi ^ c) << i);
            c = (ai & bi) | (ai & c) | (bi & c);
        }
        cout = (c != 0);
        return LAT;                        // latency 走返回值
    }
};
```

- 模板参数 `W` 对应 SV 的 `parameter int W`，同一份模型覆盖 18-bit / 32-bit 三处实例。
- **逐 bit 循环**而不是直接写 `a+b`：与 RTL 的行波结构一一对应，后续换超前进位时改动点也一一对应。

## latency 推导

纯组合、无寄存器 ⇒ **LAT = 0**。输入施加当拍输出即有效。

## Driver / Monitor / Scoreboard 对拍

组合模块没有 valid/ready，对拍规则简化为**同拍判定**：

| 角色 | 行为 |
|---|---|
| Driver | 每拍施加一组 `a/b/cin`（含定向用例：全 0、全 1、进位链贯穿、随机），当拍记 `issue_cycle = t` |
| Monitor | 同拍采样 `sum/cout`，`resp_cycle = t` |
| Scoreboard | `sum/cout` 与模型一致；`resp - issue == 0` 恒成立 |

```d2
shape: sequence_diagram
**.style.font-size: 20

drv: Driver
dut: DUT(RTL)
mdl: carry_adder_cpp
sb: Scoreboard
mon: Monitor

drv -> dut: 拍 t：a, b, cin {
  style.stroke: "#6c8ebf"
}
drv -> mdl: compute(a,b,cin) → sum, cout, 0 {
  style.stroke: "#d6b656"
}
mdl -> sb: push_expected((sum,cout), lat=0, issue=t) {
  style.stroke: "#d6b656"
}
dut -> mon: 拍 t（同拍）：sum_rtl, cout_rtl {
  style.stroke: "#82b366"
}
mon -> sb: check((sum_rtl,cout_rtl), resp=t) {
  style.stroke: "#9673a6"
}
sb -> sb: 功能相等 且 resp-issue==0 ⇒ PASS {
  style.stroke: "#9673a6"
  style.stroke-dash: 3
}
```

对拍结果见 [对拍结果汇总](../verification.md)。
