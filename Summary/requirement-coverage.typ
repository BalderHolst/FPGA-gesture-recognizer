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
#let coverage = report.report_requirement_coverage
#let colors = (
  complete: rgb("#dff3e4"),
  partial: rgb("#fff1cc"),
  incomplete: rgb("#fde2e2"),
)
#let names = (complete: [Complete], partial: [Partial], incomplete: [Incomplete])
#let count(status) = coverage.filter(row => row.status == status).len()

#align(center)[
  #text(size: 20pt, weight: "bold")[Requirement Coverage]
  #v(2mm)
  #text(size: 11pt)[FPGA gesture recognizer]
]

Assessed against #raw(report.metadata.requirements_source). The text in italics is quoted from it.
#for status in ("complete", "partial", "incomplete") [
  #box(fill: colors.at(status), inset: 4pt, radius: 2pt)[#names.at(status): #count(status)]
  #h(2mm)
]

#table(
  columns: (auto, 1.6fr, auto, 1.2fr, 1.2fr),
  table.header([*Task*], [*Requirement*], [*Status*], [*What we have*], [*What is missing*]),
  ..for row in coverage {
    (
      table.cell(breakable: false, row.task),
      table.cell(breakable: false)[
        #row.requirement \
        #text(size: 7.5pt, fill: rgb("#555555"), style: "italic")["#row.quote"]
      ],
      table.cell(fill: colors.at(row.status))[*#names.at(row.status)*],
      if row.evidence == none [–] else { row.evidence },
      if row.missing == none [–] else { row.missing },
    )
  },
)
