// ==============================================================
// Vitis HLS - High-Level Synthesis from C, C++ and OpenCL v2022.2 (64-bit)
// Version: 2022.2
// Copyright 1986-2022 Xilinx, Inc. All Rights Reserved.
// ==============================================================
`timescale 1 ns / 1 ps
module mnist_nn_B1q_ROM_AUTO_1R (
    address0, ce0, q0, 
    reset, clk);

parameter DataWidth = 6;
parameter AddressWidth = 5;
parameter AddressRange = 32;
 
input[AddressWidth-1:0] address0;
input ce0;
output reg[DataWidth-1:0] q0;

input reset;
input clk;

 
reg [DataWidth-1:0] rom0[0:AddressRange-1];


initial begin
    rom0[0] = 6'h11;
    rom0[1] = 6'h0B;
    rom0[2] = 6'h33;
    rom0[3] = 6'h3F;
    rom0[4] = 6'h38;
    rom0[5] = 6'h06;
    rom0[6] = 6'h0E;
    rom0[7] = 6'h37;
    rom0[8] = 6'h07;
    rom0[9] = 6'h09;
    rom0[10] = 6'h01;
    rom0[11] = 6'h3F;
    rom0[12] = 6'h01;
    rom0[13] = 6'h37;
    rom0[14] = 6'h09;
    rom0[15] = 6'h01;
    rom0[16] = 6'h0E;
    rom0[17] = 6'h0A;
    rom0[18] = 6'h3F;
    rom0[19] = 6'h3E;
    rom0[20] = 6'h0C;
    rom0[21] = 6'h3B;
    rom0[22] = 6'h3D;
    rom0[23] = 6'h3E;
    rom0[24] = 6'h04;
    rom0[25] = 6'h0C;
    rom0[26] = 6'h0A;
    rom0[27] = 6'h08;
    rom0[28] = 6'h39;
    rom0[29] = 6'h3D;
    rom0[30] = 6'h09;
    rom0[31] = 6'h3F;
end

  
always @(posedge clk) 
begin 
    if (ce0) 
    begin
        q0 <= rom0[address0];
    end
end


endmodule

