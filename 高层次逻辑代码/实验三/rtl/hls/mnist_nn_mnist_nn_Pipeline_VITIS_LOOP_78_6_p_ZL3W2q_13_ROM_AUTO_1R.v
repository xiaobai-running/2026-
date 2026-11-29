// ==============================================================
// Vitis HLS - High-Level Synthesis from C, C++ and OpenCL v2022.2 (64-bit)
// Version: 2022.2
// Copyright 1986-2022 Xilinx, Inc. All Rights Reserved.
// ==============================================================
`timescale 1 ns / 1 ps
module mnist_nn_mnist_nn_Pipeline_VITIS_LOOP_78_6_p_ZL3W2q_13_ROM_AUTO_1R (
    address0, ce0, q0, 
    reset, clk);

parameter DataWidth = 8;
parameter AddressWidth = 4;
parameter AddressRange = 10;
 
input[AddressWidth-1:0] address0;
input ce0;
output reg[DataWidth-1:0] q0;

input reset;
input clk;

 
reg [DataWidth-1:0] rom0[0:AddressRange-1];


initial begin
    rom0[0] = 8'hF1;
    rom0[1] = 8'hF3;
    rom0[2] = 8'h0D;
    rom0[3] = 8'h03;
    rom0[4] = 8'hBE;
    rom0[5] = 8'h0F;
    rom0[6] = 8'hF6;
    rom0[7] = 8'h08;
    rom0[8] = 8'hFC;
    rom0[9] = 8'hF7;
end

  
always @(posedge clk) 
begin 
    if (ce0) 
    begin
        q0 <= rom0[address0];
    end
end


endmodule

