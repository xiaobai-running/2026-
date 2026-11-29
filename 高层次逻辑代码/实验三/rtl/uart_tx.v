// =====================================================================
// uart_tx.v -- 8N1 串口发送（发送寄存器右移，位宽固定不用动态索引）
// =====================================================================
module uart_tx #(
    parameter CLK_FREQ = 50_000_000,
    parameter BAUD     = 921_600
)(
    input  wire       clk,
    input  wire       rst_n,
    input  wire       send,        // 给 1 拍脉冲开始发送
    input  wire [7:0] data,
    output reg        tx,
    output reg        busy
);
    localparam integer BIT_CNT = CLK_FREQ / BAUD;

    reg [15:0] cnt;
    reg [3:0]  bit_i;
    reg [9:0]  sh;                 // [9]=stop, [8:1]=d7..d0, [0]=start

    always @(posedge clk or negedge rst_n) begin
        if (!rst_n) begin
            tx <= 1'b1; busy <= 1'b0; cnt <= 16'd0; bit_i <= 4'd0; sh <= 10'h3FF;
        end else if (!busy) begin
            tx <= 1'b1;
            if (send) begin
                sh    <= {1'b1, data, 1'b0};
                busy  <= 1'b1;
                cnt   <= BIT_CNT - 1;
                bit_i <= 4'd0;
                tx    <= 1'b0;                 // 起始位
            end
        end else begin
            if (cnt == 16'd0) begin
                cnt <= BIT_CNT - 1;
                if (bit_i == 4'd9) begin
                    busy <= 1'b0;              // 停止位发完
                    tx   <= 1'b1;
                end else begin
                    sh    <= {1'b1, sh[9:1]};  // 右移，sh[1] 就是下一位
                    tx    <= sh[1];
                    bit_i <= bit_i + 4'd1;
                end
            end else begin
                cnt <= cnt - 16'd1;
            end
        end
    end
endmodule
