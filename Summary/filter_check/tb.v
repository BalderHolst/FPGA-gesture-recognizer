`timescale 1ns/1ps
module tb;
 reg clk=0; always #5 clk=~clk; reg rst=1; integer f,g,h,r,n=0,m=0; reg signed [15:0] x; integer v;
 reg iv=0,fv=0; wire [31:0] iy,fy; wire io,fo,frdy; integer total=0; reg idone;
 IIR_filter i(.clk(clk),.rst(rst),.data_valid(iv),.data_in(x),.data_out(iy),.output_valid(io));
 FIRMOD u(.aclk(clk),.s_axis_data_tvalid(fv),.s_axis_data_tready(frdy),.s_axis_data_tdata(x),.m_axis_data_tvalid(fo),.m_axis_data_tdata(fy));
 always @(posedge clk) begin if(io&&!rst) $fdisplay(g,"%0d",$signed(iy)); if(fo) begin $fdisplay(h,"%0d",$signed(fy)); m=m+1; end end
 initial begin f=$fopen("x.txt","r"); g=$fopen("iir.txt","w"); h=$fopen("fir.txt","w"); #400 @(posedge clk) #1 rst=0; #200;
  r=$fscanf(f,"%d",v);
  while(r==1) begin @(posedge clk); #1 x=v; iv=1; fv=1; while(!frdy) @(posedge clk) #1; @(posedge clk) #1 iv=0; fv=0; repeat(40) @(posedge clk); r=$fscanf(f,"%d",v); end
  repeat(500) @(posedge clk); $fclose(g); $fclose(h); $finish; end
endmodule
