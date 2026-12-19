// 逐位串行行波进位加法器：每拍处理 1 bit，共 W 拍
//   start 在空闲拍有效，输入需保持到 done；done 拉高一拍，sum/cout 有效
//   LAT = W
module serial_adder #(
  parameter int W = 16
)(
  input  logic         clk,
  input  logic         rst_n,
  input  logic         start,
  output logic         busy,
  output logic         done,
  input  logic         cin,
  input  logic [W-1:0] a,
  input  logic [W-1:0] b,
  output logic [W-1:0] sum,
  output logic         cout
);
  typedef enum logic [1:0] {IDLE, CALC, DONE} state_t;

  state_t state;
  logic [W-1:0] a_r, b_r, sum_r;
  logic         carry, cout_r;
  logic [$clog2(W+1)-1:0] idx;

  assign busy = (state != IDLE);
  assign done = (state == DONE);
  assign sum  = sum_r;
  assign cout = cout_r;

  always_ff @(posedge clk or negedge rst_n) begin
    if (!rst_n) begin
      state  <= IDLE;
      a_r    <= '0;
      b_r    <= '0;
      sum_r  <= '0;
      carry  <= 1'b0;
      cout_r <= 1'b0;
      idx    <= '0;
    end else begin
      case (state)
        // 接收输入的同一拍就处理 bit 0，保证 LAT = W
        IDLE: begin
          if (start) begin
            a_r <= a;
            b_r <= b;
            for (int i = 0; i < W; i++)
              sum_r[i] <= (i == 0) ? (a[0] ^ b[0] ^ cin) : 1'b0;
            carry <= (a[0] & b[0]) | (a[0] & cin) | (b[0] & cin);
            idx   <= 1;
            if (W == 1) begin
              cout_r <= (a[0] & b[0]) | (a[0] & cin) | (b[0] & cin);
              state  <= DONE;
            end else begin
              state <= CALC;
            end
          end
        end
        CALC: begin
          sum_r[idx] <= a_r[idx] ^ b_r[idx] ^ carry;
          carry <= (a_r[idx] & b_r[idx]) |
                   (a_r[idx] & carry)    |
                   (b_r[idx] & carry);
          if (idx == W - 1) begin
            cout_r <= (a_r[idx] & b_r[idx]) |
                      (a_r[idx] & carry)    |
                      (b_r[idx] & carry);
            state  <= DONE;
          end else begin
            idx <= idx + 1'b1;
          end
        end
        DONE: begin
          state <= IDLE;
        end
        default: state <= IDLE;
      endcase
    end
  end
endmodule
