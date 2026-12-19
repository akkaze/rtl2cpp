# 步骤 ① · serial_adder（逐位串行行波进位加法器）

> 对应 RTL：`rtl/serial_adder.sv` · C++ 模型：`cpp_model/serial_adder_cpp.h`

**为什么最先改它**：全工程被复用最多的叶子模块——`fir_mod` 实例化 2 次（18-bit）、
`sink_mod` 实例化 1 次（32-bit）。改写一次，三处直接受益。

## RTL 功能与端口

`sum = a + b + cin`，`cout` 为最高位进位。加法器**每拍只处理 1 bit**：

```text
sum[k]  = a[k] ^ b[k] ^ carry
carry   = (a[k]&b[k]) | (a[k]&carry) | (b[k]&carry)
```

- `start`：空闲拍有效，同一拍处理 bit 0
- `busy`：运算期间为 1，输入需保持到 `done`
- `done`：结果有效拍，持续 1 拍，`sum/cout` 已寄存

⇒ 从 `start` 到 `done` 共 **W 拍**，即 `LAT = W`。

## C++ 模型

```cpp
template <int W>
class serial_adder_cpp {
public:
    static constexpr int LAT = W;          // 每拍 1 bit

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
- `compute()` 仍是无状态纯函数；**多拍时序由 RTL 的 start/done 协议表达**，模型只返回总 latency。

## latency 推导

逐位串行、每拍 1 bit ⇒ **LAT = W**。16-bit 实例 16 拍、18-bit 实例 18 拍、32-bit 实例 32 拍。

## Driver / Monitor / Scoreboard 对拍

TB 统一使用 `verif/common/tb_env.h` 的模板组件：

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `StartDoneDriver` | 等待 `!busy`，拉高 `start` 并给出 `a/b/cin`，握手拍记 `issue_cycle` |
| Monitor | `Monitor`（done 采样） | `done` 拍采样 `(sum, cout)`，记 `resp_cycle` |
| Scoreboard | `Scoreboard<uint32_t, bool>` | 双输出整体比较；`resp - issue == W` |

```d2
shape: sequence_diagram
**.style.font-size: 20

drv: Driver
dut: DUT(RTL)
mdl: serial_adder_cpp
sb: Scoreboard
mon: Monitor

drv -> dut: 拍 t：start=1, a, b, cin {
  style.stroke: "#6c8ebf"
}
drv -> mdl: compute(a,b,cin) → sum, cout, W {
  style.stroke: "#d6b656"
}
mdl -> sb: push_expected((sum,cout), lat=W, issue=t) {
  style.stroke: "#d6b656"
}
dut -> mon: 拍 t+W：done=1, sum_rtl, cout_rtl {
  style.stroke: "#82b366"
}
mon -> sb: check((sum_rtl,cout_rtl), resp=t+W) {
  style.stroke: "#9673a6"
}
sb -> sb: 功能相等 且 resp-issue==W ⇒ PASS {
  style.stroke: "#9673a6"
  style.stroke-dash: 3
}
```

对拍结果见 [对拍结果汇总](../verification.md)。
