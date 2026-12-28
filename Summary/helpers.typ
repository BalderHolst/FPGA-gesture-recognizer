// Small helper functions shared by the Summary reports (project-summary.typ,
// requirement-coverage.typ, and anything else that imports this module).
//
// The formatting helpers (label, num, pct, ms, padded-decimal, tally, stat,
// gain, key-figure) are pure: they only touch the values passed to them.
//
// The report-lookup helpers (per, chosen-of, pooled, core, power-of, errors)
// take the report, or a piece of it, as their first argument(s) so they stay
// reusable outside this report's own scope. A caller that uses one of them
// repeatedly with the same context can bind it once with `.with(...)`, e.g.:
//   #let chosen-of = chosen-of.with(report)
//   #let per = per.with(variants)
// and then call the result exactly like the original single-argument helper.

// The report data backing every Summary document.
#let report = json("summary.json")

#let board = report.hardware.checked_in_uart_replay.results
#let dfx-configs = report.hardware.vivado_dfx_implementation.configurations.values()

#let variants = ("raw", "fir", "iir")
#let board = report.hardware.checked_in_uart_replay.results
#let dfx-configs = report.hardware.vivado_dfx_implementation.configurations.values()

#let label(value) = value.replace("_", " ").replace("-", " ")

#let num(value, digits: 2) = str(calc.round(value, digits: digits))

#let pct(value, digits: 1) = [#num(100 * value, digits: digits)%]

#let ms(us) = num(us / 1000)

// Rounds `value` to `digits` decimals and zero-pads the fractional part so
// every result has the same number of decimals (e.g. 97.4 -> "97.40").
#let padded-decimal(value, digits) = {
  let parts = str(calc.round(value, digits: digits)).split(".")
  parts.first() + "." + parts.at(1, default: "") + "0" * (digits - parts.at(1, default: "").len())
}

// right/total as "right / total".
#let tally(right, wrong) = [#right / #(right + wrong)]

// "mean ± std", reading `.mean_us`/`.std_us` from `x`.
#let stat(x) = [#num(x.mean_us, digits: 1) ± #num(x.std_us, digits: 1)]

// Designed gain (dB) of filter `f` at frequency `hz`.
#let gain(f, hz) = num(f.theoretical_response.point_response.at(hz).gain_db, digits: 1)

// One row of a CNN-vs-SNN comparison table: formats both values with
// `show-value` and decides which one is better.
#let key-figure(name, cnn-value, snn-value, show-value, higher-is-better: false) = (
  name,
  show-value(cnn-value),
  show-value(snn-value),
  if cnn-value == snn-value [Equal] else if (cnn-value > snn-value) == higher-is-better [CNN] else [SNN],
)

// Applies `f` to every entry of `variants` and joins the results with " / ".
#let per(variants, f) = variants.map(f).join(" / ")

// "<model>_<filter>" for the filter deployed for `model`, per `report`.
#let chosen-of(report, model) = model + "_" + report.deployment_filter.at(model)

// Pooled correct/total across every filter variant for `model`.
#let pooled(variants, board, model) = {
  let results = variants.map(v => board.at(model + "_" + v))
  (correct: results.map(r => r.correct).sum(), total: results.map(r => r.total).sum())
}

#let pooled-share(p) = p.correct / p.total

// Network core utilization (from `cores`) for the filter chosen for `model`.
#let core(report, cores, model) = cores.at(chosen-of(report, model))

// Estimated on-chip power (W) of the DFX configuration for `model`/`filter`.
#let power-of(dfx-configs, model, filter) = {
  let target = upper(model) + "_" + upper(filter)
  dfx-configs.find(c => c.network == target).power_w.total_on_chip
}

// Total confusion-matrix errors from class `from` into class `to`, summed
// over every row (network/filter configuration) in `board`.
#let errors(board, from, to) = (
  board
    .values()
    .map(r => {
      r.confusion_matrix.at(r.class_order.position(c => c == from)).at(r.class_order.position(c => c == to))
    })
    .sum()
)
