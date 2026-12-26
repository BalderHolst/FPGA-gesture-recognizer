extern "C" void dummy_snn(const int *gmem_in, int *gmem_out,
                          int a, int b, int c, int d) {
#pragma HLS INTERFACE m_axi port=gmem_in bundle=gmem_in offset=off depth=1 max_read_burst_length=16 num_read_outstanding=16
#pragma HLS INTERFACE m_axi port=gmem_out bundle=gmem_out offset=off depth=1 max_write_burst_length=16 num_write_outstanding=16
#pragma HLS INTERFACE s_axilite port=a bundle=control_r
#pragma HLS INTERFACE s_axilite port=b bundle=control_r
#pragma HLS INTERFACE s_axilite port=c bundle=control_r
#pragma HLS INTERFACE s_axilite port=d bundle=control_r
#pragma HLS INTERFACE ap_ctrl_none port=return
    if (a == 1) {
        gmem_out[0] = gmem_in[0] + b + c + d;
    }
}