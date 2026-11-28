/* Copyright 2026 the SumatraPDF project authors (see AUTHORS file).
   License: GPLv3 */

#include "base/Base.h"
#include "base/Win.h"
#include "base/GuessFileType.h"
#include "gui/Dpi.h"

#include "gui/UIModels.h"
#include "gui/Layout.h"
#include "gui/win/WinGui.h"
#include "gui/PlatformFont.h"
#include "gui/Gfx.h"
#include "gui/VirtCtrl.h"

#include "Settings.h"
#include "AppSettings.h"
#include "Annotation.h"
#include "DocController.h"
#include "EngineBase.h"
#include "EngineAll.h"
#include "DisplayModel.h"
#include "MainWindow.h"
#include "WindowTab.h"
#include "Notifications.h"
#include "Commands.h"
#include "Theme.h"
#include "SumatraConfig.h"
#include "SumatraPDF.h"
#include "Translations.h"
#include "SumatraDialogs.h"
#include "shared/PdfToolsCommon.h"
#include "AnnotPlacement.h"
#include "AnnotPlacementCommon.h"
#include "Measure.h"

// Measure Distance / Perimeter / Area place a line or a path with the line and
// polyline placement modes; the commit makes a Line, PolyLine or Polygon
// measurement annotation (see "measurements" in Annotation.cpp).
//
// The scale of a point, first match wins:
//   1. set in this session for this document (Set Measurement Scale, Calibrate)
//   2. the page's own viewport scale (/VP /Measure)
//   3. the Measure settings: the last scale set
//
// Calibrate places a line over a known distance and asks for its real length.

static SeqStrings kMeasureUnitTok = "mm\0cm\0m\0in\0ft\0";
// PDF points per unit, in kMeasureUnitTok order
static const float kPtsPerUnit[] = {72.f / 25.4f, 72.f / 2.54f, 7200.f / 2.54f, 72.f, 864.f};
constexpr int kUnitCm = 1;
constexpr int kMeasureMaxPrecisionChoice = 4;

// the drawing scale presets of the dialog: 1:N, page and real in the same unit
static const int kRatioPresets[] = {1, 10, 20, 50, 100, 200, 500, 1000};

// U+202A LEFT-TO-RIGHT EMBEDDING .. U+202C POP DIRECTIONAL FORMATTING: a value
// like "12.50 m" in right-to-left text keeps its order
static const char kLre[] = "\xE2\x80\xAA";
static const char kPdf[] = "\xE2\x80\xAC";

bool IsMeasureCmd(int cmdId) {
    return cmdId >= CmdMeasureDistance && cmdId <= CmdMeasureCalibrate;
}

static MeasureKind MeasureKindFromCmd(int cmdId) {
    switch (cmdId) {
        case CmdMeasurePerimeter:
            return MeasureKind::Perimeter;
        case CmdMeasureArea:
            return MeasureKind::Area;
        default:
            return MeasureKind::Distance;
    }
}

static int UnitIdx(Str unit, int def) {
    int idx = SeqStrIndexIS(kMeasureUnitTok, unit);
    return idx < 0 ? def : idx;
}

static TempStr NumTemp(float v) {
    return fmt("%g", v);
}

static void SetScaleText(char* dst, int dstSize, Str s) {
    str::BufSet(Str(dst, dstSize), s);
}

// docLen docUnit on the page stand for realLen realUnit
static MeasureScale MakeScale(float docLen, int docUnit, float realLen, int realUnit, int precision) {
    MeasureScale s;
    s.ptToUnit = realLen / (docLen * kPtsPerUnit[docUnit]);
    SetScaleText(s.unit, dimof(s.unit), SeqStrByIndex(kMeasureUnitTok, realUnit));
    TempStr ratio = fmt("%s %s = %s %s", NumTemp(docLen), SeqStrByIndex(kMeasureUnitTok, docUnit), NumTemp(realLen),
                        SeqStrByIndex(kMeasureUnitTok, realUnit));
    SetScaleText(s.ratio, dimof(s.ratio), ratio);
    s.precision = limitValue(precision, 0, kMeasureMaxPrecisionChoice);
    return s;
}

static MeasureScale ScaleFromSettings() {
    Measure& m = gSettings->measure;
    float docLen = m.scaleDocLength > 0 ? m.scaleDocLength : 1;
    float realLen = m.scaleRealLength > 0 ? m.scaleRealLength : 1;
    int docUnit = UnitIdx(m.scaleDocUnit, kUnitCm);
    int realUnit = UnitIdx(m.scaleRealUnit, kUnitCm);
    return MakeScale(docLen, docUnit, realLen, realUnit, m.precision);
}

//--- the scale set in this session, per document

struct DocMeasureScale {
    Str path;
    MeasureScale scale;
};

static Vec<DocMeasureScale> gDocScales;

static DocMeasureScale* FindDocScale(Str path) {
    for (DocMeasureScale& d : gDocScales) {
        if (str::EqI(d.path, path)) {
            return &d;
        }
    }
    return nullptr;
}

static void SetDocScale(WindowTab* tab, const MeasureScale& scale) {
    if (!tab || len(tab->filePath) == 0) {
        return;
    }
    DocMeasureScale* d = FindDocScale(tab->filePath);
    if (!d) {
        DocMeasureScale added;
        str::ReplaceWithCopy(&added.path, tab->filePath);
        VecAppend(gDocScales, added);
        d = &VecLast(gDocScales);
    }
    d->scale = scale;
}

enum class ScaleLookup {
    Exact,
    // the live readout repaints on every mouse move: reuse the page's
    // viewport scale rather than take the document lock each time
    Cached,
};

struct PageScaleCache {
    EngineBase* engine = nullptr;
    int pageNo = -1;
    bool found = false;
    MeasureScale scale;
};

static PageScaleCache gPageScaleCache;

static bool PageScale(EngineBase* engine, int pageNo, PointF pt, ScaleLookup lookup, MeasureScale& out) {
    PageScaleCache& c = gPageScaleCache;
    if (lookup == ScaleLookup::Cached && c.engine == engine && c.pageNo == pageNo) {
        out = c.scale;
        return c.found;
    }
    c.engine = engine;
    c.pageNo = pageNo;
    c.found = EngineMupdfPageMeasureScale(engine, pageNo, pt, c.scale);
    out = c.scale;
    return c.found;
}

static MeasureScale ScaleAt(MainWindow* win, int pageNo, PointF pt, ScaleLookup lookup) {
    WindowTab* tab = win ? win->CurrentTab() : nullptr;
    if (tab) {
        if (DocMeasureScale* d = FindDocScale(tab->filePath)) {
            return d->scale;
        }
    }
    DisplayModel* dm = win ? win->AsFixed() : nullptr;
    MeasureScale pageScale;
    if (dm && PageScale(dm->GetEngine(), pageNo, pt, lookup, pageScale)) {
        return pageScale;
    }
    return ScaleFromSettings();
}

// a calibration line is measured in the scale's page unit
static MeasureScale PaperScale() {
    int docUnit = UnitIdx(gSettings->measure.scaleDocUnit, kUnitCm);
    return MakeScale(1, docUnit, 1, docUnit, 2);
}

static TempStr IsolateLtrTemp(Str s) {
    if (!IsUIRtl()) {
        return str::DupTemp(s);
    }
    return fmt("%s%s%s", StrL(kLre), s, StrL(kPdf));
}

//--- placing

// what the placement measures so far, e.g. "Distance: 12.50 m"; empty when
// not measuring or nothing is placed yet
TempStr MeasureReadoutTemp(MainWindow* win, DisplayModel* dm) {
    AnnotPlacement& p = win->annotPlacement;
    int cmdId = OrigCommandId(p.cmdId);
    if (!dm || !IsMeasureCmd(cmdId) || !dm->ValidPageNo(p.pageNo)) {
        return {};
    }
    Vec<PointF> pts;
    if (p.kind == AnnotPlacementKind::Line) {
        VecAppend(pts, p.start);
    } else {
        for (PointF pt : p.points) {
            VecAppend(pts, pt);
        }
    }
    if (len(pts) == 0) {
        return {};
    }
    VecAppend(pts, dm->CvtFromScreen(p.end, p.pageNo));

    bool calibrate = cmdId == CmdMeasureCalibrate;
    MeasureScale scale = calibrate ? PaperScale() : ScaleAt(win, p.pageNo, pts[0], ScaleLookup::Cached);
    MeasureKind kind = MeasureKindFromCmd(cmdId);
    float value = MeasureValue(kind, pts, scale.ptToUnit);
    TempStr text = IsolateLtrTemp(FormatMeasureTemp(value, kind, scale));
    switch (cmdId) {
        case CmdMeasurePerimeter:
            return fmt(Tr("Perimeter: %s").s, text);
        case CmdMeasureArea:
            return fmt(Tr("Area: %s").s, text);
        case CmdMeasureCalibrate:
            return fmt(Tr("On the page: %s").s, text);
        default:
            return fmt(Tr("Distance: %s").s, text);
    }
}

static float CalibrationLineLength(MainWindow* win) {
    Point pt;
    int pageNo = -1;
    PointF start;
    PointF end;
    AnnotCreateArgs args{AnnotationType::Line};
    if (!AnnotationPlacementFillCreate(win, AnnotationType::Line, pt, pageNo, start, end, args)) {
        return 0;
    }
    return hypotf(end.x - start.x, end.y - start.y);
}

static Annotation* CreateMeasurement(MainWindow* win, int cmdId, CustomCommand* cmd) {
    DisplayModel* dm = win->AsFixed();
    EngineBase* engine = dm ? dm->GetEngine() : nullptr;
    if (!engine || !EngineSupportsAnnotations(engine)) {
        return nullptr;
    }
    MeasureKind kind = MeasureKindFromCmd(cmdId);
    AnnotationType type = AnnotationType::Line;
    if (kind == MeasureKind::Perimeter) {
        type = AnnotationType::PolyLine;
    } else if (kind == MeasureKind::Area) {
        type = AnnotationType::Polygon;
    }

    Point pt;
    int pageNo = -1;
    PointF ptOnPage;
    PointF lineEnd;
    AnnotCreateArgs args{type};
    SetAnnotCreateArgs(args, cmd);
    if (!AnnotationPlacementFillCreate(win, type, pt, pageNo, ptOnPage, lineEnd, args)) {
        return nullptr;
    }

    // a polygon closes itself: Ctrl+click's repeated first corner is dropped
    Vec<PointF> corners;
    if (kind == MeasureKind::Area) {
        for (PointF c : *args.polyLinePoints) {
            VecAppend(corners, c);
        }
        if (len(corners) > 2 && corners[0] == VecLast(corners)) {
            corners.len--;
        }
        if (len(corners) < 3) {
            ShowWarningNotification(win, Tr("An area needs at least three corners"), kNotif5SecsTimeOut);
            return nullptr;
        }
        args.polyLinePoints = &corners;
    }

    MeasureScale scale = ScaleAt(win, pageNo, ptOnPage, ScaleLookup::Exact);
    args.measureKind = kind;
    args.measure = &scale;
    return EngineMupdfCreateAnnotation(engine, pageNo, ptOnPage, &args);
}

// Distance / Perimeter / Area / Calibrate start their placement mode; its
// commit comes back here and makes the measurement (Calibrate: asks for the
// real length). Set Measurement Scale opens the dialog.
Annotation* MeasureCommand(MainWindow* win, int cmdId, int invokedCmdId, CustomCommand* cmd, bool isPlacementCommit) {
    DisplayModel* dm = win ? win->AsFixed() : nullptr;
    if (!dm || !EngineMupdfIsPdf(dm->GetEngine())) {
        return nullptr;
    }
    if (cmdId == CmdMeasureSetScale) {
        CancelAnnotationPlacement(win);
        ShowMeasureScaleDialog(win, 0);
        return nullptr;
    }
    if (!isPlacementCommit) {
        StartAnnotationPlacement(win, invokedCmdId);
        return nullptr;
    }
    if (cmdId == CmdMeasureCalibrate) {
        float lenPts = CalibrationLineLength(win);
        if (lenPts > 0) {
            ShowMeasureScaleDialog(win, lenPts);
        }
        return nullptr;
    }
    return CreateMeasurement(win, cmdId, cmd);
}

//--- the dialog
//
// Set Measurement Scale:
//   (This page has its own scale: 1:100. A scale set here is used instead.)
//   On the page:  1___  [cm v]
//   Stands for:   2___  [m  v]
//   Ratio:        [1:100      v]   fills the two rows
//   Precision:    [2 v]
//                         [Calibrate...] [Cancel] [OK]
//
// Calibrate (after the line is placed):
//   The line is 3.52 cm long on the page. Its real length:
//   Real length:  ____  [m v]
//                                  [Cancel] [OK]

constexpr int kMeasureDlgDx = 380;
constexpr int kMeasureNumChars = 8;

struct MeasureScaleWnd : WindowBase {
    MainWindow* win = nullptr;
    // > 0: calibrating from a placed line this long, in points
    float calibrateLenPts = 0;

    Edit* editDocLen = nullptr;
    DropDown* ddDocUnit = nullptr;
    Edit* editRealLen = nullptr;
    DropDown* ddRealUnit = nullptr;
    DropDown* ddRatio = nullptr;
    DropDown* ddPrecision = nullptr;

    bool Create(MainWindow* win, float calibrateLenPts);
    void LoadFromPrefs();
    void OnRatioChanged();
    void OnCalibrate(VirtMouseEvent* ev);
    void OnCancel(VirtMouseEvent* ev = nullptr);
    void OnOk(VirtMouseEvent* ev = nullptr);
};

static MeasureScaleWnd* gMeasureScaleWnd = nullptr;

static void ClearMeasureScaleWnd() {
    gMeasureScaleWnd = nullptr;
}

static float EditFloat(Edit* e) {
    if (!e) {
        return 0;
    }
    const char* cs = CStrTemp(e->GetTextTemp());
    char* end = nullptr;
    float v = strtof(cs, &end);
    return end == cs ? 0 : v;
}

void MeasureScaleWnd::LoadFromPrefs() {
    Measure& m = gSettings->measure;
    if (editDocLen) {
        editDocLen->SetText(NumTemp(m.scaleDocLength > 0 ? m.scaleDocLength : 1));
        CbSetCurrentSelection(ddDocUnit, UnitIdx(m.scaleDocUnit, kUnitCm));
        editRealLen->SetText(NumTemp(m.scaleRealLength > 0 ? m.scaleRealLength : 1));
    }
    CbSetCurrentSelection(ddRealUnit, UnitIdx(m.scaleRealUnit, kUnitCm));
    if (ddPrecision) {
        CbSetCurrentSelection(ddPrecision, limitValue(m.precision, 0, kMeasureMaxPrecisionChoice));
    }
}

// a 1:N preset: the page unit for both rows
void MeasureScaleWnd::OnRatioChanged() {
    int idx = CbGetCurrentSelection(ddRatio);
    if (idx <= 0 || idx > dimofi(kRatioPresets)) {
        return;
    }
    editDocLen->SetText(StrL("1"));
    editRealLen->SetText(NumTemp((float)kRatioPresets[idx - 1]));
    CbSetCurrentSelection(ddRealUnit, CbGetCurrentSelection(ddDocUnit));
}

void MeasureScaleWnd::OnCalibrate(VirtMouseEvent*) {
    MainWindow* w = win;
    ScheduleDelete();
    if (IsMainWindowValidAndNotClosing(w)) {
        StartAnnotationPlacement(w, CmdMeasureCalibrate);
    }
}

void MeasureScaleWnd::OnCancel(VirtMouseEvent*) {
    ScheduleDelete();
}

void MeasureScaleWnd::OnOk(VirtMouseEvent*) {
    Measure& m = gSettings->measure;
    float realLen = EditFloat(editRealLen);
    int realUnit = std::max(CbGetCurrentSelection(ddRealUnit), 0);
    float docLen = 1;
    int docUnit = UnitIdx(m.scaleDocUnit, kUnitCm);
    if (calibrateLenPts > 0) {
        // the line is calibrateLenPts long: 1 page unit stands for that much
        float lineDocLen = calibrateLenPts / kPtsPerUnit[docUnit];
        realLen = realLen / lineDocLen;
    } else {
        docLen = EditFloat(editDocLen);
        docUnit = std::max(CbGetCurrentSelection(ddDocUnit), 0);
        m.precision = std::max(CbGetCurrentSelection(ddPrecision), 0);
    }
    if (docLen <= 0 || realLen <= 0) {
        // keep the dialog open to fix it
        MessageBeep(MB_ICONWARNING);
        return;
    }

    m.scaleDocLength = docLen;
    str::ReplaceWithCopy(&m.scaleDocUnit, SeqStrByIndex(kMeasureUnitTok, docUnit));
    m.scaleRealLength = realLen;
    str::ReplaceWithCopy(&m.scaleRealUnit, SeqStrByIndex(kMeasureUnitTok, realUnit));
    if (HasPermission(Perm::SavePreferences)) {
        ScheduleSaveSettings();
    }

    MainWindow* w = win;
    ScheduleDelete();
    if (!IsMainWindowValidAndNotClosing(w)) {
        return;
    }
    MeasureScale scale = ScaleFromSettings();
    SetDocScale(w->CurrentTab(), scale);
    ShowTemporaryNotification(w, fmt(Tr("Measurement scale: %s").s, IsolateLtrTemp(Str(scale.ratio))));
}

static void OnMeasureScaleClose(WindowBase::CloseEvent*) {
    if (gMeasureScaleWnd) {
        gMeasureScaleWnd->OnCancel();
    }
}

static void OnMeasureScaleDestroy(WindowBase::DestroyEvent*) {
    if (gMeasureScaleWnd) {
        gMeasureScaleWnd->ScheduleDelete();
    }
}

// the scale the current page has of its own at its center, if any
static bool CurrentPageScale(MainWindow* win, MeasureScale& out) {
    DisplayModel* dm = win ? win->AsFixed() : nullptr;
    EngineBase* engine = dm ? dm->GetEngine() : nullptr;
    if (!engine) {
        return false;
    }
    int pageNo = dm->CurrentPageNo();
    RectF box = engine->PageMediabox(pageNo);
    PointF center{box.x + (box.dx / 2), box.y + (box.dy / 2)};
    return EngineMupdfPageMeasureScale(engine, pageNo, center, out);
}

bool MeasureScaleWnd::Create(MainWindow* mainWin, float lenPts) {
    win = mainWin;
    calibrateLenPts = lenPts;
    bool calibrating = lenPts > 0;
    Color colTxt = ThemeWindowTextColor();
    Color colBg = ThemeWindowControlBackgroundColor();
    Color colMuted = ThemeWindowTextDisabledColor();
    PlatformFont* fontText = DlgUiFont(kToolDlgTextFontPx);
    PlatformFont* fontMeta = DlgUiFont(kToolDlgMetaFontPx);
    SetFont(fontText);
    bool isRtl = IsUIRtl();
    {
        CreateCustomArgs args;
        args.owner = win ? win->hwndFrame : nullptr;
        args.title = calibrating ? Tr("Calibrate Measurement Scale") : Tr("Set Measurement Scale");
        args.visible = false;
        args.style = WS_POPUPWINDOW | WS_CAPTION;
        args.font = fontText;
        args.isRtl = isRtl;
        args.bgColor = colBg;
        args.icon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(GetAppIconID()));
        CreateCustom(args);
    }
    if (!hwnd) {
        return false;
    }
    SetColors(colTxt, colBg);

    Vec<VirtText*> labels;
    auto addRow = [&](VBox* box, Str label, ILayout* ctrl) {
        HBox* row = NewDlgFieldRow();
        VirtText* t = NewDlgLabel(label, fontText, colMuted, kToolDlgRowDy);
        VecAppend(labels, t);
        row->AddChild(t);
        row->AddChild(ctrl, 1);
        box->AddChild(row);
    };
    auto addNote = [&](VBox* box, Str s) { box->AddChild(NewDlgLabel(s, fontMeta, colMuted, kToolDlgRowDy)); };
    auto makeDropDown = [&](StrVec& items) {
        DropDown::CreateArgs args;
        args.parent = hwnd;
        args.font = fontText;
        args.isRtl = isRtl;
        auto* d = new DropDown();
        d->Create(args);
        d->SetItems(items);
        return d;
    };
    StrVec unitItems;
    for (Str u = SeqStrFirst(kMeasureUnitTok); len(u) > 0; u = SeqStrNext(u)) {
        unitItems.Append(u);
    }
    // a length edit and its unit, on one row
    auto addLength = [&](VBox* box, Str label, Edit*& edit, DropDown*& unit) {
        HBox* row = NewDlgRow();
        edit = NewDlgEdit(hwnd, fontText, {}, kMeasureNumChars);
        row->AddChild(NewDlgUnderlined(edit), 1);
        unit = makeDropDown(unitItems);
        row->AddChild(unit);
        addRow(box, label, row);
    };

    auto* main = new VBox();
    main->alignCross = CrossAxisAlign::Stretch;
    if (calibrating) {
        MeasureScale paper = PaperScale();
        float onPage = lenPts * paper.ptToUnit;
        TempStr shown = IsolateLtrTemp(FormatMeasureTemp(onPage, MeasureKind::Distance, paper));
        addNote(main, fmt(Tr("The line is %s long on the page. Enter its real length.").s, shown));
        addLength(main, Tr("Real length:"), editRealLen, ddRealUnit);
    } else {
        MeasureScale own;
        if (CurrentPageScale(win, own) && own.ratio[0]) {
            TempStr ratio = IsolateLtrTemp(Str(own.ratio));
            addNote(main, fmt(Tr("This page has its own scale: %s. A scale set here is used instead.").s, ratio));
        }
        addLength(main, Tr("On the page:"), editDocLen, ddDocUnit);
        addLength(main, Tr("Stands for:"), editRealLen, ddRealUnit);
        StrVec ratios;
        ratios.Append(StrL(""));
        for (int n : kRatioPresets) {
            ratios.Append(fmt("1:%d", n));
        }
        ddRatio = makeDropDown(ratios);
        ddRatio->onSelectionChanged = MkMethod0<MeasureScaleWnd, &MeasureScaleWnd::OnRatioChanged>(this);
        addRow(main, Tr("Ratio:"), ddRatio);
        StrVec digits;
        for (int i = 0; i <= kMeasureMaxPrecisionChoice; i++) {
            digits.Append(fmt("%d", i));
        }
        ddPrecision = makeDropDown(digits);
        addRow(main, Tr("Decimal places:"), ddPrecision);
    }
    AlignDlgLabels(labels);

    auto* vbox = new VBox();
    vbox->alignCross = CrossAxisAlign::Stretch;
    vbox->AddChild(NewDlgSection(main));

    auto* btnCancel = NewDlgButton(hwnd, Tr("Cancel"), fontText, DlgButtonStyle::Outline, false);
    btnCancel->onClick = MkMethod1<MeasureScaleWnd, VirtMouseEvent*, &MeasureScaleWnd::OnCancel>(this);
    auto* btnOk = NewDlgButton(hwnd, Tr("OK"), fontText, DlgButtonStyle::Filled, true);
    btnOk->onClick = MkMethod1<MeasureScaleWnd, VirtMouseEvent*, &MeasureScaleWnd::OnOk>(this);
    VirtButton* btnCalibrate = nullptr;
    if (!calibrating) {
        btnCalibrate = NewDlgButton(hwnd, Tr("Calibrate..."), fontText, DlgButtonStyle::Ghost, false);
        btnCalibrate->onClick = MkMethod1<MeasureScaleWnd, VirtMouseEvent*, &MeasureScaleWnd::OnCalibrate>(this);
    }
    vbox->AddChild(NewDlgFooter(btnCancel, btnOk, btnCalibrate));
    layout = vbox;

    LayoutAndSizeToContent(layout, DpiScale(kMeasureDlgDx), 0, hwnd);
    DoLayout(HwndClientRect(hwnd).Size());
    HwndCenterDialog(hwnd, win ? win->hwndFrame : nullptr);
    UpdateTheme();

    LoadFromPrefs();

    SetIsVisible(true);
    Edit* first = calibrating ? editRealLen : editDocLen;
    EditSelectAll(first);
    EditSetFocus(first);
    return true;
}

// calibrateLenPts > 0: ask for the real length of a placed line that long
void ShowMeasureScaleDialog(MainWindow* win, float calibrateLenPts) {
    if (gMeasureScaleWnd) {
        HwndSetFocus(gMeasureScaleWnd->hwnd);
        return;
    }
    auto* wnd = new MeasureScaleWnd();
    wnd->closeOnEsc = true;
    wnd->onBeforeDelete = MkFunc0Void(ClearMeasureScaleWnd);
    wnd->onClose = MkFunc1Void<WindowBase::CloseEvent*>(OnMeasureScaleClose);
    wnd->onDestroy = MkFunc1Void<WindowBase::DestroyEvent*>(OnMeasureScaleDestroy);
    wnd->SetFont(GetAppFont());
    if (!wnd->Create(win, calibrateLenPts)) {
        delete wnd;
        return;
    }
    gMeasureScaleWnd = wnd;
}
