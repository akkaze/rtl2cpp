# 对拍结果汇总

全部 **10 个模块**的 Driver / Monitor / Scoreboard 对拍均通过：
**功能逐笔一致，且 `resp_cycle - issue_cycle` 与 `compute()` 返回的 latency 严格相等。**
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
| ⑨ | `top` | 端到端逐拍一致 | 16 笔 + `done_cycle` + checksum=105 | PASS |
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

**C++ 顶层模型预测的 `done_cycle = 679` 与 RTL 逐拍一致**，`checksum = 105` 与黄金参考一致。

## 逐笔延迟表（top_cpp 输出，与 RTL 逐拍对齐）

| i | issue | resp | 驻留拍数 | varlat_lat | y |
|---|---|---|---|---|---|
| 0 | 1 | 43 | 42 | 1 | 0 |
| 1 | 2 | 83 | 81 | 1 | 0 |
| 2 | 3 | 124 | 121 | 2 | 1 |
| 3 | 4 | 165 | 161 | 3 | 2 |
| 4 | 5 | 205 | 200 | 3 | 3 |
| 5 | 6 | 246 | 240 | 4 | 4 |
| 6 | 7 | 286 | 279 | 4 | 5 |
| 7 | 8 | 326 | 318 | 4 | 6 |
| 8 | 9 | 366 | 357 | 4 | 7 |
| 9 | 43 | 407 | 364 | 5 | 8 |
| 10 | 83 | 447 | 364 | 5 | 9 |
| 11 | 123 | 487 | 364 | 5 | 10 |
| 12 | 163 | 527 | 364 | 5 | 11 |
| 13 | 203 | 567 | 364 | 5 | 12 |
| 14 | 243 | 607 | 364 | 5 | 13 |
| 15 | 283 | 647 | 364 | 5 | 14 |

两个可直接读出的现象：

- **驻留时间 ≠ 各段 latency 之和**：第 0 笔驻留 42 拍（fifo 1 + fir 39 + varlat 1 + sat 1），
  之后逐笔增大到 364 拍——差值全部来自 FIFO/fir 排队与 `varlat_mod` 反压。
- **issue 间隔受 fir 吞吐限制**：前 8 笔每拍发出一笔（FIFO 仍能缓冲），
  第 9 笔起 issue 间隔稳定为 40 拍（fir 39 拍事务 + 1 拍空闲），
  说明瓶颈已经从 varlat 转移到多拍 `fir_mod`。

## 复现

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/tb_top   # 查看逐笔延迟表，并生成 tb_top.vcd 波形
```
