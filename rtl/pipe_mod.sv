// 流水线复合模块：两条并行支路 + 组合汇聚
//   支路 A：mul_mod(x*3) → 1 拍寄存 → 1 拍对齐寄存（等慢支路）
//   支路 B：carry_adder(x+7) → 2 拍寄存
//   汇  聚：carry_adder(a_align + b_reg2)，组合输出
// 整体 LAT = max(支路A=1, 支路B=2) + 汇聚0 = 2（并行支路取 max，不是求和）
module pipe_mod #(
  parameter int DATA_W = 16
)(
  stream_if.snk in_if,
  stream_if.src out_if
);
  // 全局使能：输出被反压时整条流水冻结（保证 valid/data 稳定）
  logic en;
  assign en = !(out_if.valid && !out_if.ready);
  assign in_if.ready = en;

  // valid 移位链：2 拍
  logic [1:0] vld;
  always_ff @(posedge in_if.clk or negedge in_if.rst_n) begin
    if (!in_if.rst_n) vld <= '0;
    else if (en)      vld <= {vld[0], in_if.valid && in_if.ready};
  end
  assign out_if.valid = vld[1];

  // ---- 支路 A：x*3 → a_reg（1 拍）→ a_align（对齐寄存，补齐到 max）----
  logic [DATA_W:0] a_next;
  mul_mod #(.A_W(DATA_W), .B_W(2), .OUT_W(DATA_W + 1)) u_mul_a (
    .a (in_if.data),
    .b (2'd3),
    .p (a_next)
  );
  logic [DATA_W:0] a_reg, a_align;
  always_ff @(posedge in_if.clk or negedge in_if.rst_n) begin
    if (!in_if.rst_n) begin
      a_reg <= '0; a_align <= '0;
    end else if (en) begin
      a_reg   <= a_next;
      a_align <= a_reg;
    end
  end

  // ---- 支路 B：x+7 → b_reg1 → b_reg2（2 拍）----
  logic [DATA_W:0] b_next;
  logic            b_cout;
  carry_adder #(.W(DATA_W + 1)) u_add_b (
    .cin  (1'b0),
    .a    ({1'b0, in_if.data}),
    .b    ((DATA_W + 1)'(7)),
    .sum  (b_next),
    .cout (b_cout)
  );
  logic [DATA_W:0] b_reg1, b_reg2;
  always_ff @(posedge in_if.clk or negedge in_if.rst_n) begin
    if (!in_if.rst_n) begin
      b_reg1 <= '0; b_reg2 <= '0;
    end else if (en) begin
      b_reg1 <= b_next;
      b_reg2 <= b_reg1;
    end
  end

  // ---- 汇聚：a_align + b_reg2（组合，0 拍）----
  logic [DATA_W+1:0] y_sum;
  logic              y_cout;
  carry_adder #(.W(DATA_W + 2)) u_add_y (
    .cin  (1'b0),
    .a    ({1'b0, a_align}),
    .b    ({1'b0, b_reg2}),
    .sum  (y_sum),
    .cout (y_cout)
  );
  assign out_if.data = y_sum[DATA_W-1:0];
endmodule
