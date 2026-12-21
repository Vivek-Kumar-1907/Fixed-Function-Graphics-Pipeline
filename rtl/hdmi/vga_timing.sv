`timescale 1ns/1ps
`default_nettype none

module vga_timing(
    input wire clk,
    input wire rst,
    output logic [9:0] h_count,
    output logic [9:0] v_count,
    output logic vde,
    output logic hsync,
    output logic vsync
);
    localparam H_VISIBLE=640;
    localparam H_FP=16;
    localparam H_SYNC=96;
    localparam H_BP=48;
    localparam h_sync_start=H_VISIBLE+H_FP;
    localparam h_sync_end=H_VISIBLE+H_FP+H_SYNC-1;
    localparam V_VISIBLE=480;
    localparam V_FP=10;
    localparam V_SYNC=2;
    localparam V_BP=33;
    localparam v_sync_start=V_VISIBLE+V_FP;
    localparam v_sync_end=V_VISIBLE+V_FP+V_SYNC-1;
    localparam h_total=H_VISIBLE+ H_FP+H_SYNC+H_BP;
    localparam v_total=V_VISIBLE+V_FP+V_SYNC+V_BP;
    always_ff@(posedge clk)begin
        if(rst)begin
            h_count<=0;
            v_count<=0;
        end 
        else if (h_count==h_total-1)begin
            h_count<=0;
            if(v_count==v_total-1)begin
                v_count<=0;
            end
            else begin
                v_count<=v_count+1;
            end
        end
        else begin
            h_count<=h_count+1;
        end
    end
    assign hsync=!((h_count>=h_sync_start)&&(h_count<=h_sync_end));
    assign vsync=!((v_count>=v_sync_start)&&(v_count<=v_sync_end));
    assign vde=(h_count<H_VISIBLE)&&(v_count<V_VISIBLE);
endmodule
`default_nettype wire


