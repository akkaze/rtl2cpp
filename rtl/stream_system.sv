// ============================================================
//  流式数据处理系统 —— 顶层 + 常用模块
// ============================================================

interface stream_if #(
  parameter int DATA_W = 16
)(
  input logic clk,
  input logic rst_n
);
  logic              valid;
  logic              ready;
  logic [DATA_W-1:0] data;

  modport src (
    output valid, output data,
    input  ready, input  clk, input rst_n
  );
  modport snk (
    input  valid, input  data,
    output ready, input  clk, input rst_n
  );

  property p_stable_when_stalled;
    @(posedge clk) disable iff (!rst_n)
      (valid && !ready) |=> (valid && $stable(data));
  endproperty
  a_stable: assert property (p_stable_when_stalled)
    else $error("[stream_if] valid/data changed during stall");
endinterface


// ---------------- 数据发生器 (计数器) ----------------
module gen_mod #(
  parameter int DATA_W = 16,
  parameter int NUM    = 16
)(
  stream_if.src out_if
);
  logic [DATA_W-1:0] cnt;
  logic              done;

  assign out_if.valid = out_if.rst_n && !done;
  assign out_if.data  = cnt;

  always_ff @(posedge out_if.clk or negedge out_if.rst_n) begin
    if (!out_if.rst_n) begin
      cnt  <= '0;
      done <= 1'b0;
    end else if (out_if.valid && out_if.ready) begin
      if (cnt == DATA_W'(NUM - 1)) done <= 1'b1;
      else                         cnt  <= cnt + 1'b1;
    end
  end
endmodule


// ---------------- 同步 FIFO (存储) ----------------
module sync_fifo #(
  parameter int DATA_W = 16,
  parameter int DEPTH  = 8
)(
  stream_if.snk in_if,
  stream_if.src out_if,
  output logic [$clog2(DEPTH):0] count_o
);
  localparam int AW = $clog2(DEPTH);

  logic [DATA_W-1:0] mem [0:DEPTH-1];
  logic [AW:0]       wr_ptr, rd_ptr;
  logic              full, empty;

  assign full  = (wr_ptr[AW] != rd_ptr[AW]) &&
                 (wr_ptr[AW-1:0] == rd_ptr[AW-1:0]);
  assign empty = (wr_ptr == rd_ptr);

  assign in_if.ready  = !full;
  assign out_if.valid = !empty;
  assign out_if.data  = mem[rd_ptr[AW-1:0]];
  assign count_o      = wr_ptr - rd_ptr;

  always_ff @(posedge in_if.clk or negedge in_if.rst_n) begin
    if (!in_if.rst_n) begin
      wr_ptr <= '0;
      rd_ptr <= '0;
    end else begin
      if (in_if.valid && in_if.ready) begin
        mem[wr_ptr[AW-1:0]] <= in_if.data;
        wr_ptr              <= wr_ptr + 1'b1;
      end
      if (out_if.valid && out_if.ready)
        rd_ptr <= rd_ptr + 1'b1;
    end
  end
endmodule


// ---------------- FIR (mul_mod + carry_adder×2) ----------------
module fir_mod #(
  parameter int DATA_W = 16
)(
  stream_if.snk in_if,
  stream_if.src out_if
);
  logic [DATA_W-1:0] x_d1, x_d2, y_reg;
  logic              valid_r;

  // 乘法器: 2 * x_d1  → 17 bit
  logic [DATA_W:0] two_xd1;
  mul_mod #(
    .A_W   (DATA_W),
    .B_W   (2),
    .OUT_W (DATA_W + 1)
  ) u_mul (
    .a (x_d1),
    .b (2'd2),
    .p (two_xd1)
  );

  // 进位加法器 #1: x + 2*x_d1  (18 bit)
  logic [DATA_W+1:0] partial;
  logic              partial_cout;
  carry_adder #(.W(DATA_W + 2)) u_add1 (
    .cin  (1'b0),
    .a    ({2'b00, in_if.data}),
    .b    ({1'b0, two_xd1}),
    .sum  (partial),
    .cout (partial_cout)
  );

  // 进位加法器 #2: partial + x_d2  (18 bit)
  logic [DATA_W+1:0] total;
  logic              total_cout;
  carry_adder #(.W(DATA_W + 2)) u_add2 (
    .cin  (1'b0),
    .a    (partial),
    .b    ({2'b00, x_d2}),
    .sum  (total),
    .cout (total_cout)
  );

  // y = total >> 2
  logic [DATA_W-1:0] y_next;
  assign y_next = total[DATA_W+1:2];

  assign in_if.ready  = !valid_r || out_if.ready;
  assign out_if.valid = valid_r;
  assign out_if.data  = y_reg;

  always_ff @(posedge in_if.clk or negedge in_if.rst_n) begin
    if (!in_if.rst_n) begin
      x_d1 <= '0; x_d2 <= '0; y_reg <= '0; valid_r <= 1'b0;
    end else if (in_if.valid && in_if.ready) begin
      y_reg   <= y_next;
      x_d1    <= in_if.data;
      x_d2    <= x_d1;
      valid_r <= 1'b1;
    end else if (out_if.ready)
      valid_r <= 1'b0;
  end
endmodule


// ---------------- 数据接收 + 校验和 (32-bit carry_adder) ----------------
module sink_mod #(
  parameter int DATA_W = 16,
  parameter int NUM    = 16
)(
  stream_if.snk in_if,
  output logic        done_o,
  output logic [31:0] checksum_o
);
  logic [7:0]  cnt;
  logic [31:0] acc, acc_next, acc_addend;
  logic        acc_cout;

  assign in_if.ready = 1'b1;
  assign acc_addend  = {{(32 - DATA_W){1'b0}}, in_if.data};

  carry_adder #(.W(32)) u_acc (
    .cin  (1'b0),
    .a    (acc),
    .b    (acc_addend),
    .sum  (acc_next),
    .cout (acc_cout)
  );

  assign checksum_o = acc;

  always_ff @(posedge in_if.clk or negedge in_if.rst_n) begin
    if (!in_if.rst_n) begin
      cnt    <= '0;
      done_o <= 1'b0;
      acc    <= '0;
    end else if (in_if.valid && in_if.ready && !done_o) begin
      if (cnt < NUM) begin
        acc <= acc_next;
        cnt <= cnt + 1'b1;
        if (cnt == 8'(NUM - 1)) done_o <= 1'b1;
      end
    end
  end
endmodule


// ---------------- 顶层集成 ----------------
module top #(
  parameter int DATA_W = 16,
  parameter int NUM    = 16,
  parameter int DEPTH  = 8
)(
  input  logic        clk,
  input  logic        rst_n,
  output logic        done_o,
  output logic [31:0] checksum_o
);
  // 五段流通道
  stream_if #(.DATA_W(DATA_W)) u_if_s0 (.clk(clk), .rst_n(rst_n)); // gen    -> fifo
  stream_if #(.DATA_W(DATA_W)) u_if_s1 (.clk(clk), .rst_n(rst_n)); // fifo   -> fir
  stream_if #(.DATA_W(DATA_W)) u_if_s2 (.clk(clk), .rst_n(rst_n)); // fir    -> varlat
  stream_if #(.DATA_W(DATA_W)) u_if_s3 (.clk(clk), .rst_n(rst_n)); // varlat -> sat
  stream_if #(.DATA_W(DATA_W)) u_if_s4 (.clk(clk), .rst_n(rst_n)); // sat    -> sink

  logic [$clog2(DEPTH):0] fifo_count;

  gen_mod #(.DATA_W(DATA_W), .NUM(NUM)) u_gen (
    .out_if (u_if_s0.src)
  );

  sync_fifo #(.DATA_W(DATA_W), .DEPTH(DEPTH)) u_fifo (
    .in_if   (u_if_s0.snk),
    .out_if  (u_if_s1.src),
    .count_o (fifo_count)
  );

  fir_mod #(.DATA_W(DATA_W)) u_fir (
    .in_if  (u_if_s1.snk),
    .out_if (u_if_s2.src)
  );

  varlat_mod #(.DATA_W(DATA_W)) u_varlat (
    .in_if  (u_if_s2.snk),
    .out_if (u_if_s3.src)
  );

  sat_mod #(
    .DATA_W  (DATA_W),
    .SAT_MAX (1000),
    .SAT_MIN (-1000)
  ) u_sat (
    .in_if  (u_if_s3.snk),
    .out_if (u_if_s4.src)
  );

  sink_mod #(.DATA_W(DATA_W), .NUM(NUM)) u_sink (
    .in_if      (u_if_s4.snk),
    .done_o     (done_o),
    .checksum_o (checksum_o)
  );
endmodule
