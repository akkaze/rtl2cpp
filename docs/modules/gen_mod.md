# 步骤 ⑥ · gen_mod（数据发生器）

> 对应 RTL：`rtl/stream_system.sv` 中 `gen_mod` · C++ 模型：`cpp_model/gen_mod_cpp.h`

计数器数据源：输出 `0..15` 共 16 笔，发完后 `valid` 撤销。没有输入通道。

## C++ 模型

```cpp
template <int DATA_W = 16, int NUM = 16>
class gen_mod_cpp {
public:
    static constexpr int LAT = 0;

    int compute(uint32_t cnt, uint32_t& x) const
    {
        x = cnt & mask<DATA_W>();  // 输出 = 计数器直通
        return LAT;
    }
};
```

计数器状态 `cnt` 外置，模型只做"序号 → 数据"的映射。

## latency 推导

`out.data = cnt` 组合直通 ⇒ **LAT = 0**：数据源当拍供数，无输入可等，
对拍时 `issue = resp = 当拍`，延迟判定退化为 0。

## Driver / Monitor / Scoreboard 对拍

纯源模块没有输入端口，TB 使用 `tb_env.h` 中对应的模板组件：

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `ReadyDriver` | 只驱动 `out_ready = 1`，不注入任何数据 |
| Monitor | `Monitor` | 每拍检查 `out_valid && out_ready`，采样 `out_data` |
| Scoreboard | `Scoreboard<uint32_t>` | 用 `gen_mod_cpp.compute(recv)` 生成期望值，逐笔比较序列 `0..15`；附加检查：16 笔发完后 `out_valid` 必须保持 0 |

对拍结果见 [对拍结果汇总](../verification.md)。
