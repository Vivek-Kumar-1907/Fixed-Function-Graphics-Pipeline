module counters #(parameter OVF_CLEAR_AT_FRAME = 0 , parameter N = 31 )(
    input logic clk_gpu,
                rst_gpu,
                frame_go, frame_done,
                ev_tri_in, ev_dropped, ev_culled, ev_steep, ev_written, ev_depth_fail, ev_ovf,
    input logic [2:0] tile_x,
    input logic [1:0] tile_y,
    input logic [2:0] stat_sel,
    output logic [N:0] stat_val,
    output logic ovf
);

logic [N:0] ct_clk;
logic [N:0] ct_tri;
logic [N:0] ct_dropped;
logic [N:0] ct_culled_steep;
logic [N:0] ct_pixel_written;
logic [N:0] ct_depth_fail;
logic [N:0] ct_frames;
logic frame_working;
logic prev_frame_done;

logic [N:0] snap_clk;
logic [N:0] snap_tri;
logic [N:0] snap_dropped;
logic [N:0] snap_culled_steep;
logic [N:0] snap_pixel_written;
logic [N:0] snap_depth_fail;
logic [N:0] snap_frames;

always_ff @(posedge clk_gpu ) begin     

    if(rst_gpu) begin
        ct_clk <= '0;
        ct_tri <= '0;
        ct_dropped <= '0;
        ct_culled_steep <= '0;
        ct_pixel_written <= '0;
        ct_depth_fail <= '0;
        ovf <= 0;
        frame_working <= 0;
        ct_frames <= '0;
        
        snap_clk <= '0;
        snap_tri <= '0;
        snap_dropped <= '0;
        snap_culled_steep <= '0;
        snap_pixel_written <= '0;
        snap_depth_fail <= '0;
        snap_frames <= '0;


    end else if(frame_go)begin
        
        ct_clk <= '0;
        ct_tri <= '0;
        ct_dropped <= '0;
        ct_culled_steep <= '0;
        ct_pixel_written <= '0;
        ct_depth_fail <= '0;
        if(OVF_CLEAR_AT_FRAME)
            ovf <= 0;
        frame_working <= 1;

    end else if (frame_working) begin
        ct_clk <= ct_clk + 1;
        if(tile_x == '0 && tile_y == '0)begin
            if(ev_tri_in) begin
                ct_tri <= ct_tri + 1;
            end
            if(ev_dropped) begin
                ct_dropped <= ct_dropped + 1;
            end
            if(ev_culled) begin
                if(ev_steep) begin
                    ct_culled_steep <= ct_culled_steep + 2;
                end else begin
                    ct_culled_steep <= ct_culled_steep + 1;
                end
            end else  if (ev_steep) begin
                ct_culled_steep <= ct_culled_steep + 1;
            end
        end else begin
            if(ev_steep) 
                ct_culled_steep <= ct_culled_steep + 1;
        end

        if(ev_written) begin
            ct_pixel_written <= ct_pixel_written + 1;
        end
        if(ev_depth_fail) begin
            ct_depth_fail <= ct_depth_fail + 1 ; 
        end
        if(ev_ovf)begin
            ovf <= 1;
        end        

        prev_frame_done <= frame_done;
        if(frame_done && !prev_frame_done )begin

            ct_frames <= ct_frames + 1;
            snap_clk <= ct_clk;
            snap_tri <= ct_tri;
            snap_dropped <= ct_dropped;
            snap_culled_steep <= ct_culled_steep;
            snap_pixel_written <= ct_pixel_written;
            snap_depth_fail <= ct_depth_fail;
            snap_frames <= ct_frames + 1;
            frame_working <= 0 ;
        end


    end   
    
    
end

always_comb begin : DISPLAY
    case (stat_sel)
        3'b000: stat_val = snap_clk;
        3'b001: stat_val = snap_tri;
        3'b010: stat_val = snap_dropped;
        3'b011: stat_val = snap_culled_steep;
        3'b100: stat_val = snap_pixel_written;
        3'b101: stat_val = snap_depth_fail;
        3'b110: stat_val = snap_frames;
        default: stat_val = 32'hC0FFEE01;            
    endcase
end



endmodule