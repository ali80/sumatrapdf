/* Copyright 2026 the SumatraPDF project authors (see AUTHORS file).
   License: GPLv3 */

#include "base/Base.h"
#include "base/Win.h"
#include "gui/Dpi.h"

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
#include "CommandAvailability.h"
#include "Menu.h"
#include "ToolbarCommon.h"
#include "shared/PdfToolsCommon.h"

// Customize Toolbar: picks and orders the toolbar's buttons. It writes
// ToolbarCustomLayout (see PopulateToolbarLayout), so the result is the same
// as editing that setting by hand.
//
//   On the toolbar            Add to toolbar
//   Open               [<- Add]    [filter________]
//   Print              [Remove]    Separator
//   | separator        [Up]        Dark Mode (built-in)
//   Page number        [Down]      Save
//   ...                            Rotate Pages...  (any command)
//   The Stamps button opens a list of all your stamps.  [Manage Stamps...]
//   [Reset]                                        [Cancel] [Save]
constexpr int kToolbarDlgDx = 640;
constexpr int kToolbarListLines = 14;
constexpr int kToolbarFilterChars = 20;
#define kSeparatorToken "|"
#define kPageInfoToken "PageInfo"

// one toolbar entry: a command, a separator (cmdId 0) or the page box
struct TbEntry {
    int cmdId = 0;
};

static Str EntryLabel(int cmdId) {
    if (cmdId == 0) {
        return Tr("--- separator ---");
    }
    if (cmdId == PageInfoId) {
        return Tr("Page number box");
    }
    ToolbarButtonInfo tbi;
    if (ToolbarButtonForCmd(cmdId, &tbi) && !tbi.isText && len(tbi.toolTip) > 0) {
        TempStr s = trans::GetTranslation(tbi.toolTip);
        return ParseMenuAccelTextTemp(s).display;
    }
    return GetCommandDescription(cmdId);
}

// "icon" or "text": how the button shows on the toolbar
static Str EntryMeta(int cmdId) {
    if (cmdId == 0 || cmdId == PageInfoId) {
        return {};
    }
    ToolbarButtonInfo tbi;
    if (ToolbarButtonForCmd(cmdId, &tbi) && !tbi.isText) {
        return Tr("icon");
    }
    return Tr("text");
}

struct TbListModel : ListBoxModel {
    Vec<int>* ids = nullptr;
    int ItemsCount() override { return ids ? len(*ids) : 0; }
    Str Item(int i) override { return EntryLabel((*ids)[i]); }
};

struct ToolbarWnd : WindowBase {
    ~ToolbarWnd() override;

    MainWindow* win = nullptr;
    Vec<int> current;   // what the toolbar will have, in order
    Vec<int> available; // what can be added, filtered
    VirtListBox* listCurrent = nullptr;
    VirtListBox* listAvailable = nullptr;
    TbListModel* modelCurrent = nullptr;
    TbListModel* modelAvailable = nullptr;
    Edit* editFilter = nullptr;

    bool Create(MainWindow* mainWin);
    void ApplyDarkMode() override;
    void LoadCurrent(Str layout);
    void FillAvailable();
    void Refresh(int selCurrent);
    void OnAdd(VirtMouseEvent* ev = nullptr);
    void OnRemove(VirtMouseEvent* ev = nullptr);
    void OnUp(VirtMouseEvent* ev = nullptr);
    void OnDown(VirtMouseEvent* ev = nullptr);
    void OnReset(VirtMouseEvent* ev = nullptr);
    void OnManageStamps(VirtMouseEvent* ev);
    void OnCancel(VirtMouseEvent* ev = nullptr);
    void OnSave(VirtMouseEvent* ev = nullptr);
};

static ToolbarWnd* gToolbarWnd = nullptr;

// the list boxes own and delete the models
ToolbarWnd::~ToolbarWnd() = default;

static void ClearToolbarWnd() {
    gToolbarWnd = nullptr;
}

// the toolbar's buttons as ToolbarCustomLayout lists them (empty: the default)
void ToolbarWnd::LoadCurrent(Str layout) {
    VecReset(current);
    if (str::IsEmptyOrWhiteSpace(layout)) {
        const ToolbarButtonInfo* def = nullptr;
        int n = DefaultToolbarButtons(&def);
        for (int i = 0; i < n; i++) {
            VecAppend(current, def[i].cmdId);
        }
        return;
    }
    TempStr normalized = str::ReplaceTemp(layout, StrL(","), StrL(" "));
    StrVec toks;
    Split(&toks, normalized, StrL(" "), true);
    for (Str tok : toks) {
        if (str::Eq(tok, StrL(kSeparatorToken)) || str::EqI(tok, StrL("Separator"))) {
            VecAppend(current, 0);
            continue;
        }
        if (str::EqI(tok, StrL(kPageInfoToken))) {
            VecAppend(current, (int)PageInfoId);
            continue;
        }
        ToolbarButtonInfo tbi;
        int cmdId = GetCommandIdByName(tok);
        if (ToolbarButtonForCmd(cmdId, &tbi)) {
            VecAppend(current, cmdId);
        }
    }
}

// what can be added: a separator, the page box, buttons with icons, then
// every other command by name; narrowed by the filter
void ToolbarWnd::FillAvailable() {
    VecReset(available);
    TempStr filter = editFilter ? editFilter->GetTextTemp() : TempStr{};
    str::TrimWSInPlace(filter, str::TrimOpt::Both);
    auto add = [&](int cmdId) {
        if (len(filter) > 0 && !str::ContainsI(EntryLabel(cmdId), filter)) {
            return;
        }
        if (VecContains(available, cmdId)) {
            return;
        }
        // a command button goes on the toolbar once; separators any number of times
        bool isCmd = cmdId != 0;
        if (isCmd && VecContains(current, cmdId)) {
            return;
        }
        VecAppend(available, cmdId);
    };
    add(0);
    add((int)PageInfoId);
    const ToolbarButtonInfo* btns = nullptr;
    int n = DefaultToolbarButtons(&btns);
    for (int i = 0; i < n; i++) {
        if (btns[i].cmdId != 0) {
            add(btns[i].cmdId);
        }
    }
    n = ExtraToolbarButtons(&btns);
    for (int i = 0; i < n; i++) {
        add(btns[i].cmdId);
    }
    for (int i = 0; i < gCommandsCount; i++) {
        int cmdId = gCommands[i].id;
        if (cmdId <= 0 || cmdId == CmdNone || cmdId > CmdLast) {
            continue;
        }
        // debug commands only make sense in a debug build's toolbar
        if (str::StartsWith(Str(gCommands[i].name), StrL("CmdDebug"))) {
            continue;
        }
        add(cmdId);
    }
}

void ToolbarWnd::Refresh(int selCurrent) {
    FillAvailable();
    listCurrent->SetModel(modelCurrent);
    listAvailable->SetModel(modelAvailable);
    if (selCurrent >= 0 && selCurrent < len(current)) {
        listCurrent->SetCurrentSelection(selCurrent);
        listCurrent->EnsureVisible(selCurrent);
    }
}

// after the selected button in the toolbar list, else at the end
void ToolbarWnd::OnAdd(VirtMouseEvent*) {
    int sel = listAvailable->GetCurrentSelection();
    if (sel < 0 || sel >= len(available)) {
        return;
    }
    int cmdId = available[sel];
    int at = listCurrent->GetCurrentSelection();
    at = (at < 0) ? len(current) : at + 1;
    VecInsertAt(current, at, cmdId);
    Refresh(at);
    int nAvail = len(available);
    if (nAvail > 0) {
        listAvailable->SetCurrentSelection(std::min(sel, nAvail - 1));
    }
}

void ToolbarWnd::OnRemove(VirtMouseEvent*) {
    int sel = listCurrent->GetCurrentSelection();
    if (sel < 0 || sel >= len(current)) {
        return;
    }
    VecRemoveAt(current, sel);
    Refresh(std::min(sel, len(current) - 1));
}

void ToolbarWnd::OnUp(VirtMouseEvent*) {
    int sel = listCurrent->GetCurrentSelection();
    if (sel <= 0 || sel >= len(current)) {
        return;
    }
    std::swap(current[sel], current[sel - 1]);
    Refresh(sel - 1);
}

void ToolbarWnd::OnDown(VirtMouseEvent*) {
    int sel = listCurrent->GetCurrentSelection();
    if (sel < 0 || sel >= len(current) - 1) {
        return;
    }
    std::swap(current[sel], current[sel + 1]);
    Refresh(sel + 1);
}

void ToolbarWnd::OnReset(VirtMouseEvent*) {
    LoadCurrent({});
    Refresh(-1);
}

void ToolbarWnd::OnManageStamps(VirtMouseEvent*) {
    ShowManageStampsDialog(win);
}

void ToolbarWnd::OnCancel(VirtMouseEvent*) {
    ScheduleDelete();
}

// the list as ToolbarCustomLayout tokens; the default layout is saved as empty
static TempStr LayoutTokensTemp(const Vec<int>& ids) {
    str::Builder s;
    for (int cmdId : ids) {
        if (s.len > 0) {
            s.AppendChar(' ');
        }
        if (cmdId == 0) {
            s.Append(StrL(kSeparatorToken));
        } else if (cmdId == PageInfoId) {
            s.Append(StrL(kPageInfoToken));
        } else {
            s.Append(GetCommandName(cmdId));
        }
    }
    return ToStrTemp(s);
}

void ToolbarWnd::OnSave(VirtMouseEvent*) {
    Vec<int> def;
    const ToolbarButtonInfo* btns = nullptr;
    int n = DefaultToolbarButtons(&btns);
    for (int i = 0; i < n; i++) {
        VecAppend(def, btns[i].cmdId);
    }
    TempStr layout = LayoutTokensTemp(current);
    if (str::Eq(layout, LayoutTokensTemp(def))) {
        layout = {};
    }
    str::ReplaceWithCopy(&gSettings->toolbarCustomLayout, layout);
    ApplyCommandSettingsChange();
    ScheduleDelete();
}

static void DrawTbItem(ToolbarWnd* w, VirtListBox::DrawItemEvent* ev) {
    bool isCurrent = ev->listBox == w->listCurrent;
    Vec<int>& ids = isCurrent ? w->current : w->available;
    if (ev->itemIndex < 0 || ev->itemIndex >= len(ids)) {
        return;
    }
    int cmdId = ids[ev->itemIndex];
    DrawDlgListItem(ev->listBox, ev->gfx, ev->itemRect, ev->selected, EntryLabel(cmdId), EntryMeta(cmdId));
}

static void OnFilterChanged(ToolbarWnd* w) {
    w->FillAvailable();
    w->listAvailable->SetModel(w->modelAvailable);
}

// double-click moves a button between the lists
static void OnCurrentDoubleClick(ToolbarWnd* w) {
    w->OnRemove();
}

static void OnAvailableDoubleClick(ToolbarWnd* w) {
    w->OnAdd();
}

void ToolbarWnd::ApplyDarkMode() {
    DarkModeApplyToWindowAndEraseBg(hwnd);
}

static void OnToolbarWndClose(WindowBase::CloseEvent* ev) {
    ((ToolbarWnd*)ev->e->self)->ScheduleDelete();
}

static void OnToolbarWndDestroy(WindowBase::DestroyEvent* ev) {
    ((ToolbarWnd*)ev->e->self)->ScheduleDelete();
}

bool ToolbarWnd::Create(MainWindow* mainWin) {
    win = mainWin;
    Color colTxt = ThemeWindowTextColor();
    Color colBg = ThemeWindowControlBackgroundColor();
    Color colMuted = ThemeWindowTextDisabledColor();
    PlatformFont* fontText = DlgUiFont(kToolDlgTextFontPx);
    PlatformFont* fontMeta = DlgUiFont(kToolDlgMetaFontPx);
    SetFont(fontText);
    {
        CreateCustomArgs args;
        args.owner = win ? win->hwndFrame : nullptr;
        args.title = Tr("Customize Toolbar");
        args.visible = false;
        args.style = WS_POPUPWINDOW | WS_CAPTION;
        args.font = fontText;
        args.isRtl = IsUIRtl();
        args.bgColor = colBg;
        args.icon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(GetAppIconID()));
        CreateCustom(args);
    }
    if (!hwnd) {
        return false;
    }
    SetColors(colTxt, colBg);

    LoadCurrent(gSettings->toolbarCustomLayout);
    modelCurrent = new TbListModel();
    modelCurrent->ids = &current;
    modelAvailable = new TbListModel();
    modelAvailable->ids = &available;

    auto newList = [&](TbListModel* m) {
        VirtListBox* lb = NewDlgList(GetDpi(), fontText);
        lb->idealSizeLines = kToolbarListLines;
        lb->onDrawItem = MkFunc1(DrawTbItem, this);
        lb->SetModel(m);
        return lb;
    };
    auto newButton = [&](Str text) { return NewDlgButton(hwnd, text, fontText, DlgButtonStyle::Ghost, false); };
    auto newColumn = [&]() {
        auto* box = new VBox();
        box->alignCross = CrossAxisAlign::Stretch;
        return box;
    };

    auto* vbox = new VBox();
    vbox->alignCross = CrossAxisAlign::Stretch;
    auto* columns = NewDlgRow();
    columns->alignCross = CrossAxisAlign::Stretch;

    // the toolbar, in order
    VBox* left = newColumn();
    left->AddChild(NewDlgLabel(Tr("On the toolbar"), fontMeta, colMuted, kToolDlgRowDy));
    listCurrent = newList(modelCurrent);
    listCurrent->onDoubleClick = MkFunc0(OnCurrentDoubleClick, this);
    left->AddChild(NewDlgListBox(listCurrent), 1);
    columns->AddChild(left, 1);

    VBox* mid = newColumn();
    mid->AddChild(new Spacer(0, DpiScale(kToolDlgRowDy)));
    VirtButton* b = newButton(Tr("< Add"));
    b->onClick = MkMethod1<ToolbarWnd, VirtMouseEvent*, &ToolbarWnd::OnAdd>(this);
    mid->AddChild(b);
    b = newButton(Tr("Remove >"));
    b->onClick = MkMethod1<ToolbarWnd, VirtMouseEvent*, &ToolbarWnd::OnRemove>(this);
    mid->AddChild(b);
    b = newButton(Tr("Up"));
    b->onClick = MkMethod1<ToolbarWnd, VirtMouseEvent*, &ToolbarWnd::OnUp>(this);
    mid->AddChild(b);
    b = newButton(Tr("Down"));
    b->onClick = MkMethod1<ToolbarWnd, VirtMouseEvent*, &ToolbarWnd::OnDown>(this);
    mid->AddChild(b);
    columns->AddChild(mid);

    // what can be added
    VBox* right = newColumn();
    {
        HBox* row = NewDlgRow();
        row->AddChild(NewDlgLabel(Tr("Find:"), fontText, colMuted, kToolDlgRowDy));
        editFilter = NewDlgEdit(hwnd, fontText, {}, kToolbarFilterChars);
        editFilter->onTextChanged = MkFunc0(OnFilterChanged, this);
        row->AddChild(NewDlgUnderlined(editFilter), 1);
        right->AddChild(row);
    }
    listAvailable = newList(modelAvailable);
    listAvailable->onDoubleClick = MkFunc0(OnAvailableDoubleClick, this);
    right->AddChild(NewDlgListBox(listAvailable), 1);
    columns->AddChild(right, 1);
    vbox->AddChild(new Padding(columns, DpiScaledInsets(0, kToolDlgPadDx)), 1);

    // the Stamps button lists every stamp, so stamps don't get buttons of their own
    {
        HBox* row = NewDlgRow();
        row->AddChild(
            NewDlgLabel(Tr("The Stamps button opens a list of all your stamps."), fontMeta, colMuted, kToolDlgRowDy));
        row->AddChild(new Spacer(0, 0), 1);
        VirtButton* stamps = newButton(Tr("Manage Stamps..."));
        stamps->onClick = MkMethod1<ToolbarWnd, VirtMouseEvent*, &ToolbarWnd::OnManageStamps>(this);
        row->AddChild(stamps);
        vbox->AddChild(new Padding(row, DpiScaledInsets(0, kToolDlgPadDx)));
    }

    auto* btnReset = newButton(Tr("Reset"));
    btnReset->onClick = MkMethod1<ToolbarWnd, VirtMouseEvent*, &ToolbarWnd::OnReset>(this);
    auto* btnCancel = NewDlgButton(hwnd, Tr("Cancel"), fontText, DlgButtonStyle::Outline, false);
    btnCancel->onClick = MkMethod1<ToolbarWnd, VirtMouseEvent*, &ToolbarWnd::OnCancel>(this);
    auto* btnSave = NewDlgButton(hwnd, Tr("Save"), fontText, DlgButtonStyle::Filled, true);
    btnSave->onClick = MkMethod1<ToolbarWnd, VirtMouseEvent*, &ToolbarWnd::OnSave>(this);
    vbox->AddChild(NewDlgFooter(btnCancel, btnSave, btnReset));
    layout = vbox;

    LayoutAndSizeToContent(layout, DpiScale(kToolbarDlgDx), 0, hwnd);
    DoLayout(HwndClientRect(hwnd).Size());
    HwndCenterDialog(hwnd, win ? win->hwndFrame : nullptr);
    UpdateTheme();
    Refresh(-1);
    SetIsVisible(true);
    EditSetFocus(editFilter);
    return true;
}

void ShowCustomizeToolbarDialog(MainWindow* win) {
    if (gToolbarWnd) {
        HwndSetFocus(gToolbarWnd->hwnd);
        return;
    }
    auto* wnd = new ToolbarWnd();
    wnd->closeOnEsc = true;
    wnd->onBeforeDelete = MkFunc0Void(ClearToolbarWnd);
    wnd->onClose = MkFunc1Void<WindowBase::CloseEvent*>(OnToolbarWndClose);
    wnd->onDestroy = MkFunc1Void<WindowBase::DestroyEvent*>(OnToolbarWndDestroy);
    wnd->SetFont(GetAppFont());
    if (!wnd->Create(win)) {
        delete wnd;
        return;
    }
    gToolbarWnd = wnd;
}

// Dump of the dialog for -dbg-control tests, with an action applied first:
// "filter:<s>", "add:<CmdName>" (selects it in the available list and adds it),
// "remove:<n>", "reset", "save".
TempStr ToolbarDialogTestTemp(Str action, int* exitCodeOut) {
    *exitCodeOut = 0;
    ToolbarWnd* w = gToolbarWnd;
    if (!w) {
        *exitCodeOut = 2;
        return str::DupTemp(StrL("NOTREADY no-dialog\n"));
    }
    if (str::StartsWith(action, StrL("filter:"))) {
        w->editFilter->SetText(Str(action.s + 7, len(action) - 7));
        OnFilterChanged(w);
    } else if (str::StartsWith(action, StrL("add:"))) {
        int cmdId = GetCommandIdByName(Str(action.s + 4, len(action) - 4));
        int idx = VecFind(w->available, cmdId);
        if (idx >= 0) {
            w->listAvailable->SetCurrentSelection(idx);
            w->OnAdd();
        }
    } else if (str::StartsWith(action, StrL("remove:"))) {
        w->listCurrent->SetCurrentSelection(ParseInt(Str(action.s + 7, len(action) - 7)));
        w->OnRemove();
    } else if (str::Eq(action, StrL("reset"))) {
        w->OnReset();
    } else if (str::Eq(action, StrL("save"))) {
        w->OnSave();
        return fmt("OK saved layout=%s\n", gSettings->toolbarCustomLayout);
    }
    return fmt("current=%s\navailable=%d\n", LayoutTokensTemp(w->current), len(w->available));
}
