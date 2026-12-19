// 饱和限幅器（时序）: 把有符号输入夹到 [SAT_MIN, SAT_MAX]，输出寄存一拍
//   in.ready = !valid_r || out.ready，out.valid = valid_r，LAT = 1
module sat_clamp #(
  parameter int DATA_W  = 16,
  parameter int SAT_MAX =  1000,
  parameter int SAT_MIN = -1000
)(
  stream_if.snk in_if,
  stream_if.src out_if
);
  localparam logic signed [DATA_W-1:0] MAX_V = SAT_MAX;
  localparam logic signed [DATA_W-1:0] MIN_V = SAT_MIN;

  logic signed [DATA_W-1:0] din, dout_next, dout_r;
  logic                     valid_r;

  assign din       = $signed(in_if.data);
  assign dout_next = (din > MAX_V) ? MAX_V :
                     (din < MIN_V) ? MIN_V : din;

  assign in_if.ready  = !valid_r || out_if.ready;
  assign out_if.valid = valid_r;
  assign out_if.data  = dout_r;

  always_ff @(posedge in_if.clk or negedge in_if.rst_n) begin
    if (!in_if.rst_n) begin
      valid_r <= 1'b0;
      dout_r  <= '0;
    end else begin
      if (in_if.valid && in_if.ready) begin
        dout_r  <= dout_next;
        valid_r <= 1'b1;
      end else if (out_if.ready) begin
        valid_r <= 1'b0;
      end
    end
  end
endmodule
