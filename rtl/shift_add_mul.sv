// 逐位移位相加乘法器：每拍处理乘数 1 bit，共 B_W 拍
//   start 在空闲拍有效，输入需保持到 done；done 拉高一拍，p 有效
//   LAT = B_W
module shift_add_mul #(
  parameter int A_W   = 16,
  parameter int B_W   = 16,
  parameter int OUT_W = 32
)(
  input  logic             clk,
  input  logic             rst_n,
  input  logic             start,
  output logic             busy,
  output logic             done,
  input  logic [A_W-1:0]   a,
  input  logic [B_W-1:0]   b,
  output logic [OUT_W-1:0] p
);
  typedef enum logic [1:0] {IDLE, CALC, DONE} state_t;

  state_t state;
  logic [OUT_W-1:0] mcand, acc, p_r;
  logic [B_W-1:0]   mplier;
  logic [$clog2(B_W+1)-1:0] idx;

  assign busy = (state != IDLE);
  assign done = (state == DONE);
  assign p    = p_r;

  always_ff @(posedge clk or negedge rst_n) begin
    if (!rst_n) begin
      state  <= IDLE;
      mcand  <= '0;
      acc    <= '0;
      p_r    <= '0;
      mplier <= '0;
      idx    <= '0;
    end else begin
      case (state)
        // 接收输入的同一拍就处理 bit 0，保证 LAT = B_W
        IDLE: begin
          if (start) begin
            mcand  <= OUT_W'(a) << 1;
            mplier <= b >> 1;
            acc    <= b[0] ? OUT_W'(a) : '0;
            idx    <= 1;
            if (B_W == 1) begin
              p_r   <= b[0] ? OUT_W'(a) : '0;
              state <= DONE;
            end else begin
              state <= CALC;
            end
          end
        end
        CALC: begin
          if (mplier[0]) acc <= acc + mcand;
          mcand  <= mcand << 1;
          mplier <= mplier >> 1;
          if (idx == B_W - 1) begin
            p_r   <= mplier[0] ? (acc + mcand) : acc;
            state <= DONE;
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
