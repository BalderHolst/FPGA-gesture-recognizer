#set document(
  title: "FPGA Gesture Recognizer -- Project Summary",
  author: "BalderHolst/FPGA-gesture-recognizer",
)
#set page(
  paper: "a4",
  margin: (x: 14mm, y: 15mm),
  header: [FPGA gesture recognizer #h(1fr) Project summary],
  footer: context align(right, counter(page).display("1 / 1", both: true)),
)

#import "system-overview.typ": system-overview

// Renders the project summary report; call to embed its content (headings,
// tables, figures) in another document. Headings are labeled "sec:ps-..."
// and figures "fig:ps-..." to avoid colliding with the host document's labels.
#let project-summary() = [
  #set figure(placement: none)
  #show heading.where(level: 1): set text(fill: rgb("#16324f"))

  #let report = json("summary.json")

  #let label(value) = value.replace("_", " ").replace("-", " ")

  #let num(value, digits: 2) = str(calc.round(value, digits: digits))
  #let pct(value, digits: 1) = [#num(100 * value, digits: digits)%]
  #let variants = ("raw", "fir", "iir")


  // #set text(size: 9pt)

  Generated from commit #raw(report.metadata.git_commit) on
  #raw(report.metadata.git_commit_date)#if report.metadata.git_uncommitted_changes [, with uncommitted changes].
  All numbers are read from #raw("summary.json").

  = System overview <sec:ps-system-overview>

  #figure(
    {
      text(weight: "bold", size: 11pt)[System overview]
      v(1mm)
      system-overview
    },
    caption: [Data path from the sensor to the prediction, and the split between PL and PS. Parts marked _DFX_ are swapped at runtime with partial bitstreams.],
  ) <fig:ps-system-overview>

  = Results <sec:ps-results>

  #let board = report.hardware.checked_in_uart_replay.results

  #let accuracy-table = table(
    columns: (auto, auto, auto, auto, auto),
    align: (left, left, right, right, right),
    table.header([Model], [Filter], [Software accuracy], [Board accuracy], [Test windows]),
    ..for row in report.software_comparison.conditions {
      let board-row = board.at(lower(row.model) + "_" + lower(row.filter))
      let chosen = report.deployment_filter.at(lower(row.model)) == lower(row.filter)
      (
        upper(row.model),
        if chosen [*#upper(row.filter) (chosen)*] else { upper(row.filter) },
        [#calc.round(100 * row.accuracy, digits: 2)% (#row.correct)],
        [#calc.round(100 * board-row.accuracy, digits: 2)% (#board-row.correct)],
        str(row.total),
      )
    },
  )
  #accuracy-table

  "Chosen" marks the filter selected for deployment with each network. #link(<sec:ps-chosen-filter>)[Chosen filter] gives the reasons.

  The current software evaluation contains
  #strong[#report.software_comparison.identical_test_windows_per_condition]
  held-out windows per configuration. The board results come from replaying
  #strong[#report.hardware.checked_in_uart_replay.test_windows_per_configuration]
  windows per configuration over UART on the PYNQ-Z2. The number of correct
  predictions is in parentheses.

  #figure(
    image("figures/accuracy_software_vs_board.png", width: 85%),
    caption: [Test accuracy in software and on the board.],
  ) <fig:ps-accuracy-software-vs-board>

  == CNN and SNN side by side <sec:ps-cnn-and-snn-side-by-side>

  #let cnn = report.models.cnn
  #let snn = report.models.snn
  #let hls-cnn = report.hardware.hls.cnn_external_vitis_projects
  #let hls-snn = report.hardware.hls.snn_current_packaged_ip
  #let cores = report.hardware.network_core_utilization
  #let clock = report.platform.accelerator_clock_frequency_mhz
  #let per(f) = variants.map(f).join(" / ")
  #let timing = report.hardware.board_timing
  #let ms(us) = num(us / 1000)

  #table(
    columns: (1.3fr, 1fr, 1fr),
    align: (left, right, right),
    table.header([RAW / FIR / IIR where three values are given], [CNN], [SNN]),
    [Input], [208 samples x 6 channels], [208 steps x 12 spike inputs],
    [Software accuracy (%)],
    per(v => num(100 * cnn.software_results.at(v).accuracy, digits: 1)),
    per(v => num(100 * snn.software_results.at(v).accuracy, digits: 1)),

    [Board accuracy (%)],
    per(v => num(100 * board.at("cnn_" + v).accuracy, digits: 1)),
    per(v => num(100 * board.at("snn_" + v).accuracy, digits: 1)),

    [Trainable parameters], str(cnn.parameter_count.trainable), str(snn.parameter_count.trainable),
    [Parameter memory on the FPGA (bytes)],
    str(cnn.hardware_export.effective_weight_bias_storage_bytes),
    str(snn.hardware_export.parameter_storage_bytes),

    [Operations per window],
    [#cnn.multiply_accumulates_per_window multiply-accumulates],
    [#per(v => str(calc.round(snn.software_results.at(v).synops_per_window))) synaptic additions],

    [HLS latency at #clock MHz (ms)],
    num(hls-cnn.raw.latency_cycles / clock / 1000, digits: 3),
    num(hls-snn.raw.latency_cycles / clock / 1000, digits: 3),

    [Measured inference time (ms)],
    per(v => ms(timing.steps.at("cnn_" + v).inference.mean_us)),
    per(v => ms(timing.steps.at("snn_" + v).inference.mean_us)),

    [Measured time, all steps (ms)],
    per(v => ms(timing.steps.at("cnn_" + v).total.mean_us)),
    per(v => ms(timing.steps.at("snn_" + v).total.mean_us)),

    [Core LUTs],
    per(v => str(calc.round(cores.at("cnn_" + v).lut))),
    per(v => str(calc.round(cores.at("snn_" + v).lut))),

    [Core registers],
    per(v => str(calc.round(cores.at("cnn_" + v).ff))),
    per(v => str(calc.round(cores.at("snn_" + v).ff))),

    [Core BRAM tiles], per(v => str(cores.at("cnn_" + v).bram)), per(v => str(cores.at("snn_" + v).bram)),
    [Core DSPs],
    per(v => str(calc.round(cores.at("cnn_" + v).dsp))),
    per(v => str(calc.round(cores.at("snn_" + v).dsp))),
  )

  #for note in report.software_comparison.notes [#note ]
  HLS latency covers only the network core. #link(<sec:ps-measured-timing>)[Measured timing] explains the measured times. The operations
  cover the weights only. The CNN also computes ReLU and pooling, and the SNN updates all
  #(snn.architecture.hidden_neurons + snn.architecture.output_neurons) neurons at each of the 208 steps. The CNN does the same work for every window, while the
  work of the SNN depends on the number of spikes. Core resources are from Vivado
  synthesis of each core alone.

  == Key figures for choosing a network <sec:ps-key-figures-for-choosing-a-network>

  #let fixed(value, digits) = {
    let parts = str(calc.round(value, digits: digits)).split(".")
    parts.first() + "." + parts.at(1, default: "") + "0" * (digits - parts.at(1, default: "").len())
  }
  #let key-figure(name, cnn-value, snn-value, show-value, higher-is-better: false) = (
    name,
    show-value(cnn-value),
    show-value(snn-value),
    if cnn-value == snn-value [Equal] else if (cnn-value > snn-value) == higher-is-better [CNN] else [SNN],
  )
  #let chosen-of(model) = model + "_" + report.deployment_filter.at(model)
  #let pooled(model) = {
    let results = variants.map(v => board.at(model + "_" + v))
    (correct: results.map(r => r.correct).sum(), total: results.map(r => r.total).sum())
  }
  #let pooled-share(p) = p.correct / p.total
  #let core(model) = cores.at(chosen-of(model))

  #table(
    columns: 4,
    align: (left, right, right, left),
    table.header([], [CNN], [SNN], [Better]),
    ..key-figure(
      [Board accuracy with the chosen filter (#upper(report.deployment_filter.cnn))],
      board.at(chosen-of("cnn")).accuracy,
      board.at(chosen-of("snn")).accuracy,
      v => [#fixed(100 * v, 1)%],
      higher-is-better: true,
    ),
    ..key-figure(
      [Board accuracy, all filters together],
      pooled-share(pooled("cnn")),
      pooled-share(pooled("snn")),
      v => {
        let p = if v == pooled-share(pooled("cnn")) { pooled("cnn") } else { pooled("snn") }
        [#fixed(100 * v, 1)% (#p.correct/#p.total)]
      },
      higher-is-better: true,
    ),
    ..key-figure(
      [Inference time (ms)],
      timing.steps.at(chosen-of("cnn")).inference.mean_us,
      timing.steps.at(chosen-of("snn")).inference.mean_us,
      v => fixed(v / 1000, 2),
    ),
    ..key-figure([LUTs, network core], core("cnn").lut, core("snn").lut, v => str(calc.round(v))),
    ..key-figure([BRAM tiles, network core], core("cnn").bram, core("snn").bram, str),
    ..key-figure([DSPs, network core], core("cnn").dsp, core("snn").dsp, v => str(calc.round(v))),
  )

  Accuracy is from the UART replay of the test set, inference time is measured on the board (#link(<sec:ps-measured-timing>)[Measured timing]), and resources are
  from Vivado synthesis of each core. Time and resources are for the chosen filter.

  = Classification performance <sec:ps-classification-performance>

  In all figures, #text(fill: rgb("#257de0"), weight: "bold")[blue] marks the software
  models (Keras for the CNNs, snnTorch for the SNNs) and
  #text(fill: rgb("#7b2fbe"), weight: "bold")[purple] marks results measured on the board.
  In the confusion matrices, each cell shows the number of windows and the shading
  shows the share of the true class.

  #figure(
    {
      text(weight: "bold", size: 11pt)[Confusion matrices]
      grid(
        columns: (1fr, 1fr),
        column-gutter: 4mm,
        image("figures/software_confusion_matrices.png", width: 100%),
        image("figures/board_confusion_matrices.png", width: 100%),
      )
    },
    caption: [Confusion matrices for the held-out test set, in software and on the board (UART replay).],
  ) <fig:ps-confusion-matrices>

  #figure(
    image("figures/f1_per_class_software.png", width: 70%),
    caption: [F1 score per class in software: Keras for the CNNs, snnTorch for the SNNs.],
  ) <fig:ps-f1-per-class-software>

  #figure(
    image("figures/f1_per_class_board.png", width: 70%),
    caption: [F1 score per class on the board.],
  ) <fig:ps-f1-per-class-board>

  #let agreement = report.hardware.verification_coverage.emulation_agreement

  The board reproduces the exported networks exactly: when the software emulation gets the
  same inputs, #agreement.cnn.matching_predictions of #agreement.cnn.windows CNN predictions
  and #agreement.snn.matching_predictions of #agreement.snn.windows SNN predictions match.
  All five CNN scores are also identical in #agreement.cnn.windows_with_all_logits_equal of #agreement.cnn.windows windows. The SNN scores could not be compared.
  #report.hardware.checked_in_uart_replay.software_vs_board_note

  == Errors and variation in the gestures <sec:ps-errors-and-variation-in-the-gestures>

  #let errors(from, to) = (
    board
      .values()
      .map(r => {
        r.confusion_matrix.at(r.class_order.position(c => c == from)).at(r.class_order.position(c => c == to))
      })
      .sum()
  )
  #let all-errors = board.values().map(r => r.total - r.correct).sum()
  The most common error on the board is a square read as a triangle: #errors("square", "triangle") of #all-errors errors across
  the six networks.

  We did our best to vary the data while recording: the size, shape, start position, end position and drawing speed of
  the gestures were deliberately varied, and the tilt of the board differed naturally between recordings. The test set
  comes from these same recordings, so the reported accuracy and confusion matrices include this variation. The conditions
  were not labelled per recording, so accuracy is not reported separately for speed, orientation or execution.

  == Live robustness testing <sec:ps-live-robustness-testing>

  Beyond the held-out test split, team members drew gestures live on the board and tallied the predictions
  by hand, including people who did not contribute to the training recordings. These counts are informal
  (no fixed number of attempts per class, no replay for reproducibility) and are not comparable to the
  test-set accuracy above, but they surface failure modes that a fixed test set may not.

  #let tally(right, wrong) = [#right / #(right + wrong)]
  #table(
    columns: (auto, auto, auto, auto, auto),
    align: (left, left, right, right, left),
    table.header([Network, filter], [Tester], [Class], [Right / total], [Notes]),
    [CNN, FIR], [Cornelia], [Idle], tally(11, 0), [Idle is very sensitive to small movements],
    [], [], [Square], tally(10, 0), [],
    [], [], [Circle], tally(7, 14), [Hard to recreate consistently],
    [], [], [Triangle], tally(11, 0), [],
    [], [], [Stroke], tally(11, 0), [],
    [SNN, FIR], [Cornelia], [Idle], tally(10, 0), [],
    [], [], [Square], tally(12, 0), [],
    [], [], [Circle], tally(6, 7), [],
    [], [], [Triangle], tally(7, 6), [],
    [], [], [Stroke], tally(11, 0), [],
    [CNN], [Louisa], [Idle], tally(4, 10), [Board held horizontal; not all six axes exercised],
    [], [], [Square], tally(10, 7), [],
    [], [], [Stroke], tally(22, 20), [Fast or big-and-fast strokes work; slow strokes (of either size) do not],
    [], [], [Triangle], tally(13, 3), [Robust to speed],
    [], [], [Circle], tally(3, 10), [Best when slow; too slow reads as idle, too fast as triangle],
    [SNN], [Simone], [Idle], tally(19, 0), [Robust to board orientation],
    [], [], [Square], tally(11, 1), [Robust to speed and size],
    [], [], [Stroke], tally(19, 3), [A sudden stop gives a weird, uncertain output],
    [], [], [Triangle], tally(10, 17), [Slow favors triangle, fast favors square],
    [], [], [Circle], tally(9, 6), [Slow favors circle, fast favors triangle],
  )

  A recurring theme is that *drawing speed shifts predictions between visually similar classes* (slow
  circles and triangles are confused with each other and, at the extremes, with idle or square), matching
  the square/triangle confusion also seen on the held-out test set, above. Idle is sensitive to
  any movement for the CNN, but robust to orientation for the SNN. One tester noted that gestures can be
  recognised reliably even by someone who did not record the training data, as long as they are drawn
  deliberately.

  = Dataset <sec:ps-dataset>

  #let data = report.dataset
  #let recordings = data.original_recordings

  The data comes from the #data.sensor.part IMU over #data.sensor.interface at
  #data.sensor.sampling_rate_hz Hz, with an accelerometer range of
  #data.sensor.accelerometer_range.replace("+/-", "±"). There are #recordings.total recordings from
  #recordings.recording_dates.len() dates, about
  #num(recordings.nominal_total_duration_seconds / 60, digits: 0) minutes in total.
  #recordings.repeated_consecutive_samples_removed repeated sensor reads were removed.

  #let splits = data.split.counts_by_split_and_class
  #table(
    columns: 7,
    align: (left, right, right, right, right, right, right),
    table.header([Class], [Recordings], [Mean length (s)], [Shortest / longest (s)], [Training], [Validation], [Test]),
    ..for class in data.classes {
      let c = recordings.by_class.at(class)
      let l = c.recording_length_samples
      (
        class,
        str(c.recordings),
        num(l.mean / 104),
        [#num(l.minimum / 104) / #num(l.maximum / 104)],
        str(splits.train.at(class)),
        str(splits.val.at(class)),
        str(splits.test.at(class)),
      )
    },
  )

  == Recording <sec:ps-recording>

  #let recorder = data.recorder
  The recordings were made with the tools in #raw(recorder.directory + "/"). The board sends one line of six
  integers per sample over UART at 115200 baud, and #raw("monitor.py") on the PC plots them live and saves them.

  - *People:* Balder and Louisa made the recordings.
  - *Sensor placement:* the IMU was plugged directly into the pins of the board, and the board was held in the hand.
  - *Drawing plane:* the board was held so that the shapes are mostly drawn in the ACC_X/ACC_Z plane.
  - *Gestures:* the size, shape, start position, end position and drawing speed of the gestures were deliberately varied
    between recordings. The drawing direction was not fixed, and the tilt of the board differed naturally between recordings.
    Strokes are single straight lines in varying directions. For idle, the board was held in the hand without making a gesture.
  - *Axes:* in the idle recordings the median acceleration is
    #recorder.idle_median_acceleration_g.map(v => num(v)).join(" / ") g (X / Y / Z). The sensor's +Z axis therefore points
    at the floor, and the drawing plane is vertical.
  - *Start and stop:* the operator starts a recording by hand with a button or the keys 1–5, one per class. The
    same key or 0 ends it, and D discards it. Recordings therefore vary in length and can include some time before and
    after the gesture.
  - *Label:* the chosen class decides the folder, #raw("recordings/<class>/"). The file name is the start date and time.
  - *File format:* CSV with #raw("timestamp_seconds"), three accelerometer channels and three gyroscope channels, in raw
    sensor counts. The timestamp is when the PC read the sample, not when the sensor measured it, so it is not used for timing.

  #table(
    columns: 2 + recorder.dates.len(),
    align: (left,) + (right,) * (1 + recorder.dates.len()),
    table.header([Recordings], ..recorder.dates, [Total]),
    ..for (class, counts) in recorder.recordings_by_class_and_date {
      (class, ..counts.map(str), str(counts.sum()))
    },
  )

  The movement matches the drawing plane: for the closed shapes, the acceleration varies least along Y.

  #table(
    columns: 4,
    align: (left, right, right, right),
    table.header([Median standard deviation (g)], [ACC_X], [ACC_Y], [ACC_Z]),
    ..for (class, values) in recorder.median_acceleration_std_g {
      (class, ..values.map(v => num(v, digits: 3)))
    },
  )

  == Split and augmentation <sec:ps-split-and-augmentation>

  #let aug = data.augmentation
  Whole recordings were split #data.split.original_recordings_by_split.train /
  #data.split.original_recordings_by_split.val / #data.split.original_recordings_by_split.test
  into training, validation and test before augmentation. The training column includes
  #data.split.augmented_training_examples augmented copies: speed and size scaled by
  #aug.speed_range.map(str).join("–"), rotation of ±#aug.sensor_z_rotation_degrees.last()° about the
  sensor's z axis, and added noise with a standard deviation of
  #aug.added_accelerometer_noise_std_raw (accelerometer) and
  #aug.added_gyroscope_noise_std_raw (gyroscope) counts.

  = Preprocessing <sec:ps-preprocessing>

  - *Window:* #report.preprocessing.window_samples samples
    (#num(report.preprocessing.window_duration_seconds, digits: 1) s) and all six channels, for both networks.
  - *Position:* training and test windows are centered on the gyroscope activity. Idle windows
    are placed at random. Live, a rolling window is classified at up to
    #report.hardware.timing_boundaries.live_prediction_trigger_rate_hz Hz.
  - *Normalization:* per channel, with mean and deviation from the filtered training
    recordings. Both networks use the same constants, computed in the training notebooks.
  - *CNN input:* the normalized values are rounded to 16-bit fixed point with 8 fractional bits, and
    saturate at the limits.
  - *SNN input:* the normalized values are encoded as spikes. Each channel has an ON and an OFF input. When the signal is
    #report.preprocessing.snn.signed_delta_encoding.threshold_normalized_units above or below a
    reference, the matching input spikes and the reference moves by the same amount.
    The reference starts at the first sample.

  #let norm = report.preprocessing.cnn.normalization_by_variant
  #table(
    columns: 7,
    align: (left, right, right, right, right, right, right),
    table.header([Mean / deviation (counts)], ..report.preprocessing.cnn.channels),
    ..for v in variants {
      (upper(v), ..norm.at(v).mean.zip(norm.at(v).std).map(((m, d)) => [#num(m, digits: 0) / #num(d, digits: 0)]))
    },
  )

  = Filters <sec:ps-filters>

  #let fir = report.filters.fir
  #let iir = report.filters.iir
  #let measured = report.filters.measured
  #let fixed = report.filters.fixed_point_verification

  Both filters are causal low-pass filters with a cutoff of
  #report.filters.common.cutoff_frequency_hz Hz, applied before the window is cut. The FIR has
  #fir.taps taps (Hamming window). The IIR is a Butterworth filter of order #iir.order.

  #let gain(f, hz) = num(f.theoretical_response.point_response.at(hz).gain_db, digits: 1)
  #table(
    columns: 3,
    align: (left, right, right),
    table.header([], [FIR], [IIR]),
    ..for hz in ("1.0", "5.0", "8.0", "12.0", "25.0", "40.0") {
      ([Designed gain at #hz.replace(".0", "") Hz (dB)], gain(fir, hz), gain(iir, hz))
    },
    [Delay], [#fir.delay_samples samples (#num(fir.delay_ms, digits: 0) ms)],
    [#num(iir.delay_at_1_hz_samples, digits: 1) samples (#num(iir.delay_at_1_hz_ms, digits: 0) ms) at 1 Hz],
    [Measured attenuation, 25–40 Hz, idle (dB)],
    num(measured.fir.noise_attenuation_25_to_40_hz_db, digits: 1),
    num(measured.iir.noise_attenuation_25_to_40_hz_db, digits: 1),
    [Idle standard deviation, filtered / raw],
    num(measured.fir.idle_standard_deviation_ratio), num(measured.iir.idle_standard_deviation_ratio),
    [Measured distortion of gestures, 0.5–5 Hz],
    pct(measured.fir.gesture_band_distortion_0_5_to_5_hz, digits: 2),
    pct(measured.iir.gesture_band_distortion_0_5_to_5_hz, digits: 2),
    [Hardware error on recordings, max / RMS (counts)],
    [#num(fixed.fir.recordings_max_error_counts) / #num(fixed.fir.recordings_rms_error_counts)],
    [#num(fixed.iir.recordings_max_error_counts) / #num(fixed.iir.recordings_rms_error_counts)],
    [Hardware error on full-scale input, max (counts)],
    num(fixed.fir.full_scale_max_error_counts), num(fixed.iir.full_scale_max_error_counts),
  )

  #measured.method #fixed.method
  No overflow occurred: the largest output was
  #num(calc.max(fixed.fir.peak_output_counts, fixed.iir.peak_output_counts), digits: 0) of
  #fixed.fir.overflow_limit_counts counts.

  #figure(
    image("figures/filter_traces.png", width: 90%),
    caption: [A validation recording before and after filtering (floating-point filters).],
  ) <fig:ps-filter-traces>

  #let q = iir.vhdl_quantization
  *Coefficients.* FIR, first half and center (the filter is symmetric):
  #fir.coefficients.slice(0, 16).map(c => num(c, digits: 5)).join(", ").

  IIR: $b$ = #iir.transfer_function_b.map(c => num(c, digits: 5)).join(", ") and
  $a$ = #iir.transfer_function_a.map(c => num(c, digits: 5)).join(", ").

  *Number formats.* The FIR uses 16-bit coefficients. The IIR uses
  #q.coefficient_width_bits\-bit coefficients with #q.coefficient_fractional_bits fractional bits and
  #q.state_width_bits\-bit states. Both output 32 bits with #q.input_fractional_bits fractional bits.

  *Stability.* The FIR is always stable. The IIR poles have magnitude
  #num(calc.sqrt(calc.pow(iir.poles.first().real, 2) + calc.pow(iir.poles.first().imaginary, 2)), digits: 4)
  in floating point and
  #num(
    calc.sqrt(calc.pow(q.quantized_poles.first().real, 2) + calc.pow(q.quantized_poles.first().imaginary, 2)),
    digits: 4,
  )
  after quantization, so it is stable in both cases.

  == Verification details <sec:ps-verification-details>

  Each filter was first simulated against a noisy sine wave in isolation, before hardware integration:

  #figure(
    {
      grid(
        columns: (1fr, 1fr),
        column-gutter: 4mm,
        image("figures/filter_testbench_fir.png", width: 100%), image("figures/filter_testbench_iir.png", width: 100%),
      )
    },
    caption: [Vivado simulation of the FIR (left) and IIR (right) filter cores, each filtering a noisy sine wave
      in fixed point.],
  ) <fig:ps-filter-testbench>

  #figure(
    {
      grid(
        columns: (1fr, 1fr),
        column-gutter: 4mm,
        image("figures/iir_pole_zero.png", width: 100%), image("figures/iir_bode.png", width: 100%),
      )
    },
    caption: [Pole-zero plot and frequency response of the IIR filter, from the floating-point design.
      Both poles lie inside the unit circle, so the filter is stable.],
  ) <fig:ps-iir-pole-zero-bode>

  The IIR filter core itself is implemented as its own FSM, computing the feedforward and feedback
  sums before scaling the result back to fixed point:

  #figure(
    image("figures/iir_filter_fsm.png", width: 60%),
    caption: [FSM for the IIR filter core.],
  ) <fig:ps-iir-filter-fsm>

  == Chosen filter <sec:ps-chosen-filter>

  #let cost = report.hardware.filter_resources
  #let chosen = report.deployment_filter
  *CNN: #upper(chosen.cnn). SNN: #upper(chosen.snn).* The choice uses validation data, so the test results stay unbiased.

  - *Recognition:* on the validation split, the CNN classifies equally many recordings correctly with all three
    inputs. The SNN does best with the IIR, one recording ahead of the FIR. These differences are small, so
    delay weighs more.
  - *Delay:* the IIR delays the signal by #num(iir.delay_at_1_hz_ms, digits: 0) ms at 1 Hz, the FIR by #num(fir.delay_ms, digits: 0) ms.
  - *Cost:* the IIR partition uses #cost.iir.slice_luts LUTs, the FIR #cost.fir.slice_luts LUTs and
    #cost.fir.dsp DSPs. The IIR is larger, but it fits and meets timing with both networks.
  - *Noise:* the FIR attenuates 25–40 Hz more (#num(measured.fir.noise_attenuation_25_to_40_hz_db, digits: 1) dB against
    #num(measured.iir.noise_attenuation_25_to_40_hz_db, digits: 1) dB), but this gives no clear gain in recognition.

  On the test split, the FIR is one window ahead of the IIR for each network, in software and on the board.
  Using the same filter for both networks also means that switching network needs no filter swap.

  = Networks <sec:ps-networks>

  == CNN <sec:ps-cnn>

  #table(
    columns: 4,
    align: (left, left, left, right),
    table.header([Layer], [Settings], [Output (time x channels)], [Parameters]),
    [Convolution, batch norm, ReLU], [8 filters, kernel 5], [208 x 8], [256],
    [Max pooling], [10], [20 x 8], [0],
    [Convolution, batch norm, ReLU], [10 filters, kernel 5], [20 x 10], [420],
    [Max pooling], [2], [10 x 10], [0],
    [Convolution, ReLU], [14 filters, kernel 3], [10 x 14], [434],
    [Global average pooling, dropout], [25% dropout, training only], [14], [0],
    [Dense], [5 classes], [5], [75],
    [*Total*], [], [], [*#cnn.parameter_count.trainable*],
  )

  The class with the highest output is the prediction. Merging batch normalization into the
  convolutions leaves #cnn.hardware_export.effective_fused_parameter_count parameters on the FPGA.

  == SNN <sec:ps-snn>

  #let arch = snn.architecture
  #table(
    columns: 4,
    align: (left, left, left, right),
    table.header([Layer], [Settings], [Output (time x channels)], [Parameters]),
    [Spike encoding],
    [ON and OFF input per channel, threshold #report.preprocessing.snn.signed_delta_encoding.threshold_normalized_units],
    [208 x #arch.input_neurons],
    [0],

    [Dense, leaky integrate-and-fire],
    [#arch.hidden_neurons neurons, leak #arch.hidden_leak_beta, threshold #arch.threshold],
    [208 x #arch.hidden_neurons],
    [832],

    [Dense, leaky integrator],
    [#arch.output_neurons classes, leak 0.98, no spikes],
    [208 x #arch.output_neurons],
    [325],

    [Sum over time], [208 steps], [#arch.output_neurons], [0],
    [*Total*], [], [], [*#snn.parameter_count.trainable*],
  )

  The class with the highest sum is the prediction. The leak is the share of the neuron value kept
  at each step; #arch.hidden_leak_beta is a time constant of about
  #num(arch.hidden_membrane_time_constant_ms, digits: 0) ms. A hidden neuron subtracts the threshold when it fires.

  == Number formats on the FPGA <sec:ps-number-formats-on-the-fpga>

  #let scales = snn.hardware_export.variant_weight_scales
  #table(
    columns: 3,
    table.header([], [CNN], [SNN]),
    [Input], raw(cnn.hardware_export.data_format), [1-bit spikes],
    [Weights],
    raw(cnn.hardware_export.data_format),
    [#raw(snn.hardware_export.weights), scaled by #per(v => str(scales.at(v))) (RAW / FIR / IIR)],

    [Biases], raw(cnn.hardware_export.data_format), raw(snn.hardware_export.biases),
    [Sums and neuron values], raw(cnn.hardware_export.accumulator_format), raw(snn.hardware_export.membranes),
    [Class scores], raw(cnn.hardware_export.data_format), raw(snn.hardware_export.scores),
  )

  CNN values round and saturate, and its sums wrap on overflow.

  == Training <sec:ps-training>

  #table(
    columns: 3,
    table.header([], [CNN (Keras)], [SNN (snnTorch)]),
    [Optimizer, learning rate], [Adam, #cnn.optimizer.learning_rate], [Adam, #snn.optimizer.learning_rate],
    [Loss], [Cross-entropy], [Cross-entropy],
    [Gradient], [Exact], [Fast-sigmoid surrogate for the spikes],
    [Class weights], [Inverse class frequency], [None],
    [Dropout], [25% before the dense layer], [None],
    [Batch size], str(cnn.batch_size), str(snn.batch_size),
    [Epochs],
    [up to #cnn.maximum_epochs, stops after #cnn.early_stopping.patience without improvement],
    [#snn.epochs, no early stopping],

    [Epochs run (RAW / FIR / IIR)],
    per(v => str(cnn.software_results.at(v).completed_epochs)),
    per(v => str(snn.software_results.at(v).completed_epochs)),

    [Best epoch],
    per(v => str(cnn.software_results.at(v).best_epoch)),
    per(v => str(snn.software_results.at(v).best_epoch)),
  )

  The class weights have no effect here, because every class has 1000 training examples.
  Both keep the weights from the epoch with the best validation accuracy. All accuracies and
  confusion matrices in this report use only the test split.

  #figure(
    image("figures/training_curves.png", width: 100%),
    caption: [Training and validation loss. The dotted red line marks the epoch whose weights are used.],
  ) <fig:ps-training-curves>

  == SNN spike activity <sec:ps-snn-spike-activity>

  #table(
    columns: 6,
    align: (left, right, right, right, right, right),
    table.header(
      [Filter],
      [Input spikes per window],
      [Active inputs],
      [Hidden spikes per window],
      [Active hidden neurons],
      [Synaptic operations],
    ),
    ..for v in variants {
      let x = snn.software_results.at(v)
      (
        upper(v),
        num(x.input_spikes_per_window, digits: 0),
        pct(x.input_activity_fraction),
        num(x.hidden_spikes_per_window, digits: 0),
        pct(x.hidden_activity_fraction),
        num(x.synops_per_window, digits: 0),
      )
    },
  )

  #figure(
    image("figures/snn_ip_block_design.png", width: 100%),
    caption: [Vivado block design used to test the packaged SNN core standalone: the Zynq PS drives the core over
      AXI-Lite control signals, reads the window from an AXI BRAM controller through an AXI SmartConnect, and the core
      returns the prediction and scores the same way.],
  ) <fig:ps-snn-ip-block-design>

  The CNN has no spikes; it always performs #cnn.multiply_accumulates_per_window multiply-accumulates per window.

  A higher spike threshold gives fewer spikes and less work. This sweep used the IIR filter and
  15 training epochs per threshold, so its accuracies differ from the final networks:

  #table(
    columns: 4,
    align: right,
    table.header([Threshold], [Test accuracy], [Input spikes per window], [Synaptic operations]),
    ..for x in snn.threshold_sweep {
      (
        str(x.threshold),
        pct(x.test_accuracy),
        num(x.input_spikes_per_window, digits: 0),
        num(x.synops_per_window, digits: 0),
      )
    },
  )

  *Caveat.* The threshold of 0.3 used in the final SNN was chosen from an earlier run of this sweep,
  before the SNN training pipeline was changed to match the CNN exactly (same channels, windows and
  splits). A repeat of the sweep after that change suggested that 0.5 would give the same validation
  accuracy with about 35% fewer synaptic operations, but this came too late to retrain and rebuild the
  hardware for this report. The deployed threshold stays at 0.3; a future iteration should retrain with 0.5.

  = Hardware <sec:ps-hardware>

  == Full design by DFX configuration <sec:ps-full-design-by-dfx-configuration>

  #let dfx = report.hardware.vivado_dfx_implementation

  #table(
    columns: 8,
    align: (left, left, right, right, right, right, right, right),
    table.header([Network], [IMU filter], [LUTs], [Registers], [BRAM], [DSP], [WNS (ns)], [Power (W)]),
    ..for (_, c) in dfx.configurations.pairs() {
      (
        label(c.network),
        c.imu_filter,
        [#c.utilization.slice_luts.used (#c.utilization.slice_luts.percent%)],
        [#c.utilization.slice_registers.used (#c.utilization.slice_registers.percent%)],
        [#c.utilization.block_ram_tiles.used (#c.utilization.block_ram_tiles.percent%)],
        [#c.utilization.dsp.used (#c.utilization.dsp.percent%)],
        str(c.worst_negative_slack_ns),
        str(c.power_w.total_on_chip),
      )
    },
  )

  Each row covers the whole device, static logic included, at
  #dfx.clock_frequency_mhz MHz. Across all configurations there are
  #dfx.configurations.values().map(c => c.nets_with_errors).sum() nets with routing errors and
  #dfx.configurations.values().map(c => c.failing_setup_endpoints + c.failing_hold_endpoints).sum()
  failing timing endpoints. Power is a low-confidence tool estimate, not a measurement.

  == IMU filter cost <sec:ps-imu-filter-cost>

  #let filters = report.hardware.filter_resources

  The filter partition alone, with all six channels at #num(filters.clock_mhz, digits: 0) MHz:

  #table(
    columns: 8,
    align: (left, right, right, right, right, right, right, right),
    table.header([Filter], [LUTs], [Registers], [BRAM], [DSP], [Setup slack (ns)], [Latency (cycles)], [Latency (µs)]),
    ..for name in ("fir", "iir") {
      let c = filters.at(name)
      (
        upper(name),
        str(c.slice_luts),
        str(c.slice_registers),
        str(c.block_ram_tiles),
        str(c.dsp),
        str(c.worst_setup_slack_ns),
        str(c.latency_cycles),
        num(c.latency_cycles / filters.clock_mhz),
      )
    },
  )

  Latency here is the time to compute one output sample. It is separate from the signal delay of the filter,
  which is #num(report.filters.fir.delay_ms, digits: 0) ms for the FIR and about #num(report.filters.iir.delay_at_1_hz_ms, digits: 0) ms at 1 Hz for the IIR.
  #if filters.iir.sets_design_worst_slack [The IIR contains the slowest path of the CNN IIR configuration.]

  #filters.method

  == IMU reader project (without networks) <sec:ps-imu-reader-project>

  #let vivado = report.hardware.vivado_external_implementation

  #table(
    columns: (auto, auto, auto),
    table.header([Metric], [Used], [Device utilization]),
    [Slice LUTs], str(vivado.utilization.slice_luts.used), [#vivado.utilization.slice_luts.percent%],
    [Slice registers], str(vivado.utilization.slice_registers.used), [#vivado.utilization.slice_registers.percent%],
    [Block RAM tiles], str(vivado.utilization.block_ram_tiles.used), [#vivado.utilization.block_ram_tiles.percent%],
    [DSPs], str(vivado.utilization.dsp.used), [#vivado.utilization.dsp.percent%],
  )

  - Clock: #vivado.timing.frequency_mhz MHz
  - Routed WNS: #vivado.timing.worst_negative_slack_ns ns; failing endpoints:
    #vivado.timing.failing_setup_endpoints
  - Estimated total power: #vivado.power_estimate.total_on_chip_w W
    (dynamic #vivado.power_estimate.dynamic_w W, static
    #vivado.power_estimate.static_w W; confidence #raw(vivado.power_estimate.confidence))
  - Routing: #vivado.routing.fully_routed_nets of #vivado.routing.routable_nets
    routable nets, with #vivado.routing.nets_with_errors errors

  == IMU reader implementation <sec:ps-imu-reader-implementation>

  The IMU reader IP samples the LSM6DSO32 over SPI at the sensor's own rate and hands a stable,
  combined sample to the filters. It is built from clock dividers, a counter, an SPI control FSM,
  an address counter/controller and a data splitter.

  #figure(
    image("figures/imu_reader_signal_flow.png", width: 100%),
    caption: [Clock derivation and read sequencing for the IMU reader: the 100 MHz system clock is divided to
      104 Hz (sample rate), 6.1 kHz (one read pulse per register) and 1.8 MHz (SPI clock); a counter turns each
      104 Hz edge into 16 read pulses, one per register.],
  ) <fig:ps-imu-reader-signal-flow>

  #figure(
    image("figures/imu_reader_block_diagram.png", width: 100%),
    caption: [Block diagram of the IMU reader IP (Vivado IP integrator view).],
  ) <fig:ps-imu-reader-block-diagram>

  Between two IMU samples, all 13 registers (high and low bytes of the three accelerometer and three
  gyroscope axes, one byte of status) must be read over SPI, so the register-read clock must run
  faster than 13 x 104 Hz, and the SPI clock faster still since it must both read and write within that
  time. The SPI block reads 8 bits at a time, so the high and low bytes of each 12-bit axis value
  arrive separately and are combined by the data splitter:

  #figure(
    image("figures/spi_bit_layout.png", width: 55%),
    caption: [Each 16-bit SPI word holds 4 unused bits, 4 high bits and 8 low bits of a 12-bit axis value.],
  ) <fig:ps-spi-bit-layout>

  #figure(
    image("figures/spi_ctrl_fsm.png", width: 70%),
    caption: [SPI control FSM: it steps through setting the register address, shifting data out, waiting
      for the IMU, shifting data in and outputting the result, with a separate configuration sequence at reset.],
  ) <fig:ps-spi-ctrl-fsm>

  #figure(
    image("figures/spi_read_timing_sim.png", width: 100%),
    caption: [Simulation of the counter and SPI control FSM: the counter generates 16 read pulses on each
      rising edge of the 104 Hz sample trigger, one per IMU register, and the FSM cycles through its states accordingly.],
  ) <fig:ps-spi-read-timing-sim>

  #figure(
    image("figures/bram_writer_fsm.png", width: 90%),
    caption: [BRAM writer FSM: it writes the six filtered channels to BRAM one at a time, cycling through
      fixed addresses for each axis.],
  ) <fig:ps-bram-writer-fsm>

  == HLS estimates of the network cores <sec:ps-hls-estimates-of-the-network-cores>

  #table(
    columns: 9,
    align: (left, right, right, right, right, right, right, right, right),
    table.header(
      [Network],
      [Target clock (ns)],
      [Estimated clock (ns)],
      [Latency (cycles)],
      [Latency at #clock MHz (ms)],
      [BRAM (18K)],
      [DSP],
      [FF],
      [LUT],
    ),
    ..for (model, cores, memory) in (("CNN", hls-cnn, "bram_18k"), ("SNN", hls-snn, "bram_or_memory_elements")) {
      for v in variants {
        let c = cores.at(v)
        (
          [#model #upper(v)],
          str(c.target_clock_period_ns),
          str(c.estimated_clock_period_ns),
          str(c.latency_cycles),
          num(c.latency_cycles / clock / 1000, digits: 3),
          str(c.at(memory)),
          str(c.dsp),
          str(c.ff),
          str(c.lut),
        )
      }
    },
  )

  These are estimates from before synthesis. The side-by-side table in the results gives the
  resources after Vivado synthesis, where both networks need fewer LUTs, registers and BRAMs.

  == Measured timing <sec:ps-measured-timing>

  #let stat(x) = [#num(x.mean_us, digits: 1) ± #num(x.std_us, digits: 1)]
  #let networks = ("cnn_raw", "cnn_fir", "cnn_iir", "snn_raw", "snn_fir", "snn_iir")
  The board timed #timing.steps.cnn_raw.total.n live predictions per network. The table shows mean ± standard deviation in µs.
  The minimum and maximum are in #raw("UART_uploader/timing_results.csv").

  #table(
    columns: 7,
    align: (left,) + (right,) * 6,
    table.header([Step (µs)], ..networks.map(label)),
    ..for (step, name) in (
      ("window", [Copy window]),
      ("prepare", [Prepare input]),
      ("transfer", [Transfer]),
      ("inference", [Inference]),
      ("output", [UART output]),
      ("total", [*All steps*]),
      ("newest-sample-to-output", [Newest sample to output]),
    ) {
      (name, ..networks.map(n => stat(timing.steps.at(n).at(step))))
    },
  )

  - *Prepare input* is normalization, and spike encoding for the SNN. *Transfer* is copying the input and setting registers.
  - *Inference* is from accelerator start to done, including its own memory reads.
  - *Newest sample to output* varies because predictions start at 10 Hz and samples arrive at 104 Hz.
    It excludes the sensor and the filter.
  - The software was built without optimization and with the data cache off, so the steps in the PS could be faster.
  - Filling a window takes 2.0 s, and the signal delay of the filter (#link(<sec:ps-chosen-filter>)[Chosen filter]) comes on top.

  *Sampling.* #let counters = timing.sample_counters
  #let blocked = timing.blocked_interrupt_test
  A timer interrupt reads the newest sample from the BRAM every #num(timing.steps.cnn_raw.sample-interval.mean_us, digits: 2) µs
  (104 Hz), halfway between two updates. Inference and UART output cannot delay it.
  If a sample is missing, the program does not wait for it, because that would stretch the time axis of the signal.
  It repeats the previous sample, which keeps the spacing and holds the signal for only 9.6 ms.
  Repeated and missed samples are counted. Over #counters.runs timing runs with #counters.samples samples, #counters.repeated were repeated and
  #counters.missed were missed. As a check, interrupts were blocked for #blocked.blocked_ms ms on purpose, and #blocked.missed_after samples were counted as missed.
  The counters cannot see samples lost between the sensor and the BRAM.

  = Dynamic reconfiguration (DFX) <sec:ps-dynamic-reconfiguration-dfx>

  The design has two reconfigurable partitions: one for the network
  (#report.dfx.network_partition_variants.join(", ")) and one for the IMU filter (none, FIR, IIR).
  A swap runs these steps:

  #enum(..report.dfx.reconfiguration_sequence)

  #table(
    columns: (auto, auto, auto),
    table.header([Configuration], [Bytes], [32-bit PCAP words]),
    ..for (name, values) in report.dfx.partial_bitstreams.pairs() {
      (label(name), str(values.bytes), str(values.pcap_32_bit_words))
    },
  )

  #report.dfx.cnn_snn_switching_run_evidence

  == Swap time <sec:ps-swap-time>

  #table(
    columns: 5,
    align: (left, right, right, right, right),
    table.header([Mean ± deviation (ms)], [Swaps], ..variants.map(upper)),
    ..for (step, name) in (
      ("dfx-transfer", [Bitstream transfer]),
      ("dfx-isolated", [Partition isolated]),
      ("downtime-to-cnn", [Total downtime, SNN to CNN]),
      ("downtime-to-snn", [Total downtime, CNN to SNN]),
    ) {
      (
        name,
        [#timing.swaps.raw.at(step).n per filter],
        ..variants.map(v => {
          let x = timing.swaps.at(v).at(step)
          [#ms(x.mean_us) ± #num(x.std_us / 1000)]
        }),
      )
    },
  )

  Total downtime is from stopping the old network until the new one has classified a window. It excludes UART printing.
  Sampling continued during these swaps, and no samples were repeated or missed. Starting live inference with a command
  instead refills the window, which takes 2.0 s, or about 2.3 s if the filter also changes. Loading a filter takes
  #ms(timing.filter_load.transfer_mean_us) ms, and its partition is isolated for #ms(timing.filter_load.isolated_mean_us) ms.

  == Filter in its own partition <sec:ps-filter-in-its-own-partition>

  The assignment asks for the shared filter in the PS or static PL. We deliberately placed it in a second reconfigurable
  partition, outside the network partition. We consider this a better solution:

  - *Shared:* the CNN and the SNN get the same filtered signal, and no network needs its own copy of the filter.
  - *Undisturbed:* swapping the network does not touch the filter. It keeps its state, and sampling continues.
  - *Flexible:* the filter can be changed at runtime without loading the full FPGA, and only the selected filter is present.

  The logic saved compared with two static filters is small, about the size of the FIR
  (#cost.fir.slice_luts LUTs and #cost.fir.dsp DSPs), so the main benefit is flexibility. Loading a filter resets its state,
  so the first 32 samples after it are discarded.
]

#project-summary()
