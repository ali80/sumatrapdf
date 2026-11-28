# Measuring

Measure distances, perimeters and areas on a PDF page at a drawing scale, from the **Measure Distance** button of the Edit PDF toolbar or the page context menu. Each result is a PDF measurement annotation that Acrobat also reads, saved with the document.

**Available in the custom build (ali80) 3.7.2 or later.**

**Most often you set the drawing scale once, then click two points to measure a distance.**

- **Measure Distance:** click the start and the end; makes a dimension line with arrows and the value above it.
- **Measure Perimeter:** click each point of a path; makes a polyline labeled with its total length.
- **Measure Area:** click each corner; makes a polygon labeled with its area.
- **Set Measurement Scale...:** what a length on the page stands for (`1 cm = 2 m`, `1:100`), and the decimal places.
- **Calibrate Measurement Scale:** click both ends of a distance you know, then type its real length.
- **Live readout:** while you place points, a box by the cursor shows the value so far, e.g. `Distance: 12.50 m`.

None of these has a default keyboard shortcut. They work only in PDF files that can be annotated.

## Set the drawing scale

1. Open **Set Measurement Scale...**:
   - Hover the **Measure Distance** button on the Edit PDF toolbar and pick **Set Measurement Scale...**.
   - Right-click the page, **Annotations → Measure → Set Scale...**.
   - Press `Ctrl + K`, then `Set Measurement Scale...` (command `CmdMeasureSetScale`).
2. Fill in the dialog:
   - **On the page:** a length and unit on the paper.
   - **Stands for:** the real length and unit it represents. Measurements are shown in this unit.
   - **Ratio:** pick a preset (`1:1` to `1:1000`) to fill both rows: `1` on the page stands for `N` in the same unit.
   - **Decimal places:** `0` to `4`.
3. Click **OK**. A notification confirms the scale, e.g. `Measurement scale: 1 cm = 2 m`.

If a length is empty, zero or not a number, the dialog beeps and stays open.

If the current page has its own scale, the dialog says so above the fields. A scale you set here is used instead.

## Calibrate the scale from a known distance

Use this when the drawing has a dimension or scale bar but you don't know its ratio.

1. Start calibrating:
   - Hover the **Measure Distance** button and pick **Calibrate Measurement Scale**.
   - Click **Calibrate...** in the **Set Measurement Scale** dialog.
   - Right-click the page, **Annotations → Measure → Calibrate Scale**.
   - Press `Ctrl + K`, then `Calibrate Measurement Scale` (command `CmdMeasureCalibrate`).
2. Click both ends of the known distance. Hold `Shift` to snap to multiples of 45 degrees. The readout shows its length on the paper, e.g. `On the page: 3.52 cm`.
3. In the **Calibrate Measurement Scale** dialog, enter the **Real length** and its unit, then click **OK**.

The scale becomes `1 <page unit> = <real length per page unit>`. Calibrating adds nothing to the page and keeps the decimal places you set last.

Note: The paper length is measured in the **On the page** unit of the last scale you set (cm by default).

## Measure a distance

1. Start:
   - Click the **Measure Distance** button on the Edit PDF toolbar.
   - Right-click the page, **Annotations → Measure → Distance**.
   - Press `Ctrl + K`, then `Measure Distance` (command `CmdMeasureDistance`).
2. Click the start, then the end. Hold `Shift` to snap to multiples of 45 degrees.

Press `Esc` to cancel. Clicking off the page, or on another page, also cancels: a measurement stays on one page.

## Measure a perimeter

1. Start:
   - Hover the **Measure Distance** button and pick **Measure Perimeter**.
   - Right-click the page, **Annotations → Measure → Perimeter**.
   - Press `Ctrl + K`, then `Measure Perimeter` (command `CmdMeasurePerimeter`).
2. Click each point. Hold `Shift` to snap the next segment to multiples of 45 degrees.
3. Finish:
   - Double-click the last point.
   - Right-click, or press `Enter` or `Space`, to end at the last point you clicked.
   - `Ctrl + click` the last point to close the path back to the first point (from the third point on).

A perimeter needs at least two points. Press `Esc` to cancel.

## Measure an area

1. Start:
   - Hover the **Measure Distance** button and pick **Measure Area**.
   - Right-click the page, **Annotations → Measure → Area**.
   - Press `Ctrl + K`, then `Measure Area` (command `CmdMeasureArea`).
2. Click each corner. Hold `Shift` to snap the next side to multiples of 45 degrees.
3. Finish the same way as a perimeter: double-click the last corner, right-click, `Enter`, `Space` or `Ctrl + click`. The polygon closes itself.

An area needs at least three corners; with fewer you get a warning and nothing is added. Press `Esc` to cancel.

## Edit, delete or save a measurement

A measurement is an annotation, so the usual annotation tools apply:

- **Change its shape:** select it and drag an end or corner handle. The value is recomputed with the scale stored in that measurement.
- **Delete it:** select it and press `Delete` or `Ctrl + Delete`, or right-click it, **Annotations → Delete Annotation**.
- **Undo it:** press `Ctrl + Z`. Adding a measurement undoes in one step.
- **Save it:** save the PDF, e.g. `Ctrl + Shift + S` (**Save changes to existing PDF**), or **Save As New File**.

Note: Changing the scale later doesn't change existing measurements. Each keeps the scale it was made with.

## Tips

- Use a **Ratio** preset when the drawing states its scale (`1:50`); calibrate when it shows a dimension instead.
- Use `Shift` for walls and edges that run straight, diagonal or level.
- Use `Ctrl + click` on the last point to measure a closed outline as a perimeter.
- Hover the **Measure Distance** button to reach all five commands; it opens a drop-down.
- Add **Measure Distance** to the main toolbar with **Settings → Customize Toolbar...**.
- Watch the readout by the cursor before you finish; `Esc` throws the measurement away.

## How the scale is chosen

For each measurement, the first match wins:

1. The scale you set or calibrated for this document in this session.
2. The page's own scale, from a PDF viewport (`/VP` with a `/Measure` dictionary) that contains the first point.
3. The last scale you set in any document, remembered in the `Measure` advanced setting. The default is `1 cm = 1 cm`.

Setting a scale does both 1 and 3: it applies to the current document until you close SumatraPDF, and it becomes the default for documents without their own scale.

## What a measurement contains

| Measurement | Annotation | Intent              | Label                                    |
| ----------- | ---------- | ------------------- | ---------------------------------------- |
| Distance    | Line       | `LineDimension`     | above the line, open arrows at both ends |
| Perimeter   | PolyLine   | `PolyLineDimension` | above the longest segment                |
| Area        | Polygon    | `PolygonDimension`  | in the middle of the polygon             |

- The label is the annotation's contents, e.g. `12.50 m` or `20.00 sq m`. Areas use `sq` plus the unit.
- The scale is written as a `/Measure` dictionary: the ratio text (`1 cm = 2 m`), the unit and the decimal places.
- Labels stay upright when the line runs right to left as shown, including on rotated pages.
- Units: `mm`, `cm`, `m`, `in`, `ft`.

Note: With a right-to-left interface language, values in the readout, dialogs and notifications keep their order (`12.50 m`, not `m 12.50`). A label in a script Helvetica lacks, such as Persian or Hebrew, is laid out right to left with each value kept in order.

## Advanced settings

**Settings → Advanced Settings...**, section `Measure`: the last scale you set.

| Setting           | Default | Meaning                                               |
| ----------------- | ------- | ----------------------------------------------------- |
| `ScaleDocLength`  | `1`     | length on the page                                    |
| `ScaleDocUnit`    | `cm`    | unit of `ScaleDocLength`: `mm`, `cm`, `m`, `in`, `ft` |
| `ScaleRealLength` | `1`     | real length that `ScaleDocLength` stands for          |
| `ScaleRealUnit`   | `cm`    | unit of `ScaleRealLength` and of measurements         |
| `Precision`       | `2`     | decimal places, `0` to `4`                            |

## See also

- [Page tools](Page-tools.md): other PDF editing tools in this build.
- [Stamps](Stamps.md): another annotation you place by clicking the page.
