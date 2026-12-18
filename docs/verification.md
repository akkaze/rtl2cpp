# 对拍结果汇总

全部 **10 个模块**的 Driver / Monitor / Scoreboard 对拍均通过：
**功能逐笔一致，且 `resp_cycle - issue_cycle` 与 `compute()` 返回的 latency 严格相等。**

## 总览

| 步骤 | 模块 | latency 规则 | 激励规模 | 结果 |
|---|---|---|---|---|
| ① | `carry_adder` | 0（组合） | 200 笔（定向 3 + 随机 197） | PASS |
| ② | `mul_mod` | 0（组合） | 200 笔（定向 3 + 随机 197） | PASS |
| ③ | `fir_mod` | 0+0+0+1 = 1 | 116 笔（`0..15` + 随机 100） | PASS |
| ④ | `sat_mod` | 0（组合直通） | 113 笔（边界定向 13 + 随机 100） | PASS |
| ⑤ | `varlat_mod` | `bitwidth(din)+1` | 75 笔（全位宽档位 15 + 随机 60） | PASS |
| ⑥ | `gen_mod` | 0（当拍供数） | 16 笔 + valid 撤销检查 | PASS |
| ⑦ | `sync_fifo` | 1（写下拍可读） | 116 笔 | PASS |
| ⑧ | `sink_mod` | 0+1 = 1 | 16 笔累加序列 + `done_o` + checksum=120 | PASS |
| ⑨ | `top` | 端到端逐拍一致 | 16 笔 + `done_cycle` + checksum=105 | PASS |
| ⑩ | `pipe_mod` | `max(1,2)+0 = 2` | 116 笔 | PASS |

```text
100% tests passed, 0 tests failed out of 10
```

## 顶层端到端：C++ 预测 vs RTL 实测

```text
[CPP] done @ 79 cycles, checksum=105
[RTL] done @ 79 cycles, checksum=105
[top] PASS: 1 笔输出全部一致（功能 + latency）
```

**C++ 顶层模型预测的 `done_cycle = 79` 与 RTL 逐拍一致**，`checksum = 105` 与黄金参考一致。

## 逐笔延迟表（top_cpp 输出，与 RTL 逐拍对齐）

| i | issue | resp | 驻留拍数 | varlat_lat | y |
|---|---|---|---|---|---|
| 0 | 1 | 4 | 3 | 1 | 0 |
| 1 | 2 | 6 | 4 | 1 | 0 |
| 2 | 3 | 9 | 6 | 2 | 1 |
| 3 | 4 | 13 | 9 | 3 | 2 |
| 4 | 5 | 17 | 12 | 3 | 3 |
| 5 | 6 | 22 | 16 | 4 | 4 |
| 6 | 7 | 27 | 20 | 4 | 5 |
| 7 | 8 | 32 | 24 | 4 | 6 |
| 8 | 9 | 37 | 28 | 4 | 7 |
| 9 | 10 | 43 | 33 | 5 | 8 |
| 10 | 11 | 49 | 38 | 5 | 9 |
| 11 | 12 | 55 | 43 | 5 | 10 |
| 12 | 13 | 61 | 48 | 5 | 11 |
| 13 | 15 | 67 | 52 | 5 | 12 |
| 14 | 19 | 73 | 54 | 5 | 13 |
| 15 | 24 | 79 | 55 | 5 | 14 |

两个可直接读出的现象：

- **驻留时间 ≠ 各段 latency 之和**：第 0 笔驻留 3 拍（fifo 1 + fir 1 + varlat 1），
  之后逐笔增大到 55 拍——差值全部来自 `varlat_mod` 反压造成的排队。
- **issue 间隔后期拉大**：前 13 笔每拍发出一笔；第 13 笔起 issue 间隔变为 2、4、5 拍，
  说明 FIFO 已被填满、反压一直传到 `gen_mod`。瓶颈是 varlat 的"接收间隔 = lat+1"。

## 复现

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/tb_top   # 查看逐笔延迟表，并生成 tb_top.vcd 波形
```
