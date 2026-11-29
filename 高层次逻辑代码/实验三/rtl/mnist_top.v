`timescale 1ns / 1ps
// =====================================================================
// mnist_top.v -- 实验三顶层：UART 收帧 -> HLS 推理核 -> 数码管/LED 回显
// ---------------------------------------------------------------------
// 帧协议（上位机 -> FPGA，小端）
//   AA 55 | LEN(2B, =785) | SEQ(1B) | IMG(784B) | CRC16(2B)
//   CRC16 = CRC-16/CCITT-FALSE(poly 0x1021, init 0xFFFF)，计算范围
//           = LEN 两个字节 + SEQ + IMG，不含帧头与 CRC 自身
// 回复（FPGA -> 上位机）
//   AA 55 | SEQ(1B) | DIGIT(1B) | CRC8(1B)
//
// 健壮性设计（对应"错包/乱码不得卡死"）：
//   1) 图像先写进 784 字节片内缓冲，CRC 校验通过才送进推理核 —— 推理核
//      每次事务固定 784 字节，绝不会被半截帧"喂歪"；
//   2) 任何状态下收到 0xAA 都能重新同步（HUNT/H2 状态机）；
//   3) 推理等待加看门狗，异常时自动回到监听状态。
// 识别时间构成：串口传输 ≈ 791B × 10bit / BAUD + 推理 ≈ 0.03ms
// =====================================================================
module mnist_top #(
    parameter CLK_FREQ = 50_000_000,
    parameter BAUD     = 921_600
)(
    input  wire       sys_clk,
    input  wire       sys_rst_n,
    input  wire       uart_rxd,
    output wire       uart_txd,
    output wire [3:0] led,
    output wire [7:0] seg_led,
    output wire [5:0] seg_sel
);

    localparam NIMG    = 784;
    localparam PAYLOAD = 785;          // SEQ + IMG

    // ---------------- 复位同步 ----------------
    reg [3:0] rst_sr;
    always @(posedge sys_clk or negedge sys_rst_n) begin
        if (!sys_rst_n) rst_sr <= 4'b0000;
        else            rst_sr <= {rst_sr[2:0], 1'b1};
    end
    wire rst_n = rst_sr[3];

    // ---------------- CRC ----------------
    function [15:0] crc16_upd;
        input [15:0] c;
        input [7:0]  b;
        integer i;
        reg [15:0] t;
        begin
            t = c ^ {b, 8'h00};
            for (i = 0; i < 8; i = i + 1)
                t = t[15] ? ((t << 1) ^ 16'h1021) : (t << 1);
            crc16_upd = t;
        end
    endfunction

    function [7:0] crc8_2;
        input [7:0] a;
        input [7:0] b;
        reg [15:0] c;
        begin
            c = crc16_upd(16'hFFFF, a);
            c = crc16_upd(c, b);
            crc8_2 = c[7:0];
        end
    endfunction

    // ---------------- UART ----------------
    wire [7:0] rx_data;
    wire       rx_valid;

    uart_rx #(.CLK_FREQ(CLK_FREQ), .BAUD(BAUD)) u_rx (
        .clk     (sys_clk),
        .rst_n   (rst_n),
        .rx      (uart_rxd),
        .data    (rx_data),
        .valid   (rx_valid)
    );

    reg  [7:0] tx_data;
    reg        tx_send;
    wire       tx_busy;

    uart_tx #(.CLK_FREQ(CLK_FREQ), .BAUD(BAUD)) u_tx (
        .clk     (sys_clk),
        .rst_n   (rst_n),
        .send    (tx_send),
        .data    (tx_data),
        .tx      (uart_txd),
        .busy    (tx_busy)
    );

    wire tx_idle = ~tx_busy & ~tx_send;

    // ---------------- 图像缓冲 + 推理核接口 ----------------
    reg [7:0] img_buf [0:NIMG-1];

    reg        k_empty_n;
    wire       k_read;
    wire [7:0] k_dout = img_buf[feed_idx];
    wire [31:0] k_din;
    wire       k_write;

    reg [9:0] feed_idx;

    mnist_nn u_nn (
        .ap_clk      (sys_clk),
        .ap_rst      (~rst_n),
        .src_dout    (k_dout),
        .src_empty_n (k_empty_n),
        .src_read    (k_read),
        .dst_din     (k_din),
        .dst_full_n  (1'b1),
        .dst_write   (k_write)
    );

    // ---------------- 帧接收 / 回复 状态机 ----------------
    localparam S_HUNT = 4'd0, S_H2  = 4'd1, S_LEN0 = 4'd2, S_LEN1 = 4'd3,
               S_SEQ  = 4'd4, S_IMG = 4'd5, S_CRC0 = 4'd6, S_CRC1 = 4'd7,
               S_FEED = 4'd8, S_WAIT= 4'd9, S_TX   = 4'd10;

    reg [3:0]  st;
    reg [15:0] crc;
    reg [15:0] len;
    reg [7:0]  seq;
    reg [7:0]  crc_lo;
    reg [9:0]  idx;
    reg [2:0]  tx_idx;
    reg [7:0]  tx_buf [0:4];
    reg [3:0]  digit;
    reg [19:0] wdog;

    wire [3:0] dig_in = k_din[3:0];

    always @(posedge sys_clk or negedge rst_n) begin
        if (!rst_n) begin
            st        <= S_HUNT;
            crc       <= 16'hFFFF;
            len       <= 16'd0;
            seq       <= 8'd0;
            crc_lo    <= 8'd0;
            idx       <= 10'd0;
            feed_idx  <= 10'd0;
            tx_idx    <= 3'd0;
            tx_send   <= 1'b0;
            tx_data   <= 8'd0;
            digit     <= 4'd0;
            k_empty_n <= 1'b0;
            wdog      <= 20'd0;
        end else begin
            tx_send <= 1'b0;

            case (st)
            // -------- 找帧头 AA 55 --------
            S_HUNT: begin
                k_empty_n <= 1'b0;
                if (rx_valid && rx_data == 8'hAA) begin
                    crc <= 16'hFFFF;
                    st  <= S_H2;
                end
            end
            S_H2: begin
                if (rx_valid) begin
                    if (rx_data == 8'h55)      st <= S_LEN0;
                    else if (rx_data != 8'hAA) st <= S_HUNT;
                end
            end
            // -------- 长度 --------
            S_LEN0: if (rx_valid) begin
                len[7:0] <= rx_data;
                crc      <= crc16_upd(crc, rx_data);
                st       <= S_LEN1;
            end
            S_LEN1: if (rx_valid) begin
                crc <= crc16_upd(crc, rx_data);
                if ({len[7:0], rx_data} == PAYLOAD) st <= S_SEQ;
                else                                st <= S_HUNT;
            end
            // -------- 序号 + 图像 --------
            S_SEQ: if (rx_valid) begin
                seq <= rx_data;
                crc <= crc16_upd(crc, rx_data);
                idx <= 10'd0;
                st  <= S_IMG;
            end
            S_IMG: if (rx_valid) begin
                img_buf[idx] <= rx_data;
                crc          <= crc16_upd(crc, rx_data);
                if (idx == NIMG - 1) st <= S_CRC0;
                else                 idx <= idx + 10'd1;
            end
            // -------- 校验 --------
            S_CRC0: if (rx_valid) begin
                crc_lo <= rx_data;
                st     <= S_CRC1;
            end
            S_CRC1: if (rx_valid) begin
                if ({crc_lo, rx_data} == crc) begin
                    feed_idx  <= 10'd0;
                    k_empty_n <= 1'b1;
                    wdog      <= 20'd0;
                    st        <= S_FEED;
                end else begin
                    st <= S_HUNT;          // 错包：直接丢弃，重新同步
                end
            end
            // -------- 把 784 字节喂给推理核 --------
            S_FEED: begin
                if (k_read) begin
                    if (feed_idx == NIMG - 1) begin
                        k_empty_n <= 1'b0;
                        wdog      <= 20'd0;
                        st        <= S_WAIT;
                    end else begin
                        feed_idx <= feed_idx + 10'd1;
                    end
                end
            end
            // -------- 等推理结果 --------
            S_WAIT: begin
                k_empty_n <= 1'b0;
                if (k_write) begin
                    digit     <= dig_in;
                    tx_buf[0] <= 8'hAA;
                    tx_buf[1] <= 8'h55;
                    tx_buf[2] <= seq;
                    tx_buf[3] <= {4'h0, dig_in};
                    tx_buf[4] <= crc8_2(seq, {4'h0, dig_in});
                    tx_idx    <= 3'd0;
                    st        <= S_TX;
                end else if (wdog == 20'hFFFFF) begin
                    st <= S_HUNT;          // 看门狗：异常自动恢复
                end else begin
                    wdog <= wdog + 20'd1;
                end
            end
            // -------- 回 5 字节 --------
            S_TX: begin
                if (tx_idle) begin
                    tx_data <= tx_buf[tx_idx];
                    tx_send <= 1'b1;
                    if (tx_idx == 3'd4) st <= S_HUNT;
                    else                tx_idx <= tx_idx + 3'd1;
                end
            end
            default: st <= S_HUNT;
            endcase
        end
    end

    assign led = digit;

    // ---------------- 数码管 ----------------
    seg_display #(.CLK_FREQ(CLK_FREQ), .DIGIT_POS(0)) u_seg (
        .clk     (sys_clk),
        .rst_n   (rst_n),
        .value   (digit),
        .seg_led (seg_led),
        .seg_sel (seg_sel)
    );

endmodule
