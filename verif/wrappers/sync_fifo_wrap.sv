// sync_fifo 验证顶层：stream_if → 扁平端口，count_o 一并引出
module sync_fifo_wrap (
  input  logic        clk,
  input  logic        rst_n,
  input  logic        in_valid,
  output logic        in_ready,
  input  logic [15:0] in_data,
  output logic        out_valid,
  input  logic        out_ready,
  output logic [15:0] out_data,
  output logic [3:0]  count_o
);
  stream_if #(.DATA_W(16)) in_if  (.clk(clk), .rst_n(rst_n));
  stream_if #(.DATA_W(16)) out_if (.clk(clk), .rst_n(rst_n));

  assign in_if.valid  = in_valid;
  assign in_if.data   = in_data;
  assign in_ready     = in_if.ready;

  assign out_valid    = out_if.valid;
  assign out_data     = out_if.data;
  assign out_if.ready = out_ready;

  sync_fifo #(.DATA_W(16), .DEPTH(8)) u_dut (
    .in_if(in_if.snk), .out_if(out_if.src), .count_o(count_o)
  );
endmodule
