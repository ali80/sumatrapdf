/* Copyright 2026 the SumatraPDF project authors (see AUTHORS file).
   License: GPLv3 */

#include "base/Base.h"
#include "base/Win.h"
#include "base/File.h"
#include "base/GuessFileType.h"
#include "gui/Dpi.h"

#include <commdlg.h>

#include "gui/UIModels.h"
#include "gui/Layout.h"
#include "gui/win/WinGui.h"
#include "gui/PlatformFont.h"
#include "gui/Gfx.h"
#include "gui/VirtCtrl.h"

#include "Settings.h"
#include "AppSettings.h"
#include "DocController.h"
#include "EngineBase.h"
#include "EngineAll.h"
#include "DisplayModel.h"
#include "RenderCache.h"
#include "MainWindow.h"
#include "WindowTab.h"
#include "AnnotPlacement.h"
#include "Canvas.h"
#include "Toolbar.h"
#include "Notifications.h"
#include "Commands.h"
#include "Theme.h"
#include "SumatraConfig.h"
#include "SumatraPDF.h"
#include "Translations.h"
#include "DarkMode.h"
#include "SumatraDialogs.h"
#include "shared/PdfToolsCommon.h"

// CmdAddWatermark, CmdAddHeaderFooter, CmdAddPageNumbers, CmdAddBatesNumbering:
// one dialog, with the rows of its mode, then the text style and the pages.
// Last used values are kept in the PageMarks settings. With a pages argument
// ([CmdAddWatermark all]) a command applies them without the dialog.
//
//   Text:      CONFIDENTIAL_____        (mode rows)
//   Position:  [Center          v]
//   ------------------------------------ hairline
//   Font:      Helvetica________        (text style)
//   Size:      72___
//   Color:     [#] #ff0000
//   ------------------------------------ hairline
//   Pages:     _________   all if empty. Ranges: 2, 5-7, 13-
//                                  [Cancel] [OK]

constexpr int kMarksDlgDx = 440;
constexpr int kMarksNumChars = 6;
constexpr int kMarksTextChars = 30;
constexpr int kMarksSwatchDx = 22;
constexpr int kMarksSwatchRadius = 4;

// PageMarks position values, in PdfMarkAnchor order
SeqStrings kMarkPositionTok = "top-left\0top\0top-right\0left\0center\0right\0bottom-left\0bottom\0bottom-right\0";
const char* kMarkPositionNames[kMarkPositionCount] = {
    "Top left", "Top center", "Top right", "Left", "Center", "Right", "Bottom left", "Bottom center", "Bottom right",
};
static SeqStrings kMarkLayerTok = "over\0behind\0";
static SeqStrings kMarkTypeTok = "text\0image\0";

PdfMarkAnchor MarkAnchorFromPref(Str s, PdfMarkAnchor def) {
    int idx = SeqStrIndexIS(kMarkPositionTok, s);
    return idx < 0 ? def : (PdfMarkAnchor)idx;
}

static void ColorToRgb(ParsedColor& c, Color def, float* rgb) {
    ParseColor(c);
    Color col = (c.parsedOk && !IsSpecialColor(c.col)) ? c.col : def;
    u8 r, g, b;
    UnpackColor(col, r, g, b);
    rgb[0] = r / 255.f;
    rgb[1] = g / 255.f;
    rgb[2] = b / 255.f;
}

// a text mark in the header / footer / number style
static PdfPageMark NewStyledTextMark(PageMarks* pm, Str text, PdfMarkAnchor anchor) {
    PdfPageMark m;
    m.text = text;
    m.fontName = pm->fontName;
    m.fontSize = pm->fontSize > 0 ? pm->fontSize : 10;
    ColorToRgb(pm->textColor, 0, m.rgb);
    m.anchor = anchor;
    m.margin = pm->margin;
    return m;
}

static PdfPageMark NewWatermarkMark(PageMarks* pm) {
    PdfPageMark m;
    bool isImage = str::EqI(pm->watermarkType, StrL("image"));
    if (isImage) {
        m.imagePath = pm->watermarkImage;
    } else {
        m.text = pm->watermarkText;
    }
    m.fontName = pm->watermarkFontName;
    m.fontSize = pm->watermarkFontSize > 0 ? pm->watermarkFontSize : 72;
    ColorToRgb(pm->watermarkColor, RGB(0xff, 0, 0), m.rgb);
    m.opacity = limitValue(pm->watermarkOpacity, 0, 100) / 100.f;
    m.rotation = pm->watermarkRotation;
    m.imageScale = limitValue(pm->watermarkImageScale, 1, 100) / 100.f;
    m.anchor = MarkAnchorFromPref(pm->watermarkPosition, PdfMarkAnchor::Center);
    m.margin = pm->margin;
    bool behind = str::EqI(pm->watermarkLayer, StrL("behind"));
    m.layer = behind ? PdfMarkLayer::Behind : PdfMarkLayer::Over;
    return m;
}

// the marks of a mode from the PageMarks settings, which they point into
void PageMarksFromSettings(PageMarksMode mode, PdfPageMarks& out) {
    PageMarks* pm = &gSettings->pageMarks;
    out.pageNumberStart = pm->pageNumberStart;
    out.batesPrefix = pm->batesPrefix;
    out.batesSuffix = pm->batesSuffix;
    out.batesStart = pm->batesStart;
    out.batesDigits = limitValue(pm->batesDigits, 1, 20);
    switch (mode) {
        case PageMarksMode::Watermark:
            VecAppend(out.marks, NewWatermarkMark(pm));
            break;
        case PageMarksMode::HeaderFooter: {
            Str parts[] = {pm->headerLeft, pm->headerCenter, pm->headerRight,
                           pm->footerLeft, pm->footerCenter, pm->footerRight};
            PdfMarkAnchor anchors[] = {PdfMarkAnchor::TopLeft,    PdfMarkAnchor::Top,    PdfMarkAnchor::TopRight,
                                       PdfMarkAnchor::BottomLeft, PdfMarkAnchor::Bottom, PdfMarkAnchor::BottomRight};
            for (int i = 0; i < dimofi(parts); i++) {
                if (len(parts[i]) > 0) {
                    VecAppend(out.marks, NewStyledTextMark(pm, parts[i], anchors[i]));
                }
            }
            break;
        }
        case PageMarksMode::PageNumbers: {
            PdfMarkAnchor a = MarkAnchorFromPref(pm->pageNumberPosition, PdfMarkAnchor::Bottom);
            VecAppend(out.marks, NewStyledTextMark(pm, pm->pageNumberFormat, a));
            break;
        }
        case PageMarksMode::Bates: {
            PdfMarkAnchor a = MarkAnchorFromPref(pm->batesPosition, PdfMarkAnchor::BottomRight);
            VecAppend(out.marks, NewStyledTextMark(pm, StrL("{bates}"), a));
            break;
        }
    }
}

static TempStr TodayTemp() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    return fmt("%04d-%02d-%02d", (int)st.wYear, (int)st.wMonth, (int)st.wDay);
}

// Writes the last used marks of mode into the current PDF, on pagesStr ("all"
// or empty for every page, else ranges like "2, 5-7, 13-"). Bates numbering
// continues from where it stopped.
bool ApplyPageMarks(MainWindow* win, PageMarksMode mode, Str pagesStr) {
    WindowTab* tab = win ? win->CurrentTab() : nullptr;
    DisplayModel* dm = win ? win->AsFixed() : nullptr;
    EngineBase* engine = dm ? dm->GetEngine() : nullptr;
    if (!tab || !engine || !EngineMupdfIsPdf(engine) || !EngineSupportsAnnotations(engine)) {
        return false;
    }

    PdfPageMarks marks;
    Str pages = pagesStr;
    str::TrimWSInPlace(pages, str::TrimOpt::Both);
    bool all = len(pages) == 0 || str::EqI(pages, StrL("all"));
    if (!all && !ParseDeletePages(pages, engine->PageCount(), marks.pages)) {
        ShowWarningNotification(win, fmt(Tr("Invalid page range '%s'").s, pages), kNotif5SecsTimeOut);
        return false;
    }
    PageMarksFromSettings(mode, marks);
    if (len(marks.marks) == 0) {
        ShowTemporaryNotification(win, Tr("Nothing to add"));
        return false;
    }
    marks.date = TodayTemp();
    marks.fileName = path::GetBaseNameTemp(tab->filePath);

    CancelAnnotationPlacement(win);
    CancelDrag(win);
    if (gRenderCache) {
        gRenderCache->AbortRendering(dm);
    }
    TempStr err;
    bool ok = EngineMupdfAddPageMarks(engine, marks, &err);
    ToolbarUpdateStateForWindow(win, true);
    MainWindowRerender(win);
    if (!ok) {
        ShowWarningNotification(win, fmt(Tr("Couldn't add page marks: %s").s, err), kNotif5SecsTimeOut);
        return false;
    }

    if (mode == PageMarksMode::Bates) {
        int nMarked = all ? engine->PageCount() : len(marks.pages);
        gSettings->pageMarks.batesStart += nMarked;
        if (HasPermission(Perm::SavePreferences)) {
            ScheduleSaveSettings();
        }
    }
    ShowTemporaryNotification(win, Tr("Added to the document. Save to keep it."));
    return true;
}

static PageMarksMode PageMarksModeFromCmd(int cmdId) {
    switch (cmdId) {
        case CmdAddHeaderFooter:
            return PageMarksMode::HeaderFooter;
        case CmdAddPageNumbers:
            return PageMarksMode::PageNumbers;
        case CmdAddBatesNumbering:
            return PageMarksMode::Bates;
    }
    return PageMarksMode::Watermark;
}

//--- the dialog

struct PageMarksWnd : WindowBase {
    MainWindow* win = nullptr;
    PageMarksMode mode = PageMarksMode::Watermark;
    // the color of the text style rows: watermark or header / numbers
    Color currentColor = 0;

    DropDown* ddType = nullptr;
    Edit* editText = nullptr;
    Edit* editImage = nullptr;
    Edit* editOpacity = nullptr;
    Edit* editRotation = nullptr;
    Edit* editImageScale = nullptr;
    DropDown* ddLayer = nullptr;
    Edit* editParts[6]{};
    Edit* editFormat = nullptr;
    Edit* editStart = nullptr;
    Edit* editPrefix = nullptr;
    Edit* editSuffix = nullptr;
    Edit* editDigits = nullptr;
    DropDown* ddPosition = nullptr;
    Edit* editFont = nullptr;
    Edit* editSize = nullptr;
    VirtCustom* swatch = nullptr;
    Edit* editColor = nullptr;
    Edit* editMargin = nullptr;
    Edit* editPages = nullptr;
    VirtButton* btnCancel = nullptr;
    VirtButton* btnOk = nullptr;

    bool Create(MainWindow* win, PageMarksMode mode);
    void LoadFromPrefs();
    void SaveToPrefs();
    void OnColorEditChanged();
    void OnSwatchClick(VirtMouseEvent* ev);
    void OnBrowse(VirtMouseEvent* ev);
    void OnCancel(VirtMouseEvent* ev = nullptr);
    void OnOk(VirtMouseEvent* ev = nullptr);
};

static PageMarksWnd* gPageMarksWnd = nullptr;
static COLORREF gPageMarksCustColors[16]{};

static void ClearPageMarksWnd() {
    gPageMarksWnd = nullptr;
}

static float EditFloat(Edit* e, float def) {
    if (!e) {
        return def;
    }
    TempStr s = e->GetTextTemp();
    const char* cs = CStrTemp(s);
    char* end = nullptr;
    float v = strtof(cs, &end);
    return end == cs ? def : v;
}

static int EditInt(Edit* e, int def) {
    float v = EditFloat(e, (float)def);
    return (int)(v + (v >= 0 ? 0.5f : -0.5f));
}

static void SetEditText(Edit* e, Str s) {
    if (e) {
        e->SetText(s);
    }
}

static void SetEditNum(Edit* e, float v) {
    SetEditText(e, fmt("%g", v));
}

static void ReadEditTo(Edit* e, Str* dst) {
    if (e) {
        str::ReplaceWithCopy(dst, e->GetTextTemp());
    }
}

static void ReadDropDownTo(DropDown* d, SeqStrings tokens, Str* dst) {
    int idx = d ? CbGetCurrentSelection(d) : -1;
    if (idx >= 0) {
        str::ReplaceWithCopy(dst, SeqStrByIndex(tokens, idx));
    }
}

static void SelectToken(DropDown* d, SeqStrings tokens, Str value, int def) {
    int idx = SeqStrIndexIS(tokens, value);
    CbSetCurrentSelection(d, idx < 0 ? def : idx);
}

void PageMarksWnd::LoadFromPrefs() {
    PageMarks* pm = &gSettings->pageMarks;
    bool isWatermark = mode == PageMarksMode::Watermark;
    ParsedColor& color = isWatermark ? pm->watermarkColor : pm->textColor;
    ParseColor(color);
    Color def = isWatermark ? RGB(0xff, 0, 0) : 0;
    currentColor = (color.parsedOk && !IsSpecialColor(color.col)) ? color.col : def;
    SetEditText(editColor, SerializeColorTemp(currentColor));
    SetEditText(editFont, isWatermark ? pm->watermarkFontName : pm->fontName);
    SetEditNum(editSize, isWatermark ? pm->watermarkFontSize : pm->fontSize);
    SetEditNum(editMargin, pm->margin);

    if (ddType) {
        SelectToken(ddType, kMarkTypeTok, pm->watermarkType, 0);
    }
    SetEditText(editText, pm->watermarkText);
    SetEditText(editImage, pm->watermarkImage);
    SetEditNum(editOpacity, (float)pm->watermarkOpacity);
    SetEditNum(editRotation, pm->watermarkRotation);
    SetEditNum(editImageScale, (float)pm->watermarkImageScale);
    if (ddLayer) {
        SelectToken(ddLayer, kMarkLayerTok, pm->watermarkLayer, 0);
    }

    Str parts[] = {pm->headerLeft, pm->headerCenter, pm->headerRight,
                   pm->footerLeft, pm->footerCenter, pm->footerRight};
    for (int i = 0; i < dimofi(parts); i++) {
        SetEditText(editParts[i], parts[i]);
    }
    SetEditText(editFormat, pm->pageNumberFormat);
    SetEditText(editPrefix, pm->batesPrefix);
    SetEditText(editSuffix, pm->batesSuffix);
    SetEditNum(editDigits, (float)pm->batesDigits);
    if (mode == PageMarksMode::Bates) {
        SetEditNum(editStart, (float)pm->batesStart);
    } else {
        SetEditNum(editStart, (float)pm->pageNumberStart);
    }

    if (ddPosition) {
        Str pos = pm->watermarkPosition;
        int defPos = (int)PdfMarkAnchor::Center;
        if (mode == PageMarksMode::PageNumbers) {
            pos = pm->pageNumberPosition;
            defPos = (int)PdfMarkAnchor::Bottom;
        } else if (mode == PageMarksMode::Bates) {
            pos = pm->batesPosition;
            defPos = (int)PdfMarkAnchor::BottomRight;
        }
        SelectToken(ddPosition, kMarkPositionTok, pos, defPos);
    }
    if (swatch) {
        swatch->Invalidate();
    }
}

void PageMarksWnd::SaveToPrefs() {
    PageMarks* pm = &gSettings->pageMarks;
    bool isWatermark = mode == PageMarksMode::Watermark;
    SetColorText(isWatermark ? pm->watermarkColor : pm->textColor, SerializeColorTemp(currentColor));
    float size = limitValue(EditFloat(editSize, 0), 0.f, 1000.f);
    if (isWatermark) {
        ReadEditTo(editFont, &pm->watermarkFontName);
        pm->watermarkFontSize = size;
    } else {
        ReadEditTo(editFont, &pm->fontName);
        pm->fontSize = size;
    }
    if (editMargin) {
        pm->margin = limitValue(EditFloat(editMargin, pm->margin), 0.f, 720.f);
    }

    switch (mode) {
        case PageMarksMode::Watermark:
            ReadDropDownTo(ddType, kMarkTypeTok, &pm->watermarkType);
            ReadEditTo(editText, &pm->watermarkText);
            ReadEditTo(editImage, &pm->watermarkImage);
            pm->watermarkOpacity = limitValue(EditInt(editOpacity, pm->watermarkOpacity), 0, 100);
            pm->watermarkRotation = limitValue(EditFloat(editRotation, pm->watermarkRotation), -360.f, 360.f);
            pm->watermarkImageScale = limitValue(EditInt(editImageScale, pm->watermarkImageScale), 1, 100);
            ReadDropDownTo(ddLayer, kMarkLayerTok, &pm->watermarkLayer);
            ReadDropDownTo(ddPosition, kMarkPositionTok, &pm->watermarkPosition);
            break;
        case PageMarksMode::HeaderFooter: {
            Str* parts[] = {&pm->headerLeft, &pm->headerCenter, &pm->headerRight,
                            &pm->footerLeft, &pm->footerCenter, &pm->footerRight};
            for (int i = 0; i < dimofi(parts); i++) {
                ReadEditTo(editParts[i], parts[i]);
            }
            break;
        }
        case PageMarksMode::PageNumbers:
            ReadEditTo(editFormat, &pm->pageNumberFormat);
            pm->pageNumberStart = EditInt(editStart, pm->pageNumberStart);
            ReadDropDownTo(ddPosition, kMarkPositionTok, &pm->pageNumberPosition);
            break;
        case PageMarksMode::Bates:
            ReadEditTo(editPrefix, &pm->batesPrefix);
            ReadEditTo(editSuffix, &pm->batesSuffix);
            pm->batesStart = std::max(EditInt(editStart, pm->batesStart), 0);
            pm->batesDigits = limitValue(EditInt(editDigits, pm->batesDigits), 1, 20);
            ReadDropDownTo(ddPosition, kMarkPositionTok, &pm->batesPosition);
            break;
    }
    if (HasPermission(Perm::SavePreferences)) {
        ScheduleSaveSettings();
    }
}

void PageMarksWnd::OnColorEditChanged() {
    ParsedColor parsed;
    ParseColor(parsed, editColor->GetTextTemp());
    if (!parsed.parsedOk || IsSpecialColor(parsed.col)) {
        return;
    }
    currentColor = parsed.col;
    if (swatch) {
        swatch->Invalidate();
    }
}

void PageMarksWnd::OnSwatchClick(VirtMouseEvent*) {
    CHOOSECOLORW cc{};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = hwnd;
    cc.lpCustColors = gPageMarksCustColors;
    cc.rgbResult = currentColor;
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (!DarkModeChooseColor(&cc)) {
        return;
    }
    // sets currentColor through OnColorEditChanged
    editColor->SetText(SerializeColorTemp(cc.rgbResult));
}

void PageMarksWnd::OnBrowse(VirtMouseEvent*) {
    TempStr path = PickImageFilePathTemp(hwnd);
    if (len(path) == 0) {
        return;
    }
    editImage->SetText(path);
    CbSetCurrentSelection(ddType, SeqStrIndexIS(kMarkTypeTok, StrL("image")));
}

void PageMarksWnd::OnCancel(VirtMouseEvent*) {
    ScheduleDelete();
}

void PageMarksWnd::OnOk(VirtMouseEvent*) {
    SaveToPrefs();
    if (!IsMainWindowValidAndNotClosing(win)) {
        ScheduleDelete();
        return;
    }
    // a bad page range keeps the dialog open to fix it
    TempStr pages = editPages ? editPages->GetTextTemp() : TempStr{};
    if (ApplyPageMarks(win, mode, pages)) {
        ScheduleDelete();
    }
}

static void OnPageMarksClose(WindowBase::CloseEvent*) {
    if (gPageMarksWnd) {
        gPageMarksWnd->OnCancel();
    }
}

static void OnPageMarksDestroy(WindowBase::DestroyEvent*) {
    if (gPageMarksWnd) {
        gPageMarksWnd->ScheduleDelete();
    }
}

static void PaintPageMarksSwatch(VirtCustom* sw, VirtPaintCtx* ctx) {
    auto* wnd = (PageMarksWnd*)sw->userData;
    if (!wnd) {
        return;
    }
    ctx->gfx->FillRoundedRect(ctx->content, DpiScale(kMarksSwatchRadius), wnd->currentColor, ThemeEdgeColor());
}

static Str PageMarksTitle(PageMarksMode mode) {
    switch (mode) {
        case PageMarksMode::HeaderFooter:
            return Tr("Add Header and Footer");
        case PageMarksMode::PageNumbers:
            return Tr("Add Page Numbers");
        case PageMarksMode::Bates:
            return Tr("Add Bates Numbering");
        default:
            return Tr("Add Watermark");
    }
}

bool PageMarksWnd::Create(MainWindow* mainWin, PageMarksMode dlgMode) {
    win = mainWin;
    mode = dlgMode;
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
        args.title = PageMarksTitle(mode);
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

    // every row is a muted label in one column, then its control
    Vec<VirtText*> labels;
    auto addRow = [&](VBox* box, Str label, ILayout* ctrl, int flex) {
        HBox* row = NewDlgFieldRow();
        VirtText* t = NewDlgLabel(label, fontText, colMuted, kToolDlgRowDy);
        VecAppend(labels, t);
        row->AddChild(t);
        row->AddChild(ctrl, flex);
        box->AddChild(row);
    };
    auto addHeader = [&](VBox* box, Str s) { box->AddChild(NewDlgLabel(s, fontMeta, colMuted, kToolDlgRowDy)); };
    auto addEdit = [&](VBox* box, Str label, int nChars) {
        Edit* e = NewDlgEdit(hwnd, fontText, {}, nChars);
        bool wide = nChars >= kMarksTextChars;
        addRow(box, label, NewDlgUnderlined(e), wide ? 1 : 0);
        return e;
    };
    auto makeDropDown = [&](const char* const* names, int n) {
        DropDown::CreateArgs args;
        args.parent = hwnd;
        args.font = fontText;
        args.isRtl = isRtl;
        auto* d = new DropDown();
        d->Create(args);
        StrVec items;
        for (int i = 0; i < n; i++) {
            items.Append(Tr(names[i]));
        }
        d->SetItems(items);
        return d;
    };
    auto newSection = [&]() {
        auto* box = new VBox();
        box->alignCross = CrossAxisAlign::Stretch;
        return box;
    };
    auto addPosition = [&](VBox* box) {
        ddPosition = makeDropDown(kMarkPositionNames, dimofi(kMarkPositionNames));
        addRow(box, Tr("Position:"), ddPosition, 1);
    };
    Str varsHint = StrL("{page} {pages} {date} {file} {bates}");

    auto* vbox = new VBox();
    vbox->alignCross = CrossAxisAlign::Stretch;

    // the rows of the mode
    VBox* main = newSection();
    Edit* firstEdit = nullptr;
    switch (mode) {
        case PageMarksMode::Watermark: {
            static const char* typeNames[] = {"Text", "Image"};
            ddType = makeDropDown(typeNames, dimofi(typeNames));
            addRow(main, Tr("Type:"), ddType, 1);
            editText = addEdit(main, Tr("Text:"), kMarksTextChars);
            firstEdit = editText;
            {
                HBox* imageRow = NewDlgRow();
                editImage = NewDlgEdit(hwnd, fontText, {}, kMarksTextChars);
                imageRow->AddChild(NewDlgUnderlined(editImage), 1);
                auto* btn = NewDlgButton(hwnd, Tr("Browse..."), fontText, DlgButtonStyle::Ghost, false);
                btn->onClick = MkMethod1<PageMarksWnd, VirtMouseEvent*, &PageMarksWnd::OnBrowse>(this);
                imageRow->AddChild(btn);
                addRow(main, Tr("Image:"), imageRow, 1);
            }
            editImageScale = addEdit(main, Tr("Image width (% of page):"), kMarksNumChars);
            editOpacity = addEdit(main, Tr("Opacity (%):"), kMarksNumChars);
            editRotation = addEdit(main, Tr("Rotation (degrees):"), kMarksNumChars);
            addPosition(main);
            static const char* layerNames[] = {"Over page content", "Behind page content"};
            ddLayer = makeDropDown(layerNames, dimofi(layerNames));
            addRow(main, Tr("Layer:"), ddLayer, 1);
            break;
        }
        case PageMarksMode::HeaderFooter: {
            Str names[] = {Tr("Left:"), Tr("Center:"), Tr("Right:")};
            addHeader(main, Tr("Header"));
            for (int i = 0; i < 3; i++) {
                editParts[i] = addEdit(main, names[i], kMarksTextChars);
            }
            addHeader(main, Tr("Footer"));
            for (int i = 0; i < 3; i++) {
                editParts[3 + i] = addEdit(main, names[i], kMarksTextChars);
            }
            addHeader(main, varsHint);
            firstEdit = editParts[0];
            break;
        }
        case PageMarksMode::PageNumbers:
            editFormat = addEdit(main, Tr("Format:"), kMarksTextChars);
            addHeader(main, varsHint);
            editStart = addEdit(main, Tr("Start at:"), kMarksNumChars);
            addPosition(main);
            firstEdit = editFormat;
            break;
        case PageMarksMode::Bates:
            editPrefix = addEdit(main, Tr("Prefix:"), kMarksTextChars);
            editStart = addEdit(main, Tr("Start at:"), kMarksNumChars);
            editDigits = addEdit(main, Tr("Digits:"), kMarksNumChars);
            editSuffix = addEdit(main, Tr("Suffix:"), kMarksTextChars);
            addPosition(main);
            firstEdit = editPrefix;
            break;
    }
    vbox->AddChild(NewDlgSection(main));
    vbox->AddChild(new VirtLine());

    // the text style
    VBox* look = newSection();
    editFont = addEdit(look, Tr("Font:"), kMarksTextChars);
    editSize = addEdit(look, Tr("Font size:"), kMarksNumChars);
    {
        HBox* colorRow = NewDlgRow();
        auto* c = new VirtCustom();
        c->idealSize = {DpiScale(kMarksSwatchDx), DpiScale(kMarksSwatchDx)};
        c->userData = (uintptr_t)this;
        c->SetFlag(vwfFocusable, true);
        c->cursor = CursorId::Hand;
        c->onPaint = MkFunc1(PaintPageMarksSwatch, c);
        c->onClick = MkMethod1<PageMarksWnd, VirtMouseEvent*, &PageMarksWnd::OnSwatchClick>(this);
        swatch = c;
        colorRow->AddChild(c);
        editColor = NewDlgEdit(hwnd, fontText, {}, kMarksNumChars + 2);
        editColor->onTextChanged = MkMethod0<PageMarksWnd, &PageMarksWnd::OnColorEditChanged>(this);
        colorRow->AddChild(NewDlgUnderlined(editColor));
        addRow(look, Tr("Color:"), colorRow, 0);
    }
    editMargin = addEdit(look, Tr("Margin (points):"), kMarksNumChars);
    vbox->AddChild(NewDlgSection(look));
    vbox->AddChild(new VirtLine());

    VBox* range = newSection();
    editPages = addEdit(range, Tr("Pages:"), kMarksTextChars);
    addHeader(range, fmt("%s. %s", Tr("All pages if empty"), PageRangeHint()));
    vbox->AddChild(NewDlgSection(range));
    AlignDlgLabels(labels);

    btnCancel = NewDlgButton(hwnd, Tr("Cancel"), fontText, DlgButtonStyle::Outline, false);
    btnCancel->onClick = MkMethod1<PageMarksWnd, VirtMouseEvent*, &PageMarksWnd::OnCancel>(this);
    btnOk = NewDlgButton(hwnd, Tr("OK"), fontText, DlgButtonStyle::Filled, true);
    btnOk->onClick = MkMethod1<PageMarksWnd, VirtMouseEvent*, &PageMarksWnd::OnOk>(this);
    vbox->AddChild(NewDlgFooter(btnCancel, btnOk));
    layout = vbox;

    LayoutAndSizeToContent(layout, DpiScale(kMarksDlgDx), 0, hwnd);
    DoLayout(HwndClientRect(hwnd).Size());
    HwndCenterDialog(hwnd, win ? win->hwndFrame : nullptr);
    UpdateTheme();

    LoadFromPrefs();

    SetIsVisible(true);
    EditSelectAll(firstEdit);
    EditSetFocus(firstEdit);
    return true;
}

void ShowPageMarksDialog(MainWindow* win, PageMarksMode mode) {
    if (gPageMarksWnd) {
        HwndSetFocus(gPageMarksWnd->hwnd);
        return;
    }
    auto* wnd = new PageMarksWnd();
    wnd->closeOnEsc = true;
    wnd->onBeforeDelete = MkFunc0Void(ClearPageMarksWnd);
    wnd->onClose = MkFunc1Void<WindowBase::CloseEvent*>(OnPageMarksClose);
    wnd->onDestroy = MkFunc1Void<WindowBase::DestroyEvent*>(OnPageMarksDestroy);
    wnd->SetFont(GetAppFont());
    if (!wnd->Create(win, mode)) {
        delete wnd;
        return;
    }
    gPageMarksWnd = wnd;
}

// the dialog, or with a pages argument ([CmdAddWatermark all]) the last used
// values applied right away
void PageMarksCommand(MainWindow* win, int cmdId, CustomCommand* cmd) {
    DisplayModel* dm = win ? win->AsFixed() : nullptr;
    if (!dm || !EngineMupdfIsPdf(dm->GetEngine())) {
        return;
    }
    PageMarksMode mode = PageMarksModeFromCmd(cmdId);
    CommandArg* pages = cmd ? GetCommandArg(cmd, kCmdArgPages) : nullptr;
    if (pages) {
        ApplyPageMarks(win, mode, pages->strVal);
        return;
    }
    ShowPageMarksDialog(win, mode);
}
