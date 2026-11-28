/* Copyright 2024 the SumatraPDF project authors (see AUTHORS file).
   License: Simplified BSD (see COPYING.BSD) */

#include "base/Base.h"
#include "base/Win.h"
#include "gui/Dpi.h"

#include "gui/UIModels.h"

#include "gui/Layout.h"
#include "gui/win/WinGui.h"

//--- TreeView

/*
- https://docs.microsoft.com/en-us/windows/win32/controls/tree-view-control-reference

Tree view, checkboxes and other info:
- https://devblogs.microsoft.com/oldnewthing/20171127-00/?p=97465
- https://devblogs.microsoft.com/oldnewthing/20171128-00/?p=97475
- https://devblogs.microsoft.com/oldnewthing/20171129-00/?p=97485
- https://devblogs.microsoft.com/oldnewthing/20171130-00/?p=97495
- https://devblogs.microsoft.com/oldnewthing/20171201-00/?p=97505
- https://devblogs.microsoft.com/oldnewthing/20171204-00/?p=97515
- https://devblogs.microsoft.com/oldnewthing/20171205-00/?p=97525
-
https://stackoverflow.com/questions/34161879/how-to-remove-checkboxes-on-specific-tree-view-items-with-the-tvs-checkboxes-sty
*/

static Kind kindTreeView = "treeView";

TreeView::TreeView() {
    kind = kindTreeView;
}

TreeView::~TreeView() {}

HWND TreeView::Create(const CreateArgs& args) {
    shouldEraseBackground = false;
    onWndProc = MkMethod1<TreeView, ControlBase::WndProcEvent*, &TreeView::WndProc>(this);
    onNotifyReflect = MkMethod1<TreeView, ControlBase::NotifyReflectEvent*, &TreeView::OnNotifyReflect>(this);
    CreateControlArgs cargs;
    cargs.className = WC_TREEVIEWW;
    cargs.parent = args.parent;
    cargs.font = args.font;
    cargs.style = WS_CHILD | WS_VISIBLE | WS_TABSTOP;
    cargs.style |= TVS_HASBUTTONS | TVS_HASLINES | TVS_LINESATROOT | TVS_SHOWSELALWAYS;
    cargs.style |= TVS_TRACKSELECT | TVS_NOHSCROLL | TVS_INFOTIP;
    // nothing handles TVN_BEGINDRAG; without this the control runs a modal
    // drag-detect loop on every button-down, which never ends for a synthetic
    // (sent) click that has no button-up behind it
    cargs.style |= TVS_DISABLEDRAGDROP;
    cargs.exStyle = args.exStyle | TVS_EX_DOUBLEBUFFER;
    cargs.isRtl = args.isRtl;

    idealSize = {48, 120}; // arbitrary
    fullRowSelect = args.fullRowSelect;

    if (fullRowSelect) {
        cargs.style |= TVS_FULLROWSELECT;
        cargs.style &= ~TVS_HASLINES;
    }

    ControlBase::CreateControl(cargs);

    if (IsWindowsVistaOrGreater()) {
        SendMessageW(hwnd, TVM_SETEXTENDEDSTYLE, TVS_EX_DOUBLEBUFFER, TVS_EX_DOUBLEBUFFER);
    }
    SetWindowTheme(hwnd, L"Explorer", nullptr);

    TreeView_SetUnicodeFormat(hwnd, true);

    SetToolTipsDelayTime(TTDT_AUTOPOP, 32767);

    // must be done at the end. Doing  HwndSetWindowStyle() sends bogus (?)
    // TVN_ITEMCHANGED notification. As an alternative we could ignore TVN_ITEMCHANGED
    // if hItem doesn't point to an TreeItem

    return hwnd;
}

Size TreeView::GetIdealSize() {
    return {idealSize.dx, idealSize.dy};
}

void TreeView::SetBounds(Rect bounds) {
    int prevDx = lastBounds.dx;
    ControlBase::SetBounds(bounds);
    // Width changes (sidebar splitter) need a new paint so ellipsis and
    // full-row selection match the new clip. Height-only (window resize)
    // must not: MoveWindow copies the rows and only the new strip paints.
    if (hwnd && bounds.dx != prevDx) {
        HwndInvalidate(hwnd, false);
    }
}

void TreeView::SetToolTipsDelayTime(int type, int timeInMs) {
    ReportIf(!IsValidDelayType(type));
    ReportIf(timeInMs < 0);
    ReportIf(timeInMs > 32767);
    HWND hwndToolTips = GetToolTipsHwnd();
    SendMessageW(hwndToolTips, TTM_SETDELAYTIME, type, (LPARAM)timeInMs);
}

// https://docs.microsoft.com/en-us/windows/win32/controls/tvm-gettooltips
HWND TreeView::GetToolTipsHwnd() {
    return TreeView_GetToolTips(hwnd);
}

HTREEITEM TreeView::GetHandleByTreeItem(TreeItem item) {
    auto h = (HTREEITEM)treeModel->GetUserData(item);
    if (h || !lazyChildren) {
        return h;
    }
    // not inserted yet: insert from the nearest inserted ancestor down
    TreeItem parent = treeModel->Parent(item);
    if (parent == TreeModel::kNullItem || parent == treeModel->Root()) {
        return nullptr; // top-level items are always inserted
    }
    EnsureChildrenPopulated(parent, GetHandleByTreeItem(parent));
    return (HTREEITEM)treeModel->GetUserData(item);
}

// the result only valid until the next GetItem call
static TVITEMW* GetTVITEM(TreeView* tree, HTREEITEM hItem) {
    TVITEMW* ti = &tree->item;
    ZeroStruct(ti);
    ti->hItem = hItem;
    // https: // docs.microsoft.com/en-us/windows/win32/api/commctrl/ns-commctrl-tvitemexa
    ti->mask = TVIF_HANDLE | TVIF_PARAM | TVIF_STATE | TVIF_CHILDREN | TVIF_IMAGE | TVIF_SELECTEDIMAGE;
    ti->stateMask = TVIS_SELECTED | TVIS_CUT | TVIS_DROPHILITED | TVIS_BOLD | TVIS_EXPANDED | TVIS_STATEIMAGEMASK;
    BOOL ok = TreeView_GetItem(tree->hwnd, ti);
    if (!ok) {
        return nullptr;
    }
    return ti;
}

static TVITEMW* GetTVITEM(TreeView* tree, TreeItem ti) {
    HTREEITEM hi = tree->GetHandleByTreeItem(ti);
    return GetTVITEM(tree, hi);
}

// expand if collapse, collapse if expanded
static void TreeViewToggle(TreeView* tree, HTREEITEM hItem, bool recursive) {
    HWND hTree = tree->hwnd;
    tree->EnsureChildrenPopulated(tree->GetTreeItemByHandle(hItem), hItem);
    HTREEITEM child = TreeView_GetChild(hTree, hItem);
    if (!child) {
        // only applies to nodes with children
        return;
    }

    TVITEMW* item = GetTVITEM(tree, hItem);
    if (!item) {
        return;
    }
    uint flag = TVE_EXPAND;
    bool isExpanded = bit::IsMaskSet(item->state, TVIS_EXPANDED);
    if (isExpanded) {
        flag = TVE_COLLAPSE;
    }
    if (recursive) {
        TreeViewExpandRecursively(hTree, hItem, flag, false);
    } else {
        TreeView_Expand(hTree, hItem, flag);
    }
}

static bool HandleKey(TreeView* tree, WPARAM wp) {
    HWND hwnd = tree->hwnd;
    // consistently expand/collapse whole (sub)trees
    if (VK_MULTIPLY == wp) {
        if (IsShiftPressed()) {
            TreeViewExpandRecursively(hwnd, TreeView_GetRoot(hwnd), TVE_EXPAND, false);
        } else {
            TreeViewExpandRecursively(hwnd, TreeView_GetSelection(hwnd), TVE_EXPAND, true);
        }
    } else if (VK_DIVIDE == wp) {
        if (IsShiftPressed()) {
            HTREEITEM root = TreeView_GetRoot(hwnd);
            if (!TreeView_GetNextSibling(hwnd, root)) {
                root = TreeView_GetChild(hwnd, root);
            }
            TreeViewExpandRecursively(hwnd, root, TVE_COLLAPSE, false);
        } else {
            TreeViewExpandRecursively(hwnd, TreeView_GetSelection(hwnd), TVE_COLLAPSE, true);
        }
    } else if (wp == 13) {
        // this is Enter key
        bool recursive = IsShiftPressed();
        TreeViewToggle(tree, TreeView_GetSelection(hwnd), recursive);
    } else {
        return false;
    }
    TreeView_EnsureVisible(hwnd, TreeView_GetSelection(hwnd));
    return true;
}

//--- dragging items within the tree

// Started by a mouse move with the button down (the control's own drag
// detection, TVS_DISABLEDRAGDROP, stays off: it runs a modal loop on every
// button-down). The drop position is drawn over the control after it paints:
//
//   ------------ Before: line at the row's top
//   [ target ]   Onto: frame around the label
//   ------------ After: line at the row's bottom

static constexpr UINT_PTR kDragScrollTimerId = 0x7d01;
static constexpr UINT kDragScrollMs = 60;

static void InvalidateDropMark(TreeView* tv) {
    if (tv->dropMarkRect.IsEmpty()) {
        return;
    }
    RECT rc = ToRECT(tv->dropMarkRect);
    InvalidateRect(tv->hwnd, &rc, TRUE);
}

// the row under pt, which part of it, and the mark for that
static HTREEITEM DropTargetAt(TreeView* tv, Point pt, TreeView::DropPos* posOut, Rect* markOut) {
    HWND hwnd = tv->hwnd;
    *posOut = TreeView::DropPos::None;
    *markOut = {};
    TVHITTESTINFO ht{};
    ht.pt = {pt.x, pt.y};
    HTREEITEM h = TreeView_HitTest(hwnd, &ht);
    constexpr UINT onRow = TVHT_ONITEM | TVHT_ONITEMINDENT | TVHT_ONITEMRIGHT | TVHT_ONITEMBUTTON;
    TreeView::DropPos pos = TreeView::DropPos::None;
    if (h && (ht.flags & onRow)) {
        RECT rc{};
        TreeView_GetItemRect(hwnd, h, &rc, FALSE);
        int dy = rc.bottom - rc.top;
        int y = pt.y - rc.top;
        pos = TreeView::DropPos::Onto;
        if (y < dy / 4) {
            pos = TreeView::DropPos::Before;
        } else if (y >= dy - dy / 4) {
            pos = TreeView::DropPos::After;
        }
        // right below an open parent is its first child
        HTREEITEM child = TreeView_GetChild(hwnd, h);
        bool isOpen = (TreeView_GetItemState(hwnd, h, TVIS_EXPANDED) & TVIS_EXPANDED) != 0;
        if (pos == TreeView::DropPos::After && child && isOpen) {
            h = child;
            pos = TreeView::DropPos::Before;
        }
    } else if (!h && pt.y >= 0) {
        // empty space below the items: after the last top-level item
        h = TreeView_GetRoot(hwnd);
        for (HTREEITEM next = h; next; next = TreeView_GetNextSibling(hwnd, next)) {
            h = next;
        }
        pos = TreeView::DropPos::After;
    }
    if (!h || pos == TreeView::DropPos::None) {
        return nullptr;
    }

    RECT row{};
    RECT label{};
    RECT client{};
    TreeView_GetItemRect(hwnd, h, &row, FALSE);
    TreeView_GetItemRect(hwnd, h, &label, TRUE);
    GetClientRect(hwnd, &client);
    int thick = std::max(2, DpiScaleByDpi(DpiGetForHwnd(hwnd), 2));
    if (pos == TreeView::DropPos::Onto) {
        *markOut = Rect(label.left, row.top, client.right - label.left, row.bottom - row.top);
    } else {
        int y = pos == TreeView::DropPos::Before ? row.top : row.bottom;
        // the first and last rows' lines stay inside
        y = std::clamp(y - thick / 2, 0, std::max(0, (int)client.bottom - thick));
        *markOut = Rect(label.left, y, client.right - label.left, thick);
    }
    *posOut = pos;
    return h;
}

static void DrawDropMark(TreeView* tv) {
    if (!tv->dropAllowed || tv->dropMarkRect.IsEmpty()) {
        return;
    }
    HDC hdc = GetDC(tv->hwnd);
    if (!hdc) {
        return;
    }
    COLORREF col = TreeView_GetTextColor(tv->hwnd);
    if (col == (COLORREF)-1) {
        col = GetSysColor(COLOR_WINDOWTEXT);
    }
    HBRUSH br = CreateSolidBrush(col);
    RECT rc = ToRECT(tv->dropMarkRect);
    if (tv->dropPos == TreeView::DropPos::Onto) {
        int thick = std::max(2, DpiScaleByDpi(DpiGetForHwnd(tv->hwnd), 2));
        for (int i = 0; i < thick; i++) {
            FrameRect(hdc, &rc, br);
            InflateRect(&rc, -1, -1);
        }
    } else {
        FillRect(hdc, &rc, br);
    }
    DeleteObject(br);
    ReleaseDC(tv->hwnd, hdc);
}

static bool CallDragDrop(TreeView* tv, TreeItem target, TreeView::DropPos pos, bool isDrop) {
    TreeView::DragDropEvent ev;
    ev.treeView = tv;
    ev.dragged = tv->dragItem;
    ev.target = target;
    ev.pos = pos;
    ev.isDrop = isDrop;
    tv->onDragDrop.Call(&ev);
    return ev.allowed;
}

// capture is false when not driven by the mouse (tests)
bool TreeView::BeginItemDrag(TreeItem ti, bool capture) {
    if (!onDragDrop.IsValid() || !ti || dragItem) {
        return false;
    }
    dragItem = ti;
    if (!CallDragDrop(this, 0, DropPos::None, false)) {
        dragItem = 0;
        return false;
    }
    dropTarget = 0;
    dropPos = DropPos::None;
    dropAllowed = false;
    dropMarkRect = {};
    dragCaptured = capture;
    if (capture) {
        SetCapture(hwnd);
    }
    SetTimer(hwnd, kDragScrollTimerId, kDragScrollMs, nullptr);
    return true;
}

// pt is in client coordinates, may be outside of the control
void TreeView::UpdateItemDrag(Point pt) {
    if (!dragItem) {
        return;
    }
    dragPt = pt;
    DropPos pos = DropPos::None;
    Rect mark;
    HTREEITEM h = DropTargetAt(this, pt, &pos, &mark);
    TreeItem target = h ? GetTreeItemByHandle(h) : 0;
    bool changed = target != dropTarget || pos != dropPos || !(mark == dropMarkRect);
    if (changed) {
        InvalidateDropMark(this);
        dropTarget = target;
        dropPos = pos;
        dropMarkRect = mark;
        dropAllowed = target && CallDragDrop(this, target, pos, false);
        InvalidateDropMark(this);
    }
    if (dragCaptured) {
        SetCursor(LoadCursorW(nullptr, dropAllowed ? IDC_ARROW : IDC_NO));
    }
}

void TreeView::EndItemDrag(bool drop) {
    if (!dragItem) {
        return;
    }
    KillTimer(hwnd, kDragScrollTimerId);
    InvalidateDropMark(this);
    TreeItem target = dropTarget;
    DropPos pos = dropPos;
    bool allowed = dropAllowed;
    bool captured = dragCaptured;
    // cleared before ReleaseCapture(): WM_CAPTURECHANGED ends a drag
    dragCaptured = false;
    if (captured && GetCapture() == hwnd) {
        ReleaseCapture();
    }
    if (drop && allowed) {
        CallDragDrop(this, target, pos, true);
    }
    dragItem = 0;
    dragCandidate = 0;
    dropTarget = 0;
    dropPos = DropPos::None;
    dropAllowed = false;
    dropMarkRect = {};
}

// near the top or bottom edge the tree scrolls, a line per tick
static void DragAutoScroll(TreeView* tv) {
    RECT client{};
    GetClientRect(tv->hwnd, &client);
    int margin = std::max(8, (int)TreeView_GetItemHeight(tv->hwnd));
    int y = tv->dragPt.y;
    WPARAM dir = 0;
    if (y < client.top + margin) {
        dir = SB_LINEUP;
    } else if (y >= client.bottom - margin) {
        dir = SB_LINEDOWN;
    } else {
        return;
    }
    SendMessageW(tv->hwnd, WM_VSCROLL, dir, 0);
    // what's under the point changed
    tv->dropTarget = 0;
    tv->UpdateItemDrag(tv->dragPt);
}

// mouse side of dragging; true if msg was used up
static bool DragOnMessage(TreeView* tv, ControlBase::WndProcEvent* ev) {
    UINT msg = ev->msg;
    WPARAM wp = ev->wparam;
    LPARAM lp = ev->lparam;
    Point pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    switch (msg) {
        case WM_LBUTTONDOWN:
            tv->dragCandidate = tv->GetItemAt(pt.x, pt.y);
            tv->dragStartPt = pt;
            return false;
        case WM_MOUSEMOVE: {
            if (tv->dragItem) {
                // a drag not started by the mouse (tests) ignores it
                if (!tv->dragCaptured) {
                    return true;
                }
                if (wp & MK_LBUTTON) {
                    tv->UpdateItemDrag(pt);
                } else {
                    tv->EndItemDrag(false);
                }
                return true;
            }
            if (!tv->dragCandidate || !(wp & MK_LBUTTON)) {
                tv->dragCandidate = 0;
                return false;
            }
            int dx = std::abs(pt.x - tv->dragStartPt.x);
            int dy = std::abs(pt.y - tv->dragStartPt.y);
            if (dx <= GetSystemMetrics(SM_CXDRAG) && dy <= GetSystemMetrics(SM_CYDRAG)) {
                return false;
            }
            TreeItem ti = tv->dragCandidate;
            tv->dragCandidate = 0;
            if (!tv->BeginItemDrag(ti, true)) {
                return false;
            }
            tv->UpdateItemDrag(pt);
            return true;
        }
        case WM_LBUTTONUP:
            tv->dragCandidate = 0;
            if (!tv->dragItem || !tv->dragCaptured) {
                return false;
            }
            tv->UpdateItemDrag(pt);
            tv->EndItemDrag(true);
            // the control may still hold the capture from its button-down
            if (GetCapture() == tv->hwnd) {
                ReleaseCapture();
            }
            return true;
        case WM_KEYDOWN:
            if (tv->dragItem && wp == VK_ESCAPE) {
                tv->EndItemDrag(false);
                return true;
            }
            return false;
        case WM_CAPTURECHANGED:
            if (tv->dragItem && tv->dragCaptured && (HWND)lp != tv->hwnd) {
                tv->EndItemDrag(false);
            }
            return false;
        case WM_TIMER:
            if (wp == kDragScrollTimerId && tv->dragItem) {
                DragAutoScroll(tv);
                return true;
            }
            return false;
    }
    return false;
}

void TreeView::WndProc(ControlBase::WndProcEvent* ev) {
    HWND hwnd = ev->hwnd;
    UINT msg = ev->msg;
    WPARAM wparam = ev->wparam;
    LPARAM lparam = ev->lparam;
    TreeView* w = this;

    if (onDragDrop.IsValid() && DragOnMessage(this, ev)) {
        ev->result = 0;
        ev->didHandle = true;
        return;
    }
    if (WM_PAINT == msg && dragItem && dropAllowed) {
        ev->result = FinalWindowProc(msg, wparam, lparam);
        ev->didHandle = true;
        DrawDropMark(this);
        return;
    }

    if (WM_RBUTTONDOWN == msg) {
        // this is needed to make right click trigger context menu
        // otherwise it gets turned into NM_CLICK and it somehow
        // blocks WM_RBUTTONUP, which is a trigger for WM_CONTEXTMENU
        ev->result = DefWindowProcW(hwnd, msg, wparam, lparam);
        ev->didHandle = true;
        return;
    }

    // A 0-sized tree scrolls a newly selected item to just above its top.
    if (WM_SIZE == msg && revealSelOnSize && LOWORD(lparam) > 0 && HIWORD(lparam) > 0) {
        revealSelOnSize = false;
        ev->result = FinalWindowProc(msg, wparam, lparam);
        ev->didHandle = true;
        TreeView_EnsureVisible(hwnd, TreeView_GetSelection(hwnd));
        return;
    }

    if (WM_KEYDOWN == msg) {
        // Enter is handled here (expand/collapse) before DefWindowProc, so TVN_KEYDOWN
        // never fires for it. Let onKeyDown run first — Favorites uses Enter to open
        // the selected item (sidebar and full-window tab); Toc leaves result 0 so
        // the default toggle still applies.
        if (wparam == VK_RETURN && onKeyDown.IsValid()) {
            KeyDownEvent kev{};
            kev.treeView = w;
            kev.keyCode = (int)wparam;
            onKeyDown.Call(&kev);
            if (kev.result != 0) {
                ev->result = 0;
                ev->didHandle = true;
                return;
            }
        }
        if (HandleKey(w, wparam)) {
            ev->result = 0;
            ev->didHandle = true;
            return;
        }
    }

    // Swallow WM_CHAR for Enter after we handled WM_KEYDOWN so Windows does not
    // play the default "invalid key" beep (e.g. opening a favorite with Enter).
    if (WM_CHAR == msg && (wparam == VK_RETURN || wparam == '\r' || wparam == '\n')) {
        ev->result = 0;
        ev->didHandle = true;
    }
}

bool TreeView::IsExpanded(TreeItem ti) {
    TVITEMW* item = GetTVITEM(this, ti);
    return item && bit::IsMaskSet(item->state, TVIS_EXPANDED);
}

// https://docs.microsoft.com/en-us/windows/win32/api/commctrl/nf-commctrl-treeview_getitemrect
bool TreeView::GetItemRect(TreeItem ti, bool justText, Rect& r) {
    HTREEITEM hi = GetHandleByTreeItem(ti);
    BOOL b = toBOOL(justText);
    RECT rc{};
    BOOL ok = TreeView_GetItemRect(hwnd, hi, &rc, b);
    if (ok) {
        r = ToRect(rc);
    }
    return ok == TRUE;
}

TreeItem TreeView::GetSelection() {
    HTREEITEM hi = TreeView_GetSelection(hwnd);
    return GetTreeItemByHandle(hi);
}

bool TreeView::SelectItem(TreeItem ti) {
    HTREEITEM hi = nullptr;
    if (ti != TreeModel::kNullItem) {
        hi = GetHandleByTreeItem(ti);
    }
    // TVM_SELECTITEM focuses the tree, which activates the parent frame and
    // buries other top-level windows (annotations editor, command palette).
    HWND prev = ::GetFocus();
    BOOL ok = TreeView_SelectItem(hwnd, hi);
    revealSelOnSize = hi && HwndClientRect(hwnd).IsEmpty();
    if (prev && prev != hwnd && ::GetFocus() == hwnd) {
        ::SetFocus(prev);
    }
    return ok == TRUE;
}

void TreeView::SetColors(Color textCol, Color bgCol) {
    ControlBase::SetColors(textCol, bgCol);
    if (!IsSpecialColor(textCol)) {
        TreeView_SetTextColor(hwnd, textCol);
    } else if (textColor == kColorUnset) {
        TreeView_SetTextColor(hwnd, CLR_DEFAULT);
    }
    if (!IsSpecialColor(bgCol)) {
        TreeView_SetBkColor(hwnd, bgCol);
    } else if (bgCol == kColorUnset) {
        TreeView_SetBkColor(hwnd, CLR_DEFAULT);
    }
}

void TreeView::ExpandAll() {
    SuspendRedraw();
    auto* root = TreeView_GetRoot(this->hwnd);
    TreeViewExpandRecursively(this->hwnd, root, TVE_EXPAND, false);
    ResumeRedraw();
}

void TreeView::CollapseAll() {
    SuspendRedraw();
    auto* root = TreeView_GetRoot(this->hwnd);
    TreeViewExpandRecursively(this->hwnd, root, TVE_COLLAPSE, false);
    ResumeRedraw();
}

// TreeView_DeleteAllItems during scrollbar thumb tracking leaves mouse capture
// stuck and breaks menu clicks until the user activates the control again.
static void CancelInProgressInteraction(HWND hwnd) {
    if (!hwnd) {
        return;
    }
    HWND cap = GetCapture();
    if (!cap) {
        return;
    }
    if (cap != hwnd && !IsChild(hwnd, cap)) {
        return;
    }
    SendMessageW(cap, WM_CANCELMODE, 0, 0);
}

void TreeView::Clear() {
    treeModel = nullptr;

    HWND hwnd = this->hwnd;
    CancelInProgressInteraction(hwnd);
    ::SendMessageW(hwnd, WM_SETREDRAW, FALSE, 0);
    TreeView_DeleteAllItems(hwnd);
    SendMessageW(hwnd, WM_SETREDRAW, TRUE, 0);
    uint flags = RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN;
    ::RedrawWindow(hwnd, nullptr, nullptr, flags);
}

TempStr TreeView::GetDefaultTooltipTemp(TreeItem ti) {
    auto* hItem = GetHandleByTreeItem(ti);
    WCHAR buf[INFOTIPSIZE + 1]{}; // +1 just in case

    TVITEMW it{};
    it.hItem = hItem;
    it.mask = TVIF_TEXT;
    it.pszText = buf;
    it.cchTextMax = dimof(buf);
    TreeView_GetItem(hwnd, &it);

    return ToUtf8Temp(buf);
}

// get the item at a given (x,y) position in the window
TreeItem TreeView::GetItemAt(int x, int y) {
    TVHITTESTINFO ht{};
    ht.pt = {x, y};
    TreeView_HitTest(hwnd, &ht);
    return GetTreeItemByHandle(ht.hItem);
}

TreeItem TreeView::GetTreeItemByHandle(HTREEITEM item) {
    if (item == nullptr) {
        return TreeModel::kNullItem;
    }
    auto* tvi = GetTVITEM(this, item);
    if (!tvi) {
        return TreeModel::kNullItem;
    }
    TreeItem res = (TreeItem)(tvi->lParam);
    return res;
}

static void FillTVITEM(TVITEMEXW* tvitem, TreeModel* tm, TreeItem ti) {
    uint mask = TVIF_TEXT | TVIF_PARAM | TVIF_STATE;
    tvitem->mask = mask;

    uint stateMask = TVIS_EXPANDED;
    uint state = 0;
    if (tm->IsExpanded(ti)) {
        state = TVIS_EXPANDED;
    }

    tvitem->state = state;
    tvitem->stateMask = stateMask;
    tvitem->lParam = static_cast<LPARAM>(ti);
    Str title = tm->Text(ti);
    tvitem->pszText = CWStrTemp(title);
}

// inserting in front is faster:
// https://devblogs.microsoft.com/oldnewthing/20111125-00/?p=9033
static HTREEITEM insertItemFront(TreeView* treeView, TreeItem ti, HTREEITEM parent) {
    TVINSERTSTRUCTW toInsert{};

    toInsert.hParent = parent;
    toInsert.hInsertAfter = TVI_FIRST;

    TVITEMEXW* tvitem = &toInsert.itemex;
    FillTVITEM(tvitem, treeView->treeModel, ti);
    if (treeView->lazyChildren && treeView->treeModel->ChildCount(ti) > 0) {
        // show the expand button before the children are inserted
        tvitem->mask |= TVIF_CHILDREN;
        tvitem->cChildren = 1;
    }
    HTREEITEM res = TreeView_InsertItem(treeView->hwnd, &toInsert);
    return res;
}

bool TreeView::UpdateItem(TreeItem ti) {
    HTREEITEM ht = GetHandleByTreeItem(ti);
    ReportIf(!ht);
    if (!ht) {
        return false;
    }

    TVITEMEXW tvitem;
    tvitem.hItem = ht;
    FillTVITEM(&tvitem, treeModel, ti);
    BOOL ok = TreeView_SetItem(hwnd, &tvitem);
    return ok != 0;
}

// complicated because it inserts items backwards, as described in
// https://devblogs.microsoft.com/oldnewthing/20111125-00/?p=9033
static void PopulateTreeItem(TreeView* treeView, TreeItem item, HTREEITEM parent) {
    auto* tm = treeView->treeModel;
    int n = tm->ChildCount(item);
    TreeItem* a = AllocArrayTemp<TreeItem>(n);
    // ChildAt() is optimized for sequential access and we need to
    // insert backwards, so gather the items in v first
    for (int i = 0; i < n; i++) {
        auto ti = tm->ChildAt(item, i);
        ReportIf(ti == 0);
        a[n - 1 - i] = ti;
    }

    for (int i = 0; i < n; i++) {
        auto ti = a[i];
        HTREEITEM h = insertItemFront(treeView, ti, parent);
        tm->SetUserData(ti, (uintptr_t)h);
        // Lazy trees populate collapsed branches on their first expansion.
        if (tm->ChildCount(ti) > 0 && (!treeView->lazyChildren || tm->IsExpanded(ti))) {
            PopulateTreeItem(treeView, ti, h);
        }
    }
}

// lazy: insert the item's children if that hasn't happened yet
void TreeView::EnsureChildrenPopulated(TreeItem item, HTREEITEM h) {
    if (lazyChildren && h && !TreeView_GetChild(hwnd, h) && treeModel->ChildCount(item) > 0) {
        PopulateTreeItem(this, item, h);
    }
}

// Clear handles from the model's previous native tree.
static void ResetUserData(TreeModel* tm, TreeItem item) {
    int n = tm->ChildCount(item);
    for (int i = 0; i < n; i++) {
        TreeItem ti = tm->ChildAt(item, i);
        tm->SetUserData(ti, 0);
        if (tm->ChildCount(ti) > 0) {
            ResetUserData(tm, ti);
        }
    }
}

static void PopulateTree(TreeView* treeView, TreeModel* tm) {
    TreeItem root = tm->Root();
    PopulateTreeItem(treeView, root, nullptr);
}

void TreeView::SetTreeModel(TreeModel* tm) {
    ReportIf(!tm);
    if (!tm) {
        return;
    }

    CancelInProgressInteraction(hwnd);
    SuspendRedraw();

    TreeView_DeleteAllItems(hwnd);

    treeModel = tm;
    if (lazyChildren) {
        ResetUserData(tm, tm->Root());
    }
    PopulateTree(this, tm);
    ResumeRedraw();

    uint flags = RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN;
    RedrawWindow(hwnd, nullptr, nullptr, flags);
}

void TreeView::SetState(TreeItem item, bool enable) {
    HTREEITEM hi = GetHandleByTreeItem(item);
    ReportIf(!hi);
    TreeView_SetCheckState(hwnd, hi, enable);
}

bool TreeView::GetState(TreeItem item) {
    HTREEITEM hi = GetHandleByTreeItem(item);
    ReportIf(!hi);
    auto res = TreeView_GetCheckState(hwnd, hi);
    return res != 0;
}

// TVS_EDITLABELS is on only while editing: with it a click on the selected
// item would start editing too
static void SetEditLabelsStyle(HWND hwnd, bool on) {
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    style = on ? (style | TVS_EDITLABELS) : (style & ~(LONG_PTR)TVS_EDITLABELS);
    SetWindowLongPtrW(hwnd, GWL_STYLE, style);
}

// Starts editing the item's label in place; onEndLabelEdit gets the result.
// Returns the edit control
HWND TreeView::EditLabel(TreeItem ti) {
    HTREEITEM hi = GetHandleByTreeItem(ti);
    if (!hi) {
        return nullptr;
    }
    TreeView_EnsureVisible(hwnd, hi);
    ::SetFocus(hwnd);
    labelEditStarted = true;
    SetEditLabelsStyle(hwnd, true);
    HWND hwndEdit = TreeView_EditLabel(hwnd, hi);
    if (!hwndEdit) {
        labelEditStarted = false;
        SetEditLabelsStyle(hwnd, false);
    }
    return hwndEdit;
}

// if context menu invoked via keyboard, get selected item
// if via right-click, selects the item under the cursor
// in both cases can return null
// sets pt to screen position (for context menu coordinates)
TreeItem GetOrSelectTreeItemAtPos(ContextMenuEvent* args, Point& pt) {
    TreeView* treeView = (TreeView*)args->w;
    // TreeModel* tm = treeView->treeModel;
    HWND hwnd = treeView->hwnd;

    TreeItem ti;
    pt = {args->mouseWindow.x, args->mouseWindow.y};
    if (pt.x == -1 || pt.y == -1) {
        // no mouse position when launched via keyboard shortcut
        // use position of selected item to show menu
        ti = treeView->GetSelection();
        if (ti == TreeModel::kNullItem) {
            return TreeModel::kNullItem;
        }
        Rect rcItem;
        if (treeView->GetItemRect(ti, true, rcItem)) {
            // rcItem is local to window, map to global screen position
            Rect screenRect = HwndMapRectToWindow(rcItem, hwnd, HWND_DESKTOP);
            pt.x = screenRect.x;
            pt.y = screenRect.y + screenRect.dy;
        }
    } else {
        ti = treeView->GetItemAt(pt.x, pt.y);
        if (ti == TreeModel::kNullItem) {
            // only show context menu if over a node in tree
            return TreeModel::kNullItem;
        }
        // context menu acts on this item so select it
        // for better visual feedback to the user
        treeView->SelectItem(ti);
        pt.x = args->mouseScreen.x;
        pt.y = args->mouseScreen.y;
    }
    return ti;
}

// On a selection change the tree view only invalidates the label part of the
// rows involved. A CDDS_ITEMPOSTPAINT handler that paints the whole row (we do:
// selection fill, page numbers, the multi-match highlight) would leave stale
// pixels to the right of the label, so invalidate the full rows instead.
static void InvalidateTreeItemRow(HWND hwnd, HTREEITEM hItem) {
    if (!hItem) {
        return;
    }
    RECT rc{};
    // FALSE: whole row, not just the label
    if (TreeView_GetItemRect(hwnd, hItem, &rc, FALSE)) {
        InvalidateRect(hwnd, &rc, TRUE);
    }
}

void TreeView::OnNotifyReflect(ControlBase::NotifyReflectEvent* rev) {
    TreeView* w = this;
    LPARAM lp = rev->lparam;
    NMTREEVIEWW* nmtv = (NMTREEVIEWW*)lp;

    auto code = nmtv->hdr.code;
    // https://docs.microsoft.com/en-us/windows/win32/controls/tvn-getinfotip
    if (code == TVN_GETINFOTIP) {
        if (!onGetTooltip.IsValid()) {
            return;
        }
        TreeView::GetTooltipEvent ev;
        ev.treeView = w;
        ev.info = (NMTVGETINFOTIPW*)nmtv;
        ev.treeItem = GetTreeItemByHandle(ev.info->hItem);
        onGetTooltip.Call(&ev);
        rev->result = 0;
        return;
    }

    // https://docs.microsoft.com/en-us/windows/win32/controls/nm-customdraw-tree-view
    if (code == NM_CUSTOMDRAW) {
        if (!onCustomDraw.IsValid()) {
            rev->result = CDRF_DODEFAULT;
            return;
        }
        TreeView::CustomDrawEvent ev;
        ev.treeView = w;
        ev.nm = (NMTVCUSTOMDRAW*)lp;
        HTREEITEM hItem = (HTREEITEM)ev.nm->nmcd.dwItemSpec;
        // it can be 0 in CDDS_PREPAINT state
        ev.treeItem = GetTreeItemByHandle(hItem);
        // allow CDDS_PREPAINT through even with null treeItem
        // so the handler can return CDRF_NOTIFYITEMDRAW
        DWORD drawStage = ev.nm->nmcd.dwDrawStage;
        if (!ev.treeItem && drawStage != CDDS_PREPAINT) {
            rev->result = CDRF_DODEFAULT;
            return;
        }
        onCustomDraw.Call(&ev);
        LRESULT res = ev.result;
        if (res < 0) {
            rev->result = CDRF_DODEFAULT;
            return;
        }
        rev->result = res;
        return;
    }

    if (code == TVN_ITEMEXPANDING && lazyChildren) {
        NMTREEVIEWW* nmExp = (NMTREEVIEWW*)lp;
        if (nmExp->action == TVE_EXPAND) {
            EnsureChildrenPopulated((TreeItem)nmExp->itemNew.lParam, nmExp->itemNew.hItem);
        }
        return;
    }

    // https://docs.microsoft.com/en-us/windows/win32/controls/tvn-selchanged
    if (code == TVN_SELCHANGED) {
        // log(StrL("tv: TVN_SELCHANGED\n"));
        // only needed when a handler paints beyond the label; without one the
        // control's own invalidation is enough and this would just cost repaints
        if (onCustomDraw.IsValid()) {
            InvalidateTreeItemRow(hwnd, nmtv->itemOld.hItem);
            InvalidateTreeItemRow(hwnd, nmtv->itemNew.hItem);
        }
        if (!onSelectionChanged.IsValid()) {
            return;
        }
        TreeView::SelectionChangedEvent ev;
        ev.treeView = w;
        ev.nmtv = nmtv;
        auto action = ev.nmtv->action;
        if (action == TVC_BYKEYBOARD) {
            ev.byKeyboard = true;
        } else if (action == TVC_BYMOUSE) {
            ev.byMouse = true;
        }
        ev.prevSelectedItem = w->GetTreeItemByHandle(nmtv->itemOld.hItem);
        ev.selectedItem = w->GetTreeItemByHandle(nmtv->itemNew.hItem);
        onSelectionChanged.Call(&ev);
        rev->result = 0;
        return;
    }

    // https://docs.microsoft.com/en-us/windows/win32/controls/nm-click-tree-view
    if (code == NM_CLICK || code == NM_DBLCLK) {
        // log(StrL("tv: NM_CLICK\n"));
        if (!onClick.IsValid()) {
            return;
        }
        NMHDR* nmhdr = (NMHDR*)lp;
        TreeView::ClickEvent ev{};
        ev.treeView = w;
        ev.isDblClick = (code == NM_DBLCLK);

        DWORD pos = GetMessagePos();
        ev.mouseScreen.x = GET_X_LPARAM(pos);
        ev.mouseScreen.y = GET_Y_LPARAM(pos);
        Point pt = ev.mouseScreen;
        if (pt.x != -1) {
            pt = HwndMapWindowPoint(HWND_DESKTOP, nmhdr->hwndFrom, pt);
        }
        ev.mouseWindow = pt;

        // determine which item has been clicked (if any)
        TVHITTESTINFO ht{};
        ht.pt.x = ev.mouseWindow.x;
        ht.pt.y = ev.mouseWindow.y;
        TreeView_HitTest(nmhdr->hwndFrom, &ht);
        if ((ht.flags & TVHT_ONITEM)) {
            ev.treeItem = GetTreeItemByHandle(ht.hItem);
        }
        onClick.Call(&ev);
        rev->result = ev.result;
        return;
    }

    if (code == TVN_BEGINLABELEDITW) {
        // only edits we started; TRUE cancels
        rev->result = labelEditStarted ? FALSE : TRUE;
        return;
    }

    if (code == TVN_ENDLABELEDITW) {
        labelEditStarted = false;
        SetEditLabelsStyle(hwnd, false);
        auto* di = (NMTVDISPINFOW*)lp;
        // pszText is null when cancelled
        if (onEndLabelEdit.IsValid() && di->item.pszText) {
            TreeView::EndLabelEditEvent ev;
            ev.treeView = w;
            ev.treeItem = GetTreeItemByHandle(di->item.hItem);
            ev.newText = ToUtf8Temp(WStr(di->item.pszText));
            onEndLabelEdit.Call(&ev);
        }
        // the model owns the text: the handler updates it
        rev->result = FALSE;
        return;
    }

    // https://docs.microsoft.com/en-us/windows/win32/controls/tvn-keydown
    if (code == TVN_KEYDOWN) {
        if (!onKeyDown.IsValid()) {
            return;
        }
        NMTVKEYDOWN* nmkd = (NMTVKEYDOWN*)nmtv;
        TreeView::KeyDownEvent ev{};
        ev.treeView = w;
        ev.nmkd = nmkd;
        ev.keyCode = nmkd->wVKey;
        ev.flags = nmkd->flags;
        onKeyDown.Call(&ev);
        // non-zero: prevent default tree handling (e.g. type-ahead) when requested
        rev->result = ev.result;
    }
}
