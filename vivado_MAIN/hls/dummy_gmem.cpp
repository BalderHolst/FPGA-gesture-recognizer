extern "C" void dummy_gmem(const int *gmem) {
    #pragma HLS INTERFACE m_axi port=gmem bundle=gmem offset=off depth=1 max_read_burst_length=16 num_read_outstanding=16
    #pragma HLS INTERFACE ap_ctrl_none port=return
}