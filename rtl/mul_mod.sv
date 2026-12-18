// 无符号乘法器: p = a * b (零扩展/截断到 OUT_W)
module mul_mod #(
  parameter int A_W   = 16,
  parameter int B_W   = 16,
  parameter int OUT_W = 32
)(
  input  logic [A_W-1:0]   a,
  input  logic [B_W-1:0]   b,
  output logic [OUT_W-1:0] p
);
  logic [OUT_W-1:0] a_ext, b_ext;
  assign a_ext = OUT_W'(a);
  assign b_ext = OUT_W'(b);
  assign p     = a_ext * b_ext;
endmodule
