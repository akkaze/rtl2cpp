// 数据相关延迟单元: 处理周期 = bitwidth(din) + 1
//   0      -> 1 拍
//   1      -> 2 拍
//   2..3   -> 3 拍
//   4..7   -> 4 拍
//   8..15  -> 5 拍
module varlat_mod #(
  parameter int DATA_W = 16
)(
  stream_if.snk in_if,
  stream_if.src out_if
);
  typedef enum logic [1:0] {IDLE, WAIT, DONE} state_t;
  state_t             state;
  logic [DATA_W-1:0]  data_r;
  logic [7:0]         cnt;

  // 组合计算输入数据的位宽 (最高置位 bit 索引 + 1, 0 时为 0)
  logic [7:0] input_bw;
  always_comb begin
    input_bw = 8'd0;
    for (int i = 0; i < DATA_W; i++) begin
      if (in_if.data[i]) input_bw = 8'(i + 1);
    end
  end

  logic [7:0] lat;
  assign lat = input_bw + 8'd1;

  assign in_if.ready  = (state == IDLE);
  assign out_if.valid = (state == DONE);
  assign out_if.data  = data_r;

  always_ff @(posedge in_if.clk or negedge in_if.rst_n) begin
    if (!in_if.rst_n) begin
      state  <= IDLE;
      data_r <= '0;
      cnt    <= '0;
    end else begin
      unique case (state)
        IDLE: begin
          if (in_if.valid && in_if.ready) begin
            data_r <= in_if.data;
            cnt    <= lat - 8'd1;
            state  <= (lat > 8'd1) ? WAIT : DONE;
          end
        end
        WAIT: begin
          if (cnt > 8'd1) cnt   <= cnt - 8'd1;
          else            state <= DONE;
        end
        DONE: begin
          if (out_if.valid && out_if.ready) state <= IDLE;
        end
        default: state <= IDLE;
      endcase
    end
  end
endmodule
