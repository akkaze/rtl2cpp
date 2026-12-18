// gen_mod 验证顶层：纯数据源，只有输出通道
module gen_mod_wrap (
  input  logic        clk,
  input  logic        rst_n,
  output logic        out_valid,
  input  logic        out_ready,
  output logic [15:0] out_data
);
  stream_if #(.DATA_W(16)) out_if (.clk(clk), .rst_n(rst_n));

  assign out_valid    = out_if.valid;
  assign out_data     = out_if.data;
  assign out_if.ready = out_ready;

  gen_mod #(.DATA_W(16), .NUM(16)) u_dut (.out_if(out_if.src));
endmodule
