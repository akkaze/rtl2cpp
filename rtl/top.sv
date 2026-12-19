// 顶层集成：gen_mod → sync_fifo → fir_mod → varlat_mod → sat_clamp → sink_mod
// 依赖 rtl/stream_system.sv 中的 stream_if 与各子模块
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
