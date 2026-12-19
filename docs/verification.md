# 对拍结果汇总

全部 **10 个模块**的 Driver / Monitor / Scoreboard 对拍均通过。
其中 9 个单模块同时判定**功能与 latency**（`resp_cycle - issue_cycle - stall == compute()`）；
顶层 `top` 只判定端到端 `checksum`——`top_cpp` 是纯函数，不模拟握手与排队。
所有 TB 统一使用 `verif/common/tb_env.h` 的模板组件（`ClockDriver` /
`StreamDriver` / `StartDoneDriver` / `ReadyDriver` / `Monitor` / `Scoreboard`）。

## 总览

| 步骤 | 模块 | latency 规则 | 激励规模 | 结果 |
|---|---|---|---|---|
| ① | `serial_adder` | `W`（逐位串行 16 拍） | 200 笔（定向 3 + 随机 197） | PASS |
| ② | `shift_add_mul` | `B_W`（逐位 16 拍） | 200 笔（定向 3 + 随机 197） | PASS |
| ③ | `fir_mod` | 2+18+18+1 = 39 | 116 笔（`0..15` + 随机 100） | PASS |
| ④ | `sat_clamp` | 1（输出寄存） | 113 笔（边界定向 13 + 随机 100） | PASS |
| ⑤ | `varlat_mod` | `bitwidth(din)+1` | 75 笔（全位宽档位 15 + 随机 60） | PASS |
| ⑥ | `gen_mod` | 0（当拍供数） | 16 笔 + valid 撤销检查 | PASS |
| ⑦ | `sync_fifo` | 1（写下拍可读） | 116 笔 | PASS |
| ⑧ | `sink_mod` | 32+1 = 33 | 16 笔累加序列 + `done_o` + checksum=120 | PASS |
| ⑨ | `top` | 纯函数，不预测端到端拍数 | 16 笔，checksum=105 | PASS |
| ⑩ | `parallel_pipe` | `max(2,17)+18+1 = 36` | 116 笔 | PASS |

```text
100% tests passed, 0 tests failed out of 10
```

## 顶层端到端：C++ 预测 vs RTL 实测

```text
[CPP] checksum=105, path latency=79
[RTL] done @ 679 cycles, checksum=105
[top] PASS: 1 笔输出功能一致（latency 未预测）
```

- `top_cpp::compute()` 按顺序复用子模型，得到 **checksum = 105**，与 RTL 一致。
- 单笔链路 latency = `0(gen) + 1(fifo) + 39(fir) + 5(varlat) + 1(sat) + 33(sink) = 79`。
- RTL 端到端 `done_cycle = 679` 包含 16 笔之间的重叠、FIFO 排队与反压，
  属于系统调度行为；纯函数模型不模拟这些细节，因此只作观测打印，不参与判定。

## 逐笔 `varlat_lat` 与 `y`（top_cpp 输出）

| i | varlat_lat | y |
|---|---|---|
| 0 | 1 | 0 |
| 1 | 1 | 0 |
| 2 | 2 | 1 |
| 3 | 3 | 2 |
| 4 | 3 | 3 |
| 5 | 4 | 4 |
| 6 | 4 | 5 |
| 7 | 4 | 6 |
| 8 | 4 | 7 |
| 9 | 5 | 8 |
| 10 | 5 | 9 |
| 11 | 5 | 10 |
| 12 | 5 | 11 |
| 13 | 5 | 12 |
| 14 | 5 | 13 |
| 15 | 5 | 14 |

## 复现

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/tb_top   # 查看 checksum / 单笔 latency / 逐笔 varlat 表，并生成 tb_top.vcd
```
