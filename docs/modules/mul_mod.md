# 步骤 ② · mul_mod（无符号乘法器）

> 对应 RTL：`rtl/mul_mod.sv` · C++ 模型：`cpp_model/mul_mod_cpp.h`

第二个叶子模块，只被 `fir_mod` 实例化（`A_W=16, B_W=2, OUT_W=17`，计算 `2*x_d1`）。

## RTL 功能与端口

`p = a * b`：先把 `a/b` 零扩展到 `OUT_W`，相乘后截断到 `OUT_W`。

## C++ 模型

```cpp
template <int A_W, int B_W, int OUT_W>
class mul_mod_cpp {
public:
    static constexpr int LAT = 0;

    int compute(uint32_t a, uint32_t b, uint32_t& p) const
    {
        const uint64_t a_ext = a & mask<A_W>();
        const uint64_t b_ext = b & mask<B_W>();
        p = static_cast<uint32_t>(a_ext * b_ext) & mask<OUT_W>();
        return LAT;
    }
};
```

中间用 `uint64_t` 相乘，保证 `OUT_W ≤ 32` 时不会先溢出再截断，与 SV 位宽语义一致。

## latency 推导

纯组合 ⇒ **LAT = 0**。

## Driver / Monitor / Scoreboard 对拍

与步骤 ① 完全同构：Driver 每拍施加 `a/b`，Monitor 同拍采样 `p`，Scoreboard 判定
`p_rtl == p_model` 且 `resp - issue == 0`。

定向用例：`0×N`、`N×0`、`2×x_d1`（真实使用形态）、最大位宽截断。

对拍结果见 [对拍结果汇总](../verification.md)。
