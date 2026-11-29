// ==============================================================
// Vitis HLS - High-Level Synthesis from C, C++ and OpenCL v2022.2 (64-bit)
// Version: 2022.2
// Copyright 1986-2022 Xilinx, Inc. All Rights Reserved.
// ==============================================================
`timescale 1 ns / 1 ps
module mnist_nn_mnist_nn_Pipeline_VITIS_LOOP_78_6_p_ZL3W2q_16_ROM_AUTO_1R (
    address0, ce0, q0, 
    reset, clk);

parameter DataWidth = 7;
parameter AddressWidth = 4;
parameter AddressRange = 10;
 
input[AddressWidth-1:0] address0;
input ce0;
output reg[DataWidth-1:0] q0;

input reset;
input clk;

 
reg [DataWidth-1:0] rom0[0:AddressRange-1];


initial begin
    rom0[0] = 7'h7D;
    rom0[1] = 7'h03;
    rom0[2] = 7'h56;
    rom0[3] = 7'h7A;
    rom0[4] = 7'h0B;
    rom0[5] = 7'h00;
    rom0[6] = 7'h75;
    rom0[7] = 7'h0C;
    rom0[8] = 7'h78;
    rom0[9] = 7'h0E;
end

  
always @(posedge clk) 
begin 
    if (ce0) 
    begin
        q0 <= rom0[address0];
    end
end


endmodule

