# 改造方法论

本页记录把一个 RTL 模块改写为纯 C++ 的**标准流程**，以及保证 latency 正确的**对拍契约**。
所有模块都按同一套方法执行，区别只在模块本身的延迟语义。

## 1. 总原则：从内往外、从小往大

```d2
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

top_mod: top 顶层 {
  style.fill: "#f5f0f7"
  style.stroke: "#9673a6"

  gen: ⑥ gen_mod {
    shape: oval
    style.fill: "#dae8fc"
    style.stroke: "#6c8ebf"
  }
  fifo: ⑦ sync_fifo {
    shape: cylinder
    style.fill: "#d5e8d4"
    style.stroke: "#82b366"
  }
  fir: ③ fir_mod {
    style.fill: "#eef7ec"
    style.stroke: "#82b366"
    mul: ② shift_add_mul {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
    add1: ① serial_adder {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
    add2: ① serial_adder {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
    mul -> add1: p
    add1 -> add2: sum
  }
  varlat: ⑤ varlat_mod {
    style.fill: "#ffe6cc"
    style.stroke: "#d79b00"
  }
  sat: ④ sat_clamp {
    style.fill: "#dae8fc"
    style.stroke: "#6c8ebf"
  }
  sink: ⑧ sink_mod {
    style.fill: "#eef7ec"
    style.stroke: "#82b366"
    acc: ① serial_adder W=32 {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
  }
  gen -> fifo
  fifo -> fir
  fir -> varlat
  varlat -> sat
  sat -> sink
}
```

1. **先叶子、后父模块**：没有任何子模块依赖的叶子（`serial_adder`、`shift_add_mul`）最先改写、最先对拍。
2. **复用次数优先**：`serial_adder` 被实例化 3 次，改写一次、三处受益，排第 ① 步。
3. **父模块 = 组装已验证的子模型**：`fir_mod_cpp.h` 内部持有 `shift_add_mul_cpp` 与两个 `serial_adder_cpp`，
   与 RTL 的实例化结构一一对应；`sink_mod_cpp.h` 复用 `serial_adder_cpp<32>`。
4. **顶层最后**：RTL 顶层在 `rtl/top.sv`；`top_cpp.h` 复用子模型的功能与 latency，
   用事务级事件递推预测 `done_cycle`，并与 RTL 严格比较 checksum 和总拍数。
5. **文件名小写蛇形**：`serial_adder.sv` → `serial_adder_cpp.h`，与 RTL 模块名一一对应。

## 2. C++ 模型契约

每个模块一个 class，遵守同一条契约：

| 约定 | 内容 |
|---|---|
| 延迟走返回值 | `int compute(...)` 的**返回值就是 latency** |
| 功能输出走引用 | `uint32_t& sum, bool& cout` 等引用参数 |
| `const` + 无状态 | 模型可重入、可多线程；**时序状态显式外置**为参数（如 `fir` 的 `x_d1/x_d2`、`sink` 的 `acc`） |
| 延迟常量挂类上 | 固定延迟模块提供 `static constexpr int LAT`；数据相关延迟模块（`varlat`）**没有** LAT，只能走返回值 |
| 位宽语义显式 | 用 `bit_util.h` 的 `mask<W>()` / `sign_extend<W>()` 复刻 SV 的截断与 `$signed` |

**分工是固定的**：

- **C++ 模型是纯函数**：`for` 循环算功能，返回值里带 latency 注解；
  **不摆流水、不 `wait()`、不要时钟**，不持有任何寄存器状态。
- **RTL 是真正的 MODULE**：用寄存器 / 流水线（`pipe[LAT]`）把延迟做到物理上。
- **契约**：C++ 模型是延迟的"承诺方"，RTL 是延迟的"执行方"，
  Scoreboard 验证两者对得上。

## 3. latency 推导规则

| 模块类型 | 规则 | 例子 |
|---|---|---|
| 纯组合 / 数据源 | `LAT = 0` | `gen_mod`（输出是计数器直通） |
| 逐位串行加法 | `LAT = W`（每拍 1 bit） | `serial_adder`：16/18/32 bit 分别 16/18/32 拍 |
| 逐位移位相加 | `LAT = B_W`（每拍 1 bit） | `shift_add_mul`：`2*x` 用 2 拍，16×16 用 16 拍 |
| 寄存一拍 | `LAT = 1` | `sat_clamp`（输出寄存）、`sync_fifo`（写下拍可读） |
| 复合模块（串行） | **子模块延迟之和 + 自身寄存拍数** | `fir`：`2(mul)+18(add1)+18(add2)+1 = 39`；`sink`：`32(add32)+1 = 33` |
| 复合模块（并行流水） | **各支路延迟取 max**，再 + 汇聚级延迟 | `parallel_pipe`：`max(2, 17)+18+1 = 36` |
| 数据相关延迟 | 运行时返回，无 LAT 常量 | `varlat`：`bitwidth(din)+1` |

!!! note "排队不是模块 latency"
    模块 latency 在**下游无反压**（`out_ready` 恒 1）时测量，只由模块自身结构决定。
    顶层总拍数还包含排队与反压；`top_cpp` 用各阶段事件拍号的 `max` 递推复现这些等待，
    最终 `done_cycle` 必须与 RTL 完全相等。

## 4. Driver / Monitor / Scoreboard 对拍架构

**每个模块**（包括最小的叶子模块）都搭一套对拍环境：

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

drv: Driver {
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
}
dut: DUT = RTL\nVerilator 模型 {
  style.fill: "#d5e8d4"
  style.stroke: "#82b366"
}
mdl: C++ Model\ncompute() {
  style.fill: "#fff2cc"
  style.stroke: "#d6b656"
}
mon: Monitor {
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
}
sb: Scoreboard {
  style.fill: "#e1d5e7"
  style.stroke: "#9673a6"
}

drv -> dut: 驱动输入端口 {
  style.stroke: "#6c8ebf"
  style.stroke-width: 2
}
drv -> mdl: 同一笔激励 {
  style.stroke: "#d6b656"
}
mdl -> sb: push_expected(输出元组, latency, issue) {
  style.stroke: "#d6b656"
}
dut -> mon: 采样输出端口 {
  style.stroke: "#82b366"
  style.stroke-width: 2
}
mon -> sb: check(实际输出元组, resp, stall) {
  style.stroke: "#9673a6"
}
```

- **Driver**：按 valid/ready 或 start/busy/done 协议驱动激励；**握手成功那拍**
  记为 `issue_cycle`，并用同一笔激励调用 C++ 模型拿 `(expected, latency)`。
- **Monitor**：在 `out_valid && out_ready` 或 `done` 拍采样 RTL 输出，记为 `resp_cycle`。
- **Scoreboard**：期望队列按序弹出，做两项判定——

```text
功能：actual_data == expected_data
延迟：resp_cycle - issue_cycle - stall == expected_latency
```

`stall` 是该事务在输出侧被反压的拍数；本工程各单模块 TB 都令 `out_ready` 恒 1，
因此 `stall = 0`，延迟判定退化为 `resp - issue == latency`。

## 5. 对拍时序（以 `fir_mod`，LAT=39 为例）

```d2
shape: sequence_diagram
**.style.font-size: 26

drv: Driver
dut: DUT(RTL)
mdl: C++ Model
sb: Scoreboard
mon: Monitor

drv -> dut: 拍 t：in_valid=1, in_data=x（握手） {
  style.stroke: "#6c8ebf"
}
drv -> mdl: compute(x, x_d1, x_d2, y) → 返回 39 {
  style.stroke: "#d6b656"
}
mdl -> sb: push_expected((y), lat=39, issue=t) {
  style.stroke: "#d6b656"
}
dut -> mon: 拍 t+39：out_valid=1, out_data=y_rtl {
  style.stroke: "#82b366"
}
mon -> sb: check((y_rtl), resp=t+39) {
  style.stroke: "#9673a6"
}
sb -> sb: y_rtl==y 且 (t+39)-t==39 ⇒ PASS {
  style.stroke: "#9673a6"
  style.stroke-dash: 3
}
```

## 6. 单模块改造五步法

1. **写模型**：新建 `cpp_model/<name>_cpp.h`，按 §2 契约实现 `compute()`，按 §3 推导 latency。
2. **写 wrapper**（仅带 `stream_if` 的模块）：在 `verif/wrappers/` 把接口展平成
   `in_valid/in_ready/in_data/out_valid/out_ready/out_data` 端口，Verilator 才能直接驱动。
3. **写 TB**：`verif/tb_<name>.cpp`，内含 Driver / Monitor / Scoreboard，按 §4 接线。
4. **跑对拍**：`ctest` 中新增一项，功能与 latency 全部通过才算完成本步骤。
5. **记录**：在 `docs/modules/<name>.md` 写下 latency 推导、对拍方法与结果，然后才进入下一模块。
6. **复用 TB 封装**：所有 TB 统一使用 `verif/common/tb_env.h` 的模板组件——
   `ClockDriver`、`StreamDriver` / `StartDoneDriver` / `ReadyDriver`、
   `StreamMonitor` / `Monitor`、`Scoreboard`，不在 TB 里手写驱动/采样循环。
7. **d2 布局**：文档所有 d2 图统一使用 **tala** 引擎渲染
   （`mkdocs.yml` 中 `plugins.d2.layout: tala`），并以本地 `mkdocs build` 通过为准。
