/* Copyright 2022 the SumatraPDF project authors (see AUTHORS file).
   License: GPLv3 */

#include "base/Base.h"
#include "gui/Dpi.h"
#include "base/File.h"
#include "base/UITask.h"
#include "base/Win.h"

#include "gui/UIModels.h"
#include "gui/Layout.h"
#include "gui/win/WinGui.h"

#include "gui/PlatformFont.h"
#include "gui/Gfx.h"
#include "gui/GuiColors.h"
#include "gui/VirtCtrl.h"

#include "Settings.h"
#include "AppSettings.h"
#include "DocController.h"
#include "EngineBase.h"
#include "base/GuessFileType.h"
#include "EngineAll.h"
#include "SumatraPDF.h"
#include "MainWindow.h"
#include "DisplayModel.h"
#include "Favorites.h"
#include "WindowTab.h"
#include "resource.h"
#include "Commands.h"
#include "Translations.h"
#include "Tabs.h"
#include "Menu.h"
#include "Accelerators.h"
#include "Theme.h"
#include "FilterHighlightDraw.h"
#include "PageThumbnails.h"
#include "SidebarPanel.h"
#include "SignatureUI.h"
#include "Notifications.h"
#include "Toolbar.h"
#include "Selection.h"
#include "AnnotEditToolbar.h"
#include "TableOfContents.h"
#include "TableOfContentsCommon.h"
#include "MenuDefs.h"

// set tooltip for this item but only if the text isn't fully shown
// TODO: I might have lost something in translation
static void TocCustomizeTooltip(TreeView::GetTooltipEvent* ev) {
    auto* treeView = ev->treeView;
    auto ti = ev->treeItem;
    auto* nm = ev->info;
    TocItem* tocItem = (TocItem*)ti;
    IPageDestination* link = tocItem->dest;
    if (!link) {
        return;
    }
    Str path = link->GetValue();
    if (len(path) == 0) {
        path = tocItem->title;
    }
    if (len(path) == 0) {
        return;
    }
    const auto* k = link->GetKind();
    // TODO: TocItem from Chm contain other types
    // we probably shouldn't set TocItem::dest there
    if (k == kindDestinationScrollTo) {
        return;
    }
    if (k == kindDestinationNone) {
        return;
    }

    bool isOk = IsLaunchLinkKind(k) || (k == kindDestinationLaunchEmbedded) || (k == kindDestinationMupdf) ||
                (k == kindDestinationDjVu) || (k == kindDestinationAttachment) || (k == kindDestinationJsMenu);
    ReportIf(!isOk);

    str::Builder infotip;

    // Display the item's full label, if it's overlong
    Rect rcLine, rcLabel;
    treeView->GetItemRect(ev->treeItem, false, rcLine);
    treeView->GetItemRect(ev->treeItem, true, rcLabel);

    // TODO: this causes a duplicate. Not sure what changed
    if (false && rcLine.x + rcLine.dx + 2 < rcLabel.x + rcLabel.dx) {
        Str currInfoTip = treeView->treeModel->Text(ti);
        infotip.Append(currInfoTip);
        infotip.Append(StrL("\r\n"));
    }

    if (kindDestinationLaunchEmbedded == k || kindDestinationAttachment == k) {
        TempStr tmp = fmt(Tr("Attachment: %s").s, path);
        infotip.Append(tmp);
    } else {
        infotip.Append(path);
    }

    str::BufSet(nm->pszText, nm->cchTextMax, ToStr(infotip));
}

// Deferred TOC navigation must not hold raw TocItem* / IPageDestination*
// pointers: the TOC tree can be rebuilt or freed before the uitask runs
// (while tab->ctrl still matches), which caused UAF in HandleLink
// (crash 8bfe7adb1000001: EngineMupdf::HandleLink / dest->GetKind).

#if IS_DEBUG
bool TableOfContents_UnitTestSnapshotNamedDest() {
    PageDestination source;
    source.kind = kindDestinationScrollTo;
    source.pageNo = 1;
    source.rect = RectF(2, 3, 4, 5);
    source.zoom = 125;
    source.value = str::Dup(StrL("value"));
    source.name = str::Dup(StrL("https://sumatrapdf.md/issue-5842.html#target-heading"));

    IPageDestination* snapshot = SnapshotDestForDeferredNav(&source, 7);
    bool ok = snapshot && snapshot->GetKind() == kindDestinationScrollTo && PageDestGetPageNo(snapshot) == 1 &&
              snapshot->GetRect() == source.rect && snapshot->GetZoom() == source.zoom &&
              str::Eq(snapshot->GetValue(), source.value) && str::Eq(snapshot->GetName(), source.name);
    delete snapshot;
    return ok;
}
#endif

void GoToTocLink(GoToTocLinkData* d) {
    AutoDelete delData(d);

    auto* tab = d->tab;
    auto* ctrl = d->ctrl;

    // validate tab before dereferencing — it may have been freed
    // while this task was queued (e.g. user closed the tab/window)
    if (!IsWindowTabValid(tab)) {
        return;
    }
    MainWindow* win = tab->win;
    // destination snapshot is invalid if the DocController has been replaced
    if (!ctrl || !IsMainWindowValidAndNotClosing(win) || !IsCurrentTab(win, tab) || tab->ctrl != ctrl) {
        return;
    }

    // make sure that the tree item that the user selected
    // isn't unselected in UpdateTocSelection right again
    win->tocKeepSelection = true;
    if (d->dest) {
        ctrl->HandleLink(d->dest, win->linkHandler);
    } else if (d->pageNo > 0) {
        ctrl->GoToPage(d->pageNo, true);
    }
    win->tocKeepSelection = false;

    // when driven from the command palette the tree wasn't the source of the
    // navigation, so the page-based UpdateTocSelection was suppressed above and
    // the tree still shows the old item. Move the selection to this item now
    // (programmatic SelectItem doesn't re-navigate -- see TocTreeSelectionChanged).
    if (d->selectInTree && win->tocLoaded && win->tocTreeView) {
        TocTree* tree = tab->currToc;
        TocItem* tocItem = nullptr;
        if (tree && tree->root) {
            tocItem = FindTocItemByTitlePage(tree->root, d->title, d->pageNo);
        }
        if (tocItem) {
            TreeView* treeView = win->tocTreeView;
            HTREEITEM hi = treeView->GetHandleByTreeItem((TreeItem)tocItem);
            if (hi) {
                TreeView_EnsureVisible(treeView->hwnd, hi);
            }
            treeView->SelectItem((TreeItem)tocItem);
        }
    }
}

void ClearTocBox(MainWindow* win) {
    if (!win->tocLoaded) {
        return;
    }

    // set tocLoaded to false before SetText("") because SetText triggers
    // EN_CHANGE synchronously which calls ApplyTocFilter() re-entrantly
    // and we need it to bail out early
    win->tocLoaded = false;

    win->tocTreeView->Clear();
    VecReset(win->tocMatchingItems);

    // clear filter state
    delete win->tocFilteredTree;
    win->tocFilteredTree = nullptr;
    if (win->tocFilterEdit) {
        win->tocFilterEdit->SetText(StrL(""));
    }

    win->currPageNo = 0;
}

// Fill win->tocMatchingItems with every entry that should look "current" for
// bestMatch: all TOC items on the same page, plus the ancestor chain (so a
// nested 6 / 6.1 / 6.1.1 path all highlight together). TreeView still has only
// one selection; extras are painted in OnTocCustomDraw when gShowAllMatchingTOC.
static void SetTocMultiHighlight(MainWindow* win, TreeView* treeView, TocItem* bestMatch) {
    Vec<TocItem*> next;
    if (gShowAllMatchingTOC && bestMatch && treeView) {
        // All bookmarks that point at the same page as the best match (the issue's
        // "subsequent" same-page entries that TreeView single-select cannot show).
        if (bestMatch->pageNo >= 1 && treeView->treeModel) {
            CollectTocItemsOnPage(treeView->treeModel, bestMatch->pageNo, next);
        }

        // Ancestor chain (chapter → section → subsection), including bestMatch.
        for (TocItem* p = bestMatch; p; p = p->parent) {
            if (!TocMatchingItemsContains(next, p)) {
                VecAppend(next, p);
            }
        }
    }

    // RelayoutFrame calls this on every resize. Re-invalidating an unchanged
    // set blanks the tree via WM_ERASEBKGND.
    if (TocMatchingItemsEq(win->tocMatchingItems, next)) {
        return;
    }
    win->tocMatchingItems = next;
    if (treeView && treeView->hwnd) {
        HwndInvalidate(treeView->hwnd, false);
    }
}

// TODO: I can't use TreeItem->IsExpanded() because it's not in sync with
// the changes user makes to TreeCtrl
static TocItem* FindVisibleParentTreeItem(TreeView* treeView, TocItem* ti) {
    if (!ti) {
        return nullptr;
    }
    while (true) {
        auto* parent = ti->parent;
        if (parent == nullptr) {
            // ti is a root node
            return ti;
        }
        if (treeView->IsExpanded((TreeItem)parent)) {
            return ti;
        }
        ti = parent;
    }
    return nullptr;
}

void UpdateTocSelection(MainWindow* win, int currPageNo) {
    if (win->pageThumbs && win->pageThumbs->active) {
        win->pageThumbs->SetCurrentPage(currPageNo);
    }
    auto* treeView = win->tocTreeView;
    if (!win->tocLoaded || !IsSidebarViewShown(win, SidebarView::Bookmarks) || !treeView) {
        return;
    }

    // Browser (WebView2) markdown/HTML docs render a whole file as a single
    // "page" and we can't detect which heading is scrolled into view, so a
    // page-based update would select/highlight every heading in the file. Skip
    // it and leave the TOC selection wherever the user's last click put it.
    if (win->ctrl && win->ctrl->AsMarkdown()) {
        return;
    }

    TocItem* item = nullptr;
    if (win->ctrl && win->ctrl->HasChapters()) {
        item = TreeItemForChapter(treeView->treeModel, win->ctrl->CurrentLocation().chapter, currPageNo);
    }
    if (!item) {
        item = TreeItemForPageNo(treeView->treeModel, currPageNo);
    }
    if (win->tocKeepSelection) {
        // the tree selection is deliberately left alone: the user clicked a
        // bookmark and GoToTocLink set tocKeepSelection so the page change
        // doesn't move the selection off it. The multi-match "current page"
        // highlight is a different thing though and must still follow the page,
        // otherwise the previous page's highlight stays until the sidebar is
        // rebuilt.
        SetTocMultiHighlight(win, treeView, item);
        return;
    }

    // only select the items that are visible i.e. are top nodes or
    // children of expanded node
    TreeItem toSelect = (TreeItem)FindVisibleParentTreeItem(treeView, item);
    treeView->SelectItem(toSelect);
    SetTocMultiHighlight(win, treeView, item);
}

// expand the table of contents tree down to the entry matching the current
// page, then select and scroll to it (issue #1998, like Explorer's
// "Expand to current folder")
void ExpandTocToCurrentPage(MainWindow* win) {
    if (!win || !win->IsDocLoaded()) {
        return;
    }
    // make sure the bookmarks (table of contents) are showing
    ShowSidebarView(win, SidebarView::Bookmarks);
    if (!win->tocLoaded || !IsSidebarViewShown(win, SidebarView::Bookmarks)) {
        return;
    }
    TreeView* treeView = win->tocTreeView;
    int currPageNo = win->ctrl->CurrentPageNo();
    TocItem* item = nullptr;
    if (win->ctrl->HasChapters()) {
        // unresolved chaptered items keep pageNo == -1; match by chapter first
        item = TreeItemForChapter(treeView->treeModel, win->ctrl->CurrentLocation().chapter, currPageNo);
    }
    if (!item) {
        item = TreeItemForPageNo(treeView->treeModel, currPageNo);
    }
    if (!item) {
        return;
    }
    HTREEITEM hi = treeView->GetHandleByTreeItem((TreeItem)item);
    if (!hi) {
        return;
    }
    // TreeView_EnsureVisible expands any collapsed ancestors and scrolls the
    // item into view, which is exactly the "expand to current page" behavior
    TreeView_EnsureVisible(treeView->hwnd, hi);
    treeView->SelectItem((TreeItem)item);
    SetTocMultiHighlight(win, treeView, item);
    HwndSetFocus(treeView->hwnd);
}

static void UpdateDocTocExpansionStateRecur(TreeView* treeView, Vec<int>& tocState, TocItem* tocItem) {
    while (tocItem) {
        // items without children cannot be toggled
        if (tocItem->child) {
            // Query loaded items; unloaded ones retain their saved model state.
            bool isExpanded = tocItem->IsExpanded();
            if (tocItem->userData) {
                isExpanded = treeView->IsExpanded((TreeItem)tocItem);
            }
            bool wasToggled = isExpanded != tocItem->isOpenDefault;
            if (wasToggled) {
                VecAppend(tocState, tocItem->id);
            }
            UpdateDocTocExpansionStateRecur(treeView, tocState, tocItem->child);
        }
        tocItem = tocItem->next;
    }
}

void UpdateTocExpansionState(Vec<int>& tocState, TreeView* treeView, TocTree* docTree) {
    if (treeView->treeModel != docTree) {
        // CrashMe();
        return;
    }
    VecReset(tocState);
    TocItem* tocItem = docTree->root->child;
    UpdateDocTocExpansionStateRecur(treeView, tocState, tocItem);
}

static void SaveAttachment(WindowTab* tab, Str fileName, int attachmentNo) {
    EngineBase* engine = tab->AsFixed()->GetEngine();
    Str data = EngineMupdfLoadAttachment(engine, attachmentNo);
    if (len(data) == 0) {
        return;
    }
    TempStr dir = path::GetDirTemp(tab->filePath);
    fileName = path::GetBaseNameTemp(fileName);
    TempStr dstPath = path::JoinTemp(dir, fileName);
    SaveDataToFile(tab->win->hwndFrame, dstPath, data);
    str::Free(data);
}

static void OpenEmbeddedFile(WindowTab* tab, IPageDestination* dest) {
    ReportIf(!tab || !dest);
    if (!tab || !dest) {
        return;
    }
    MainWindow* win = tab->win;
    PageDestinationFile* destFile = (PageDestinationFile*)dest;
    Str path = destFile->path;
    Str tabPath = tab->filePath;
    if (!str::StartsWith(path, tabPath)) {
        return;
    }
    LoadArgs args(path, win);
    args.activateExisting = true;
    args.activateExistingInWindow = true;
    LoadDocument(&args);
}

static void SaveEmbeddedFile(WindowTab* tab, Str srcPath, Str fileName) {
    Str data = LoadEmbeddedPDFFile(srcPath);
    if (len(data) == 0) {
        // TODO: show an error message
        return;
    }
    TempStr dir = path::GetDirTemp(tab->filePath);
    fileName = path::GetBaseNameTemp(fileName);
    TempStr dstPath = path::JoinTemp(dir, fileName);
    SaveDataToFile(tab->win->hwndFrame, dstPath, data);
    str::Free(data);
}

// Expand outline nodes whose depth is < maxDepth (depth 1 = top-level rows).
// Call after a full collapse so the tree ends at exactly that level.
static void TocExpandItemsToDepth(HWND hwnd, HTREEITEM item, int depth, int maxDepth) {
    while (item) {
        if (depth < maxDepth) {
            TreeView_Expand(hwnd, item, TVE_EXPAND);
            HTREEITEM child = TreeView_GetChild(hwnd, item);
            if (child) {
                TocExpandItemsToDepth(hwnd, child, depth + 1, maxDepth);
            }
        }
        item = TreeView_GetNextSibling(hwnd, item);
    }
}

// Expand outline only through `level` (1 = top-level rows collapsed, 2 = expand
// top-level once, 3 = two levels deep). Issue #5239.
static void TocExpandToLevel(TreeView* tv, int level) {
    if (!tv || !tv->hwnd || level < 1) {
        return;
    }
    HWND hwnd = tv->hwnd;
    tv->SuspendRedraw();
    HTREEITEM root = TreeView_GetRoot(hwnd);
    TreeViewExpandRecursively(hwnd, root, TVE_COLLAPSE, false);
    if (level > 1) {
        TocExpandItemsToDepth(hwnd, root, 1, level);
    }
    tv->ResumeRedraw();
}

// Collapse all; if there is a single top-level entry with children (typical
// Word-export TOC), expand it one level so Collapse All is useful (#5239).
static void TocCollapseAll(TreeView* tv) {
    if (!tv || !tv->hwnd) {
        return;
    }
    TocExpandToLevel(tv, 1);
    HWND hwnd = tv->hwnd;
    HTREEITEM root = TreeView_GetRoot(hwnd);
    if (root && !TreeView_GetNextSibling(hwnd, root) && tv->treeModel->ChildCount(tv->GetTreeItemByHandle(root)) > 0) {
        TreeView_Expand(hwnd, root, TVE_EXPAND);
    }
}

// Collapse every outline row that shares the parent of `ti` (same nesting level
// / siblings). If `ti` is null, use the current selection; if still none, all
// top-level rows. Issue #1895.
static void TocCollapseSameLevel(TreeView* tv, TreeItem ti) {
    if (!tv || !tv->hwnd) {
        return;
    }
    HWND hwnd = tv->hwnd;
    HTREEITEM hItem = TreeModel::kNullItem != ti ? tv->GetHandleByTreeItem(ti) : nullptr;
    if (!hItem) {
        hItem = TreeView_GetSelection(hwnd);
    }
    HTREEITEM first = nullptr;
    if (hItem) {
        HTREEITEM parent = TreeView_GetParent(hwnd, hItem);
        first = parent ? TreeView_GetChild(hwnd, parent) : TreeView_GetRoot(hwnd);
    } else {
        first = TreeView_GetRoot(hwnd);
    }
    if (!first) {
        return;
    }
    tv->SuspendRedraw();
    for (HTREEITEM sibling = first; sibling; sibling = TreeView_GetNextSibling(hwnd, sibling)) {
        if (TreeView_GetChild(hwnd, sibling)) {
            TreeView_Expand(hwnd, sibling, TVE_COLLAPSE);
        }
    }
    tv->ResumeRedraw();
}

static void RemoveTocEditMenuItems(MainWindow* win, HMENU popup);

static void TocContextMenu(ContextMenuEvent* ev) {
    MainWindow* win = FindMainWindowByHwnd(ev->w->hwnd);
    Str filePath = win->ctrl->GetFilePath();

    Point pt{};

    TreeItem ti = GetOrSelectTreeItemAtPos(ev, pt);
    if (ti == TreeModel::kNullItem) {
        pt = {ev->mouseScreen.x, ev->mouseScreen.y};
    }
    int pageNo = 0;
    TocItem* dti = (TocItem*)ti;
    IPageDestination* dest = dti ? dti->dest : nullptr;
    if (dest) {
        pageNo = PageDestGetPageNo(dti->dest);
    }

    WindowTab* tab = win->CurrentTab();
    HMENU popup = BuildMenuFromDef(menuDefContextToc, CreatePopupMenu(), nullptr);

    Str path;
    Str fileName;
    Kind destKind = dest ? dest->GetKind() : nullptr;

    // TODO: this is pontentially not used at all
    if (destKind == kindDestinationLaunchEmbedded) {
        auto* embeddedFile = (PageDestinationFile*)dest;
        // this is a path to a file on disk, e.g. a path to opened PDF
        // with the embedded stream number
        path = embeddedFile->path;
        // this is name of the file as set inside PDF file
        fileName = dest->GetName();
        bool canOpenEmbedded = str::EndsWithI(fileName, StrL(".pdf"));
        if (!canOpenEmbedded) {
            MenuRemove(popup, CmdOpenEmbeddedPDF);
        }
    } else {
        // TODO: maybe move this to BuildMenuFromMenuDef
        MenuRemove(popup, CmdSaveEmbeddedFile);
        MenuRemove(popup, CmdOpenEmbeddedPDF);
    }

    int attachmentNo = -1;
    if (destKind == kindDestinationAttachment) {
        auto* attachment = (PageDestinationFile*)dest;
        // this is a path to a file on disk, e.g. a path to opened PDF
        // with the embedded stream number
        path = attachment->path;
        // this is name of the file as set inside PDF file
        fileName = dest->GetName();
        // hack: attachmentNo is saved in pageNo see
        // PdfLoadAttachments and DestFromAttachment
        attachmentNo = pageNo;
        bool canOpenEmbedded = str::EndsWithI(fileName, StrL(".pdf"));
        if (!canOpenEmbedded) {
            MenuRemove(popup, CmdOpenAttachment);
        }
    } else {
        // TODO: maybe move this to BuildMenuFromMenuDef
        MenuRemove(popup, CmdSaveAttachment);
        MenuRemove(popup, CmdOpenAttachment);
    }

    if (pageNo > 0) {
        bool isBookmarked = IsPageInFavorites(filePath, pageNo, win->ctrl);

        TempStr addText;
        TempStr delText;
        if (win->ctrl->HasChapters()) {
            Location loc = win->ctrl->LocationFromPageNo(pageNo);
            addText = fmt(Tr("Add chapter %d page %d to favorites").s, loc.chapter, loc.page);
            delText = fmt(Tr("Remove chapter %d page %d from favorites").s, loc.chapter, loc.page);
        } else {
            TempStr pageLabel = win->ctrl->GetPageLabeTemp(pageNo);
            addText = fmt(Tr("Add page %s to favorites").s, pageLabel);
            delText = fmt(Tr("Remove page %s from favorites").s, pageLabel);
        }

        if (isBookmarked) {
            MenuRemove(popup, CmdFavoriteAdd);
            MenuSetText(popup, CmdFavoriteDel, delText);
        } else {
            MenuRemove(popup, CmdFavoriteDel);
            TempStr s = AppendAccelKeyToMenuStringTemp(addText, CmdFavoriteAdd);
            MenuSetText(popup, CmdFavoriteAdd, s);
        }
    } else {
        MenuRemove(popup, CmdFavoriteAdd);
        MenuRemove(popup, CmdFavoriteDel);
    }
    RemoveTocEditMenuItems(win, popup);
    RemoveBadMenuSeparators(popup);
    MarkMenuOwnerDraw(popup);
    uint flags = TPM_RETURNCMD | TPM_RIGHTBUTTON;
    int cmd = TrackPopupMenu(popup, flags, pt.x, pt.y, 0, win->hwndFrame, nullptr);
    FreeMenuOwnerDrawInfoData(popup);
    DestroyMenu(popup);
    switch (cmd) {
        case CmdExpandAll:
            win->tocTreeView->ExpandAll();
            break;
        case CmdCollapseAll:
            TocCollapseAll(win->tocTreeView);
            break;
        case CmdTocExpandToLevel1:
            TocExpandToLevel(win->tocTreeView, 1);
            break;
        case CmdTocExpandToLevel2:
            TocExpandToLevel(win->tocTreeView, 2);
            break;
        case CmdTocExpandToLevel3:
            TocExpandToLevel(win->tocTreeView, 3);
            break;
        case CmdTocCollapseSameLevel:
            TocCollapseSameLevel(win->tocTreeView, ti);
            break;
        case CmdExpandToCurrentPage:
            ExpandTocToCurrentPage(win);
            break;
        case CmdFavoriteAdd:
            AddFavoriteFromToc(win, dti);
            break;
        case CmdFavoriteDel:
            DelFavorite(filePath, pageNo, win->ctrl);
            break;
        case CmdSaveEmbeddedFile: {
            SaveEmbeddedFile(tab, path, fileName);
        } break;
        case CmdOpenEmbeddedPDF:
            // TODO: maybe also allow for a fileName hint
            OpenEmbeddedFile(tab, dest);
            break;
        case CmdSaveAttachment: {
            SaveAttachment(tab, fileName, attachmentNo);
            break;
        }
        case CmdOpenAttachment: {
            OpenAttachment(tab, fileName, attachmentNo);
            break;
        }
        default:
            TocBookmarkCommand(win, cmd);
            break;
    }
}

static void OnTocCustomDraw(TreeView::CustomDrawEvent* /*ev*/);

void LoadTocTree(MainWindow* win) {
    WindowTab* tab = win->CurrentTab();
    if (!tab) {
        ReportIf(true);
        return;
    }

    if (win->tocLoaded && win->tocTreeView && win->tocTreeView->treeModel) {
        return;
    }

    // clear filter when loading new toc
    // null out currToc first so that SetText("") callback doesn't use stale pointer
    delete win->tocFilteredTree;
    win->tocFilteredTree = nullptr;
    tab->currToc = nullptr;
    if (win->tocFilterEdit) {
        win->tocFilterEdit->SetText(StrL(""));
    }

    auto* tocTree = tab->ctrl ? tab->ctrl->GetToc() : nullptr;
    if (!tocTree || !tocTree->root || !tocTree->root->child) {
        return;
    }

    tab->currToc = tocTree;
    win->tocLoaded = true;

    // consider a ToC tree right-to-left if a more than half of the
    // alphabetic characters are in a right-to-left script
    int l2r = 0, r2l = 0;
    GetLeftRightCounts(tocTree->root, l2r, r2l);
    bool isRTL = r2l > l2r;

    TreeView* treeView = win->tocTreeView;
    HWND hwnd = treeView->hwnd;
    HwndSetRtl(hwnd, isRTL);

    UpdateControlsColors(win);
    SetInitialExpandState(tocTree->root, tab->tocState);
    AutoExpandTopLevelItems(tocTree->root->child);

    treeView->onCustomDraw = MkFunc1Void(OnTocCustomDraw);
    treeView->SetTreeModel(tocTree);
    if (SidebarPanel* p = SidebarPanelShowing(win, SidebarView::Bookmarks)) {
        RelayoutSidebarPanel(p);
    }
}

// TreeView items inserted while the sidebar is hidden or 0-sized stay blank
// until the native control is rebuilt at a real size (resize used to unstick it).
void RefreshTocTreeIfNeeded(MainWindow* win) {
    if (!win || !win->tocLoaded || !win->tocTreeView) {
        return;
    }
    WindowTab* tab = win->CurrentTab();
    if (!tab || !tab->currToc || !tab->currToc->root) {
        return;
    }
    SidebarPanel* p = SidebarPanelShowing(win, SidebarView::Bookmarks);
    if (!p || HwndClientRect(p->hwnd).IsEmpty() || !HwndIsVisible(p->hwnd)) {
        return;
    }
    win->tocTreeView->SetTreeModel(tab->currToc);
}

// The controller swapped in a different TocTree (the markdown / html TOC is
// built in the background, see MarkdownModel). Show the new one, keeping the
// selection on the same entry when it's still there.
// Must not return while anything still points into the old tree: the caller
// deletes it as soon as we're done.
void ReloadTocTree(WindowTab* tab) {
    MainWindow* win = tab ? tab->win : nullptr;
    if (!win) {
        return;
    }
    // the tree view only ever shows the current tab; another tab picks up the
    // new tree when it's switched to
    if (!IsCurrentTab(win, tab) || !win->tocLoaded) {
        tab->currToc = nullptr;
        return;
    }

    // the items are about to be freed, so remember the selection the way the
    // user sees it rather than by pointer
    TreeView* treeView = win->tocTreeView;
    TempStr selTitle;
    int selPageNo = 0;
    if (treeView) {
        auto* sel = (TocItem*)treeView->GetSelection();
        if (sel) {
            selTitle = str::DupTemp(sel->title);
            selPageNo = sel->pageNo;
        }
    }
    int currPageNo = win->currPageNo;

    ClearTocBox(win);
    LoadTocTree(win);

    if (!treeView || !tab->currToc) {
        return;
    }
    TocItem* toSelect = nullptr;
    if (selTitle) {
        toSelect = FindTocItemByTitleAndPage(tab->currToc->root, selTitle, selPageNo);
    }
    if (toSelect) {
        treeView->SelectItem((TreeItem)toSelect);
        SetTocMultiHighlight(win, treeView, toSelect);
        return;
    }
    // nothing matched (or nothing was selected): fall back to the current page
    UpdateTocSelection(win, currPageNo);
}

// TODO: use https://docs.microsoft.com/en-us/windows/win32/api/wingdi/nf-wingdi-getobject?redirectedfrom=MSDN
// to get LOGFONT from existing font and then create a derived font
static PlatformFont* UpdateFont(HDC hdc, int fontFlags) {
    bool italic = bit::IsSet(fontFlags, kFontBitItalic);
    bool bold = bit::IsSet(fontFlags, kFontBitBold);
    PlatformFont* font = GetAppTreeFontEx(bold, italic);
    SelectObject(hdc, font->GetHFont());
    return font;
}

static void GetTocFilterWords(MainWindow* win, StrVec& wordsOut) {
    wordsOut.Reset();
    if (!win || !win->tocFilterEdit) {
        return;
    }
    TempStr filter = win->tocFilterEdit->GetTextTemp();
    if (filter) {
        SplitFilterToWords(filter, wordsOut);
    }
}

static bool HasTocFilter(MainWindow* win) {
    StrVec words;
    GetTocFilterWords(win, words);
    return len(words) > 0;
}

// POSTPAINT: redraw title (optional filter highlight), optional right-aligned
// page label, and multi-match "current page" highlight (issue #4642).
static void DrawTocItemPostPaint(TreeView::CustomDrawEvent* ev, MainWindow* win) {
    TocItem* tocItem = (TocItem*)ev->treeItem;
    if (!tocItem || len(tocItem->title) == 0) {
        return;
    }

    TreeView* tv = ev->treeView;
    Rect labelRect{};
    if (!tv->GetItemRect(ev->treeItem, true, labelRect)) {
        return;
    }
    Rect itemRect{};
    tv->GetItemRect(ev->treeItem, false, itemRect);

    NMTVCUSTOMDRAW* tvcd = ev->nm;
    HDC hdc = tvcd->nmcd.hdc;
    NMCUSTOMDRAW* cd = &tvcd->nmcd;
    if (cd->rc.right <= cd->rc.left || cd->rc.bottom <= cd->rc.top) {
        return;
    }

    // POSTPAINT often omits CDIS_SELECTED; also check the control selection.
    bool isTreeSelected = (cd->uItemState & CDIS_SELECTED) != 0;
    if (!isTreeSelected) {
        HTREEITEM hSel = TreeView_GetSelection(tv->hwnd);
        HTREEITEM hItem = tv->GetHandleByTreeItem(ev->treeItem);
        isTreeSelected = hSel && hItem && hSel == hItem;
    }
    bool isMultiMatch = TocItemIsMultiHighlight(win, tocItem);
    // Treat multi-match rows like selected for fill/text colors so every
    // current bookmark is visible, not only the TreeView selection.
    bool isSelected = isTreeSelected || isMultiMatch;
    // Focus ring / highlight-text only for the real tree selection.
    bool hasFocus = isTreeSelected && (GetFocus() == tv->hwnd);
    Color bgCol, txtCol;
    ResolveTreeFilterItemColors(hdc, itemRect, tv->bgColor, tv->textColor, isSelected, hasFocus, &bgCol, &txtCol);
    // Per-bookmark color from the document (when not the focused selection).
    if (!(isTreeSelected && hasFocus) && tocItem->color != kColorUnset) {
        txtCol = tocItem->color;
    }

    // check win->ctrl directly, not IsDocLoaded(): a paint can arrive while
    // win->ctrl and CurrentTab()->ctrl transiently disagree (tab close/switch,
    // pending load) and IsDocLoaded() asserts on that mismatch
    bool showPage = gSettings->showTocPageNumbers && win && win->ctrl && tocItem->pageNo > 0;
    TempStr pageLabel{};
    if (showPage) {
        pageLabel = win->ctrl->GetPageLabeTemp(tocItem->pageNo);
        if (len(pageLabel) == 0) {
            showPage = false;
        }
    }

    StrVec words;
    GetTocFilterWords(win, words);
    bool filterActive = len(words) > 0;

    // Always repaint selected / multi-match rows so themed selection colors
    // replace Explorer's light inactive-selection face (issue #5848). Also
    // when page numbers or filter bars need drawing.
    if (!showPage && !filterActive && !isSelected) {
        return;
    }

    // Label area extends to the visible right edge so the page number stays
    // right-aligned against the sidebar, not under a long title.
    RECT drawRc = ToRECT(labelRect);
    drawRc.right = std::min(itemRect.x + itemRect.dx, (int)cd->rc.right);
    if (drawRc.right <= drawRc.left) {
        return;
    }

    PlatformFont* font = tv->GetFont();
    if (tocItem->fontFlags != 0) {
        font = UpdateFont(hdc, tocItem->fontFlags);
    }
    GfxHdc gfx(hdc);

    Size pageSize{};
    int pageReserve = 0;
    if (showPage) {
        if (len(pageLabel) > 0) {
            pageSize = gfx.MeasureText(pageLabel, font);
            pageReserve = pageSize.dx + DpiScale(8);
        } else {
            showPage = false;
        }
    }

    Rect drawRect = ToRect(drawRc);
    gfx.FillRect(drawRect, bgCol);

    Rect titleRect = drawRect;
    titleRect.dx = std::max(0, titleRect.dx - pageReserve);
    titleRect.Inflate(-2, -1);

    if (filterActive) {
        DrawTreeItemFilterHighlight(&gfx, titleRect, tocItem->title, words, bgCol, txtCol, font);
    } else {
        gfx.DrawText(tocItem->title, titleRect, gfxTextVCenter | gfxTextEllipsis, font, txtCol);
    }

    if (showPage && len(pageLabel) > 0) {
        Rect pageRect = drawRect;
        pageRect.Inflate(-2, -1);
        int right = pageRect.x + pageRect.dx;
        pageRect.x = std::max(pageRect.x, right - pageSize.dx);
        pageRect.dx = right - pageRect.x;
        // Slightly muted vs title when not selected (keeps numbers secondary).
        Color pageCol = txtCol;
        if (!(isTreeSelected && hasFocus)) {
            pageCol =
                MkRgb((GetRValue(txtCol) * 2 + GetRValue(bgCol)) / 3, (GetGValue(txtCol) * 2 + GetGValue(bgCol)) / 3,
                      (GetBValue(txtCol) * 2 + GetBValue(bgCol)) / 3);
        }
        gfx.DrawText(pageLabel, pageRect, gfxTextVCenter | gfxTextRight, font, pageCol);
    }

    if ((cd->uItemState & CDIS_FOCUS) && isTreeSelected && hasFocus) {
        gfx.DrawFocusRect(drawRect);
    }
}

// https://docs.microsoft.com/en-us/windows/win32/controls/about-custom-draw
// https://docs.microsoft.com/en-us/windows/win32/api/commctrl/ns-commctrl-nmtvcustomdraw
void OnTocCustomDraw(TreeView::CustomDrawEvent* ev) {
    ev->result = CDRF_DODEFAULT;
    NMTVCUSTOMDRAW* tvcd = ev->nm;
    NMCUSTOMDRAW* cd = &(tvcd->nmcd);

    if (cd->dwDrawStage == CDDS_PREPAINT) {
        ev->result = CDRF_NOTIFYITEMDRAW;
        return;
    }

    MainWindow* win = FindMainWindowByHwnd(ev->treeView->hwnd);
    bool filterActive = HasTocFilter(win);
    bool showPageNumbers = gSettings->showTocPageNumbers;
    bool multiHighlight = gShowAllMatchingTOC && win && len(win->tocMatchingItems) > 0;

    if (cd->dwDrawStage == CDDS_ITEMPREPAINT) {
        TocItem* tocItem = (TocItem*)ev->treeItem;
        if (!tocItem) {
            return;
        }
        TreeView* tv = ev->treeView;
        bool isTreeSelected = (cd->uItemState & CDIS_SELECTED) != 0;
        if (!isTreeSelected) {
            HTREEITEM hSel = TreeView_GetSelection(tv->hwnd);
            HTREEITEM hItem = tv->GetHandleByTreeItem(ev->treeItem);
            isTreeSelected = hSel && hItem && hSel == hItem;
        }
        bool isMultiMatch = TocItemIsMultiHighlight(win, tocItem);
        bool isSelected = isTreeSelected || isMultiMatch;
        bool hasFocus = isTreeSelected && (GetFocus() == tv->hwnd);

        LRESULT res = 0;
        if (isSelected) {
            // Theme-aware selection fill/text; strip CDIS_SELECTED so Explorer
            // theme does not paint a light inactive selection over dark text.
            Color bgCol, txtCol;
            ResolveTreeFilterItemColors(cd->hdc, ToRect(cd->rc), tv->bgColor, tv->textColor, true, hasFocus, &bgCol,
                                        &txtCol);
            if (!(isTreeSelected && hasFocus) && tocItem->color != kColorUnset) {
                txtCol = tocItem->color;
            }
            tvcd->clrText = txtCol;
            tvcd->clrTextBk = bgCol;
            cd->uItemState &= ~(CDIS_SELECTED | CDIS_FOCUS);
            res |= CDRF_NEWFONT;
        } else if (tocItem->color != kColorUnset) {
            tvcd->clrText = tocItem->color;
        }
        if (tocItem->fontFlags != 0) {
            UpdateFont(cd->hdc, tocItem->fontFlags);
            res |= CDRF_NEWFONT;
        }
        // POSTPAINT: selection colors (issue #5848), page numbers, filter, multi-match.
        bool needPost =
            isSelected || filterActive || (showPageNumbers && tocItem->pageNo > 0) || (multiHighlight && isMultiMatch);
        if (needPost) {
            res |= CDRF_NOTIFYPOSTPAINT;
        }
        ev->result = res;
        return;
    }

    if (cd->dwDrawStage == CDDS_ITEMPOSTPAINT) {
        if (win) {
            DrawTocItemPostPaint(ev, win);
        }
        ev->result = CDRF_DODEFAULT;
        return;
    }
}

// disabled because of https://github.com/sumatrapdfreader/sumatrapdf/issues/2202
// it was added for https://github.com/sumatrapdfreader/sumatrapdf/issues/1716
// but unclear if its still needed
// this calls GoToTocLinkTask) which will eventually call GoToPage()
// which adds nav point. Maybe I should not add nav point
// if going to the same page?
// set when a mouse click changed the tree selection (handled by
// TocTreeSelectionChanged), so the NM_CLICK that follows doesn't navigate again
static bool gTocSelChangedByMouseClick = false;

static void TocTreeClick(TreeView::ClickEvent* ev) {
    bool handledBySelChange = gTocSelChangedByMouseClick;
    gTocSelChangedByMouseClick = false;
    // A normal click changes the selection and is handled by
    // TocTreeSelectionChanged. Clicking the item that is already selected fires
    // no selection-change notification, so handle that here to let the user
    // re-click the current bookmark to jump back to its page (#2465).
    if (ev->isDblClick || !ev->treeItem || handledBySelChange) {
        return;
    }
    MainWindow* win = FindMainWindowByHwnd(ev->treeView->hwnd);
    if (!win) {
        ReportIf(true);
        return;
    }
    GoToTocTreeItem(win, (TocItem*)ev->treeItem, true);
}

static void TocTreeSelectionChanged(TreeView::SelectionChangedEvent* ev) {
    MainWindow* win = FindMainWindowByHwnd(ev->treeView->hwnd);
    if (!win) {
        ReportIf(true);
        return;
    }

    // When the focus is set to the toc window the first item in the treeview is automatically
    // selected and a TVN_SELCHANGEDW notification message is sent with the special code pnmtv->action ==
    // 0x00001000. We have to ignore this message to prevent the current page to be changed.
    // The case pnmtv->action==TVC_UNKNOWN is ignored because
    // it corresponds to a notification sent by
    // the function TreeView_DeleteAllItems after deletion of the item.
    bool shouldHandle = ev->byKeyboard || ev->byMouse;
    if (!shouldHandle) {
        return;
    }
    if (ev->byMouse) {
        // remember that this click already navigated, so the following
        // NM_CLICK (TocTreeClick) doesn't navigate a second time (#2465)
        gTocSelChangedByMouseClick = true;
    }
    bool allowExternal = ev->byMouse;
    GoToTocTreeItem(win, (TocItem*)ev->selectedItem, allowExternal);
}

// Tab / Ctrl+Tab focus movement (also reused by Favorites tree)
void TocTreeKeyDown2(TreeView::KeyDownEvent* ev);

static void FocusTocFilterEdit(MainWindow* win) {
    if (!win || !win->tocFilterEdit || !win->tocFilterEdit->hwnd) {
        return;
    }
    EditSetFocus(win->tocFilterEdit);
    EditSetCursorPosAtEnd(win->tocFilterEdit);
}

// Select the first top-level bookmark (Down from the search box).
static void SelectFirstTocTreeItem(MainWindow* win) {
    TreeView* tv = win ? win->tocTreeView : nullptr;
    if (!tv || !tv->treeModel || !tv->hwnd) {
        return;
    }
    TreeModel* tm = tv->treeModel;
    TreeItem root = tm->Root();
    if (tm->ChildCount(root) == 0) {
        return;
    }
    TreeItem first = tm->ChildAt(root, 0);
    tv->SelectItem(first);
    HTREEITEM h = tv->GetHandleByTreeItem(first);
    if (h) {
        TreeView_EnsureVisible(tv->hwnd, h);
    }
}

// TOC tree keyboard: Esc clears filter / focuses search; Up on first row returns
// to the search box. Tab (and Ctrl+Tab) stay in TocTreeKeyDown2 so Favorites can
// reuse that path.
static void TocTreeKeyDown(TreeView::KeyDownEvent* ev) {
    MainWindow* win = FindMainWindowByHwnd(ev->treeView->hwnd);
    if (ev->keyCode == VK_ESCAPE) {
        if (win && win->tocFilterEdit) {
            win->tocFilterEdit->SetText(StrL(""));
            FocusTocFilterEdit(win);
            ev->result = 1;
            return;
        }
    }
    if (ev->keyCode == VK_UP && win && win->tocFilterEdit) {
        TreeItem sel = ev->treeView->GetSelection();
        HTREEITEM hSel = sel ? ev->treeView->GetHandleByTreeItem(sel) : nullptr;
        HTREEITEM hFirst = TreeView_GetRoot(ev->treeView->hwnd);
        if (hSel && hFirst && hSel == hFirst) {
            FocusTocFilterEdit(win);
            ev->result = 1;
            return;
        }
    }
    TocTreeKeyDown2(ev);
}

void TocTreeKeyDown2(TreeView::KeyDownEvent* ev) {
    if (ev->keyCode != VK_TAB) {
        ev->result = 0;
        return;
    }

    MainWindow* win = FindMainWindowByHwnd(ev->treeView->hwnd);
    if (win->tabsVisible && IsCtrlPressed()) {
        TabsOnCtrlTab(win, IsShiftPressed());
        ev->result = 1;
        return;
    }
    AdvanceFocus(win);
    ev->result = 1;
}

static void ApplyTocFilter(MainWindow* win, Str filter) {
    if (!win->tocLoaded) {
        return;
    }
    WindowTab* tab = win->CurrentTab();
    if (!tab || !tab->currToc) {
        return;
    }
    // free previous filtered tree
    delete win->tocFilteredTree;
    win->tocFilteredTree = nullptr;

    TreeView* treeView = win->tocTreeView;
    TocTree* origTree = tab->currToc;

    StrVec words;
    if (filter) {
        SplitFilterToWords(filter, words);
    }
    if (len(words) == 0) {
        // restore original tree
        SetInitialExpandState(origTree->root, tab->tocState);
        treeView->SetTreeModel(origTree);
        return;
    }

    TocItem* filteredItems = FilterTocItemRec(origTree->root, words);
    if (!filteredItems) {
        treeView->Clear();
        return;
    }
    // TreeView populates Root()'s children only (the root itself is invisible).
    // Promote-filter returns a sibling list of matching items, so wrap them in
    // a dummy root — same shape every engine uses for the unfiltered TocTree.
    auto* wrapRoot = AllocTocItem(nullptr, {}, 0);
    wrapRoot->child = filteredItems;
    for (TocItem* c = filteredItems; c; c = c->next) {
        c->parent = wrapRoot;
    }
    auto* filteredTree = new TocTree(wrapRoot);
    win->tocFilteredTree = filteredTree;
    treeView->SetTreeModel(filteredTree);
}

void TocFilterChanged(MainWindow* win) {
    Edit* edit = win->tocFilterEdit;
    if (!edit) {
        return;
    }
    TempStr filter = edit->GetTextTemp();
    ApplyTocFilter(win, filter);
}

static void OnTocFilterTextChanged(MainWindow* win) {
    TocFilterChanged(win);
}

static LRESULT CALLBACK WndProcTocFilterEdit(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR /*subclassId*/,
                                             DWORD_PTR data) {
    MainWindow* win = (MainWindow*)data;
    if (msg == WM_KEYDOWN) {
        if (wp == VK_DOWN) {
            // move into the tree: first top-level bookmark
            if (win && win->tocTreeView) {
                SelectFirstTocTreeItem(win);
                HwndSetFocus(win->tocTreeView->hwnd);
            }
            return 0;
        }
        if (wp == VK_ESCAPE) {
            Edit* edit = win ? win->tocFilterEdit : nullptr;
            if (edit) {
                TempStr txt = edit->GetTextTemp();
                if (txt && len(txt) > 0) {
                    edit->SetText(StrL(""));
                    // onTextChanged will fire and restore the tree
                    return 0;
                }
                // empty: move focus to the tree
                if (win->tocTreeView) {
                    SetFocus(win->tocTreeView->hwnd);
                }
                return 0;
            }
        }
        if (wp == VK_RETURN) {
            // prevent ding; navigation is done from the tree
            return 0;
        }
    }
    if (msg == WM_CHAR && (wp == VK_RETURN || wp == '\r' || wp == '\n')) {
        return 0;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

// The Bookmarks and Thumbnails views; a sidebar panel shows them (SidebarPanel.cpp)
//--- editing bookmarks (the PDF outline)

// Edits go to the PDF as one undo step each and are saved with Save / Save As.
// The tree is rebuilt after each; entries are tracked by pdf object number,
// which survives the edit while TocItems don't.

static EngineBase* TocEditEngine(MainWindow* win) {
    DisplayModel* dm = win ? win->AsFixed() : nullptr;
    EngineBase* engine = dm ? dm->GetEngine() : nullptr;
    if (!engine || !EngineSupportsAnnotations(engine) || !EngineMupdfCanEditOutline(engine)) {
        return nullptr;
    }
    return engine;
}

struct TocEntries {
    Vec<TocItem*> items;
    Vec<int> objs;

    explicit TocEntries(EngineBase* engine) { EngineMupdfOutlineEntries(engine, items, objs); }
    int Obj(TocItem* item) {
        int i = item ? VecFind(items, item) : -1;
        return i < 0 ? 0 : objs[i];
    }
    TocItem* Item(int obj) {
        int i = obj ? VecFind(objs, obj) : -1;
        return i < 0 ? nullptr : items[i];
    }
};

// the bookmark the commands act on
static TocItem* SelectedTocItem(MainWindow* win) {
    if (!win->tocLoaded || !win->tocTreeView || HasTocFilter(win)) {
        return nullptr;
    }
    return (TocItem*)win->tocTreeView->GetSelection();
}

static TocItem* FirstSibling(MainWindow* win, TocItem* item) {
    if (item->parent) {
        return item->parent->child;
    }
    WindowTab* tab = win->CurrentTab();
    TocTree* tree = tab && tab->ctrl ? tab->ctrl->GetToc() : nullptr;
    return tree && tree->root ? tree->root->child : nullptr;
}

static TocItem* PrevSibling(MainWindow* win, TocItem* item) {
    TocItem* prev = nullptr;
    for (TocItem* it = FirstSibling(win, item); it && it != item; it = it->next) {
        prev = it;
    }
    return prev;
}

static TocItem* LastChild(TocItem* item) {
    TocItem* last = item ? item->child : nullptr;
    while (last && last->next) {
        last = last->next;
    }
    return last;
}

struct TocEditState {
    MainWindow* win = nullptr;
    WindowTab* tab = nullptr;
    DisplayModel* dm = nullptr;
    EngineBase* engine = nullptr;
    Vec<int> expanded;
    int selectObj = 0;
    bool rename = false;
};

static void CollectExpandedObjs(TocEditState* st) {
    TocEntries entries(st->engine);
    TreeView* tv = st->win->tocLoaded ? st->win->tocTreeView : nullptr;
    bool tvShowsEntries = tv && st->tab->currToc && tv->treeModel == st->tab->currToc;
    for (int i = 0; i < len(entries.items); i++) {
        TocItem* it = entries.items[i];
        if (!it->child) {
            continue;
        }
        bool isExpanded = it->IsExpanded();
        if (tvShowsEntries && it->userData) {
            isExpanded = tv->IsExpanded((TreeItem)it);
        }
        if (isExpanded) {
            VecAppend(st->expanded, entries.objs[i]);
        }
    }
}

struct TocRenameData {
    MainWindow* win = nullptr;
    WindowTab* tab = nullptr;
    int obj = 0;
};

static void StartTocRename(TocRenameData* d);

// the engine returns the new tree: carry the expansion over, show the tree
// and select the edited entry
static void TocOutlineReloaded(TocEditState* st) {
    TocEntries entries(st->engine);
    VecReset(st->tab->tocState);
    for (int i = 0; i < len(entries.items); i++) {
        TocItem* it = entries.items[i];
        bool wantOpen = VecContains(st->expanded, entries.objs[i]);
        if (it->child && wantOpen != it->isOpenDefault) {
            VecAppend(st->tab->tocState, it->id);
        }
    }
    st->dm->cb->TocChanged(st->dm);

    MainWindow* win = st->win;
    TocItem* sel = entries.Item(st->selectObj);
    if (!sel || !win->tocLoaded || !IsCurrentTab(win, st->tab)) {
        return;
    }
    TreeView* tv = win->tocTreeView;
    HTREEITEM hi = tv->GetHandleByTreeItem((TreeItem)sel);
    if (hi) {
        TreeView_EnsureVisible(tv->hwnd, hi);
    }
    tv->SelectItem((TreeItem)sel);
    if (st->rename) {
        // after the sidebar has its size
        auto* d = new TocRenameData{win, st->tab, st->selectObj};
        uitask::Post(MkFunc0(StartTocRename, d), "StartTocRename");
    }
}

static bool ApplyTocEdit(MainWindow* win, OutlineEdit& edit, TocEditState& st) {
    st.win = win;
    st.tab = win->CurrentTab();
    st.dm = win->AsFixed();
    st.engine = TocEditEngine(win);
    if (!st.tab || !st.dm || !st.engine) {
        return false;
    }
    CollectExpandedObjs(&st);
    // so the moved / new entry shows
    if (edit.parent) {
        VecAppend(st.expanded, edit.parent);
    }
    int obj = 0;
    bool ok = EngineMupdfEditOutline(st.engine, edit, &obj);
    if (!ok) {
        ShowWarningNotification(win, Tr("Couldn't edit bookmarks"), kNotif5SecsTimeOut);
        return false;
    }
    if (!st.selectObj) {
        st.selectObj = obj;
    }
    EngineMupdfReloadOutline(st.engine, MkFunc0(TocOutlineReloaded, &st));
    ToolbarUpdateStateForWindow(win, true);
    NotifyAnnotationsChanged(st.tab);
    return true;
}

// first line of the selected text, for a new bookmark's title
static TempStr SelectionTitleTemp(WindowTab* tab) {
    constexpr int kMaxTitleLen = 120;
    if (!tab->selectionOnPage || len(*tab->selectionOnPage) == 0) {
        return {};
    }
    bool isTextOnly = false;
    TempStr s = GetSelectedTextTemp(tab, StrL("\n"), isTextOnly);
    if (!isTextOnly || len(s) == 0) {
        return {};
    }
    int end = str::IndexOfChar(s, '\n');
    if (end >= 0) {
        s = Str(s.s, end);
    }
    str::TrimWsBoth(s);
    if (len(s) > kMaxTitleLen) {
        // don't cut a utf-8 sequence
        int n = kMaxTitleLen;
        while (n > 0 && ((u8)s.s[n] & 0xC0) == 0x80) {
            n--;
        }
        s = Str(s.s, n);
    }
    return s;
}

// a new bookmark goes after the selected one, at the current view
static void AddTocBookmark(MainWindow* win) {
    WindowTab* tab = win->CurrentTab();
    DisplayModel* dm = win->AsFixed();
    EngineBase* engine = TocEditEngine(win);
    if (!tab || !dm || !engine) {
        return;
    }
    TocEntries entries(engine);
    OutlineEdit edit;
    edit.kind = OutlineEditKind::Add;
    TocItem* sel = SelectedTocItem(win);
    if (entries.Obj(sel)) {
        edit.parent = entries.Obj(sel->parent);
        edit.after = entries.Obj(sel);
    } else {
        // at the end of the top level, before attachments
        for (TocItem* it : entries.items) {
            if (!it->parent) {
                edit.after = entries.Obj(it);
            }
        }
    }
    ScrollState ss = dm->GetScrollState();
    edit.pageNo = ss.page;
    edit.pos = PointF((float)std::max(ss.x, 0.0), (float)std::max(ss.y, 0.0));
    edit.title = SelectionTitleTemp(tab);
    if (len(edit.title) == 0) {
        edit.title = fmt(Tr("Page %s").s, dm->GetPageLabeTemp(ss.page));
    }
    tab->showToc = true;
    TocEditState st;
    st.rename = true;
    ApplyTocEdit(win, edit, st);
}

static void TocEndLabelEdit(TreeView::EndLabelEditEvent* ev);

static void StartTocRename(TocRenameData* d) {
    AutoDelete delData(d);
    MainWindow* win = d->win;
    if (!IsMainWindowValid(win) || !IsWindowTabValid(d->tab) || !IsCurrentTab(win, d->tab)) {
        return;
    }
    EngineBase* engine = TocEditEngine(win);
    TocItem* item = engine ? TocEntries(engine).Item(d->obj) : nullptr;
    if (!item || !win->tocLoaded || HasTocFilter(win)) {
        return;
    }
    if (!SidebarPanelShowing(win, SidebarView::Bookmarks)) {
        ShowSidebarView(win, SidebarView::Bookmarks);
    }
    TreeView* tv = win->tocTreeView;
    tv->onEndLabelEdit = MkFunc1Void(TocEndLabelEdit);
    HWND hwndEdit = tv->EditLabel((TreeItem)item);
    if (!hwndEdit) {
        return;
    }
    // a Persian / Arabic title in a left-to-right tree reads right to left
    TocItem one{};
    one.title = item->title;
    int l2r = 0, r2l = 0;
    GetLeftRightCounts(&one, l2r, r2l);
    bool treeIsRtl = (GetWindowLongW(tv->hwnd, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) != 0;
    if (r2l > l2r && !treeIsRtl) {
        LONG ex = GetWindowLongW(hwndEdit, GWL_EXSTYLE);
        SetWindowLongW(hwndEdit, GWL_EXSTYLE, ex | WS_EX_RTLREADING | WS_EX_RIGHT);
    }
}

struct TocRenameDone {
    MainWindow* win = nullptr;
    WindowTab* tab = nullptr;
    int obj = 0;
    Str title;

    ~TocRenameDone() { str::Free(title); }
};

static void ApplyTocRename(TocRenameDone* d) {
    AutoDelete delData(d);
    MainWindow* win = d->win;
    if (!IsMainWindowValid(win) || !IsWindowTabValid(d->tab) || !IsCurrentTab(win, d->tab)) {
        return;
    }
    OutlineEdit edit;
    edit.kind = OutlineEditKind::Rename;
    edit.obj = d->obj;
    edit.title = d->title;
    TocEditState st;
    ApplyTocEdit(win, edit, st);
}

// runs inside the tree's notification: the tree is rebuilt later
static void TocEndLabelEdit(TreeView::EndLabelEditEvent* ev) {
    MainWindow* win = FindMainWindowByHwnd(ev->treeView->hwnd);
    EngineBase* engine = TocEditEngine(win);
    auto* item = (TocItem*)ev->treeItem;
    if (!engine || !item) {
        return;
    }
    Str title = ev->newText;
    str::TrimWsBoth(title);
    int obj = TocEntries(engine).Obj(item);
    if (!obj || len(title) == 0 || str::Eq(title, item->title)) {
        return;
    }
    auto* d = new TocRenameDone{win, win->CurrentTab(), obj, str::Dup(title)};
    uitask::Post(MkFunc0(ApplyTocRename, d), "ApplyTocRename");
}

static bool CanEditTocItem(MainWindow* win, int cmdId) {
    EngineBase* engine = TocEditEngine(win);
    if (!engine) {
        return false;
    }
    if (cmdId == CmdTocAddBookmark) {
        return true;
    }
    TocEntries entries(engine);
    TocItem* sel = SelectedTocItem(win);
    if (!entries.Obj(sel)) {
        return false;
    }
    switch (cmdId) {
        case CmdTocMoveBookmarkUp:
            return PrevSibling(win, sel) != nullptr;
        case CmdTocMoveBookmarkDown:
            return entries.Obj(sel->next) != 0;
        case CmdTocIndentBookmark:
            return PrevSibling(win, sel) != nullptr;
        case CmdTocOutdentBookmark:
            return sel->parent != nullptr;
        default:
            return true;
    }
}

static bool IsTocBookmarkCmd(int cmdId) {
    return cmdId >= CmdTocAddBookmark && cmdId <= CmdTocSetBookmarkDest;
}

// commands from the bookmarks context menu, the menu and the command palette.
// Returns false if cmdId isn't one of them
bool TocBookmarkCommand(MainWindow* win, int cmdId) {
    if (!IsTocBookmarkCmd(cmdId)) {
        return false;
    }
    if (!CanEditTocItem(win, cmdId)) {
        if (cmdId != CmdTocAddBookmark && TocEditEngine(win)) {
            ShowTemporaryNotification(win, Tr("Select a bookmark first"));
        }
        return true;
    }
    if (cmdId == CmdTocAddBookmark) {
        AddTocBookmark(win);
        return true;
    }
    TocEntries entries(TocEditEngine(win));
    TocItem* sel = SelectedTocItem(win);
    TocItem* prev = PrevSibling(win, sel);
    OutlineEdit edit;
    edit.obj = entries.Obj(sel);
    TocEditState st;
    switch (cmdId) {
        case CmdTocRenameBookmark: {
            auto* d = new TocRenameData{win, win->CurrentTab(), edit.obj};
            StartTocRename(d);
            return true;
        }
        case CmdTocDeleteBookmark: {
            edit.kind = OutlineEditKind::Delete;
            TocItem* next = sel->next ? sel->next : (prev ? prev : sel->parent);
            st.selectObj = entries.Obj(next);
            break;
        }
        case CmdTocMoveBookmarkUp:
            edit.kind = OutlineEditKind::Move;
            edit.parent = entries.Obj(sel->parent);
            edit.after = entries.Obj(PrevSibling(win, prev));
            break;
        case CmdTocMoveBookmarkDown:
            edit.kind = OutlineEditKind::Move;
            edit.parent = entries.Obj(sel->parent);
            edit.after = entries.Obj(sel->next);
            break;
        case CmdTocIndentBookmark:
            edit.kind = OutlineEditKind::Move;
            edit.parent = entries.Obj(prev);
            edit.after = entries.Obj(LastChild(prev));
            break;
        case CmdTocOutdentBookmark:
            edit.kind = OutlineEditKind::Move;
            edit.parent = entries.Obj(sel->parent->parent);
            edit.after = entries.Obj(sel->parent);
            break;
        case CmdTocSetBookmarkDest: {
            edit.kind = OutlineEditKind::SetDest;
            ScrollState ss = win->AsFixed()->GetScrollState();
            edit.pageNo = ss.page;
            edit.pos = PointF((float)std::max(ss.x, 0.0), (float)std::max(ss.y, 0.0));
            break;
        }
    }
    ApplyTocEdit(win, edit, st);
    return true;
}

// keys for editing in the focused bookmarks tree: F2 rename, Del delete, Ins add,
// Alt+Shift+arrows move, Esc cancels a drag. Returns true if the key was used
bool TocTreeTakesKey(MainWindow* win, HWND hwnd, WPARAM key) {
    if (!win || !win->tocTreeView || hwnd != win->tocTreeView->hwnd) {
        return false;
    }
    if (key == VK_ESCAPE && win->tocTreeView->IsDragging()) {
        win->tocTreeView->EndItemDrag(false);
        return true;
    }
    if (!TocEditEngine(win)) {
        return false;
    }
    bool ctrl = IsCtrlPressed();
    bool shift = IsShiftPressed();
    bool alt = IsAltPressed();
    int cmdId = 0;
    if (!ctrl && !shift && !alt) {
        if (key == VK_F2) {
            cmdId = CmdTocRenameBookmark;
        } else if (key == VK_DELETE) {
            cmdId = CmdTocDeleteBookmark;
        } else if (key == VK_INSERT) {
            cmdId = CmdTocAddBookmark;
        }
    } else if (alt && shift && !ctrl) {
        // in a right-to-left tree a child is indented to the left
        bool isRtl = (GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) != 0;
        WPARAM indentKey = isRtl ? VK_LEFT : VK_RIGHT;
        WPARAM outdentKey = isRtl ? VK_RIGHT : VK_LEFT;
        if (key == VK_UP) {
            cmdId = CmdTocMoveBookmarkUp;
        } else if (key == VK_DOWN) {
            cmdId = CmdTocMoveBookmarkDown;
        } else if (key == indentKey) {
            cmdId = CmdTocIndentBookmark;
        } else if (key == outdentKey) {
            cmdId = CmdTocOutdentBookmark;
        }
    }
    if (!cmdId) {
        return false;
    }
    TocBookmarkCommand(win, cmdId);
    return true;
}

// drop the bookmark edit items the clicked entry can't use
static void RemoveTocEditMenuItems(MainWindow* win, HMENU popup) {
    for (int cmdId = CmdTocAddBookmark; cmdId <= CmdTocSetBookmarkDest; cmdId++) {
        if (!CanEditTocItem(win, cmdId)) {
            MenuRemove(popup, cmdId);
        }
    }
}

// The move that dropping dragged on target makes. false if it can't be
// dropped there or the drop changes nothing. No target: can it be dragged
static bool TocDropEdit(MainWindow* win, TocItem* dragged, TocItem* target, TreeView::DropPos pos, OutlineEdit& edit) {
    EngineBase* engine = TocEditEngine(win);
    if (!engine || HasTocFilter(win)) {
        return false;
    }
    TocEntries entries(engine);
    edit.kind = OutlineEditKind::Move;
    edit.obj = entries.Obj(dragged);
    if (!edit.obj) {
        return false;
    }
    if (!target) {
        return true;
    }
    if (!entries.Obj(target)) {
        return false;
    }
    // not on itself or into its own children
    for (TocItem* p = target; p; p = p->parent) {
        if (p == dragged) {
            return false;
        }
    }
    switch (pos) {
        case TreeView::DropPos::Onto: {
            TocItem* last = LastChild(target);
            edit.parent = entries.Obj(target);
            edit.after = entries.Obj(last);
            return last != dragged;
        }
        case TreeView::DropPos::Before: {
            TocItem* prev = PrevSibling(win, target);
            edit.parent = entries.Obj(target->parent);
            edit.after = entries.Obj(prev);
            return prev != dragged;
        }
        case TreeView::DropPos::After:
            edit.parent = entries.Obj(target->parent);
            edit.after = entries.Obj(target);
            return target->next != dragged;
        default:
            return false;
    }
}

struct TocDropData {
    MainWindow* win = nullptr;
    WindowTab* tab = nullptr;
    OutlineEdit edit;
};

static void ApplyTocDrop(TocDropData* d) {
    AutoDelete delData(d);
    if (!IsMainWindowValid(d->win) || !IsWindowTabValid(d->tab) || !IsCurrentTab(d->win, d->tab)) {
        return;
    }
    TocEditState st;
    ApplyTocEdit(d->win, d->edit, st);
}

static void TocDragDrop(TreeView::DragDropEvent* ev) {
    MainWindow* win = FindMainWindowByHwnd(ev->treeView->hwnd);
    if (!win) {
        return;
    }
    OutlineEdit edit;
    ev->allowed = TocDropEdit(win, (TocItem*)ev->dragged, (TocItem*)ev->target, ev->pos, edit);
    if (!ev->isDrop || !ev->allowed) {
        return;
    }
    // the tree is rebuilt: not while it's handling the mouse
    auto* d = new TocDropData{win, win->CurrentTab(), edit};
    uitask::Post(MkFunc0(ApplyTocDrop, d), "ApplyTocDrop");
}

static void CollectTocItemsPreOrder(TocItem* item, Vec<TocItem*>& out) {
    for (; item; item = item->next) {
        VecAppend(out, item);
        CollectTocItemsPreOrder(item->child, out);
    }
}

// for -dbg-control: one line per bookmark, "<no> <depth> <page>[ *] <title>",
// * on the selected one
TempStr TocSelectResultTemp(MainWindow* win, int itemNo, Str labelText, int* exitCodeOut) {
    *exitCodeOut = 1;
    WindowTab* tab = win->CurrentTab();
    TocTree* tree = tab && tab->ctrl ? tab->ctrl->GetToc() : nullptr;
    TreeView* tv = win->tocTreeView;
    if (!tree || !tree->root || !win->tocLoaded || !tv) {
        return str::DupTemp(StrL("ERROR no-toc\n"));
    }
    Vec<TocItem*> items;
    CollectTocItemsPreOrder(tree->root->child, items);
    if (itemNo > len(items)) {
        return fmt("ERROR no-item %d\n", itemNo);
    }
    if (itemNo > 0) {
        TocItem* item = items[itemNo - 1];
        HTREEITEM hi = tv->GetHandleByTreeItem((TreeItem)item);
        if (hi) {
            TreeView_EnsureVisible(tv->hwnd, hi);
        }
        tv->SelectItem((TreeItem)item);
    }
    HWND hwndEdit = TreeView_GetEditControl(tv->hwnd);
    if (hwndEdit && len(labelText) > 0) {
        SetWindowTextW(hwndEdit, CWStrTemp(ToWStrTemp(labelText)));
        TreeView_EndEditLabelNow(tv->hwnd, FALSE);
        hwndEdit = nullptr;
    }

    str::Builder out;
    EngineBase* engine = win->AsFixed() ? win->AsFixed()->GetEngine() : nullptr;
    out.Append(fmt("dirty=%d editing=%d\n", EngineHasUnsavedAnnotations(engine) ? 1 : 0, hwndEdit ? 1 : 0));
    auto* sel = (TocItem*)tv->GetSelection();
    for (int i = 0; i < len(items); i++) {
        TocItem* it = items[i];
        int depth = 0;
        for (TocItem* p = it->parent; p; p = p->parent) {
            depth++;
        }
        out.Append(fmt("%d %d %d%s %s\n", i + 1, depth, it->pageNo, it == sel ? StrL(" *") : StrL(""), it->title));
    }
    *exitCodeOut = 0;
    return ToStrTemp(out);
}

// for -dbg-control: drags bookmark fromNo (pre-order, 1-based) to bookmark
// toNo. pos: 0 before, 1 after, 2 onto, 3 above the tree, 4 below it.
// mode: "drop", "hold" (keeps dragging), "finish" (drops a held drag), "esc"
// (posts Esc to the tree), "mouse" (sends the button / move messages)
TempStr TocDragResultTemp(MainWindow* win, int fromNo, int toNo, int pos, Str mode, int* exitCodeOut) {
    *exitCodeOut = 1;
    WindowTab* tab = win->CurrentTab();
    TocTree* tree = tab && tab->ctrl ? tab->ctrl->GetToc() : nullptr;
    TreeView* tv = win->tocTreeView;
    if (!tree || !tree->root || !win->tocLoaded || !tv) {
        return str::DupTemp(StrL("ERROR no-toc\n"));
    }
    Vec<TocItem*> items;
    CollectTocItemsPreOrder(tree->root->child, items);
    auto itemAt = [&](int no) -> TocItem* { return no >= 1 && no <= len(items) ? items[no - 1] : nullptr; };

    // the point for pos on bookmark toNo, in client coordinates
    Point pt{};
    RECT client{};
    GetClientRect(tv->hwnd, &client);
    if (pos == 3 || pos == 4) {
        pt = {DpiScale(20), pos == 3 ? -4 : (int)client.bottom + 4};
    } else if (TocItem* to = itemAt(toNo)) {
        Rect row, label;
        HTREEITEM h = tv->GetHandleByTreeItem((TreeItem)to);
        TreeView_EnsureVisible(tv->hwnd, h);
        tv->GetItemRect((TreeItem)to, false, row);
        tv->GetItemRect((TreeItem)to, true, label);
        int y = row.y + row.dy / 2;
        if (pos == 0) {
            y = row.y + 1;
        } else if (pos == 1) {
            y = row.y + row.dy - 2;
        }
        pt = {label.x + 5, y};
    }

    TocItem* from = itemAt(fromNo);
    if (str::Eq(mode, StrL("mouse")) && from) {
        Rect label;
        tv->GetItemRect((TreeItem)from, true, label);
        Point start{label.x + 5, label.y + label.dy / 2};
        SendMessageW(tv->hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(start.x, start.y));
        Point step{start.x, start.y + GetSystemMetrics(SM_CYDRAG) + 2};
        SendMessageW(tv->hwnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(step.x, step.y));
        SendMessageW(tv->hwnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(pt.x, pt.y));
        SendMessageW(tv->hwnd, WM_LBUTTONUP, 0, MAKELPARAM(pt.x, pt.y));
    } else if (str::Eq(mode, StrL("esc"))) {
        PostMessageW(tv->hwnd, WM_KEYDOWN, VK_ESCAPE, 1);
    } else if (str::Eq(mode, StrL("finish"))) {
        tv->EndItemDrag(true);
    } else if (from || tv->IsDragging()) {
        if (!tv->IsDragging() && !tv->BeginItemDrag((TreeItem)from, false)) {
            return str::DupTemp(StrL("ERROR can't drag\n"));
        }
        tv->UpdateItemDrag(pt);
        UpdateWindow(tv->hwnd);
        if (str::Eq(mode, StrL("drop"))) {
            tv->EndItemDrag(true);
        }
    }

    str::Builder out;
    auto* target = (TocItem*)tv->dropTarget;
    TreeItem top = tv->GetTreeItemByHandle(TreeView_GetFirstVisible(tv->hwnd));
    out.Append(fmt("dragging=%d target=%s pos=%d allowed=%d top=%s\n", tv->IsDragging() ? 1 : 0,
                   target ? target->title : StrL("-"), (int)tv->dropPos, tv->dropAllowed ? 1 : 0,
                   top ? ((TocItem*)top)->title : StrL("-")));
    *exitCodeOut = 0;
    return ToStrTemp(out);
}

void CreateToc(MainWindow* win) {
    HWND parent = win->sidebarTop->hwnd;
    auto* filterEdit = new Edit();
    {
        Edit::CreateArgs eargs;
        eargs.parent = parent;
        eargs.withBorder = true;
        eargs.cueText = Tr("Search Bookmarks");
        eargs.font = GetAppFont();
        filterEdit->Create(eargs);
    }
    win->tocFilterEdit = filterEdit;
    filterEdit->onTextChanged = MkFunc0(OnTocFilterTextChanged, win);
    SetWindowSubclass(filterEdit->hwnd, WndProcTocFilterEdit, NextSubclassId(), (DWORD_PTR)win);

    auto* treeView = new TreeView();
    treeView->lazyChildren = true;
    TreeView::CreateArgs args;
    args.parent = parent;
    args.font = GetAppTreeFont();
    args.fullRowSelect = true;
    args.exStyle = 0;
    args.isRtl = IsUIRtl();

    auto fn = MkFunc1Void(TocContextMenu);
    treeView->onContextMenu = fn;
    treeView->onSelectionChanged = MkFunc1Void(TocTreeSelectionChanged);
    treeView->onKeyDown = MkFunc1Void(TocTreeKeyDown);
    treeView->onGetTooltip = MkFunc1Void(TocCustomizeTooltip);
    treeView->onClick = MkFunc1Void(TocTreeClick);
    treeView->onDragDrop = MkFunc1Void(TocDragDrop);

    treeView->Create(args);
    ReportIf(!treeView->hwnd);
    win->tocTreeView = treeView;

    // the filter edit over the tree, which takes the remaining height
    auto* vbox = new VBox();
    vbox->alignMain = MainAxisAlign::MainStart;
    vbox->alignCross = CrossAxisAlign::Stretch;
    vbox->AddChild(filterEdit);
    vbox->AddChild(new Spacer(0, 2)); // gap under the search field
    vbox->AddChild(treeView, 1);
    win->tocViewLayout = vbox;

    int dpi = DpiGetForHwnd(parent);
    win->pageThumbs = new PageThumbnailsCtrl(win, GetAppFont(), dpi, ThumbnailsHost::Sidebar);
    win->pageThumbs->SetIsVisible(false);
    CreateSignaturesCtrl(win);

    UpdateControlsColors(win);
}

//--- Thumbnails view

bool CanShowThumbnails(WindowTab* tab) {
    return tab && tab->IsDocLoaded() && tab->AsFixed();
}

void UpdateSidebarColors(MainWindow* win) {
    if (!win->pageThumbs) {
        return;
    }
    win->pageThumbs->SetColor(kColListText, ThemeWindowTextColor());
    win->pageThumbs->SetColor(kColListBg, ThemeControlBackgroundColor());
    SignaturesCtrlColorsAndDpi(win, DpiGetForHwnd(win->hwndFrame));
    SigBarUpdate(win);
    UpdateSidebarPanelsIcons(win);
}

// the thumbnails render while a sidebar panel shows them
void UpdateSidebarThumbnails(MainWindow* win) {
    PageThumbnailsCtrl* thumbs = win->pageThumbs;
    if (!thumbs) {
        return;
    }
    WindowTab* tab = win->CurrentTab();
    if (!IsSidebarViewShown(win, SidebarView::Thumbnails) || !CanShowThumbnails(tab)) {
        thumbs->Deactivate();
        return;
    }
    DisplayModel* dm = tab->AsFixed();
    if (thumbs->tab != tab || thumbs->dm != dm || thumbs->pageCount != dm->PageCount()) {
        thumbs->SetTab(tab);
    }
    thumbs->Activate();
}

// Keys the focused thumbnails handle rather than the canvas: Up / Down. The
// message loop skips accelerators for them
bool ThumbnailsTakeKey(MainWindow* win, HWND hwnd, WPARAM key) {
    SidebarPanel* p = win ? SidebarPanelShowing(win, SidebarView::Thumbnails) : nullptr;
    if (!p || hwnd != p->hwnd || !CanShowThumbnails(win->CurrentTab())) {
        return false;
    }
    if (IsCtrlPressed() || IsAltPressed()) {
        return false;
    }
    return key == VK_UP || key == VK_DOWN;
}

// The document is going away: the thumbnails let go of it
void ClearSidebarThumbnails(MainWindow* win) {
    if (!win->pageThumbs) {
        return;
    }
    win->pageThumbs->Deactivate();
    win->pageThumbs->SetTab(nullptr);
}

// pages were moved, inserted or removed: the thumbnails start over
void SidebarPagesChanged(MainWindow* win) {
    PageThumbnailsCtrl* thumbs = win->pageThumbs;
    if (!thumbs || !IsCurrentTab(win, thumbs->tab)) {
        return;
    }
    thumbs->SetTab(thumbs->tab);
}
