# 步骤 ⑩ · parallel_pipe（并行流水 · max 综合）

> 对应 RTL：`rtl/parallel_pipe.sv` · C++ 模型：`cpp_model/parallel_pipe_cpp.h`

前面所有复合模块都是**串行**结构，latency 用**求和**综合（`fir` = 2+18+18+1 = 39）。
本步骤新增一个**并行流水**模块：两条支路同时从输入取数，末端汇聚。
它的 latency 综合规则是 **`std::max`**——这是与串行模块的本质区别。

`parallel_pipe` 是独立教学模块，不接入 `top`，不影响 `checksum = 105` 的黄金参考。

## 内部结构

```d2
direction: down
**.style.font-size: 20
(** -> **)[*].style.font-size: 20
(** -> **)[*].style.stroke: "#6c8ebf"

x: in_if.data {
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
}

parallel_pipe: {
  style.fill: "#eef7ec"
  style.stroke: "#82b366"

  branch_a: 支路 A · 快 {
    style.fill: "#f4f8fc"
    style.stroke: "#6c8ebf"
    u_mul_a: shift_add_mul\nx·3\n逐位 2 拍 {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
  }

  branch_b: 支路 B · 慢 {
    style.fill: "#f4f8fc"
    style.stroke: "#6c8ebf"
    u_add_b: serial_adder\nx+7\n逐位 17 拍 {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
  }

  u_add_y: serial_adder\n汇聚 a+b\n逐位 18 拍 {
    style.fill: "#d5e8d4"
    style.stroke: "#82b366"
  }

  branch_a.u_mul_a -> u_add_y: a {
    style.stroke-width: 2
  }
  branch_b.u_add_b -> u_add_y: b {
    style.stroke-width: 2
  }
}

x -> parallel_pipe.branch_a.u_mul_a
x -> parallel_pipe.branch_b.u_add_b
parallel_pipe.u_add_y -> y: out_if.data

y: {
  style.fill: "#d5e8d4"
  style.stroke: "#82b366"
}
```

- 支路 A：`shift_add_mul(x·3)` 逐位乘法 ⇒ `lat_a = 2`
- 支路 B：`serial_adder(x+7)` 逐位加法 ⇒ `lat_b = 17`
- 汇聚：慢支路完成后启动 `serial_adder(a+b)`，再寄存一拍输出 ⇒ `lat_y = 18 + 1 = 19`
- 输出 `y = (3x + x + 7)[15:0]`；输出反压时 `in_ready=0`，FSM 保持在当前阶段

## C++ 模型：每支路各调 compute，max 综合

```cpp
template <int DATA_W = 16>
class parallel_pipe_cpp {
public:
    static constexpr int LAT =
        (shift_add_mul_cpp<DATA_W, 2, DATA_W + 1>::LAT > serial_adder_cpp<DATA_W + 1>::LAT
             ? shift_add_mul_cpp<DATA_W, 2, DATA_W + 1>::LAT
             : serial_adder_cpp<DATA_W + 1>::LAT)
        + serial_adder_cpp<DATA_W + 2>::LAT + 1;

    int compute(uint32_t x, uint32_t& y) const
    {
        uint32_t a = 0;
        const int lat_a = mul_a_.compute(x, 3, a);          // 2
        uint32_t b = 0; bool cb = false;
        const int lat_b = add_b_.compute(x, 7, false, b, cb); // 17
        uint32_t sum = 0; bool cy = false;
        const int lat_y = add_y_.compute(a, b, false, sum, cy) + 1; // 18+1

        y = sum & mask<DATA_W>();
        return std::max(lat_a, lat_b) + lat_y;               // ★ max，不是求和
    }
};
```

## latency 推导：为什么是 max

两条支路在**同一拍**接受同一笔输入，并行推进，FSM 等两条都 `done` 后才启动汇聚加法：

```text
拍 t     ：输入 x 握手，mul 与 add_b 同拍启动
拍 t+2   ：支路 A 完成（mul done）
拍 t+17  ：支路 B 完成（add_b done），立即启动汇聚加法
拍 t+35  ：汇聚加法完成
拍 t+36  ：输出寄存一拍，out_valid=1
```

- 若错误地求和：`2 + 17 = 19`，意味着"先走 A 再走 B"，与硬件并行事实不符。
- 支路 A 的完成标志被锁存，等支路 B 完成后才一起启动汇聚级；
  这就是"补齐到 max"的实现，不产生额外端到端延迟。
- 因此：`LAT = max(2, 17) + 18 + 1 = 36`。

## Driver / Monitor / Scoreboard 对拍

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `StreamDriver` | 按 `in_valid/in_ready` 握手（FSM 运算期间 `in_ready=0`），握手拍记 `issue_cycle`，同笔激励调 `parallel_pipe_cpp::compute` |
| Monitor | `StreamMonitor` | `out_valid && out_ready` 拍采样 `out_data`，记 `resp_cycle` |
| Scoreboard | `Scoreboard<uint32_t>` | 功能 `y_rtl == y_model`；延迟 `resp - issue == 36` |

```d2
shape: sequence_diagram
**.style.font-size: 20

drv: Driver
dut: parallel_pipe(RTL)
mdl: parallel_pipe_cpp
sb: Scoreboard
mon: Monitor

drv -> dut: 拍 t：握手 x（两支路同时取数） {
  style.stroke: "#6c8ebf"
}
drv -> mdl: compute(x) → y, max(2,17)+19=36 {
  style.stroke: "#d6b656"
}
mdl -> sb: push_expected((y), 36, t) {
  style.stroke: "#d6b656"
}
dut -> mon: 拍 t+36：out_valid, y_rtl {
  style.stroke: "#82b366"
}
mon -> sb: check((y_rtl), t+36) {
  style.stroke: "#9673a6"
}
sb -> sb: y_rtl==y 且延迟==36 ⇒ PASS {
  style.stroke: "#9673a6"
  style.stroke-dash: 3
}
```

对拍结果见 [对拍结果汇总](../verification.md)。
