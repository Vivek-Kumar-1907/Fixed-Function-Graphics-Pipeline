`timescale 1ns/1ps 
`default_nettype none
module pipe3_broken(
    input wire clk,rst,
    input wire in_valid,
    input wire [7:0]in_data,
    input wire out_ready,
    output wire in_ready,out_valid,
    output wire [7:0] out_data
);
logic v1,v2,v3;
logic [7:0]d1,d2,d3;
wire en;
assign en =!v2||out_ready;
assign in_ready=en;
assign out_valid=v3;
assign out_data=d3;
always_ff @(posedge clk) begin
    if(rst) begin
        v1<=0;
        v2<=0;
        v3<=0;
    end
    else if (en) begin
        v1<=in_valid;
        d1<=in_data + 8'd1;
        v2<=v1;
        d2<=d1+ 8'd1;
        v3<=v2;
        d3<=d2+8'd1;
    end
end
endmodule
`default_nettype wire