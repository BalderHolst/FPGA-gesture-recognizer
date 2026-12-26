create_pblock pblock_CNN_RAW_0
add_cells_to_pblock [get_pblocks pblock_CNN_RAW_0] [get_cells -quiet [list main_i/CNN_RAW_0]]
resize_pblock [get_pblocks pblock_CNN_RAW_0] -add {SLICE_X30Y75:SLICE_X67Y149 \
                                                   DSP48_X2Y30:DSP48_X2Y59 \
                                                   RAMB18_X2Y30:RAMB18_X3Y59 \
                                                   RAMB36_X2Y15:RAMB36_X3Y29 \
}
set_property RESET_AFTER_RECONFIG true [get_pblocks pblock_CNN_RAW_0]
set_property SNAPPING_MODE ON [get_pblocks pblock_CNN_RAW_0]


create_pblock pblock_MANY_IIR_0
add_cells_to_pblock [get_pblocks pblock_MANY_IIR_0] [get_cells -quiet [list main_i/MANY_IIR_0]]
resize_pblock [get_pblocks pblock_MANY_IIR_0] -add {SLICE_X50Y0:SLICE_X111Y24 \
                                                    DSP48_X3Y0:DSP48_X4Y9 \
                                                    RAMB18_X3Y0:RAMB18_X5Y9 \
                                                    RAMB36_X3Y0:RAMB36_X5Y4 \
}
set_property RESET_AFTER_RECONFIG true [get_pblocks pblock_MANY_IIR_0]
set_property SNAPPING_MODE ON [get_pblocks pblock_MANY_IIR_0]

set_property PROHIBIT true [get_sites PMV_X0Y2]
set_property PROHIBIT true [get_sites SLICE_X49Y24]
set_property PROHIBIT true [get_sites SLICE_X48Y24]
set_property PROHIBIT true [get_sites SLICE_X49Y23]
set_property PROHIBIT true [get_sites SLICE_X48Y23]
set_property PROHIBIT true [get_sites SLICE_X49Y22]
set_property PROHIBIT true [get_sites SLICE_X48Y22]
set_property PROHIBIT true [get_sites SLICE_X49Y21]
set_property PROHIBIT true [get_sites SLICE_X48Y21]
set_property PROHIBIT true [get_sites SLICE_X49Y20]
set_property PROHIBIT true [get_sites SLICE_X48Y20]
set_property PROHIBIT true [get_sites SLICE_X49Y19]
set_property PROHIBIT true [get_sites SLICE_X48Y19]
set_property PROHIBIT true [get_sites SLICE_X49Y18]
set_property PROHIBIT true [get_sites SLICE_X48Y18]
set_property PROHIBIT true [get_sites SLICE_X49Y17]
set_property PROHIBIT true [get_sites SLICE_X48Y17]
set_property PROHIBIT true [get_sites SLICE_X49Y16]
set_property PROHIBIT true [get_sites SLICE_X48Y16]
set_property PROHIBIT true [get_sites SLICE_X49Y15]
set_property PROHIBIT true [get_sites SLICE_X48Y15]
set_property PROHIBIT true [get_sites SLICE_X49Y14]
set_property PROHIBIT true [get_sites SLICE_X48Y14]
set_property PROHIBIT true [get_sites SLICE_X49Y13]
set_property PROHIBIT true [get_sites SLICE_X48Y13]
set_property PROHIBIT true [get_sites SLICE_X49Y12]
set_property PROHIBIT true [get_sites SLICE_X48Y12]
set_property PROHIBIT true [get_sites SLICE_X49Y11]
set_property PROHIBIT true [get_sites SLICE_X48Y11]
set_property PROHIBIT true [get_sites SLICE_X49Y10]
set_property PROHIBIT true [get_sites SLICE_X48Y10]
set_property PROHIBIT true [get_sites SLICE_X49Y9]
set_property PROHIBIT true [get_sites SLICE_X48Y9]
set_property PROHIBIT true [get_sites SLICE_X49Y8]
set_property PROHIBIT true [get_sites SLICE_X48Y8]
set_property PROHIBIT true [get_sites SLICE_X49Y7]
set_property PROHIBIT true [get_sites SLICE_X48Y7]
set_property PROHIBIT true [get_sites SLICE_X49Y6]
set_property PROHIBIT true [get_sites SLICE_X48Y6]
set_property PROHIBIT true [get_sites SLICE_X49Y5]
set_property PROHIBIT true [get_sites SLICE_X48Y5]
set_property PROHIBIT true [get_sites SLICE_X49Y4]
set_property PROHIBIT true [get_sites SLICE_X48Y4]
set_property PROHIBIT true [get_sites SLICE_X49Y3]
set_property PROHIBIT true [get_sites SLICE_X48Y3]
set_property PROHIBIT true [get_sites SLICE_X49Y2]
set_property PROHIBIT true [get_sites SLICE_X48Y2]
set_property PROHIBIT true [get_sites SLICE_X49Y1]
set_property PROHIBIT true [get_sites SLICE_X48Y1]
set_property PROHIBIT true [get_sites SLICE_X49Y0]
set_property PROHIBIT true [get_sites SLICE_X48Y0]

# Keep the AXI-Lite control partition pins away from the right edge of the CNN pblock
# (SLICE_X64-X67). Nets entering there have too few legal exits, and because the static
# routing is locked by impl_1, every child run then fails with [Route 35-536] / [Route 35-2].
set_property HD.PARTPIN_RANGE {SLICE_X50Y75:SLICE_X63Y149} [get_pins main_i/CNN_RAW_0/s_axi_control*]
