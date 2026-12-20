# 步骤 ⑨ · top（顶层集成 · 功能与总延迟对拍）

> 对应 RTL：`rtl/top.sv` · C++ 模型：`cpp_model/top_cpp.h`

最后一步复用全部已验证的子模型。`top_cpp::compute()` 仍是纯函数：
用 `for` 循环计算功能和 checksum，再用各子模型返回的 latency 做**事务级事件递推**，
不展开逐拍 ready/valid 波形，但严格预测 RTL 的 `done_cycle`。

## 功能与总延迟计算

- 按 `i = 0..NUM-1` 依次调用 `gen → fifo → fir → varlat → sat → sink` 的 `compute()`。
- `x_d1/x_d2` 和累加器 `acc` 作为局部状态外置；最终 `checksum = acc`。
- 单笔延迟不能直接相加得到系统总拍数。模型记录各阶段的事件拍号，下游忙时用 `max` 延后：
  - `fir` 上一笔输出被接收后，下一拍才能接收新输入；
  - `varlat` 输出交给 `sat` 后才回到空闲；
  - `sat` 的旧输出被 `sink` 取走当拍即可装入新数据；
  - `sink` 相邻两次输入握手至少间隔 `sink_lat` 拍。
- 最后一笔进入 `sink` 后，再经过 `sink_lat - 1` 拍，`done_o` 与 `checksum_o` 同拍更新：

```text
done_cycle = last_sink_input_cycle + sink_lat - 1
           = 647 + 33 - 1
           = 679
```

这种写法只复用子模型的功能与 latency 契约，不在 C++ 中复制 RTL 的逐拍状态机。

## Driver / Monitor / Scoreboard 对拍

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `ClockDriver` | 驱动复位/时钟，让自启动系统跑完 |
| Monitor | `Monitor` | `done_o` 拉高拍采样 `checksum_o` 与拍号 |
| Scoreboard | `Scoreboard<uint32_t>` | 严格判定 `checksum` 相等且 `done_cycle == 679` |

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
sb: Scoreboard\n功能 + 总延迟 {
  style.fill: "#e1d5e7"
  style.stroke: "#9673a6"
}

mdl -> sb: checksum=105, latency=679 {
  style.stroke: "#d6b656"
}
dut -> sb: checksum=105, done_cycle=679 {
  style.stroke: "#82b366"
  style.stroke-width: 2
}
sb -> sb: 两者完全相等 ⇒ PASS {
  style.stroke: "#9673a6"
  style.stroke-dash: 3
}
```

TB 还打印 16 笔数据的 `varlat_lat` 与 `y`，便于定位功能或调度差异。
数值结果见 [对拍结果汇总](../verification.md)。
