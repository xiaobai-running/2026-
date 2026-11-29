// =====================================================================
// uart_rx.v -- 8N1 串口接收（16 倍过采样 + 起始位中点对齐）
// ---------------------------------------------------------------------
// CLK_FREQ/BAUD 个时钟为 1 位；起始位下降沿后等半个位宽再逐位采样，
// 采到中间位置，抗抖动能力最好。
// =====================================================================
module uart_rx #(
    parameter CLK_FREQ = 50_000_000,
    parameter BAUD     = 921_600
)(
    input  wire       clk,
    input  wire       rst_n,
    input  wire       rx,
    output reg  [7:0] data,
    output reg        valid        // 收完一个字节给 1 拍脉冲
);
    localparam integer BIT_CNT = CLK_FREQ / BAUD;      // 1 位 = BIT_CNT 个时钟

    reg [1:0]  rx_sync;
    reg [15:0] cnt;
    reg [3:0]  bit_i;
    reg [7:0]  sh;
    reg        busy;

    always @(posedge clk or negedge rst_n) begin
        if (!rst_n) begin
            rx_sync <= 2'b11; cnt <= 0; bit_i <= 0; sh <= 0;
            busy <= 0; valid <= 0; data <= 0;
        end else begin
            rx_sync <= {rx_sync[0], rx};
            valid   <= 1'b0;

            if (!busy) begin
                // 空闲：等起始位下降沿
                if (rx_sync[1] == 1'b0) begin
                    busy  <= 1'b1;
                    cnt   <= BIT_CNT / 2;          // 对齐到起始位中点
                    bit_i <= 4'd0;
                end
            end else begin
                if (cnt == 0) begin
                    if (bit_i == 4'd0) begin
                        // 中点复核：仍为低才认为是真起始位
                        if (rx_sync[1] == 1'b0) begin
                            cnt   <= BIT_CNT - 1;
                            bit_i <= 4'd1;
                        end else begin
                            busy <= 1'b0;
                        end
                    end else if (bit_i <= 4'd8) begin
                        sh    <= {rx_sync[1], sh[7:1]};
                        cnt   <= BIT_CNT - 1;
                        bit_i <= bit_i + 4'd1;
                    end else begin
                        data  <= sh;
                        valid <= 1'b1;
                        busy  <= 1'b0;
                    end
                end else begin
                    cnt <= cnt - 16'd1;
                end
            end
        end
    end
endmodule
