`timescale 1ns/1ps
`default_nettype none
module fb_bram#(parameter int W =16,parameter int DEPTH =76800)(
    input wire clk,
    input wire [16:0]addr,
    output logic [W-1:0] dout
);
    // localparam W = 16;
    // localparam DEPTH =76800 ;
    logic [W-1:0] mem [0:DEPTH-1];
    initial $readmemh("image.hex", mem);        
    always_ff @(posedge clk) dout <= mem[addr]; 
endmodule
`default_nettype wire
