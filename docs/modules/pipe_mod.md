# 步骤 ⑩ · pipe_mod（并行流水 · max 综合）

> 对应 RTL：`rtl/pipe_mod.sv` · C++ 模型：`cpp_model/pipe_mod_cpp.h`

前面所有复合模块都是**串行**结构，latency 用**求和**综合（`fir` = 0+0+0+1）。
本步骤新增一个**并行流水**模块：两条支路同时从输入取数，末端汇聚。
它的 latency 综合规则是 **`std::max`**——这是与串行模块的本质区别。

`pipe_mod` 是独立教学模块，不接入 `top`，不影响 `checksum = 105` 的黄金参考。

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

pipe_mod: {
  style.fill: "#eef7ec"
  style.stroke: "#82b366"

  branch_a: 支路 A · 快 {
    style.fill: "#f4f8fc"
    style.stroke: "#6c8ebf"
    u_mul_a: mul_mod\nx·3\n组合 0 拍 {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
    a_reg: 寄存 1 拍 {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
    a_align: 对齐寄存 1 拍\n等慢支路 {
      style.fill: "#ffe6cc"
      style.stroke: "#d79b00"
    }
    u_mul_a -> a_reg -> a_align
  }

  branch_b: 支路 B · 慢 {
    style.fill: "#f4f8fc"
    style.stroke: "#6c8ebf"
    u_add_b: carry_adder\nx+7\n组合 0 拍 {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
    b_reg1: 寄存 1 {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
    b_reg2: 寄存 2 {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
    u_add_b -> b_reg1 -> b_reg2
  }

  u_add_y: carry_adder\n汇聚 a+b\n组合 0 拍 {
    style.fill: "#d5e8d4"
    style.stroke: "#82b366"
  }

  branch_a.a_align -> u_add_y: a {
    style.stroke: "#d79b00"
    style.stroke-width: 2
  }
  branch_b.b_reg2 -> u_add_y: b {
    style.stroke: "#6c8ebf"
    style.stroke-width: 2
  }
}

x -> pipe_mod.branch_a.u_mul_a
x -> pipe_mod.branch_b.u_add_b
pipe_mod.u_add_y -> y: out_if.data

y: {
  style.fill: "#d5e8d4"
  style.stroke: "#82b366"
}
```

- 支路 A：`mul_mod(x·3)` 组合 + 1 拍寄存 ⇒ `lat_a = 1`
- 支路 B：`carry_adder(x+7)` 组合 + 2 拍寄存 ⇒ `lat_b = 2`
- 汇聚：`carry_adder(a+b)` 组合 ⇒ `lat_y = 0`
- 输出 `y = (3x + x + 7)[15:0]`，valid 由 2 级移位链给出；输出反压时整条流水冻结（`en` 全局使能）

## C++ 模型：每支路各调 compute，max 综合

```cpp
template <int DATA_W = 16>
class pipe_mod_cpp {
public:
    static constexpr int LAT = 2;  // max(1, 2) + 0

    int compute(uint32_t x, uint32_t& y) const
    {
        uint32_t a = 0;
        const int lat_a = mul_a_.compute(x, 3, a) + 1;        // 支路 A：0 + 1

        uint32_t b = 0; bool cb = false;
        const int lat_b = add_b_.compute(x, 7, b, cb) + 2;    // 支路 B：0 + 2

        uint32_t sum = 0; bool cy = false;
        const int lat_y = add_y_.compute(a, b, sum, cy);      // 汇聚：0

        y = sum & mask<DATA_W>();
        return std::max(lat_a, lat_b) + lat_y;                // ★ max，不是求和
    }

private:
    mul_mod_cpp<DATA_W, 2, DATA_W + 1> mul_a_;
    carry_adder_cpp<DATA_W + 1>        add_b_;
    carry_adder_cpp<DATA_W + 2>        add_y_;
};
```

## latency 推导：为什么是 max

两条支路在**同一拍**接受同一笔输入，并行推进：

```text
拍 t    ：输入 x 握手，两条支路同时开始
拍 t+1  ：支路 A 的结果已就绪（a_reg），但必须等支路 B
拍 t+2  ：支路 B 结果就绪（b_reg2），a_align 也恰好对齐 ⇒ 输出有效
```

- 若错误地求和：`1 + 2 = 3`，意味着"先走 A 再走 B"，与硬件并行事实不符。
- 快支路的**对齐寄存器** `a_align` 是"补齐到 max"的物理实现：它让 A 支路数据在 t+2 与 B 同步到达汇聚点，**不产生额外端到端延迟**。
- 因此：`LAT = max(lat_a, lat_b) + lat_y = max(1, 2) + 0 = 2`。

## Driver / Monitor / Scoreboard 对拍

| 角色 | 行为 |
|---|---|
| Driver | 每拍驱动一笔 `in_data`（`0..15` + 随机），`out_ready` 恒 1；握手拍记 `issue_cycle`，同笔激励调 `pipe_mod_cpp::compute` 拿期望 `y` 与 latency |
| Monitor | `out_valid && out_ready` 拍采样 `out_data`，记 `resp_cycle` |
| Scoreboard | 功能 `y_rtl == y_model`；延迟 `resp - issue == 2`（恒等于 max(1,2)） |

```d2
shape: sequence_diagram
**.style.font-size: 20

drv: Driver
dut: pipe_mod(RTL)
mdl: pipe_mod_cpp
sb: Scoreboard
mon: Monitor

drv -> dut: 拍 t：握手 x（两支路同时取数） {
  style.stroke: "#6c8ebf"
}
drv -> mdl: compute(x) → y, max(1,2)+0=2 {
  style.stroke: "#d6b656"
}
mdl -> sb: push_expected((y), 2, t) {
  style.stroke: "#d6b656"
}
dut -> mon: 拍 t+2：out_valid, y_rtl {
  style.stroke: "#82b366"
}
mon -> sb: check((y_rtl), t+2) {
  style.stroke: "#9673a6"
}
sb -> sb: y_rtl==y 且延迟==2 ⇒ PASS {
  style.stroke: "#9673a6"
  style.stroke-dash: 3
}
```

对拍结果见 [对拍结果汇总](../verification.md)。
