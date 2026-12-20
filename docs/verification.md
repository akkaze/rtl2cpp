# 对拍结果汇总

全部 **10 个模块**的 Driver / Monitor / Scoreboard 对拍均通过。
9 个单模块判定**功能与 latency**（`resp_cycle - issue_cycle - stall == compute()`）；
顶层 `top` 严格判定 **checksum 与端到端 `done_cycle` 都和 C++ 预测完全相等**。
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
| ⑨ | `top` | 事务级事件递推，`done_cycle=679` | 16 笔，checksum=105 | PASS |
| ⑩ | `parallel_pipe` | `max(2,17)+18+1 = 36` | 116 笔 | PASS |

```text
100% tests passed, 0 tests failed out of 10
```

## 顶层端到端：C++ 预测 vs RTL 实测

```text
[CPP] done @ 679 cycles, checksum=105
[RTL] done @ 679 cycles, checksum=105
[top] PASS: 1 笔输出全部一致（功能 + latency）
```

- `top_cpp::compute()` 复用子模型得到 **checksum = 105**。
- 各阶段事件拍号按子模型 latency 递推，下游忙时用 `max` 计入等待。
- 最后一笔在第 647 拍进入 `sink`，再经过 `33-1` 拍完成：
  **C++ 预测与 RTL 实测均为 `done_cycle = 679`**。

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
./build/tb_top   # 严格比较 checksum 与 done_cycle，并生成 tb_top.vcd
```
