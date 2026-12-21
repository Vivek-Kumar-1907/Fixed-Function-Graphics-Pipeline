`timescale 1ns/1ps
`default_nettype none
module fb_scanout(
    input wire clk,
    input wire [9:0]h_count,v_count,
    input wire hsync_in,vsync_in,vde_in,
    input wire [15:0]pixel,
    output logic [16:0]addr,
    output logic hsync_out,vsync_out,vde_out,
    output logic [7:0]red,green,blue
);
    logic [16:0] y17;
    logic [8:0] x;
    logic [4:0] r5;
    logic [5:0] g6;
    logic [4:0] b5;
    assign y17 = {8'b0, v_count[9:1]};          
    assign x    = h_count[9:1];
    assign addr =(y17<<8)+(y17<< 6)+ x;
    always_ff @(  posedge clk ) begin : delay
        hsync_out<=hsync_in;
        vsync_out<=vsync_in;
        vde_out<=vde_in;
    end
    assign r5 = pixel[15:11];
    assign g6 = pixel[10:5];
    assign b5 = pixel[4:0];
    assign red = vde_out ? {r5, r5[4:2]} : 8'h00;
    assign green = vde_out ? {g6, g6[5:4]} : 8'h00;
    assign blue = vde_out?{b5,b5[4:2]}:8'h00;

endmodule 
`default_nettype wire 
