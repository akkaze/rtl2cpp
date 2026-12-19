# 步骤 ⑨ · top（顶层集成 · 端到端逐拍对拍）

> 对应 RTL：`rtl/stream_system.sv` 中 `top` · C++ 模型：`cpp_model/top_cpp.h`

最后一步：把全部已验证的子模型组装成系统级模型，
与 RTL 做**端到端逐拍对拍**——`checksum` 与 `done_cycle` 都必须严格一致。

## 顶层 C++ 模型：复用子模型 + 外置状态逐拍推进

`top_cpp` 内部持有全部子模型对象（`gen_mod_cpp` / `sync_fifo_cpp` / `fir_mod_cpp` /
`varlat_mod_cpp` / `sat_clamp_cpp` / `sink_mod_cpp`），`run()` 每拍分三段执行，
与 SV 的"组合求值 → NBA 更新"语义一一对应：

```text
while (!done_o) {
    ++cycle;
    1. 组合求值：由各模块当前状态算 ready/valid/data
                 （fir/sink 是单笔事务，运算期间 in_ready=0）
    2. 握手判定：gen_hs / fifo_rd / varlat_hs_in / sat_hs / sink_hs
    3. 状态更新：调子模型 compute() 算功能，再更新外置状态
                 （fifo 先 pop 后 push；fir 用 busy 计数器占 39 拍；
                   sink 用 busy 计数器占 33 拍后再回写 acc）
}
```

每个子模块的 `compute()` 在顶层被复用的位置：

| 子模型 | 顶层调用点 | 贡献 |
|---|---|---|
| `gen_mod_cpp` | 每拍生成 `gen_data` | 数据源 |
| `sync_fifo_cpp` | 入队时恒等映射 | 存储语义，队列由 `std::deque` 外置 |
| `fir_mod_cpp` | fir 输入握手时算 `y_next`，busy 计数 39 拍 | LAT=39 |
| `varlat_mod_cpp` | IDLE 接收时返回 `lat=bw+1` 驱动 FSM | 数据相关延迟 |
| `sat_clamp_cpp` | sat 输入握手时算限幅值，寄存一拍 | LAT=1 |
| `sink_mod_cpp` | sink 握手时算 `acc_next`，busy 计数 33 拍后回写 | LAT=33 |

## 驻留时间 = 各段 latency + 排队

`fir_mod`（39 拍/笔）与 `sink_mod`（33 拍/笔）都是单笔事务，处理期间 `in_ready=0`。
上游 `gen/fifo` 可以继续供数直到 FIFO 填满，因此每笔数据的**驻留时间**（`resp - issue`）
= 固定段延迟 + 在 FIFO/fir 中的排队等待。排队不属于任何单模块 latency，
只能在顶层用逐拍仿真复现——这正是顶层模型存在的意义。

## 对拍方法

```d2
direction: down
**.style.font-size: 20
(** -> **)[*].style.font-size: 20
(** -> **)[*].style.stroke: "#6c8ebf"

mdl: top_cpp\nrun() 预测 {
  style.fill: "#fff2cc"
  style.stroke: "#d6b656"
}
dut: top(RTL)\nVerilator {
  style.fill: "#d5e8d4"
  style.stroke: "#82b366"
}
sb: Scoreboard {
  style.fill: "#e1d5e7"
  style.stroke: "#9673a6"
}

mdl -> sb: push_expected((checksum), lat=done_cycle, issue=0) {
  style.stroke: "#d6b656"
}
dut -> sb: check((checksum_rtl), resp=done_cycle_rtl) {
  style.stroke: "#82b366"
  style.stroke-width: 2
}
sb -> sb: checksum 相等 且 done_cycle 严格相等 ⇒ PASS {
  style.stroke: "#9673a6"
  style.stroke-dash: 3
}
```

- `issue = 0`（系统自启动），`resp = done_cycle`，latency 判定等价于
  **C++ 预测的 done_cycle 与 RTL 实测逐拍一致**
- 附加黄金检查：`checksum == 105`
- TB 使用 `ClockDriver` 驱动复位/时钟，`Monitor` 在 `done_o` 拍采样 `checksum_o`，
  `Scoreboard` 同时判定 checksum 与 done_cycle
- TB 同时打印 16 笔数据的 `issue / resp / 驻留拍数 / varlat_lat` 表，供分析排队行为

对拍数值结果（done_cycle、逐笔延迟表）见 [对拍结果汇总](../verification.md)。
