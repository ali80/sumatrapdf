/* Copyright 2026 the SumatraPDF project authors (see AUTHORS file).
   License: GPLv3 */

struct CustomCommand;

bool IsMeasureCmd(int cmdId);
Annotation* MeasureCommand(MainWindow* win, int cmdId, int invokedCmdId, CustomCommand* cmd, bool isPlacementCommit);
TempStr MeasureReadoutTemp(MainWindow* win, DisplayModel* dm);
void ShowMeasureScaleDialog(MainWindow* win, float calibrateLenPts);
