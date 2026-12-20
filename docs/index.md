# stream_sys：RTL → 纯 C++ 改造记录

本工程把一个 SystemVerilog 流式数据处理系统，**从内往外、从小往大**逐模块改写为纯 C++ 模型，
并对**每一个模块**用 **Driver / Monitor / Scoreboard** 方法与 RTL 对拍，
单模块保证功能一致、且 **`compute()` 返回的 latency 与 RTL 实测延迟逐拍一致**；
顶层 `top` 的 **checksum 与端到端 `done_cycle` 也必须和 C++ 预测完全相等**。

## 系统流水线

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

gen: gen_mod\n计数器 LAT=0 {
  shape: oval
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
}
fifo: sync_fifo\n存储 LAT=1 {
  shape: cylinder
  style.fill: "#d5e8d4"
  style.stroke: "#82b366"
}
fir: fir_mod\nmul+2×adder LAT=39 {
  shape: rectangle
  style.fill: "#d5e8d4"
  style.stroke: "#82b366"
}
varlat: varlat_mod\n变延迟 bw+1 {
  shape: rectangle
  style.fill: "#ffe6cc"
  style.stroke: "#d79b00"
}
sat: sat_clamp\n饱和限幅 LAT=1 {
  shape: rectangle
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
}
sink: sink_mod\n累加 LAT=33 {
  shape: rectangle
  style.fill: "#d5e8d4"
  style.stroke: "#82b366"
}

gen -> fifo: if_s0 valid/ready/data {
  style.stroke-width: 2
}
fifo -> fir: if_s1 {
  style.stroke-width: 2
}
fir -> varlat: if_s2 {
  style.stroke-width: 2
}
varlat -> sat: if_s3 {
  style.stroke-width: 2
}
sat -> sink: if_s4 {
  style.stroke-width: 2
}
```

- 数据源：`gen_mod` 发出 `0..15` 共 16 笔数据
- 功能链：FIFO 缓冲 → FIR 滤波 `y=(x+2·x_d1+x_d2)>>2` → 数据相关延迟 → 饱和限幅 → 32-bit 累加
- 黄金参考：`checksum = 105`，`done_o` 在约 80~100 拍出现

## 模块层次图

`top` 内部按 RTL 实例化关系逐层复用子模型；括号内为该模块当前 latency：

```d2
direction: down
**.style.font-size: 26
(** -> **)[*].style.font-size: 26
(** -> **)[*].style.stroke: "#6c8ebf"

top_mod: top 顶层 {
  style.fill: "#f5f0f7"
  style.stroke: "#9673a6"

  gen: ⑥ gen_mod\n数据源 LAT=0 {
    shape: oval
    style.fill: "#dae8fc"
    style.stroke: "#6c8ebf"
  }
  fifo: ⑦ sync_fifo\n存储 LAT=1 {
    shape: cylinder
    style.fill: "#d5e8d4"
    style.stroke: "#82b366"
  }
  fir: ③ fir_mod\n复合 LAT=39 {
    style.fill: "#eef7ec"
    style.stroke: "#82b366"

    mul: ② shift_add_mul\nLAT=2 {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
    add1: ① serial_adder\nLAT=18 {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
    add2: ① serial_adder\nLAT=18 {
      style.fill: "#dae8fc"
      style.stroke: "#6c8ebf"
    }
    reg: y_reg\n输出寄存 1 拍 {
      style.fill: "#ffe6cc"
      style.stroke: "#d79b00"
    }
    mul -> add1: 2×x_d1
    add1 -> add2: partial
    add2 -> reg: total>>2
  }
  varlat: ⑤ varlat_mod\n变延迟 bw+1 {
    style.fill: "#ffe6cc"
    style.stroke: "#d79b00"
  }
  sat: ④ sat_clamp\n限幅 LAT=1 {
    style.fill: "#dae8fc"
    style.stroke: "#6c8ebf"
  }
  sink: ⑧ sink_mod\n累加 LAT=33 {
    style.fill: "#eef7ec"
    style.stroke: "#82b366"
    acc: ① serial_adder W=32\nLAT=32 {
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

## 改造顺序总览（从内往外、从小往大）

```d2
grid-rows: 4
grid-columns: 3
**.style.font-size: 26

s1: ① serial_adder\n逐位串行 LAT=W · 被复用3次 {
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
}
s2: ② shift_add_mul\n逐位移位相加 LAT=B_W {
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
}
s3: ③ fir_mod\n= mul + 2×adder + 寄存\nLAT=39 {
  style.fill: "#d5e8d4"
  style.stroke: "#82b366"
}
s4: ④ sat_clamp\nLAT=1 {
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
}
s5: ⑤ varlat_mod\nLAT=bitwidth(din)+1 {
  style.fill: "#ffe6cc"
  style.stroke: "#d79b00"
}
s6: ⑥ gen_mod\nLAT=0 {
  style.fill: "#dae8fc"
  style.stroke: "#6c8ebf"
}
s7: ⑦ sync_fifo\nLAT=1 {
  style.fill: "#d5e8d4"
  style.stroke: "#82b366"
}
s8: ⑧ sink_mod\n= adder32 + 寄存\nLAT=33 {
  style.fill: "#d5e8d4"
  style.stroke: "#82b366"
}
s9: ⑨ top\n复用全部子模型\n功能与总延迟对拍 {
  style.fill: "#e1d5e7"
  style.stroke: "#9673a6"
}
s10: ⑩ parallel_pipe\n并行流水\nLAT=max(2,17)+19=36 {
  style.fill: "#d5e8d4"
  style.stroke: "#82b366"
}
```

先改写**被复用次数最多的最内层叶子**（`serial_adder` 在 `fir_mod` 中用 2 次、`sink_mod` 中用 1 次），
再改写其余叶子，然后**用已验证的 C++ 子模型组装父模块**（`fir_mod`、`sink_mod`），
最后组装顶层 `top`，严格对拍 checksum 与端到端 `done_cycle`。

## 工程结构

```text
stream_sys/
├── CMakeLists.txt          # Verilator + C++ 模型 + 每模块对拍 TB
├── mkdocs.yml              # 本文档站点（mkdocs-d2-plugin）
├── rtl/                    # 黄金 RTL（不改动）
│   ├── serial_adder.sv
│   ├── shift_add_mul.sv
│   ├── sat_clamp.sv
│   ├── varlat_mod.sv
│   ├── parallel_pipe.sv         # 步骤 ⑩（并行流水，独立模块）
│   ├── stream_system.sv    # stream_if/gen/fifo/fir/sink
│   └── top.sv              # 顶层集成（步骤 ⑨）
├── cpp_model/              # 纯 C++ 模型（小写蛇形命名）
│   ├── bit_util.h          # 位宽掩码 / $signed 语义
│   ├── serial_adder_cpp.h   # 步骤 ①
│   ├── shift_add_mul_cpp.h           # 步骤 ②
│   ├── fir_mod_cpp.h           # 步骤 ③（复用 ①②）
│   ├── sat_clamp_cpp.h           # 步骤 ④
│   ├── varlat_mod_cpp.h        # 步骤 ⑤
│   ├── gen_mod_cpp.h           # 步骤 ⑥
│   ├── sync_fifo_cpp.h     # 步骤 ⑦
│   ├── sink_mod_cpp.h          # 步骤 ⑧（复用 ①）
│   ├── top_cpp.h # 步骤 ⑨（复用全部）
│   └── parallel_pipe_cpp.h # 步骤 ⑩（并行流水 max 综合）
├── verif/                  # 每模块 Driver/Monitor/Scoreboard 对拍
│   ├── common/             # tb_env.h 模板化 Driver / Monitor / Scoreboard
│   ├── wrappers/           # stream_if → 扁平端口的 SV wrapper
│   └── tb_*.cpp            # 每模块一个对拍 TB（统一用 tb_env.h 组件）
└── docs/                   # 本文档
```

## 构建

```bash
# Verilator 对拍 + C++ 模型单测
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure

# 文档站点（d2 需在 PATH 中）
export PATH=$HOME/go/bin:$PATH
mkdocs serve        # 或 mkdocs build
```
