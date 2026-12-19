# 步骤 ③ · fir_mod（第一个复合模块）

> 对应 RTL：`rtl/stream_system.sv` 中 `fir_mod` · C++ 模型：`cpp_model/fir_mod_cpp.h`

**"从内往外"的第一步**：不改写任何新算法，只把已验证的 `shift_add_mul_cpp`、`serial_adder_cpp` **组装**成父模块，
结构与 RTL 的实例化一一对应。三个叶子都是多拍时序模块，父模块用一个 FSM 串行驱动它们。

## 内部结构

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

x_d1: x_d1\n历史状态 {
  style.fill: "#fff2cc"
  style.stroke: "#d6b656"
}
x_d2: x_d2\n历史状态 {
  style.fill: "#fff2cc"
  style.stroke: "#d6b656"
}

fir_mod: {
  style.fill: "#eef7ec"
  style.stroke: "#82b366"

  in_data: in_if.data
  out_data: out_if.data

  u_mul: ② shift_add_mul\n2×x_d1 LAT=2 {
    style.fill: "#dae8fc"
    style.stroke: "#6c8ebf"
  }
  u_add1: ① serial_adder\nx + 2·x_d1 LAT=18 {
    style.fill: "#dae8fc"
    style.stroke: "#6c8ebf"
  }
  u_add2: ① serial_adder\npartial + x_d2 LAT=18 {
    style.fill: "#dae8fc"
    style.stroke: "#6c8ebf"
  }
  reg: y_reg\n输出寄存 1 拍 {
    style.fill: "#ffe6cc"
    style.stroke: "#d79b00"
  }

  in_data -> u_add1
  u_mul -> u_add1: 2×x_d1
  u_add1 -> u_add2: partial
  u_add2 -> reg: total>>2
  reg -> out_data
}

x_d1 -> fir_mod.u_mul
x_d2 -> fir_mod.u_add2
```

功能：`y = (x + 2·x_d1 + x_d2) >> 2`；`x_d1/x_d2` 是前两拍输入。
父模块 FSM 依次启动 `mul → add1 → add2`，每级 `done` 后立即启动下一级，最后寄存输出。

## C++ 模型：子模型即成员

```cpp
template <int DATA_W = 16>
class fir_mod_cpp {
public:
    static constexpr int LAT = shift_add_mul_cpp<DATA_W, 2, DATA_W + 1>::LAT
                             + 2 * serial_adder_cpp<DATA_W + 2>::LAT + 1;

    int compute(uint32_t x, uint32_t x_d1, uint32_t x_d2, uint32_t& y) const
    {
        int lat = 0;
        uint32_t two_xd1 = 0;
        lat += mul_.compute(x_d1, 2, two_xd1);               // 2 拍

        uint32_t partial = 0, total = 0;
        bool c1 = false, c2 = false;
        lat += add1_.compute(x, two_xd1, false, partial, c1); // 18 拍
        lat += add2_.compute(partial, x_d2, false, total, c2); // 18 拍

        y = (total >> 2) & mask<DATA_W>();
        return lat + 1;      // 子模块延迟之和 + 1 拍输出寄存
    }

private:
    shift_add_mul_cpp<DATA_W, 2, DATA_W + 1> mul_;
    serial_adder_cpp<DATA_W + 2>     add1_, add2_;
};
```

两个关键点：

- **时序状态外置**：`x_d1/x_d2` 不作为成员，而是参数传入，`compute` 保持 `const` 纯函数；
  历史状态由调用方（TB / 顶层仿真器）按 RTL 的移位规则更新。
- **latency 是"算"出来的**：`return lat + 1`，其中 `lat` 累加三个子模块的返回值。
  叶子改成多拍后，父模块返回值自动从 1 变成 39。

## latency 推导

`2(mul) + 18(add1) + 18(add2) + 1(输出寄存) = 39` ⇒ **LAT = 39**。

## Driver / Monitor / Scoreboard 对拍

| 角色 | 组件 | 行为 |
|---|---|---|
| Driver | `StreamDriver` | 按 `in_valid/in_ready` 握手（FSM 运算期间 `in_ready=0`），握手拍记 `issue_cycle`，同笔激励调 `fir_mod_cpp::compute` 并维护 `x_d1/x_d2` |
| Monitor | `StreamMonitor` | `out_valid && out_ready` 拍采样 `out_data`，记 `resp_cycle` |
| Scoreboard | `Scoreboard<uint32_t>` | 逐笔比较 `y`；判定 `resp - issue == 39` |

```d2
shape: sequence_diagram
**.style.font-size: 26

drv: Driver
dut: fir_mod(RTL)
mdl: fir_mod_cpp
sb: Scoreboard
mon: Monitor

drv -> dut: 拍 t：握手 x {
  style.stroke: "#6c8ebf"
}
drv -> mdl: compute(x,x_d1,x_d2) → y, 39 {
  style.stroke: "#d6b656"
}
mdl -> sb: push_expected((y), 39, t) {
  style.stroke: "#d6b656"
}
dut -> mon: 拍 t+39：out_valid, y_rtl {
  style.stroke: "#82b366"
}
mon -> sb: check((y_rtl), t+39) {
  style.stroke: "#9673a6"
}
sb -> sb: y_rtl==y 且延迟==39 ⇒ PASS {
  style.stroke: "#9673a6"
  style.stroke-dash: 3
}
```

对拍结果见 [对拍结果汇总](../verification.md)。
