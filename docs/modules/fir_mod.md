# 步骤 ③ · fir_mod（第一个复合模块）

> 对应 RTL：`rtl/stream_system.sv` 中 `fir_mod` · C++ 模型：`cpp_model/fir_mod_cpp.h`

**"从内往外"的第一步**：不改写任何新算法，只把已验证的 `mul_mod_cpp`、`carry_adder_cpp` **组装**成父模块，
结构与 RTL 的实例化一一对应。

## 内部结构（d2 ports：连接到容器内的子模块端口）

```d2
direction: down
**.style.font-size: 20
(** -> **)[*].style.font-size: 20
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

  in_data: in_if.data {shape: port {side: top}}
  out_data: out_if.data {shape: port {side: bottom}}

  u_mul: ② mul_mod\n2×x_d1 {
    style.fill: "#dae8fc"
    style.stroke: "#6c8ebf"
    a: a {shape: port {side: top}}
    p: p {shape: port {side: bottom}}
  }
  u_add1: ① carry_adder\nx + 2·x_d1 {
    style.fill: "#dae8fc"
    style.stroke: "#6c8ebf"
    a: a {shape: port {side: top}}
    b: b {shape: port {side: top}}
    sum: sum {shape: port {side: bottom}}
  }
  u_add2: ① carry_adder\npartial + x_d2 {
    style.fill: "#dae8fc"
    style.stroke: "#6c8ebf"
    a: a {shape: port {side: top}}
    b: b {shape: port {side: top}}
    sum: sum {shape: port {side: bottom}}
  }
  reg: y_reg\n输出寄存 1 拍 {
    style.fill: "#ffe6cc"
    style.stroke: "#d79b00"
    d: d {shape: port {side: top}}
    q: q {shape: port {side: bottom}}
  }

  in_data -> u_add1.a
  u_mul.p -> u_add1.b
  u_add1.sum -> u_add2.a
  u_add2.sum -> reg.d: total>>2
  reg.q -> out_data
}

x_d1 -> fir_mod.u_mul.a
x_d2 -> fir_mod.u_add2.b
```

功能：`y = (x + 2·x_d1 + x_d2) >> 2`；`x_d1/x_d2` 是前两拍输入。

## C++ 模型：子模型即成员

```cpp
template <int DATA_W = 16>
class fir_mod_cpp {
public:
    static constexpr int LAT = 1;

    int compute(uint32_t x, uint32_t x_d1, uint32_t x_d2, uint32_t& y) const
    {
        int lat = 0;
        uint32_t two_xd1 = 0;
        lat += mul_.compute(x_d1, 2, two_xd1);              // ②

        uint32_t partial = 0, total = 0;
        bool c1 = false, c2 = false;
        lat += add1_.compute(x, two_xd1, false, partial, c1); // ①
        lat += add2_.compute(partial, x_d2, false, total, c2); // ①

        y = (total >> 2) & mask<DATA_W>();
        return lat + 1;      // 子模块延迟之和 + 1 拍输出寄存
    }

private:
    mul_mod_cpp<DATA_W, 2, DATA_W + 1> mul_;
    carry_adder_cpp<DATA_W + 2>     add1_, add2_;
};
```

两个关键点：

- **时序状态外置**：`x_d1/x_d2` 不作为成员，而是参数传入，`compute` 保持 `const` 纯函数；
  历史状态由调用方（TB / 顶层仿真器）按 RTL 的移位规则更新。
- **latency 是"算"出来的**：`return lat + 1`，其中 `lat` 累加三个子模块的返回值。
  将来若把乘法器改成 3 拍流水，只改 `mul_cpp.h`，父模块返回值自动正确。

## latency 推导

`0(mul) + 0(add1) + 0(add2) + 1(输出寄存) = 1` ⇒ **LAT = 1**。

## Driver / Monitor / Scoreboard 对拍

| 角色 | 行为 |
|---|---|
| Driver | 每拍驱动 `in_valid/in_data`（序列 `0..15` + 随机），`out_ready` 恒 1；输入握手拍记 `issue_cycle`，同时用同一笔激励调 `fir_mod_cpp::compute` 并维护 `x_d1/x_d2` |
| Monitor | `out_valid && out_ready` 拍采样 `out_data`，记 `resp_cycle` |
| Scoreboard | 逐笔比较 `y`；判定 `resp - issue == 1` |

```d2
shape: sequence_diagram
**.style.font-size: 20

drv: Driver
dut: fir_mod(RTL)
mdl: fir_mod_cpp
sb: Scoreboard
mon: Monitor

drv -> dut: 拍 t：握手 x {
  style.stroke: "#6c8ebf"
}
drv -> mdl: compute(x,x_d1,x_d2) → y, 1 {
  style.stroke: "#d6b656"
}
mdl -> sb: push_expected((y), 1, t) {
  style.stroke: "#d6b656"
}
dut -> mon: 拍 t+1：out_valid, y_rtl {
  style.stroke: "#82b366"
}
mon -> sb: check((y_rtl), t+1) {
  style.stroke: "#9673a6"
}
sb -> sb: y_rtl==y 且延迟==1 ⇒ PASS {
  style.stroke: "#9673a6"
  style.stroke-dash: 3
}
```

对拍结果见 [对拍结果汇总](../verification.md)。
