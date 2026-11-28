/* Copyright 2026 the SumatraPDF project authors (see AUTHORS file).
   License: GPLv3 */

#include "base/Base.h"
#include "base/Win.h"
#include "base/File.h"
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
#include "MainWindow.h"
#include "Commands.h"
#include "Theme.h"
#include "SumatraConfig.h"
#include "SumatraPDF.h"
#include "Translations.h"
#include "DarkMode.h"
#include "SumatraDialogs.h"
#include "shared/PdfToolsCommon.h"

// Manage Stamps: the Stamps entries without editing the settings file. Edits
// go to a copy; Save writes it to gSettings and rebuilds the stamp commands.
//
//   Company Seal                    image              the stamps
//   Approved                        text, locked
//   [Add Image...] [Add Text]   [Up] [Down] [Delete]
//   --------------------------------------------------
//   Name:      __________________
//   Image:     __________________ [Browse...]
//   Text:      __________________
//              ${date} ${date-fa} ${time} ${user} ...
//   Width:     ____   Text size: ____   Color: [#] ______
//   Shortcut:  __________________
//   [x] Locked when placed
//                                       [Cancel] [Save]
constexpr int kStampsDlgDx = 520;
constexpr int kStampsListLines = 6;
constexpr int kStampsNumChars = 6;
constexpr int kStampsTextChars = 32;
constexpr int kStampsSwatchDx = 22;
constexpr int kStampsSwatchRadius = 4;
#define kNewTextStampText "APPROVED ${date}"
#define kNewTextStampColor "#b00000"

// one stamp being edited; strings are owned
struct StampItem {
    Str name;
    Str image;
    Str text;
    Str color;
    Str key;
    int width = 0;
    int textSize = 0;
    bool locked = false;
};

static void FreeStampItem(StampItem* it) {
    str::Free(it->name);
    str::Free(it->image);
    str::Free(it->text);
    str::Free(it->color);
    str::Free(it->key);
    delete it;
}

struct StampsListModel : ListBoxModel {
    Vec<StampItem*>* items = nullptr;
    int ItemsCount() override { return items ? len(*items) : 0; }
    Str Item(int i) override { return (*items)[i]->name; }
};

struct StampsWnd : WindowBase {
    ~StampsWnd() override;

    MainWindow* win = nullptr;
    Vec<StampItem*> items;
    // the item the fields show, -1 for none
    int cur = -1;
    Color swatchColor = 0;

    VirtListBox* listBox = nullptr;
    StampsListModel* model = nullptr;
    Edit* editName = nullptr;
    Edit* editImage = nullptr;
    Edit* editText = nullptr;
    Edit* editWidth = nullptr;
    Edit* editSize = nullptr;
    Edit* editColor = nullptr;
    Edit* editKey = nullptr;
    Checkbox* cbLocked = nullptr;
    VirtCustom* swatch = nullptr;
    VirtButton* btnUp = nullptr;
    VirtButton* btnDown = nullptr;
    VirtButton* btnDelete = nullptr;

    bool Create(MainWindow* mainWin);
    void ApplyDarkMode() override;
    void LoadItems();
    void CommitFields();
    void LoadFields();
    void Select(int idx);
    void UpdateButtons();
    void OnSelectionChanged();
    void OnNameChanged();
    void OnColorChanged();
    void OnSwatchClick(VirtMouseEvent* ev);
    void OnAddImage(VirtMouseEvent* ev);
    void OnAddText(VirtMouseEvent* ev);
    void OnBrowse(VirtMouseEvent* ev);
    void OnUp(VirtMouseEvent* ev);
    void OnDown(VirtMouseEvent* ev);
    void OnDelete(VirtMouseEvent* ev);
    void OnCancel(VirtMouseEvent* ev = nullptr);
    void OnSave(VirtMouseEvent* ev = nullptr);
};

static StampsWnd* gStampsWnd = nullptr;
static COLORREF gStampsCustColors[16]{};

// the list box owns and deletes model; it may still paint, so leave it no items
StampsWnd::~StampsWnd() {
    for (StampItem* it : items) {
        FreeStampItem(it);
    }
    VecReset(items);
}

static void ClearStampsWnd() {
    gStampsWnd = nullptr;
}

static int EditInt(Edit* e) {
    TempStr s = e->GetTextTemp();
    str::TrimWSInPlace(s, str::TrimOpt::Both);
    return len(s) == 0 ? 0 : std::max(0, ParseInt(s));
}

static TempStr IntTextTemp(int n) {
    return n > 0 ? fmt("%d", n) : TempStr{};
}

static void ReplaceWithEdit(Str* dst, Edit* e) {
    TempStr s = e->GetTextTemp();
    str::TrimWSInPlace(s, str::TrimOpt::Both);
    str::ReplaceWithCopy(dst, s);
}

// copy gSettings->stamps
void StampsWnd::LoadItems() {
    if (!gSettings->stamps) {
        return;
    }
    for (Stamp* st : *gSettings->stamps) {
        auto* it = new StampItem();
        it->name = str::Dup(st->name);
        it->image = str::Dup(st->image);
        it->text = str::Dup(st->text);
        it->color = str::Dup(st->color.s);
        it->key = str::Dup(st->key);
        it->width = st->width;
        it->textSize = st->textSize;
        it->locked = st->locked;
        VecAppend(items, it);
    }
}

// the fields into the current item
void StampsWnd::CommitFields() {
    if (cur < 0 || cur >= len(items)) {
        return;
    }
    StampItem* it = items[cur];
    ReplaceWithEdit(&it->name, editName);
    ReplaceWithEdit(&it->image, editImage);
    ReplaceWithEdit(&it->text, editText);
    ReplaceWithEdit(&it->color, editColor);
    ReplaceWithEdit(&it->key, editKey);
    it->width = EditInt(editWidth);
    it->textSize = EditInt(editSize);
    it->locked = cbLocked->IsChecked();
}

void StampsWnd::LoadFields() {
    StampItem empty;
    StampItem* it = (cur >= 0 && cur < len(items)) ? items[cur] : &empty;
    editName->SetText(it->name);
    editImage->SetText(it->image);
    editText->SetText(it->text);
    editColor->SetText(it->color);
    editKey->SetText(it->key);
    editWidth->SetText(IntTextTemp(it->width));
    editSize->SetText(IntTextTemp(it->textSize));
    cbLocked->SetIsChecked(it->locked);
    OnColorChanged();
}

void StampsWnd::Select(int idx) {
    CommitFields();
    cur = idx;
    listBox->SetModel(model);
    if (idx >= 0) {
        listBox->SetCurrentSelection(idx);
        listBox->EnsureVisible(idx);
    }
    LoadFields();
    UpdateButtons();
}

void StampsWnd::UpdateButtons() {
    int n = len(items);
    SetDlgButtonEnabled(btnUp, DlgButtonStyle::Ghost, cur > 0);
    SetDlgButtonEnabled(btnDown, DlgButtonStyle::Ghost, cur >= 0 && cur < n - 1);
    SetDlgButtonEnabled(btnDelete, DlgButtonStyle::Ghost, cur >= 0);
}

void StampsWnd::OnSelectionChanged() {
    int sel = listBox->GetCurrentSelection();
    if (sel == cur) {
        return;
    }
    CommitFields();
    cur = sel;
    LoadFields();
    UpdateButtons();
}

// the list shows the name as it is typed
void StampsWnd::OnNameChanged() {
    if (cur < 0 || cur >= len(items)) {
        return;
    }
    ReplaceWithEdit(&items[cur]->name, editName);
    listBox->Invalidate();
}

void StampsWnd::OnColorChanged() {
    ParsedColor parsed;
    ParseColor(parsed, editColor->GetTextTemp());
    // empty or invalid: the color a text stamp gets by default
    ParsedColor def;
    ParseColor(def, StrL(kNewTextStampColor));
    bool ok = parsed.parsedOk && !IsSpecialColor(parsed.col);
    swatchColor = ok ? parsed.col : def.col;
    if (swatch) {
        swatch->Invalidate();
    }
}

void StampsWnd::OnSwatchClick(VirtMouseEvent*) {
    CHOOSECOLORW cc{};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = hwnd;
    cc.lpCustColors = gStampsCustColors;
    cc.rgbResult = swatchColor;
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (!DarkModeChooseColor(&cc)) {
        return;
    }
    // updates the swatch through OnColorChanged
    editColor->SetText(SerializeColorTemp(cc.rgbResult));
}

void StampsWnd::OnAddImage(VirtMouseEvent*) {
    TempStr path = PickImageFilePathTemp(hwnd);
    if (len(path) == 0) {
        return;
    }
    int width = 0;
    TempStr relPath = ImportStampImageTemp(path, &width);
    if (len(relPath) == 0) {
        MessageBoxW(hwnd, ToWStrTemp(fmt(Tr("Couldn't load image '%s'").s, path::GetBaseNameTemp(path))).s,
                    ToWStrTemp(Tr("Manage Stamps")).s, MB_OK | MB_ICONWARNING);
        return;
    }
    auto* it = new StampItem();
    it->name = str::Dup(path::GetPathNoExtTemp(path::GetBaseNameTemp(relPath)));
    it->image = str::Dup(relPath);
    it->width = width;
    VecAppend(items, it);
    Select(len(items) - 1);
    EditSelectAll(editName);
    EditSetFocus(editName);
}

void StampsWnd::OnAddText(VirtMouseEvent*) {
    auto* it = new StampItem();
    it->name = str::Dup(Tr("New stamp"));
    it->text = str::Dup(StrL(kNewTextStampText));
    VecAppend(items, it);
    Select(len(items) - 1);
    EditSelectAll(editName);
    EditSetFocus(editName);
}

// an image for the current stamp, copied to the stamps folder
void StampsWnd::OnBrowse(VirtMouseEvent*) {
    if (cur < 0) {
        return;
    }
    TempStr path = PickImageFilePathTemp(hwnd);
    if (len(path) == 0) {
        return;
    }
    int width = 0;
    TempStr relPath = ImportStampImageTemp(path, &width);
    if (len(relPath) == 0) {
        return;
    }
    editImage->SetText(relPath);
    if (EditInt(editWidth) == 0) {
        editWidth->SetText(IntTextTemp(width));
    }
}

void StampsWnd::OnUp(VirtMouseEvent*) {
    if (cur <= 0) {
        return;
    }
    CommitFields();
    std::swap(items[cur], items[cur - 1]);
    cur--;
    Select(cur);
}

void StampsWnd::OnDown(VirtMouseEvent*) {
    if (cur < 0 || cur >= len(items) - 1) {
        return;
    }
    CommitFields();
    std::swap(items[cur], items[cur + 1]);
    cur++;
    Select(cur);
}

// the image stays in the stamps folder: other stamps or documents may use it
void StampsWnd::OnDelete(VirtMouseEvent*) {
    if (cur < 0 || cur >= len(items)) {
        return;
    }
    StampItem* it = items[cur];
    VecRemoveAt(items, cur);
    FreeStampItem(it);
    int next = std::min(cur, len(items) - 1);
    cur = -1;
    Select(next);
}

void StampsWnd::OnCancel(VirtMouseEvent*) {
    ScheduleDelete();
}

// replace gSettings->stamps with the edited list
void StampsWnd::OnSave(VirtMouseEvent*) {
    CommitFields();
    if (!gSettings->stamps) {
        gSettings->stamps = new Vec<Stamp*>();
    }
    for (Stamp* st : *gSettings->stamps) {
        str::Free(st->name);
        str::Free(st->image);
        str::Free(st->text);
        str::Free(st->color.s);
        str::Free(st->key);
        free(st);
    }
    VecReset(*gSettings->stamps);

    int n = 0;
    for (StampItem* it : items) {
        bool hasContent = len(it->image) > 0 || len(it->text) > 0;
        if (!hasContent) {
            continue;
        }
        n++;
        auto* st = AllocStruct<Stamp>();
        st->name = len(it->name) > 0 ? str::Dup(it->name) : str::Dup(fmt("Stamp %d", n));
        st->image = str::Dup(it->image);
        st->text = str::Dup(it->text);
        st->color.s = str::Dup(it->color);
        st->key = str::Dup(it->key);
        st->width = it->width;
        st->textSize = it->textSize;
        st->locked = it->locked;
        VecAppend(*gSettings->stamps, st);
    }
    ApplyCommandSettingsChange();
    ScheduleDelete();
}

static void DrawStampItem(StampsWnd* w, VirtListBox::DrawItemEvent* ev) {
    if (ev->itemIndex < 0 || ev->itemIndex >= len(w->items)) {
        return;
    }
    StampItem* it = w->items[ev->itemIndex];
    str::Builder meta;
    meta.Append(len(it->image) > 0 ? Tr("image") : Tr("text"));
    if (it->locked) {
        meta.Append(StrL(", "));
        meta.Append(Tr("locked"));
    }
    Str name = len(it->name) > 0 ? it->name : Tr("(no name)");
    DrawDlgListItem(ev->listBox, ev->gfx, ev->itemRect, ev->selected, name, ToStrTemp(meta));
}

static void PaintStampSwatch(VirtCustom* sw, VirtPaintCtx* ctx) {
    auto* w = (StampsWnd*)sw->userData;
    if (!w) {
        return;
    }
    ctx->gfx->FillRoundedRect(ctx->content, DpiScale(kStampsSwatchRadius), w->swatchColor, ThemeEdgeColor());
}

void StampsWnd::ApplyDarkMode() {
    DarkModeApplyToWindowAndEraseBg(hwnd);
}

static void OnStampsClose(WindowBase::CloseEvent* ev) {
    ((StampsWnd*)ev->e->self)->ScheduleDelete();
}

static void OnStampsDestroy(WindowBase::DestroyEvent* ev) {
    ((StampsWnd*)ev->e->self)->ScheduleDelete();
}

bool StampsWnd::Create(MainWindow* mainWin) {
    win = mainWin;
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
        args.title = Tr("Manage Stamps");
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

    auto* vbox = new VBox();
    vbox->alignCross = CrossAxisAlign::Stretch;

    // the stamps
    LoadItems();
    model = new StampsListModel();
    model->items = &items;
    listBox = NewDlgList(GetDpi(), fontText);
    listBox->idealSizeLines = kStampsListLines;
    listBox->onDrawItem = MkFunc1(DrawStampItem, this);
    listBox->onSelectionChanged = MkMethod0<StampsWnd, &StampsWnd::OnSelectionChanged>(this);
    listBox->SetModel(model);
    vbox->AddChild(NewDlgListBox(listBox), 1);

    auto newButton = [&](Str text) { return NewDlgButton(hwnd, text, fontText, DlgButtonStyle::Ghost, false); };
    {
        HBox* row = NewDlgRow();
        VirtButton* b = newButton(Tr("Add Image..."));
        b->onClick = MkMethod1<StampsWnd, VirtMouseEvent*, &StampsWnd::OnAddImage>(this);
        row->AddChild(b);
        b = newButton(Tr("Add Text"));
        b->onClick = MkMethod1<StampsWnd, VirtMouseEvent*, &StampsWnd::OnAddText>(this);
        row->AddChild(b);
        row->AddChild(new Spacer(0, 0), 1);
        btnUp = newButton(Tr("Up"));
        btnUp->onClick = MkMethod1<StampsWnd, VirtMouseEvent*, &StampsWnd::OnUp>(this);
        row->AddChild(btnUp);
        btnDown = newButton(Tr("Down"));
        btnDown->onClick = MkMethod1<StampsWnd, VirtMouseEvent*, &StampsWnd::OnDown>(this);
        row->AddChild(btnDown);
        btnDelete = newButton(Tr("Delete"));
        btnDelete->onClick = MkMethod1<StampsWnd, VirtMouseEvent*, &StampsWnd::OnDelete>(this);
        row->AddChild(btnDelete);
        vbox->AddChild(new Padding(row, DpiScaledInsets(0, kToolDlgPadDx)));
    }
    vbox->AddChild(new VirtLine());

    // the selected stamp: a muted label column, then the controls
    Vec<VirtText*> labels;
    auto* fields = new VBox();
    fields->alignCross = CrossAxisAlign::Stretch;
    auto addRow = [&](Str label, ILayout* ctrl, int flex) {
        HBox* row = NewDlgFieldRow();
        VirtText* t = NewDlgLabel(label, fontText, colMuted, kToolDlgRowDy);
        VecAppend(labels, t);
        row->AddChild(t);
        row->AddChild(ctrl, flex);
        fields->AddChild(row);
    };
    auto newEdit = [&](int nChars) { return NewDlgEdit(hwnd, fontText, {}, nChars); };

    editName = newEdit(kStampsTextChars);
    editName->onTextChanged = MkMethod0<StampsWnd, &StampsWnd::OnNameChanged>(this);
    addRow(Tr("Name:"), NewDlgUnderlined(editName), 1);
    {
        HBox* row = NewDlgRow();
        editImage = newEdit(kStampsTextChars);
        row->AddChild(NewDlgUnderlined(editImage), 1);
        VirtButton* b = newButton(Tr("Browse..."));
        b->onClick = MkMethod1<StampsWnd, VirtMouseEvent*, &StampsWnd::OnBrowse>(this);
        row->AddChild(b);
        addRow(Tr("Image:"), row, 1);
    }
    editText = newEdit(kStampsTextChars);
    addRow(Tr("Text:"), NewDlgUnderlined(editText), 1);
    fields->AddChild(NewDlgLabel(Tr("Text is used when there is no image. ${date} ${date-fa} ${time} ${user}; \\n is a "
                                    "new line"),
                                 fontMeta, colMuted, kToolDlgRowDy));
    editWidth = newEdit(kStampsNumChars);
    addRow(Tr("Width (points, 0 = own size):"), NewDlgUnderlined(editWidth), 0);
    editSize = newEdit(kStampsNumChars);
    addRow(Tr("Text size:"), NewDlgUnderlined(editSize), 0);
    {
        HBox* row = NewDlgRow();
        auto* c = new VirtCustom();
        c->idealSize = {DpiScale(kStampsSwatchDx), DpiScale(kStampsSwatchDx)};
        c->userData = (uintptr_t)this;
        c->SetFlag(vwfFocusable, true);
        c->cursor = CursorId::Hand;
        c->onPaint = MkFunc1(PaintStampSwatch, c);
        c->onClick = MkMethod1<StampsWnd, VirtMouseEvent*, &StampsWnd::OnSwatchClick>(this);
        swatch = c;
        row->AddChild(c);
        editColor = newEdit(kStampsNumChars + 2);
        editColor->onTextChanged = MkMethod0<StampsWnd, &StampsWnd::OnColorChanged>(this);
        row->AddChild(NewDlgUnderlined(editColor));
        addRow(Tr("Text color:"), row, 0);
    }
    editKey = newEdit(kStampsTextChars);
    addRow(Tr("Shortcut (e.g. Ctrl+Alt+S):"), NewDlgUnderlined(editKey), 1);
    cbLocked = NewDlgCheckbox(hwnd, Tr("Locked when placed (can't be moved or deleted)"), fontText, false);
    fields->AddChild(cbLocked);
    AlignDlgLabels(labels);
    vbox->AddChild(NewDlgSection(fields));

    auto* btnCancel = NewDlgButton(hwnd, Tr("Cancel"), fontText, DlgButtonStyle::Outline, false);
    btnCancel->onClick = MkMethod1<StampsWnd, VirtMouseEvent*, &StampsWnd::OnCancel>(this);
    auto* btnSave = NewDlgButton(hwnd, Tr("Save"), fontText, DlgButtonStyle::Filled, true);
    btnSave->onClick = MkMethod1<StampsWnd, VirtMouseEvent*, &StampsWnd::OnSave>(this);
    vbox->AddChild(NewDlgFooter(btnCancel, btnSave));
    layout = vbox;

    LayoutAndSizeToContent(layout, DpiScale(kStampsDlgDx), 0, hwnd);
    DoLayout(HwndClientRect(hwnd).Size());
    HwndCenterDialog(hwnd, win ? win->hwndFrame : nullptr);
    UpdateTheme();

    Select(len(items) > 0 ? 0 : -1);
    SetIsVisible(true);
    SetFocusTo(listBox);
    return true;
}

void ShowManageStampsDialog(MainWindow* win) {
    if (gStampsWnd) {
        HwndSetFocus(gStampsWnd->hwnd);
        return;
    }
    auto* wnd = new StampsWnd();
    wnd->closeOnEsc = true;
    wnd->onBeforeDelete = MkFunc0Void(ClearStampsWnd);
    wnd->onClose = MkFunc1Void<WindowBase::CloseEvent*>(OnStampsClose);
    wnd->onDestroy = MkFunc1Void<WindowBase::DestroyEvent*>(OnStampsDestroy);
    wnd->SetFont(GetAppFont());
    if (!wnd->Create(win)) {
        delete wnd;
        return;
    }
    gStampsWnd = wnd;
}

// Dump of the dialog for -dbg-control tests: one line per stamp, and with an
// action ("add-text", "select:<n>", "set-name:<s>", "locked:<0|1>", "save")
// applied first.
TempStr StampsDialogTestTemp(Str action, int* exitCodeOut) {
    *exitCodeOut = 0;
    StampsWnd* w = gStampsWnd;
    if (!w) {
        *exitCodeOut = 2;
        return str::DupTemp(StrL("NOTREADY no-dialog\n"));
    }
    if (str::Eq(action, StrL("add-text"))) {
        w->OnAddText(nullptr);
    } else if (str::StartsWith(action, StrL("select:"))) {
        w->Select(ParseInt(Str(action.s + 7, len(action) - 7)));
    } else if (str::StartsWith(action, StrL("set-name:"))) {
        w->editName->SetText(Str(action.s + 9, len(action) - 9));
    } else if (str::StartsWith(action, StrL("set-text:"))) {
        w->editText->SetText(Str(action.s + 9, len(action) - 9));
    } else if (str::StartsWith(action, StrL("locked:"))) {
        w->cbLocked->SetIsChecked(action.s[7] == '1');
    } else if (str::Eq(action, StrL("delete"))) {
        w->OnDelete(nullptr);
    } else if (str::Eq(action, StrL("save"))) {
        w->OnSave(nullptr);
        return str::DupTemp(StrL("OK saved\n"));
    }
    str::Builder out;
    out.Append(fmt("n=%d cur=%d\n", len(w->items), w->cur));
    for (StampItem* it : w->items) {
        out.Append(fmt("name=%s image=%s text=%s locked=%d\n", it->name, it->image, it->text, it->locked ? 1 : 0));
    }
    return ToStrTemp(out);
}
