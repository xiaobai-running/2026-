// ==============================================================
// Vitis HLS - High-Level Synthesis from C, C++ and OpenCL v2022.2 (64-bit)
// Version: 2022.2
// Copyright 1986-2022 Xilinx, Inc. All Rights Reserved.
// ==============================================================
`timescale 1 ns / 1 ps
module mnist_nn_mnist_nn_Pipeline_VITIS_LOOP_78_6_p_ZL3W2q_2_ROM_AUTO_1R (
    address0, ce0, q0, 
    reset, clk);

parameter DataWidth = 5;
parameter AddressWidth = 4;
parameter AddressRange = 10;
 
input[AddressWidth-1:0] address0;
input ce0;
output reg[DataWidth-1:0] q0;

input reset;
input clk;

 
reg [DataWidth-1:0] rom0[0:AddressRange-1];


initial begin
    rom0[0] = 5'h12;
    rom0[1] = 5'h0B;
    rom0[2] = 5'h0A;
    rom0[3] = 5'h0D;
    rom0[4] = 5'h1A;
    rom0[5] = 5'h11;
    rom0[6] = 5'h06;
    rom0[7] = 5'h13;
    rom0[8] = 5'h0A;
    rom0[9] = 5'h08;
end

  
always @(posedge clk) 
begin 
    if (ce0) 
    begin
        q0 <= rom0[address0];
    end
end


endmodule

