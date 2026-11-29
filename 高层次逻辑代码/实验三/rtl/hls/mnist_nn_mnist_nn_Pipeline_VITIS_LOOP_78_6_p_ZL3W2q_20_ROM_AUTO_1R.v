// ==============================================================
// Vitis HLS - High-Level Synthesis from C, C++ and OpenCL v2022.2 (64-bit)
// Version: 2022.2
// Copyright 1986-2022 Xilinx, Inc. All Rights Reserved.
// ==============================================================
`timescale 1 ns / 1 ps
module mnist_nn_mnist_nn_Pipeline_VITIS_LOOP_78_6_p_ZL3W2q_20_ROM_AUTO_1R (
    address0, ce0, q0, 
    reset, clk);

parameter DataWidth = 6;
parameter AddressWidth = 4;
parameter AddressRange = 10;
 
input[AddressWidth-1:0] address0;
input ce0;
output reg[DataWidth-1:0] q0;

input reset;
input clk;

 
reg [DataWidth-1:0] rom0[0:AddressRange-1];


initial begin
    rom0[0] = 6'h00;
    rom0[1] = 6'h3D;
    rom0[2] = 6'h3A;
    rom0[3] = 6'h03;
    rom0[4] = 6'h21;
    rom0[5] = 6'h1E;
    rom0[6] = 6'h06;
    rom0[7] = 6'h09;
    rom0[8] = 6'h30;
    rom0[9] = 6'h3C;
end

  
always @(posedge clk) 
begin 
    if (ce0) 
    begin
        q0 <= rom0[address0];
    end
end


endmodule

