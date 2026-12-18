// 饱和限幅器: 把有符号输入夹到 [SAT_MIN, SAT_MAX]，组合直通
module sat_mod #(
  parameter int DATA_W  = 16,
  parameter int SAT_MAX =  1000,
  parameter int SAT_MIN = -1000
)(
  stream_if.snk in_if,
  stream_if.src out_if
);
  localparam logic signed [DATA_W-1:0] MAX_V = SAT_MAX;
  localparam logic signed [DATA_W-1:0] MIN_V = SAT_MIN;

  logic signed [DATA_W-1:0] din, dout;

  assign din  = $signed(in_if.data);
  assign dout = (din > MAX_V) ? MAX_V :
                (din < MIN_V) ? MIN_V : din;

  assign in_if.ready  = out_if.ready;
  assign out_if.valid = in_if.valid;
  assign out_if.data  = dout;
endmodule
