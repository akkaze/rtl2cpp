# 步骤 ⑨ · top（顶层集成 · 端到端功能对拍）

> 对应 RTL：`rtl/top.sv` · C++ 模型：`cpp_model/top_cpp.h`（仅测试调用）

最后一步：把全部已验证的子模型组装成系统级模型。
`top_cpp` 与其它模块保持同一改造方法——**纯函数 `compute()`**：
`for` 循环按输入顺序复用子模型算功能，返回值只带单笔链路的 latency 注解；
**不模拟握手、反压、FIFO 排队和逐拍状态**。

## 顶层 C++ 模型：复用子模型的纯函数

```cpp
template <int DATA_W = 16, int NUM = 16, int DEPTH = 8>
class top_cpp {
public:
    struct result {
        uint32_t checksum;            // 16 笔数据的累加和
        int latency;                  // 单笔数据走完整条链的 latency
        std::vector<int> varlat_lat;  // 每笔 varlat 的 latency
        std::vector<uint32_t> y;      // 每笔进入 sink 的值
    };

    result compute() const
    {
        uint32_t x_d1 = 0, x_d2 = 0, acc = 0;
        for (int i = 0; i < NUM; ++i) {
            int lat = 0;
            uint32_t x, f, y, v, s, acc_next;
            lat += gen_.compute(i, x);
            lat += fifo_.compute(x, f);          // 恒等映射，不建模队列深度
            lat += fir_.compute(f, x_d1, x_d2, y);
            x_d2 = x_d1; x_d1 = f;
            lat += varlat_.compute(y, v);
            lat += sat_.compute(v, s);
            lat += sink_.compute(acc, s, acc_next);
            acc = acc_next;
        }
        return {acc, /* 最后一笔 latency */ lat, ...};
    }
};
```

关键点与单模块完全一致：

- **功能靠循环**：按 `i = 0..NUM-1` 顺序调用子模型，历史状态 `x_d1/x_d2`、`acc` 用局部变量外置。
- **延迟靠返回值**：`lat` 累加各子模型 `compute()` 的返回值；不摆流水、不 `wait()`、不要时钟。
- **握手细节忽略**：不实现 ready/valid、FIFO 满、fir/sink 单笔事务、varlat 反压等调度逻辑。

## latency 推导

单笔链路：`gen(0) + fifo(1) + fir(39) + varlat(bw+1) + sat(1) + sink(33)`
= `74 + (bw+1)`。最后一笔 `bw=4` ⇒ **单笔 latency = 79**。

`top` 的 RTL 端到端 `done_cycle`（本配置实测 679 拍）还包含 16 笔数据之间的重叠与排队，
**不属于任何单模块 latency，也不由纯函数模型预测**；TB 只把 RTL 的 `done_cycle` 作为观测值打印。

## Driver / Monitor / Scoreboard 对拍

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `ClockDriver` | 驱动复位/时钟，让自启动系统跑完 |
| Monitor | `Monitor` | `done_o` 拉高拍采样 `checksum_o` |
| Scoreboard | `Scoreboard<uint32_t>` | 只比较 `checksum`（`lat = -1` 表示不预测端到端拍数） |

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

mdl: top_cpp\ncompute() 纯函数 {
  style.fill: "#fff2cc"
  style.stroke: "#d6b656"
}
dut: top(RTL)\nVerilator {
  style.fill: "#d5e8d4"
  style.stroke: "#82b366"
}
sb: Scoreboard\n只判 checksum {
  style.fill: "#e1d5e7"
  style.stroke: "#9673a6"
}

mdl -> sb: push_expected((checksum), lat=-1) {
  style.stroke: "#d6b656"
}
dut -> sb: check((checksum_rtl)) {
  style.stroke: "#82b366"
  style.stroke-width: 2
}
sb -> sb: checksum 相等 ⇒ PASS {
  style.stroke: "#9673a6"
  style.stroke-dash: 3
}
```

- 附加黄金检查：`checksum == 105`
- TB 打印 16 笔数据的 `varlat_lat` 与 `y`，以及 RTL 实测 `done_cycle`（仅观测，不参与判定）

对拍数值结果见 [对拍结果汇总](../verification.md)。
