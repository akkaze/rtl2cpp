// sink_mod 验证顶层：只有输入通道 + done_o/checksum_o
module sink_mod_wrap (
  input  logic        clk,
  input  logic        rst_n,
  input  logic        in_valid,
  output logic        in_ready,
  input  logic [15:0] in_data,
  output logic        done_o,
  output logic [31:0] checksum_o
);
  stream_if #(.DATA_W(16)) in_if (.clk(clk), .rst_n(rst_n));

  assign in_if.valid = in_valid;
  assign in_if.data  = in_data;
  assign in_ready    = in_if.ready;

  sink_mod #(.DATA_W(16), .NUM(16)) u_dut (
    .in_if(in_if.snk), .done_o(done_o), .checksum_o(checksum_o)
  );
endmodule
