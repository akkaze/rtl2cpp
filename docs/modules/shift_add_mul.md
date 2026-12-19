# 步骤 ② · shift_add_mul（逐位移位相加乘法器）

> 对应 RTL：`rtl/shift_add_mul.sv` · C++ 模型：`cpp_model/shift_add_mul_cpp.h`

第二个叶子模块，只被 `fir_mod` / `parallel_pipe` 实例化（`A_W=16, B_W=2, OUT_W=17`，计算 `2*x` / `3*x`）。

## RTL 功能与端口

`p = a * b`：逐拍检查乘数 1 bit，命中则把被乘数累加进部分积，然后左移被乘数、右移乘数。

- `start`：空闲拍有效，同一拍处理乘数 bit 0
- `busy`：运算期间为 1，输入需保持到 `done`
- `done`：结果有效拍，持续 1 拍，`p` 已寄存

⇒ 共 **B_W 拍**，即 `LAT = B_W`。`fir`/`pipe` 中 `B_W=2`，所以各 2 拍。

## C++ 模型

```cpp
template <int A_W, int B_W, int OUT_W>
class shift_add_mul_cpp {
public:
    static constexpr int LAT = B_W;        // 每拍处理乘数 1 bit

    int compute(uint32_t a, uint32_t b, uint32_t& p) const
    {
        const uint64_t a_ext = a & mask<A_W>();
        const uint64_t b_ext = b & mask<B_W>();
        p = static_cast<uint32_t>(a_ext * b_ext) & mask<OUT_W>();
        return LAT;
    }
};
```

功能仍按位宽语义一次算完，latency 由 `start/done` 协议表达；中间用 `uint64_t` 相乘，
保证 `OUT_W ≤ 32` 时不会先溢出再截断。

## latency 推导

逐位处理乘数 ⇒ **LAT = B_W**：`fir` 的 `2*x_d1`、`pipe` 的 `3*x` 都是 2 拍；独立对拍用 16×16 即 16 拍。

## Driver / Monitor / Scoreboard 对拍

与步骤 ① 同构，统一使用 `tb_env.h`：

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `StartDoneDriver` | 等待 `!busy`，拉高 `start` 并给出 `a/b`，握手拍记 `issue_cycle` |
| Monitor | `Monitor`（done 采样） | `done` 拍采样 `p` |
| Scoreboard | `Scoreboard<uint32_t>` | `p_rtl == p_model` 且 `resp - issue == B_W` |

定向用例：`0×N`、`N×0`、`2×x`（fir 的真实使用形态）、最大位宽截断。

对拍结果见 [对拍结果汇总](../verification.md)。
