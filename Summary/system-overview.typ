// System overview, drawn with CeTZ so that it uses the document font.
// The text is written by hand: update it when the design changes.
// To export it on its own to figures/system_overview.pdf, run in this folder:
//   echo '#import "system-overview.typ": system-overview; #set page(width: auto, height: auto, margin: 2mm); #system-overview' | typst compile - figures/system_overview.pdf
#import "@preview/cetz:0.5.3"

#let system-overview = cetz.canvas(length: 1.48mm, {
  import cetz.draw: *

  let ink = rgb("#1a1a1a")
  let line-style = (paint: ink, thickness: 0.7pt)
  let small(body) = text(size: 7.5pt, body)

  let region(y, color) = rect((17, y), (119, y + 27), radius: 1, fill: color, stroke: 0.6pt + rgb("#c2c2c2"))
  let region-name(y, anchor, body) = content((18.5, y), anchor: anchor, text(size: 9pt, weight: "bold", body))

  // A box with a title and details, centered as one block.
  let node(x, y, width, height, title, detail, dashed: false) = {
    rect(
      (x, y), (x + width, y + height),
      radius: 0.8, fill: white,
      stroke: (paint: ink, thickness: 0.8pt, dash: if dashed { "dashed" } else { none }),
    )
    content((x + width / 2, y + height / 2), align(center, {
      set par(leading: 0.45em, spacing: 0.6em)
      text(size: 9pt, weight: "bold", title)
      parbreak()
      text(size: 7.5pt, fill: rgb("#555555"), detail)
    }))
  }
  let dfx-label(x) = content((x, 52.8), anchor: "south", text(size: 8pt, weight: "bold", style: "italic", fill: rgb("#6b6b6b"))[DFX])
  let arrow(..points) = line(..points, stroke: line-style, mark: (end: "stealth", fill: ink, scale: 0.7))
  let note(position, body, anchor: "center") = content(position, anchor: anchor, align(center, small(body)))

  region(33, rgb("#eadcf8"))
  region-name(58.8, "north-west")[Programmable logic (PL), 100 MHz]
  region(1, rgb("#fdeccb"))
  region-name(2.3, "south-west")[Processing system (PS), ARM Cortex-A9]

  node(-3, 41, 13, 11, [IMU], [LSM6DSO32 \ 6 axes, 104 Hz])
  node(21, 41, 14, 11, [IMU reader], [VHDL \ SPI master])
  node(43, 41, 18, 11, [IMU filter], [raw / FIR / IIR \ state kept in PL], dashed: true)
  dfx-label(52)
  node(69, 41, 14, 11, [BRAM], [8 KiB: samples \ and spikes])
  node(94, 41, 22, 11, [Network], [CNN or SNN \ raw / FIR / IIR weights], dashed: true)
  dfx-label(105)

  node(-3, 7, 13, 12, [PC], [UART \ 115200 baud])
  node(21, 7, 19, 12, [Window], [208 samples × 6 \ ring buffer, float32])
  node(47, 7, 17, 12, [Normalize], [training mean \ and deviation])
  node(71, 14.5, 20, 9, [CNN input], [16-bit fixed, in DDR])
  node(71, 3, 20, 9, [SNN input], [12 delta spikes/step])
  node(98, 7, 18, 12, [Result], [class and scores \ as text])

  arrow((10, 46.5), (21, 46.5))
  note((13.5, 48))[SPI]
  arrow((35, 46.5), (43, 46.5))
  note((39, 48))[int16]
  arrow((61, 46.5), (69, 46.5))
  note((65, 48))[Q16.15]
  arrow((83, 46.5), (94, 46.5))
  note((88.5, 49.2))[AXI read \ (SNN)]

  arrow((72, 41), (72, 30.5), (30, 30.5), (30, 19))
  note((50, 31.7))[read at 104 Hz]
  arrow((40, 13), (47, 13))
  note((43.5, 14.5))[10 Hz]
  arrow((64, 13), (67.5, 13), (67.5, 19), (71, 19))
  arrow((67.5, 13), (67.5, 7.5), (71, 7.5))
  arrow((91, 7.5), (93, 7.5), (93, 32), (79, 32), (79, 41))
  note((80, 36.5), anchor: "west")[spikes (SNN)]
  arrow((91, 19), (95, 19), (95, 30), (100, 30), (100, 41))
  note((101, 36.5), anchor: "west")[AXI read \ (CNN)]
  arrow((113, 41), (113, 19))
  note((112, 24.5), anchor: "east")[result]
  arrow((107, 7), (107, -0.8), (3.5, -0.8), (3.5, 7))
  arrow((10, 13), (21, 13))
  note((13.5, 14.5))[upload]
})
