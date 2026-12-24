`timescale 1ns/1ps  
`default_nettype none
module color_bars(
    input wire [9:0] h_count,
    input wire vde,
    output logic [7:0]red,blue,green
);
    logic [2:0]zone;
    always_comb begin 
        zone='0;
        red='0;
        blue='0;
        green='0;
        if (h_count<80)zone=3'd0;
        else if(h_count<160)zone=3'd1;
        else if(h_count<240)zone=3'd2;
        else if(h_count<320)zone=3'd3;
        else if(h_count<400)zone=3'd4;
        else if(h_count<480)zone=3'd5;
        else if(h_count<560)zone=3'd6;
        else zone=3'd7;
        if(vde)begin
            case(zone)
                3'd0: begin red=8'hFF;green=8'hFF;blue=8'hFF; end
                3'd1: begin red=8'hFF;green=8'hFF;blue=8'h00;end 
                3'd2: begin red=8'h00;green=8'hFF;blue=8'hFF;end
                3'd3: begin red=8'h00;green=8'hFF;blue=8'h00;end
                3'd4: begin red=8'hFF;green=8'h00;blue=8'hFF;end
                3'd5: begin red=8'hFF;green=8'h00;blue=8'h00;end
                3'd6: begin red=8'h00;green=8'h00;blue=8'hFF;end
                default: begin red=8'h00;green=8'h00;blue=8'h00;end
            endcase
        end
    end

endmodule 
`default_nettype wire