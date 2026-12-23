#set document(
  title: "FPGA Gesture Recognizer -- Requirement Coverage",
  author: "BalderHolst/FPGA-gesture-recognizer",
)
#set page(
  paper: "a4",
  margin: (x: 14mm, y: 15mm),
  header: [FPGA gesture recognizer #h(1fr) Requirement coverage],
  footer: context [#align(center)[#counter(page).display()]],
)
#set text(size: 9pt)
#show heading.where(level: 1): set text(fill: rgb("#16324f"))

#let report = json("summary.json")
#let label(value) = value.replace("_", " ").replace("-", " ")

#let requirement-color(status) = {
  if status == none or status.contains("not available") {
    rgb("#fde2e2")
  } else if status.contains("partially") {
    rgb("#fff1cc")
  } else {
    rgb("#dff3e4")
  }
}

#let requirement-label(status) = {
  if status == none or status.contains("not available") {
    [Incomplete]
  } else if status.contains("partially") {
    [Partial]
  } else {
    [Complete]
  }
}

#align(center)[
  #text(size: 20pt, weight: "bold")[Requirement Coverage]
  #v(2mm)
  #text(size: 11pt)[FPGA gesture recognizer]
]

#table(
  columns: (auto, auto, 1fr),
  table.header([Status], [Requirement], [Evidence]),
  ..for (requirement, status) in report.report_requirement_coverage.pairs() {
    let status-color = requirement-color(status)
    (
      table.cell(fill: status-color)[
        #strong[#requirement-label(status)]
      ],
      table.cell(fill: status-color)[#label(requirement)],
      table.cell(fill: status-color)[
        #if status == none [not available] else [#status]
      ],
    )
  },
)

#block(above: 6pt)[
  #box(fill: rgb("#dff3e4"), inset: 4pt, radius: 2pt)[Complete]
  #h(3mm)
  #box(fill: rgb("#fff1cc"), inset: 4pt, radius: 2pt)[Partial]
  #h(3mm)
  #box(fill: rgb("#fde2e2"), inset: 4pt, radius: 2pt)[Incomplete]
]
