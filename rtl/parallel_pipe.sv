// 流水线复合模块：两条并行支路 + 多拍汇聚
//   支路 A：shift_add_mul(x*3)          LAT = B_W = 2
//   支路 B：serial_adder(x+7)      LAT = DATA_W+1
//   汇  聚：serial_adder(a+b)      LAT = DATA_W+2，再寄存一拍输出
// 整体 LAT = max(2, DATA_W+1) + (DATA_W+2) + 1 = 36
module parallel_pipe #(
  parameter int DATA_W = 16
)(
  stream_if.snk in_if,
  stream_if.src out_if
);
  typedef enum logic [1:0] {S_IDLE, S_BRANCH, S_SUM} state_t;

  state_t state;
  logic out_valid_r;
  logic mul_ok, addb_ok;

  logic start_mul, start_addb, start_addy;
  logic mul_busy, mul_done, addb_busy, addb_done, addy_busy, addy_done;

  logic [DATA_W:0]   a_prod, b_sum;
  logic [DATA_W+1:0] y_sum;

  // 快支路先完成：done 只有一拍，需要锁存完成标志等慢支路
  logic mul_fin, addb_fin;
  assign mul_fin  = mul_ok  || mul_done;
  assign addb_fin = addb_ok || addb_done;

  assign in_if.ready  = (state == S_IDLE) && !out_valid_r;
  assign out_if.valid = out_valid_r;
  assign out_if.data  = y_sum[DATA_W-1:0];

  // 两条支路同拍启动
  assign start_mul  = (state == S_IDLE) && in_if.valid && in_if.ready;
  assign start_addb = start_mul;

  shift_add_mul #(.A_W(DATA_W), .B_W(2), .OUT_W(DATA_W + 1)) u_mul_a (
    .clk   (in_if.clk),
    .rst_n (in_if.rst_n),
    .start (start_mul),
    .busy  (mul_busy),
    .done  (mul_done),
    .a     (in_if.data),
    .b     (2'd3),
    .p     (a_prod)
  );

  serial_adder #(.W(DATA_W + 1)) u_add_b (
    .clk   (in_if.clk),
    .rst_n (in_if.rst_n),
    .start (start_addb),
    .busy  (addb_busy),
    .done  (addb_done),
    .cin   (1'b0),
    .a     ({1'b0, in_if.data}),
    .b     ((DATA_W + 1)'(7)),
    .sum   (b_sum),
    .cout  ()
  );

  // 等两条支路都完成后再启动汇聚加法
  assign start_addy = (state == S_BRANCH) && mul_fin && addb_fin;

  serial_adder #(.W(DATA_W + 2)) u_add_y (
    .clk   (in_if.clk),
    .rst_n (in_if.rst_n),
    .start (start_addy),
    .busy  (addy_busy),
    .done  (addy_done),
    .cin   (1'b0),
    .a     ({1'b0, a_prod}),
    .b     ({1'b0, b_sum}),
    .sum   (y_sum),
    .cout  ()
  );

  always_ff @(posedge in_if.clk or negedge in_if.rst_n) begin
    if (!in_if.rst_n) begin
      state       <= S_IDLE;
      out_valid_r <= 1'b0;
      mul_ok      <= 1'b0;
      addb_ok     <= 1'b0;
    end else begin
      case (state)
        S_IDLE: begin
          if (in_if.valid && in_if.ready) begin
            mul_ok  <= 1'b0;
            addb_ok <= 1'b0;
            state   <= S_BRANCH;
          end
        end
        S_BRANCH: begin
          if (mul_done)  mul_ok  <= 1'b1;
          if (addb_done) addb_ok <= 1'b1;
          if (mul_fin && addb_fin)
            state <= S_SUM;
        end
        S_SUM: begin
          if (addy_done) begin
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
