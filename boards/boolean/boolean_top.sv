`default_nettype none
module boolean_top (
    input  wire       clk,                       // 100 MHz oscillator, pin F14
    input  wire [3:0] btn,                       // btn[0] = reset
    output logic       hdmi_clk_p, hdmi_clk_n,
    output logic [2:0] hdmi_tx_p,  hdmi_tx_n
);
    logic clk_25;
    logic clk_125;
    logic clk_100;
    logic locked;
    logic rst_raw;
    logic rst_s1=1'b1;
    logic rst=1'b1;
    logic [9:0]h_count,v_count;
    logic hsync,vde,vsync;
    logic [7:0]red,blue,green;
    logic [16:0] addr;
    logic [15:0] pixel;
    logic hsync_d, vsync_d, vde_d;
    clk_wiz_0 u_clk
   (
    .clk_out1(clk_25),
    .clk_out2(clk_125),
    .clk_out3(clk_100),
    .locked(locked),
    .clk_in1(clk)
);
    hdmi_tx_0 u_hdmi (
    .pix_clk(clk_25),
    .pix_clkx5(clk_125),
    .pix_clk_locked(locked),
    .rst(rst),
    .red(red),
    .green(green),
    .blue(blue),
    .hsync(hsync_d),
    .vsync(vsync_d),
    .vde(vde_d),
    .aux0_din(4'b0),
    .aux1_din(4'b0),
    .aux2_din(4'b0),
    .ade(1'b0),
    .TMDS_CLK_P(hdmi_clk_p),
    .TMDS_CLK_N(hdmi_clk_n),
    .TMDS_DATA_P(hdmi_tx_p),
    .TMDS_DATA_N(hdmi_tx_n)
);
    assign rst_raw=btn[0]|(~locked);
    always_ff @(posedge clk_25) begin
    rst_s1 <= rst_raw;
    rst <= rst_s1;
end
    vga_timing u_timing(
        .clk(clk_25),
        .rst(rst),
        .h_count(h_count),
        .v_count(v_count),
        .vde(vde),
        .hsync(hsync),
        .vsync(vsync)
    );
    fb_bram u_fb (.clk(clk_25), .addr(addr), .dout(pixel));
    fb_scanout u_scan (
    .clk       (clk_25),
    .h_count   (h_count),
    .v_count   (v_count),
    .hsync_in  (hsync),
    .vsync_in  (vsync),
    .vde_in    (vde),
    .pixel     (pixel),
    .addr      (addr),
    .hsync_out (hsync_d),
    .vsync_out (vsync_d),
    .vde_out   (vde_d),
    .red       (red),
    .green     (green),
    .blue      (blue)
      );

endmodule
`default_nettype wire