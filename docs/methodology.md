# 改造方法论

本页记录把一个 RTL 模块改写为纯 C++ 的**标准流程**，以及保证 latency 正确的**对拍契约**。
所有模块都按同一套方法执行，区别只在模块本身的延迟语义。

## 1. 总原则：从内往外、从小往大

```d2
**.style.font-size: 20
(** -> **)[*].style.font-size: 20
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
    mul: ② mul_mod {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
    add1: ① carry_adder {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
    add2: ① carry_adder {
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
  sat: ④ sat_mod {
    style.fill: "#dae8fc"
    style.stroke: "#6c8ebf"
  }
  sink: ⑧ sink_mod {
    style.fill: "#eef7ec"
    style.stroke: "#82b366"
    acc: ① carry_adder W=32 {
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

1. **先叶子、后父模块**：没有任何子模块依赖的叶子（`carry_adder`、`mul_mod`）最先改写、最先对拍。
2. **复用次数优先**：`carry_adder` 被实例化 3 次，改写一次、三处受益，排第 ① 步。
3. **父模块 = 组装已验证的子模型**：`fir_mod_cpp.h` 内部持有 `mul_mod_cpp` 与两个 `carry_adder_cpp`，
   与 RTL 的实例化结构一一对应；`sink_mod_cpp.h` 复用 `carry_adder_cpp<32>`。
4. **顶层最后**：`top_cpp.h` 复用全部子模型做端到端逐拍对拍。
5. **文件名小写蛇形**：`carry_adder.sv` → `carry_adder_cpp.h`，与 RTL 模块名一一对应。

## 2. C++ 模型契约

每个模块一个 class，遵守同一条契约：

| 约定 | 内容 |
|---|---|
| 延迟走返回值 | `int compute(...)` 的**返回值就是 latency** |
| 功能输出走引用 | `uint32_t& sum, bool& cout` 等引用参数 |
| `const` + 无状态 | 模型可重入、可多线程；**时序状态显式外置**为参数（如 `fir` 的 `x_d1/x_d2`、`sink` 的 `acc`） |
| 延迟常量挂类上 | 固定延迟模块提供 `static constexpr int LAT`；数据相关延迟模块（`varlat`）**没有** LAT，只能走返回值 |
| 位宽语义显式 | 用 `bit_util.h` 的 `mask<W>()` / `sign_extend<W>()` 复刻 SV 的截断与 `$signed` |

## 3. latency 推导规则

| 模块类型 | 规则 | 例子 |
|---|---|---|
| 纯组合 | `LAT = 0` | `carry_adder`、`mul_mod`、`sat_mod`、`gen_mod`（输出是计数器直通） |
| 寄存一拍 | `LAT = 1` | `fir_mod`（输出寄存）、`sync_fifo`（写下拍可读）、`sink_mod`（累加寄存） |
| 复合模块（串行） | **子模块延迟之和 + 自身寄存拍数** | `fir`：`0(mul)+0(add)+0(add)+1 = 1`；`sink`：`0(add32)+1 = 1` |
| 复合模块（并行流水） | **各支路延迟取 max**（快支路插对齐寄存器补齐），再 + 汇聚级延迟 | `pipe_mod`：`max(0+1, 0+2)+0 = 2` |
| 数据相关延迟 | 运行时返回，无 LAT 常量 | `varlat`：`bitwidth(din)+1` |

!!! note "排队不是模块 latency"
    模块 latency 在**下游无反压**（`out_ready` 恒 1）时测量，只由模块自身结构决定。
    数据在系统中的**驻留时间 = 各段 latency + 排队等待**，排队由 `varlat` 反压引起，
    属于顶层行为，在步骤 ⑨ 用逐拍仿真验证，不计入任何单模块的 latency。

## 4. Driver / Monitor / Scoreboard 对拍架构

**每个模块**（包括最小的组合模块）都搭一套对拍环境：

```d2
direction: down
**.style.font-size: 20
(** -> **)[*].style.font-size: 20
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
mon -> sb: check(实际输出元组, resp) {
  style.stroke: "#9673a6"
}
```

- **Driver**：按 valid/ready 协议驱动激励；输入握手发生拍记为 `issue_cycle`。
  组合模块没有握手，输入施加拍即 `issue_cycle`。
- **Monitor**：只在 `out_valid && out_ready` 拍采样输出，记为 `resp_cycle`；
  组合模块在输入施加当拍采样。
- **Scoreboard**：期望队列按序弹出，做两项判定——

```text
功能：actual_data == expected_data
延迟：resp_cycle - issue_cycle == expected_latency   （无反压时严格相等）
```

## 5. 对拍时序（以 `fir_mod`，LAT=1 为例）

```d2
shape: sequence_diagram
**.style.font-size: 20

drv: Driver
dut: DUT(RTL)
mdl: C++ Model
sb: Scoreboard
mon: Monitor

drv -> dut: 拍 t：in_valid=1, in_data=x（握手） {
  style.stroke: "#6c8ebf"
}
drv -> mdl: compute(x, x_d1, x_d2, y) → 返回 1 {
  style.stroke: "#d6b656"
}
mdl -> sb: push_expected((y), lat=1, issue=t) {
  style.stroke: "#d6b656"
}
dut -> mon: 拍 t+1：out_valid=1, out_data=y_rtl {
  style.stroke: "#82b366"
}
mon -> sb: check((y_rtl), resp=t+1) {
  style.stroke: "#9673a6"
}
sb -> sb: y_rtl==y 且 (t+1)-t==1 ⇒ PASS {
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

## 7. 文档 d2 绘图约定

本文档所有图用 [d2](https://d2lang.com) 绘制，经 `mkdocs-d2-plugin` 嵌入。统一约定：

| 约定 | 取值 |
|---|---|
| 字号 | 节点与边标签均为 20：`**.style.font-size: 20` + `(** -> **)[*].style.font-size: 20` |
| 布局 | 结构图一律 `direction: down`（从上向下） |
| 边颜色 | 默认蓝色 `(** -> **)[*].style.stroke: "#6c8ebf"`，特殊路径单独着色覆盖 |
| 形状 | 模块=矩形；数据源=椭圆 `oval`；存储=圆柱 `cylinder`；**不使用纯圆形** |
| 配色 | 蓝 `#dae8fc/#6c8ebf`=叶子与接口；绿 `#d5e8d4/#82b366`=复合/存储；橙 `#ffe6cc/#d79b00`=变延迟/对齐寄存/反压；紫 `#e1d5e7/#9673a6`=顶层/Scoreboard；黄 `#fff2cc/#d6b656`=C++ 模型/历史状态 |
| 线型 | 数据通路 `stroke-width: 2`；反压、自检等辅助路径 `stroke-dash: 3` |
| 信号连接 | 用 `shape: port`（`side: top/bottom` 指定方位，`marker` 指定端点样式）：连线接到容器边界端口，如 `reg.q -> out_data`、`u_mul.p -> u_add1.b` |
| 图类型 | 时序=`shape: sequence_diagram`；层次=嵌套容器；步骤总览=`grid-rows/grid-columns` |

!!! note "语法以网页版为准"
    d2 语法以网页版 [play.d2lang.com](https://play.d2lang.com/) 的渲染为准；
    本地 d2 版本较旧时，个别新语法可能无法本地渲染，不做降级处理。
