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


// ---------------- FIR (shift_add_mul + serial_adder×2，全部多拍时序) ----------------
//   mul(B_W=2) → add1(W=DATA_W+2) → add2(W=DATA_W+2) → 输出寄存(1)
//   LAT = 2 + (DATA_W+2) + (DATA_W+2) + 1 = 2*DATA_W + 7 = 39
module fir_mod #(
  parameter int DATA_W = 16
)(
  stream_if.snk in_if,
  stream_if.src out_if
);
  typedef enum logic [1:0] {S_IDLE, S_MUL, S_ADD1, S_ADD2} state_t;

  state_t state;
  logic [DATA_W-1:0] x_r, x_d1, x_d2, add2_b_r;
  logic [DATA_W:0]   two_xd1;
  logic [DATA_W+1:0] partial, total;
  logic [DATA_W-1:0] y_reg;
  logic              out_valid_r;

  logic start_mul, start_add1, start_add2;
  logic mul_busy, mul_done, add1_busy, add1_done, add2_busy, add2_done;

  // 单笔事务：空闲且无待取输出时才接收新输入
  assign in_if.ready  = (state == S_IDLE) && !out_valid_r;
  assign out_if.valid = out_valid_r;
  assign out_if.data  = y_reg;

  // 乘法器: 2 * x_d1（B_W=2，LAT=2）
  assign start_mul = (state == S_IDLE) && in_if.valid && in_if.ready;
  shift_add_mul #(
    .A_W   (DATA_W),
    .B_W   (2),
    .OUT_W (DATA_W + 1)
  ) u_mul (
    .clk   (in_if.clk),
    .rst_n (in_if.rst_n),
    .start (start_mul),
    .busy  (mul_busy),
    .done  (mul_done),
    .a     (x_d1),
    .b     (2'd2),
    .p     (two_xd1)
  );

  // 进位加法器 #1: x + 2*x_d1（LAT=DATA_W+2）
  assign start_add1 = (state == S_MUL) && mul_done;
  serial_adder #(.W(DATA_W + 2)) u_add1 (
    .clk   (in_if.clk),
    .rst_n (in_if.rst_n),
    .start (start_add1),
    .busy  (add1_busy),
    .done  (add1_done),
    .cin   (1'b0),
    .a     ({2'b00, x_r}),
    .b     ({1'b0, two_xd1}),
    .sum   (partial),
    .cout  ()
  );

  // 进位加法器 #2: partial + x_d2（LAT=DATA_W+2）
  assign start_add2 = (state == S_ADD1) && add1_done;
  serial_adder #(.W(DATA_W + 2)) u_add2 (
    .clk   (in_if.clk),
    .rst_n (in_if.rst_n),
    .start (start_add2),
    .busy  (add2_busy),
    .done  (add2_done),
    .cin   (1'b0),
    .a     (partial),
    .b     ({2'b00, add2_b_r}),
    .sum   (total),
    .cout  ()
  );

  always_ff @(posedge in_if.clk or negedge in_if.rst_n) begin
    if (!in_if.rst_n) begin
      state       <= S_IDLE;
      x_r         <= '0;
      x_d1        <= '0;
      x_d2        <= '0;
      add2_b_r    <= '0;
      y_reg       <= '0;
      out_valid_r <= 1'b0;
    end else begin
      case (state)
        S_IDLE: begin
          if (in_if.valid && in_if.ready) begin
            x_r      <= in_if.data;
            add2_b_r <= x_d2;
            x_d2     <= x_d1;
            x_d1     <= in_if.data;
            state    <= S_MUL;
          end
        end
        S_MUL:  if (mul_done)  state <= S_ADD1;
        S_ADD1: if (add1_done) state <= S_ADD2;
        S_ADD2: begin
          if (add2_done) begin
            y_reg       <= total[DATA_W+1:2];
            out_valid_r <= 1'b1;
            state       <= S_IDLE;
          end
        end
        default: state <= S_IDLE;
      endcase

      if (out_valid_r && out_if.ready)
        out_valid_r <= 1'b0;
    end
  end
endmodule


// ---------------- 数据接收 + 校验和 (32-bit serial_adder，逐位串行) ----------------
//   每笔累加需要 W=32 拍加法 + 1 拍结果寄存 ⇒ LAT = 33
module sink_mod #(
  parameter int DATA_W = 16,
  parameter int NUM    = 16
)(
  stream_if.snk in_if,
  output logic        done_o,
  output logic [31:0] checksum_o
);
  typedef enum logic {S_IDLE, S_ADD} state_t;

  state_t state;
  logic [7:0]  cnt;
  logic [31:0] acc, acc_sum;
  logic        done_r;
  logic        start_acc, acc_busy, acc_done;

  assign in_if.ready = (state == S_IDLE) && !done_r;
  assign start_acc   = (state == S_IDLE) && in_if.valid && in_if.ready;

  serial_adder #(.W(32)) u_acc (
    .clk   (in_if.clk),
    .rst_n (in_if.rst_n),
    .start (start_acc),
    .busy  (acc_busy),
    .done  (acc_done),
    .cin   (1'b0),
    .a     (acc),
    .b     ({{(32 - DATA_W){1'b0}}, in_if.data}),
    .sum   (acc_sum),
    .cout  ()
  );

  assign checksum_o = acc;
  assign done_o     = done_r;

  always_ff @(posedge in_if.clk or negedge in_if.rst_n) begin
    if (!in_if.rst_n) begin
      state  <= S_IDLE;
      cnt    <= '0;
      acc    <= '0;
      done_r <= 1'b0;
    end else begin
      case (state)
        S_IDLE: begin
          if (in_if.valid && in_if.ready)
            state <= S_ADD;
        end
        S_ADD: begin
          if (acc_done) begin
            acc   <= acc_sum;
            cnt   <= cnt + 1'b1;
            if (cnt == 8'(NUM - 1)) done_r <= 1'b1;
            state <= S_IDLE;
          end
        end
      endcase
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

  sat_clamp #(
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
