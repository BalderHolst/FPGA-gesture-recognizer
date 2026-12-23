#set document(
  title: "FPGA Gesture Recognizer -- Project Summary",
  author: "BalderHolst/FPGA-gesture-recognizer",
)
#set page(
  paper: "a4",
  margin: (x: 14mm, y: 15mm),
  header: [FPGA gesture recognizer #h(1fr) Project summary],
  footer: context [#align(center)[#counter(page).display()]],
)
#set text(size: 9pt)
#set heading(numbering: "1.")
#show heading.where(level: 1): set text(fill: rgb("#16324f"))

#let report = json("summary.json")

#let label(value) = value.replace("_", " ").replace("-", " ")

#let display-scalar(value) = {
  if value == none {
    emph[not available]
  } else if type(value) == str {
    value
  } else if type(value) == bool {
    if value { [yes] } else { [no] }
  } else {
    repr(value)
  }
}

#let display-json(value, depth: 0) = {
  if type(value) == dictionary {
    for (key, child) in value.pairs() {
      block(inset: (left: depth * 0.7em), above: 0.25em, below: 0.15em)[
        #strong[#label(key):]
        #display-json(child, depth: depth + 1)
      ]
    }
  } else if type(value) == array {
    if value.len() == 0 {
      block(inset: (left: depth * 0.7em))[#emph[empty]]
    } else {
      for (index, child) in value.enumerate() {
        block(inset: (left: depth * 0.7em), above: 0.2em)[
          #strong[#str(index + 1).]
          #display-json(child, depth: depth + 1)
        ]
      }
    }
  } else {
    display-scalar(value)
  }
}

#align(center)[
  #text(size: 20pt, weight: "bold")[FPGA Gesture Recognizer]
  #v(2mm)
  #text(size: 12pt)[Extracted report data]
]

Generated from commit #raw(report.metadata.git_commit) on
#raw(report.metadata.git_commit_date).
The JSON source is the authoritative, complete dataset; this document renders every
top-level field from it.

= Executive results

#let accuracy-table = table(
  columns: (auto, auto, auto, auto, auto),
  align: (left, left, right, right, right),
  table.header([Model], [Filter], [Test accuracy], [Correct], [Total]),
  ..for row in report.software_comparison.conditions {
    (
      upper(row.model),
      upper(row.filter),
      [#calc.round(100 * row.accuracy, digits: 2)%],
      str(row.correct),
      str(row.total),
    )
  },
)
#accuracy-table

The current software evaluation contains
#strong[#report.software_comparison.identical_test_windows_per_condition]
held-out windows per configuration. The full UART replay log contains
#strong[#report.hardware.checked_in_uart_replay.test_windows_per_configuration]
windows per configuration.

= Platform and preprocessing

- Board: #raw(report.platform.board), device #raw(report.platform.device)
- Accelerator clock: #report.platform.accelerator_clock_frequency_mhz MHz
- Sampling: #report.dataset.sensor.sampling_rate_hz Hz, six 16-bit IMU channels
- Training/evaluation window: #report.preprocessing.window_samples samples
  (#calc.round(report.preprocessing.window_duration_seconds, digits: 3) s)
- CNN channels: #report.preprocessing.cnn.channels.join(", ")
- SNN channels: #report.preprocessing.snn.channels.join(", ")
- Live prediction trigger: #report.hardware.timing_boundaries.live_prediction_trigger_rate_hz Hz

= Hardware evidence

== Vivado routed implementation

#let vivado = report.hardware.vivado_external_implementation

#table(
  columns: (auto, auto, auto),
  table.header([Metric], [Used], [Device utilization]),
  [Slice LUTs], str(vivado.utilization.slice_luts.used),
    [#vivado.utilization.slice_luts.percent%],
  [Slice registers], str(vivado.utilization.slice_registers.used),
    [#vivado.utilization.slice_registers.percent%],
  [Block RAM tiles], str(vivado.utilization.block_ram_tiles.used),
    [#vivado.utilization.block_ram_tiles.percent%],
  [DSPs], str(vivado.utilization.dsp.used),
    [#vivado.utilization.dsp.percent%],
)

- Clock: #vivado.timing.frequency_mhz MHz
- Routed WNS: #vivado.timing.worst_negative_slack_ns ns; failing endpoints:
  #vivado.timing.failing_setup_endpoints
- Estimated total power: #vivado.power_estimate.total_on_chip_w W
  (dynamic #vivado.power_estimate.dynamic_w W, static
  #vivado.power_estimate.static_w W; confidence #raw(vivado.power_estimate.confidence))
- Routing: #vivado.routing.fully_routed_nets of #vivado.routing.routable_nets
  routable nets, with #vivado.routing.nets_with_errors errors

== SNN HLS resources

#table(
  columns: (auto, auto, auto, auto, auto, auto, auto),
  table.header([Filter], [Latency cycles], [Latency], [BRAM/mem], [DSP], [FF], [LUT]),
  ..for (variant, values) in report.hardware.hls.snn_current_packaged_ip.pairs() {
    (
      upper(variant),
      str(values.latency_cycles),
      [#calc.round(values.latency_ms_at_target_clock, digits: 3) ms],
      str(values.bram_or_memory_elements),
      str(values.dsp),
      str(values.ff),
      str(values.lut),
    )
  },
)

#if report.hardware.hls.cnn_external_vitis_projects.raw.available [
  == CNN HLS resources

  #table(
    columns: (auto, auto, auto, auto, auto, auto, auto),
    table.header([Filter], [Latency cycles], [Latency], [BRAM], [DSP], [FF], [LUT]),
    ..for (variant, values) in report.hardware.hls.cnn_external_vitis_projects.pairs() {
      (
        upper(variant),
        str(values.latency_cycles),
        [#calc.round(values.latency_ms_at_target_clock, digits: 3) ms],
        str(values.bram_18k),
        str(values.dsp),
        str(values.ff),
        str(values.lut),
      )
    },
  )

]

= DFX artifacts

#table(
  columns: (auto, auto, auto),
  table.header([Configuration], [Bytes], [32-bit PCAP words]),
  ..for (name, values) in report.dfx.partial_bitstreams.pairs() {
    (label(name), str(values.bytes), str(values.pcap_32_bit_words))
  },
)

Partial-bitstream transfer time, total inference downtime, and measured CNN/SNN
switch runs are not present in the repository.
