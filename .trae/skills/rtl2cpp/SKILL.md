---
name: rtl2cpp
description: Rewrite RTL modules into pure C++ latency models with per-module Driver/Monitor/Scoreboard checks. Use when converting SystemVerilog to C++ inside-out leaf-first, adding compute() latency returns, wiring Verilator verilate() testbenches, or writing mkdocs d2 docs for the flow. Do not use for RTL-only tasks without a C++ model.
---

# rtl2cpp：RTL → 纯 C++ 改造方法

把 SystemVerilog 模块**从内往外、从小往大**改写为纯 C++，每步用对拍保证功能与 latency 正确，并同步写 mkdocs 文档。

## 1. 改造顺序

1. 叶子先行：无子模块依赖的模块最先改；**被复用次数最多的最内层叶子排第一**（如 carry_adder 被 3 处实例化）。
2. 父模块 = 组装已验证子模型：C++ 类持有子模型对象，与 RTL 实例化结构一一对应。
3. 顶层最后：复用全部子模型做端到端逐拍对拍。
4. 命名同步：`xxx_mod.sv` → `xxx_mod_cpp.h`，类名 `xxx_mod_cpp`，小写蛇形，与 RTL 严格对应。

## 2. compute() 契约（每个模块统一）

- `int compute(...) const` **返回值就是 latency**；功能输出走引用（`uint32_t& y` 等）。
- `const` + 无状态、可重入；**时序状态显式外置**为参数（fir 的 x_d1/x_d2、sink 的 acc、fifo 的队列由调用方持有）。
- 固定延迟给 `static constexpr int LAT`；数据相关延迟（varlat）**没有 LAT 常量**，只能走返回值。
- 位宽语义集中在一个 `bit_util.h`：`mask<W>()` 截断、`sign_extend<W>()` 复刻 `$signed`。

## 3. latency 推导规则

| 结构 | 规则 |
|---|---|
| 纯组合 | LAT = 0 |
| 寄存一拍 | LAT = 1 |
| 串行复合 | 子模块返回值求和 + 自身寄存拍数（fir = 0+0+0+1） |
| 并行流水支路 | **std::max(各支路)** + 汇聚级（pipe_mod = max(1,2)+0）；快支路插对齐寄存器是"补齐到 max"，不累加 |
| 数据相关 | 运行时返回（varlat = bitwidth(din)+1） |

排队/反压**不属于**单模块 latency；驻留时间 = 各段 latency + 排队，只能在顶层逐拍仿真复现。模块 latency 一律在 `out_ready` 恒 1 下测量。

## 4. 每模块 Driver/Monitor/Scoreboard 对拍

- 带 `stream_if` 的模块先写 wrapper 展平为 `in_valid/in_ready/in_data/out_valid/out_ready/out_data`。
- Driver 驱动激励，输入握手拍记 `issue_cycle`，同一笔激励喂 C++ 模型并 `push_expected`。
- Monitor 在 `out_valid && out_ready` 拍采样，记 `resp_cycle`；组合模块同拍采样。
- Scoreboard 模板化，**输出用 std::tuple 表达**（单输出 1 元、carry_adder 双输出 2 元），判定 `resp - issue == compute()` 返回值。
- 通用流 runner 复用（fir/sat/varlat/fifo/pipe 共用）；gen（无输入）、sink（无输出流）、top（端到端）单独写 TB。
- 顶层对拍：C++ 模型先预测 `done_cycle` 与 checksum，RTL 跑完严格比较相等。

## 5. 构建

- 用 Verilator 官方 CMake 包的 **`verilate()`** 函数（`find_package(verilator HINTS ${VERILATOR_ROOT} REQUIRED)`），不要手写 add_custom_command 建库。
- lint waiver 按原工程需要：`-Wno-DECLFILENAME -Wno-UNUSEDSIGNAL -Wno-UNUSEDPARAM -Wno-WIDTHTRUNC -Wno-WIDTHEXPAND -Wno-SYNCASYNCNET`，黄金 RTL 不改。
- 每个模块一个 `add_test`，`ctest` 全过才算完成该步骤。

## 6. 文档与 d2 约定

- 每模块一页：RTL 功能 → C++ 模型 → latency 推导 → 对拍方法 → 结果链接；另有方法论页与结果汇总页（真实数值，不虚构）。
- d2：每图 `**.style.font-size: 20`，边标签同步放大 `(** -> **)[*].style.font-size: 20`，边默认蓝色描边 `(** -> **)[*].style.stroke: "#6c8ebf"`；结构图布局一律 `direction: down`（从上向下）；模块=矩形、数据源=椭圆 oval、存储=圆柱 cylinder，不用纯圆形；蓝=叶子/接口、绿=复合、橙=变延迟/对齐/反压、紫=顶层/Scoreboard、黄=C++ 模型；数据通路 `stroke-width: 2`；信号连接用 `shape: port`（`side: top/bottom`、`marker`，本地旧版不支持时以网页版为准）；时序用 sequence_diagram、总览用 grid、层次用嵌套容器。
- d2 语法以网页版 play.d2lang.com 为准；`top` 是保留字段，不能作容器名。
- 完成标准：该模块 ctest PASS + `mkdocs build` 无 ERROR，才进入下一模块。
