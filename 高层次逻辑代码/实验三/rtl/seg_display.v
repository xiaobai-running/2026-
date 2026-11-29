// =====================================================================
// seg_display.v -- 6 位共阳极数码管动态扫描显示
// ---------------------------------------------------------------------
// 段选 seg_led[7:0] = {a,b,c,d,e,f,g,dp}，共阳极 -> 低电平点亮
// 位选 seg_sel[5:0]，低电平选中
// 显示内容：最右位（seg_sel[0]）显示识别结果，其余位熄灭；
//           上电后 1 秒内全亮 8.8.8.8.8.8 做自检（与原板行为一致）。
// 若实际板上数字出现在最左边，把 DIGIT_POS 改成 5 即可（扫描方向差异）。
// =====================================================================
module seg_display #(
    parameter CLK_FREQ  = 50_000_000,
    parameter DIGIT_POS = 0
)(
    input  wire       clk,
    input  wire       rst_n,
    input  wire [3:0] value,       // 0~9 显示数字，其他值显示 E
    output reg  [7:0] seg_led,
    output reg  [5:0] seg_sel
);
    // ---- 扫描节拍：每位约 1kHz ----
    reg [15:0] scan_cnt;
    reg [2:0]  scan_pos;
    always @(posedge clk or negedge rst_n) begin
        if (!rst_n) begin
            scan_cnt <= 16'd0;
            scan_pos <= 3'd0;
        end else if (scan_cnt == (CLK_FREQ / 1000 / 6)) begin
            scan_cnt <= 16'd0;
            scan_pos <= (scan_pos == 3'd5) ? 3'd0 : scan_pos + 3'd1;
        end else begin
            scan_cnt <= scan_cnt + 16'd1;
        end
    end

    // ---- 上电自检：前 1 秒全亮 ----
    reg [25:0] boot_cnt;
    wire       booting = ~boot_cnt[25];        // 2^25 / 50MHz ≈ 0.67 s
    always @(posedge clk or negedge rst_n) begin
        if (!rst_n) boot_cnt <= 26'd0;
        else if (!boot_cnt[25]) boot_cnt <= boot_cnt + 26'd1;
    end

    // ---- 七段译码（共阳极，低有效）：seg_led = ~{g..a, dp} ----
    function [7:0] seg_code;
        input [3:0] v;
        begin
            case (v)
                4'd0: seg_code = 8'h3F;
                4'd1: seg_code = 8'h06;
                4'd2: seg_code = 8'h5B;
                4'd3: seg_code = 8'h4F;
                4'd4: seg_code = 8'h66;
                4'd5: seg_code = 8'h6D;
                4'd6: seg_code = 8'h7D;
                4'd7: seg_code = 8'h07;
                4'd8: seg_code = 8'h7F;
                4'd9: seg_code = 8'h6F;
                default: seg_code = 8'h79;     // E
            endcase
        end
    endfunction

    wire show_this = booting || (scan_pos == DIGIT_POS);
    wire [7:0] code = booting ? 8'h7F : seg_code(value);

    always @(posedge clk or negedge rst_n) begin
        if (!rst_n) begin
            seg_led <= 8'hFF;
            seg_sel <= 6'h3F;
        end else begin
            seg_sel <= ~(6'b000001 << scan_pos);       // 选中当前位（低有效）
            // code 的 bit0=a ... bit6=g；seg_led 的 bit7=a ... bit1=g、bit0=dp
            seg_led <= show_this ?
                       {~code[0], ~code[1], ~code[2], ~code[3],
                        ~code[4], ~code[5], ~code[6], 1'b1} : 8'hFF;
        end
    end
endmodule
