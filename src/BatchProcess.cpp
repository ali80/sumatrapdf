/* Copyright 2026 the SumatraPDF project authors (see AUTHORS file).
   License: GPLv3 */

#include "base/Base.h"
#include "base/Win.h"
#include "base/AutoWin.h"
#include "base/File.h"
#include "base/DirScan.h"
#include "base/GuessFileType.h"
#include "base/UITask.h"
#include "gui/Dpi.h"

#include <commdlg.h>
#include <shobjidl.h>

#include "gui/UIModels.h"
#include "gui/Layout.h"
#include "gui/win/WinGui.h"
#include "gui/PlatformFont.h"
#include "gui/Gfx.h"
#include "gui/VirtCtrl.h"

#include "Settings.h"
#include "AppSettings.h"
#include "AppTools.h"
#include "EngineBase.h"
#include "EngineAll.h"
#include "EmbeddedResources.h"
#include "Annotation.h"
#include "MainWindow.h"
#include "WindowTab.h"
#include "Flags.h"
#include "Theme.h"
#include "SumatraConfig.h"
#include "SumatraPDF.h"
#include "Translations.h"
#include "SumatraDialogs.h"
#include "shared/PdfToolsCommon.h"

#include "SumatraLog.h"

// CmdBatchProcess: one action on many PDFs. The work runs on a thread; the
// originals are never written to. Last used values are in BatchProcess
// settings; watermarks, headers, page and Bates numbers use the PageMarks
// settings of their own dialogs.
//
//   report.pdf                      done      the files
//   scan.pdf                        error: ...
//   Add Files...  Add Folder...  Remove
//   ------------------------------------------ hairline
//   Action:   [Compress / optimize        v]
//   ...       the rows of the action
//   ------------------------------------------ hairline
//   (o) Save in folder:  ________  [Browse...]
//   ( ) Save next to each file, with suffix: _processed
//   [=========              ]  2 / 5: scan.pdf, page 3
//                                    [Close] [Run]
//
// From the command line: -batch <action> [-batch-out <folder>] <files or folders>

enum class BatchAction {
    Stamp,
    Watermark,
    HeaderFooter,
    PageNumbers,
    Bates,
    Compress,
    Ocr,
};
static SeqStrings kBatchActionTok = "stamp\0watermark\0header-footer\0page-numbers\0bates\0compress\0ocr\0";
static const char* kBatchActionNames[] = {
    "Add stamp",           "Add watermark",       "Add header and footer", "Add page numbers",
    "Add Bates numbering", "Compress / optimize", "OCR (make searchable)",
};

enum class StampPages {
    First,
    Last,
    All,
};
static SeqStrings kStampPagesTok = "first\0last\0all\0";
static const char* kStampPagesNames[] = {"First page", "Last page", "All pages"};

// distance of a stamp from the page edges, in points
constexpr float kBatchStampMargin = 36;
#define kTessdataDirName "tessdata"

enum class BatchStatus {
    Pending,
    Done,
    Failed,
};

//--- the job, shared by the dialog and the command line

struct BatchJob {
    BatchAction action = BatchAction::Compress;
    StrVec files;
    StrVec dests;
    StrVec errors;
    Vec<BatchStatus> status;
    // owns the strings the options below point to
    StrVec own;

    Stamp stamp{};
    PdfMarkAnchor stampAnchor = PdfMarkAnchor::BottomRight;
    StampPages stampPages = StampPages::First;
    bool stampLocked = false;
    PdfPageMarks marks;
    PdfCompressArgs compress;
    PdfOcrArgs ocr;
    bool useOutDir = false;
    Str outDir;
    Str suffix;

    // Bates number of the next file's first page
    int batesNext = 1;
    int nOk = 0;
    int nFailed = 0;
    bool fromCmdLine = false;

    AtomicBool cancel = 0;
    AtomicInt curFile = 0;
    // 0-based page OCR is on, -1 if none
    AtomicInt curPage = -1;

    // the dialog that started it, UI thread only
    struct BatchWnd* wnd = nullptr;

    ~BatchJob() = default;
    Str Own(Str s) {
        own.Append(s);
        return own.At(len(own) - 1);
    }
};

static void PostBatchProgress(BatchJob* job);

static TempStr TodayTemp() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    return fmt("%04d-%02d-%02d", (int)st.wYear, (int)st.wMonth, (int)st.wDay);
}

static Stamp* FindStamp(Str name) {
    if (!gSettings->stamps) {
        return nullptr;
    }
    for (Stamp* st : *gSettings->stamps) {
        if (str::EqI(st->name, name)) {
            return st;
        }
    }
    return nullptr;
}

// where Batch Process looks for <lang>.traineddata: next to the settings, then
// next to the exe, then TESSDATA_PREFIX
static TempStr FindTessdataDirTemp(Str language) {
    TempStr firstLang = str::DupTemp(language);
    int plus = str::IndexOfChar(firstLang, '+');
    if (plus >= 0) {
        firstLang.len = plus;
    }
    TempStr fileName = fmt("%s.traineddata", len(firstLang) > 0 ? firstLang : StrL("eng"));
    StrVec dirs;
    dirs.Append(GetPathInAppDataDirTemp(StrL(kTessdataDirName)));
    dirs.Append(path::JoinTemp(GetSelfExeDirTemp(), StrL(kTessdataDirName)));
    WCHAR envW[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"TESSDATA_PREFIX", envW, dimofi(envW)) > 0) {
        dirs.Append(ToUtf8Temp(envW));
    }
    for (Str dir : dirs) {
        if (file::Exists(path::JoinTemp(dir, fileName))) {
            return str::DupTemp(dir);
        }
    }
    return {};
}

// tesseract opens files with fopen: an 8.3 path survives a Persian user name
static TempStr AsciiPathTemp(Str path) {
    WCHAR buf[MAX_PATH]{};
    DWORD n = GetShortPathNameW(CWStrTemp(ToWStrTemp(path)), buf, dimofi(buf));
    if (n == 0 || n >= dimofi(buf)) {
        return str::DupTemp(path);
    }
    return ToUtf8Temp(buf);
}

// the PDFs in paths, folders searched with their sub-folders
static void CollectPdfs(const StrVec& paths, StrVec& out) {
    for (Str p : paths) {
        if (dir::Exists(p)) {
            DirIter di(p);
            di.recurse = true;
            for (DirIterEntry* de : di) {
                if (str::EndsWithI(de->filePath, StrL(".pdf"))) {
                    out.Append(de->filePath);
                }
            }
            continue;
        }
        if (file::Exists(p)) {
            out.Append(path::NormalizeTemp(p));
        }
    }
}

static bool SamePath(Str a, Str b) {
    if (file::Exists(a) && file::Exists(b)) {
        return path::IsSame(a, b);
    }
    return str::EqI(path::NormalizeTemp(a), path::NormalizeTemp(b));
}

// where file idx's result goes, never one of the inputs or an earlier result
static TempStr BatchDestPathTemp(BatchJob* job, int idx) {
    Str src = job->files[idx];
    TempStr base = path::GetBaseNameTemp(src);
    TempStr stem = path::GetPathNoExtTemp(base);
    TempStr ext = path::GetExtTemp(base);
    TempStr dir = job->useOutDir ? str::DupTemp(job->outDir) : path::GetDirTemp(src);
    Str suffix = job->useOutDir ? Str{} : job->suffix;
    for (int n = 1;; n++) {
        TempStr name = n == 1 ? fmt("%s%s%s", stem, suffix, ext) : fmt("%s%s (%d)%s", stem, suffix, n, ext);
        TempStr dest = path::JoinTemp(dir, name);
        bool taken = false;
        for (Str f : job->files) {
            taken = taken || SamePath(f, dest);
        }
        for (int i = 0; i < idx && !taken; i++) {
            taken = SamePath(job->dests[i], dest);
        }
        if (!taken) {
            return dest;
        }
    }
}

// stamps the copy at dest of the PDF at src
static bool StampFile(BatchJob* job, Str src, Str dest, TempStr* err) {
    if (!file::Copy(dest, src, false)) {
        *err = fmt("can't write '%s'", dest);
        return false;
    }
    EngineBase* engine = CreateEngineMupdfFromFile(dest, FileType::PDF, USER_DEFAULT_SCREEN_DPI, nullptr);
    if (!engine || !EngineSupportsAnnotations(engine)) {
        SafeEngineRelease(&engine);
        *err = str::DupTemp(StrL("can't open the PDF (damaged or password protected?)"));
        return false;
    }
    int nPages = engine->PageCount();
    int first = job->stampPages == StampPages::Last ? nPages : 1;
    int last = job->stampPages == StampPages::First ? 1 : nPages;
    bool ok = true;
    for (int pageNo = first; pageNo <= last && ok; pageNo++) {
        ok = AddStampToPage(engine, &job->stamp, pageNo, job->stampAnchor, kBatchStampMargin, job->stampLocked);
    }
    if (!ok) {
        *err = str::DupTemp(StrL("can't place the stamp (missing image?)"));
    } else if (!EngineMupdfSaveUpdated(engine, {}, {})) {
        *err = str::DupTemp(StrL("can't save"));
        ok = false;
    }
    SafeEngineRelease(&engine);
    return ok;
}

static void OnOcrPage(BatchJob* job, int pageIdx) {
    AtomicIntSet(&job->curPage, pageIdx);
    PostBatchProgress(job);
}

static bool ProcessFile(BatchJob* job, int idx, Str dest, TempStr* err) {
    Str src = job->files[idx];
    switch (job->action) {
        case BatchAction::Stamp:
            return StampFile(job, src, dest, err);
        case BatchAction::Compress:
            return PdfFileCompress(src, dest, job->compress, err);
        case BatchAction::Ocr: {
            PdfOcrArgs args = job->ocr;
            args.cancel = &job->cancel;
            args.onPage = MkFunc1(OnOcrPage, job);
            int nOcr = 0;
            bool ok = PdfFileOcr(src, dest, args, err, &nOcr);
            if (ok && nOcr == 0) {
                logf("Batch OCR: '%s' already has text on every page\n", src);
            }
            return ok;
        }
        default: {
            job->marks.fileName = path::GetBaseNameTemp(src);
            job->marks.batesStart = job->batesNext;
            int nPages = 0;
            bool ok = PdfFileAddPageMarks(src, dest, job->marks, err, &nPages);
            if (ok) {
                job->batesNext += nPages;
            }
            return ok;
        }
    }
}

// processes every file; on the thread, or the main thread for the command line
static void RunBatchJob(BatchJob* job) {
    // fonts like Vazirmatn, also when no document was opened yet
    InstallEmbeddedFontLoader();
    int n = len(job->files);
    for (int i = 0; i < n; i++) {
        ResetTempArena();
        if (AtomicBoolGet(&job->cancel)) {
            break;
        }
        AtomicIntSet(&job->curFile, i);
        AtomicIntSet(&job->curPage, -1);
        PostBatchProgress(job);

        TempStr dest = BatchDestPathTemp(job, i);
        job->dests.SetAt(i, dest);
        TempStr err;
        bool ok = ProcessFile(job, i, dest, &err);
        if (!ok) {
            // a half written result is worse than none
            file::Delete(dest);
            job->errors.SetAt(i, len(err) > 0 ? err : StrL("failed"));
        }
        job->status[i] = ok ? BatchStatus::Done : BatchStatus::Failed;
        ok ? job->nOk++ : job->nFailed++;
        logf("Batch %s: '%s' => '%s' %s\n", SeqStrByIndex(kBatchActionTok, (int)job->action), job->files[i], dest,
             ok ? StrL("ok") : job->errors[i]);
    }
    AtomicIntSet(&job->curFile, n);
}

// Fills job from the BatchProcess settings (and PageMarks, Stamps). On a
// problem the user must fix, returns its description
static TempStr SetupBatchJobTemp(BatchJob* job, const StrVec& files) {
    BatchProcess* bp = &gSettings->batchProcess;
    int actionIdx = SeqStrIndexIS(kBatchActionTok, bp->action);
    job->action = actionIdx < 0 ? BatchAction::Compress : (BatchAction)actionIdx;
    CollectPdfs(files, job->files);
    int n = len(job->files);
    if (n == 0) {
        return str::DupTemp(Tr("No PDF files to process"));
    }
    for (int i = 0; i < n; i++) {
        job->dests.Append({});
        job->errors.Append({});
        VecAppend(job->status, BatchStatus::Pending);
    }

    job->useOutDir = bp->useOutputDir;
    job->outDir = job->Own(bp->outputDir);
    job->suffix = job->Own(bp->outputSuffix);
    if (job->useOutDir) {
        if (str::IsEmptyOrWhiteSpace(job->outDir)) {
            return str::DupTemp(Tr("Choose the output folder"));
        }
        if (!dir::Exists(job->outDir) && !dir::CreateAll(job->outDir)) {
            return fmt(Tr("Can't create folder '%s'").s, job->outDir);
        }
    } else if (len(job->suffix) == 0) {
        return str::DupTemp(Tr("The suffix can't be empty: the originals would be overwritten"));
    }

    switch (job->action) {
        case BatchAction::Stamp: {
            Stamp* st = FindStamp(bp->stamp);
            if (!st) {
                return str::DupTemp(Tr("Choose a stamp (add stamps with Add Stamp...)"));
            }
            job->stamp.name = job->Own(st->name);
            job->stamp.image = job->Own(st->image);
            job->stamp.text = job->Own(st->text);
            job->stamp.width = st->width;
            job->stamp.textSize = st->textSize;
            job->stamp.color = *GetParsedColor(st->color);
            job->stamp.color.s = job->Own(st->color.s);
            job->stampAnchor = MarkAnchorFromPref(bp->stampPosition, PdfMarkAnchor::BottomRight);
            int pagesIdx = SeqStrIndexIS(kStampPagesTok, bp->stampPages);
            job->stampPages = pagesIdx < 0 ? StampPages::First : (StampPages)pagesIdx;
            job->stampLocked = bp->stampLocked;
            break;
        }
        case BatchAction::Compress:
            job->compress.images = bp->compressImages;
            job->compress.imageDpi = limitValue(bp->imageDpi, 36, 1200);
            job->compress.jpegQuality = limitValue(bp->jpegQuality, 10, 100);
            break;
        case BatchAction::Ocr: {
            Str lang = str::IsEmptyOrWhiteSpace(bp->ocrLanguage) ? StrL("eng") : bp->ocrLanguage;
            TempStr dir = FindTessdataDirTemp(lang);
            if (len(dir) == 0) {
                return fmt(Tr("OCR needs %s.traineddata (from github.com/tesseract-ocr/tessdata_fast) in '%s'").s, lang,
                           GetPathInAppDataDirTemp(StrL(kTessdataDirName)));
            }
            job->ocr.language = job->Own(lang);
            job->ocr.dataDir = job->Own(AsciiPathTemp(dir));
            break;
        }
        default: {
            PageMarksMode modes[] = {PageMarksMode::Watermark, PageMarksMode::HeaderFooter, PageMarksMode::PageNumbers,
                                     PageMarksMode::Bates};
            PageMarksMode mode = modes[(int)job->action - (int)BatchAction::Watermark];
            PageMarksFromSettings(mode, job->marks);
            if (len(job->marks.marks) == 0) {
                return str::DupTemp(Tr("Nothing to add: set it up in its dialog in the Document menu first"));
            }
            for (PdfPageMark& m : job->marks.marks) {
                m.text = job->Own(m.text);
                m.imagePath = job->Own(m.imagePath);
                m.fontName = job->Own(m.fontName);
            }
            job->marks.batesPrefix = job->Own(job->marks.batesPrefix);
            job->marks.batesSuffix = job->Own(job->marks.batesSuffix);
            job->marks.date = job->Own(TodayTemp());
            job->batesNext = gSettings->pageMarks.batesStart;
            break;
        }
    }
    return {};
}

// Bates numbering of the next run continues after this one
static void SaveBatesProgress(BatchJob* job) {
    if (job->action != BatchAction::Bates || job->nOk == 0) {
        return;
    }
    gSettings->pageMarks.batesStart = job->batesNext;
}

//--- command line

// -batch <action> [-batch-out <folder>] <files or folders>: the other options
// are the BatchProcess settings. Exit code 0 when every file worked
int RunBatchFromCmdLine(const Flags& flags) {
    BatchProcess* bp = &gSettings->batchProcess;
    if (SeqStrIndexIS(kBatchActionTok, flags.batchAction) < 0) {
        WriteStdoutLn(
            fmt("unknown -batch action '%s', expected one of: stamp watermark header-footer page-numbers "
                "bates compress ocr",
                flags.batchAction));
        return 1;
    }
    // the flags apply to this run only: what is saved stays as it was
    BatchProcess saved = *bp;
    bp->action = flags.batchAction;
    if (len(flags.batchOut) > 0) {
        bp->useOutputDir = true;
        bp->outputDir = path::NormalizeTemp(flags.batchOut);
    }

    auto* job = new BatchJob();
    job->fromCmdLine = true;
    TempStr problem = SetupBatchJobTemp(job, flags.fileNames);
    *bp = saved;
    if (len(problem) > 0) {
        WriteStdoutLn(problem);
        delete job;
        return 1;
    }
    RunBatchJob(job);
    for (int i = 0; i < len(job->files); i++) {
        if (job->status[i] == BatchStatus::Done) {
            WriteStdoutLn(fmt("ok: %s => %s", job->files[i], job->dests[i]));
        } else {
            WriteStdoutLn(fmt("error: %s: %s", job->files[i], job->errors[i]));
        }
    }
    SaveBatesProgress(job);
    if (job->action == BatchAction::Bates && HasPermission(Perm::SavePreferences)) {
        SaveSettingsNow();
    }
    int res = job->nFailed > 0 ? 1 : 0;
    delete job;
    return res;
}

//--- the dialog

constexpr int kBatchDlgDx = 560;
constexpr int kBatchListLines = 8;
constexpr int kBatchNumChars = 6;
constexpr int kBatchTextChars = 30;
constexpr int kBatchMaxErrorsShown = 20;

struct BatchFilesModel : ListBoxModel {
    StrVec paths;
    StrVec meta;
    int ItemsCount() override { return len(paths); }
    Str Item(int i) override { return path::GetBaseNameTemp(paths[i]); }
};

struct BatchWnd : WindowBase {
    MainWindow* win = nullptr;
    BatchJob* job = nullptr;
    bool closeWhenDone = false;

    VirtListBox* list = nullptr;
    // owned by list
    BatchFilesModel* model = nullptr;
    DropDown* ddAction = nullptr;
    // the rows of each action, only the current one shown
    ILayout* actionRows[(int)BatchAction::Ocr + 1]{};
    DropDown* ddStamp = nullptr;
    DropDown* ddStampPos = nullptr;
    DropDown* ddStampPages = nullptr;
    Checkbox* chkLocked = nullptr;
    Edit* editBatesStart = nullptr;
    Checkbox* chkImages = nullptr;
    Edit* editDpi = nullptr;
    Edit* editQuality = nullptr;
    Edit* editLang = nullptr;
    Checkbox* radioDir = nullptr;
    Checkbox* radioSuffix = nullptr;
    Edit* editDir = nullptr;
    Edit* editSuffix = nullptr;
    Progress* progress = nullptr;
    VirtText* status = nullptr;
    VirtButton* btnClose = nullptr;
    VirtButton* btnRun = nullptr;
    VirtButton* btnOpenFolder = nullptr;

    bool Create(MainWindow* win);
    void LoadFromPrefs();
    void SaveToPrefs();
    void ShowActionRows();
    void AddPaths(const StrVec& paths);
    void SetStatus(Str s);
    void OnAddFiles(VirtMouseEvent* ev);
    void OnAddFolder(VirtMouseEvent* ev);
    void OnRemove(VirtMouseEvent* ev);
    void OnBrowseDir(VirtMouseEvent* ev);
    void OnOpenFolder(VirtMouseEvent* ev);
    void OnClose(VirtMouseEvent* ev = nullptr);
    void OnRun(VirtMouseEvent* ev = nullptr);
    void OnProgress();
    void OnJobDone();
};

static BatchWnd* gBatchWnd = nullptr;

static void ClearBatchWnd() {
    gBatchWnd = nullptr;
}

static int EditIntValue(Edit* e, int def) {
    TempStr s = e->GetTextTemp();
    str::TrimWSInPlace(s, str::TrimOpt::Both);
    if (len(s) == 0) {
        return def;
    }
    return ParseInt(s);
}

// shows or collapses a layout and the controls in it
static void SetLayoutShown(ILayout* l, bool show) {
    if (!l) {
        return;
    }
    l->SetVisibility(show ? Visibility::Visible : Visibility::Collapse);
    Vec<ILayout*> todo;
    VecAppend(todo, l);
    while (len(todo) > 0) {
        ILayout* cur = VecPop(todo);
        if (ControlBase* c = cur->AsControl()) {
            c->SetIsVisible(show);
        }
        if (VirtCtrl* v = cur->AsVirtCtrl()) {
            v->SetIsVisible(show);
        }
        for (int i = 0; i < cur->LayoutChildCount(); i++) {
            VecAppend(todo, cur->LayoutChildAt(i));
        }
    }
}

static void SelectTok(DropDown* d, SeqStrings tokens, Str value, int def) {
    int idx = SeqStrIndexIS(tokens, value);
    CbSetCurrentSelection(d, idx < 0 ? def : idx);
}

static void ReadTok(DropDown* d, SeqStrings tokens, Str* dst) {
    int idx = CbGetCurrentSelection(d);
    if (idx >= 0) {
        str::ReplaceWithCopy(dst, SeqStrByIndex(tokens, idx));
    }
}

void BatchWnd::LoadFromPrefs() {
    BatchProcess* bp = &gSettings->batchProcess;
    SelectTok(ddAction, kBatchActionTok, bp->action, (int)BatchAction::Compress);

    StrVec stamps;
    int stampIdx = 0;
    if (gSettings->stamps) {
        for (Stamp* st : *gSettings->stamps) {
            if (str::EqI(st->name, bp->stamp)) {
                stampIdx = len(stamps);
            }
            stamps.Append(st->name);
        }
    }
    ddStamp->SetItems(stamps);
    CbSetCurrentSelection(ddStamp, len(stamps) > 0 ? stampIdx : -1);
    SelectTok(ddStampPos, kMarkPositionTok, bp->stampPosition, (int)PdfMarkAnchor::BottomRight);
    SelectTok(ddStampPages, kStampPagesTok, bp->stampPages, 0);
    chkLocked->SetIsChecked(bp->stampLocked);
    editBatesStart->SetText(fmt("%d", gSettings->pageMarks.batesStart));
    chkImages->SetIsChecked(bp->compressImages);
    editDpi->SetText(fmt("%d", bp->imageDpi));
    editQuality->SetText(fmt("%d", bp->jpegQuality));
    editLang->SetText(bp->ocrLanguage);
    radioDir->SetIsChecked(bp->useOutputDir);
    radioSuffix->SetIsChecked(!bp->useOutputDir);
    editDir->SetText(bp->outputDir);
    editSuffix->SetText(bp->outputSuffix);
}

void BatchWnd::SaveToPrefs() {
    BatchProcess* bp = &gSettings->batchProcess;
    ReadTok(ddAction, kBatchActionTok, &bp->action);
    int stampIdx = CbGetCurrentSelection(ddStamp);
    if (stampIdx >= 0 && gSettings->stamps && stampIdx < len(*gSettings->stamps)) {
        str::ReplaceWithCopy(&bp->stamp, (*gSettings->stamps)[stampIdx]->name);
    }
    ReadTok(ddStampPos, kMarkPositionTok, &bp->stampPosition);
    ReadTok(ddStampPages, kStampPagesTok, &bp->stampPages);
    bp->stampLocked = chkLocked->IsChecked();
    gSettings->pageMarks.batesStart = std::max(EditIntValue(editBatesStart, gSettings->pageMarks.batesStart), 0);
    bp->compressImages = chkImages->IsChecked();
    bp->imageDpi = limitValue(EditIntValue(editDpi, bp->imageDpi), 36, 1200);
    bp->jpegQuality = limitValue(EditIntValue(editQuality, bp->jpegQuality), 10, 100);
    TempStr lang = editLang->GetTextTemp();
    str::TrimWSInPlace(lang, str::TrimOpt::Both);
    str::ReplaceWithCopy(&bp->ocrLanguage, lang);
    bp->useOutputDir = radioDir->IsChecked();
    str::ReplaceWithCopy(&bp->outputDir, editDir->GetTextTemp());
    str::ReplaceWithCopy(&bp->outputSuffix, editSuffix->GetTextTemp());
    if (HasPermission(Perm::SavePreferences)) {
        ScheduleSaveSettings();
    }
}

void BatchWnd::ShowActionRows() {
    int cur = CbGetCurrentSelection(ddAction);
    for (int i = 0; i < dimofi(actionRows); i++) {
        SetLayoutShown(actionRows[i], i == cur);
    }
    LayoutAndSizeToContent(layout, DpiScale(kBatchDlgDx), 0, hwnd);
    DoLayout(HwndClientRect(hwnd).Size());
    HwndInvalidate(hwnd, true);
}

void BatchWnd::AddPaths(const StrVec& paths) {
    StrVec pdfs;
    CollectPdfs(paths, pdfs);
    for (Str p : pdfs) {
        bool dup = false;
        for (Str have : model->paths) {
            dup = dup || str::EqI(have, p);
        }
        if (!dup) {
            model->paths.Append(p);
            // the folder's own name: the list is narrow
            model->meta.Append(path::GetBaseNameTemp(path::GetDirTemp(p)));
        }
    }
    list->SetModel(model);
    SetStatus(fmt(Tr("%d files").s, len(model->paths)));
}

void BatchWnd::SetStatus(Str s) {
    status->SetText(s);
    DoLayout();
    HwndInvalidate(hwnd, true);
}

void BatchWnd::OnAddFiles(VirtMouseEvent*) {
    // a multi-select buffer: the folder, then the file names, then an empty string
    constexpr int kBufSize = 64 * 1024;
    Vec<WCHAR> buf;
    VecAppendBlanks(buf, kBufSize);
    OPENFILENAME ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFile = buf.els;
    ofn.nMaxFile = kBufSize;
    ofn.lpstrFilter = L"PDF documents\0*.pdf\0";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    if (!GetOpenFileNameW(&ofn)) {
        return;
    }
    StrVec paths;
    WCHAR* first = buf.els;
    WCHAR* name = first + wcslen(first) + 1;
    if (*name == 0) {
        // one file: the buffer is its full path
        paths.Append(ToUtf8Temp(first));
    }
    for (; *name; name += wcslen(name) + 1) {
        paths.Append(path::JoinTemp(ToUtf8Temp(first), ToUtf8Temp(name)));
    }
    AddPaths(paths);
}

// a folder from the shell's picker, empty if cancelled
static TempStr PickFolderTemp(HWND hwnd, Str title) {
    AutoReleaseComPtr<IFileOpenDialog> dlg;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg));
    if (FAILED(hr) || !dlg) {
        return {};
    }
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dlg->SetTitle(CWStrTemp(ToWStrTemp(title)));
    if (FAILED(dlg->Show(hwnd))) {
        return {};
    }
    AutoReleaseComPtr<IShellItem> result;
    PWSTR pathW = nullptr;
    if (FAILED(dlg->GetResult(&result)) || !result || FAILED(result->GetDisplayName(SIGDN_FILESYSPATH, &pathW))) {
        return {};
    }
    TempStr res = ToUtf8Temp(pathW);
    CoTaskMemFree(pathW);
    return res;
}

void BatchWnd::OnAddFolder(VirtMouseEvent*) {
    TempStr dir = PickFolderTemp(hwnd, Tr("Add the PDFs in folder"));
    if (len(dir) == 0) {
        return;
    }
    StrVec paths;
    paths.Append(dir);
    AddPaths(paths);
}

void BatchWnd::OnRemove(VirtMouseEvent*) {
    Vec<int> sel;
    list->GetSelectedIndices(sel);
    for (int i = len(sel) - 1; i >= 0; i--) {
        model->paths.RemoveAt(sel[i]);
        model->meta.RemoveAt(sel[i]);
    }
    list->SetCurrentSelection(-1);
    list->SetModel(model);
    SetStatus(fmt(Tr("%d files").s, len(model->paths)));
}

void BatchWnd::OnBrowseDir(VirtMouseEvent*) {
    TempStr dir = PickFolderTemp(hwnd, Tr("Save results in folder"));
    if (len(dir) == 0) {
        return;
    }
    editDir->SetText(dir);
    radioDir->SetIsChecked(true);
    radioSuffix->SetIsChecked(false);
}

void BatchWnd::OnOpenFolder(VirtMouseEvent*) {
    BatchProcess* bp = &gSettings->batchProcess;
    TempStr dir = bp->useOutputDir ? str::DupTemp(bp->outputDir) : TempStr{};
    if (len(dir) == 0 && len(model->paths) > 0) {
        dir = path::GetDirTemp(model->paths[0]);
    }
    if (len(dir) > 0) {
        ShellExecuteW(hwnd, L"open", CWStrTemp(ToWStrTemp(dir)), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void BatchWnd::OnClose(VirtMouseEvent*) {
    // the thread uses the job: stop it, close when it says it's done
    if (job) {
        AtomicBoolSet(&job->cancel, true);
        closeWhenDone = true;
        SetStatus(Tr("Cancelling..."));
        return;
    }
    ScheduleDelete();
}

static void OnBatchDonePosted(BatchJob* job) {
    if (job->wnd) {
        job->wnd->OnJobDone();
    }
    delete job;
}

static void BatchThread(BatchJob* job) {
    RunBatchJob(job);
    uitask::Post(MkFunc0(OnBatchDonePosted, job), "BatchDone");
    AtomicIntDec(&gDangerousThreadCount);
}

void BatchWnd::OnRun(VirtMouseEvent*) {
    if (job) {
        return;
    }
    SaveToPrefs();
    auto* j = new BatchJob();
    TempStr problem = SetupBatchJobTemp(j, model->paths);
    if (len(problem) > 0) {
        delete j;
        SetStatus(problem);
        return;
    }
    // the list shows what the job does, folders expanded
    model->paths.Reset();
    model->meta.Reset();
    for (Str f : j->files) {
        model->paths.Append(f);
        model->meta.Append({});
    }
    list->SetModel(model);

    j->wnd = this;
    job = j;
    progress->SetMax(len(j->files));
    progress->SetCurrent(0);
    SetDlgButtonEnabled(btnRun, DlgButtonStyle::Filled, false);
    btnClose->SetText(Tr("Cancel"));
    AtomicIntInc(&gDangerousThreadCount);
    ThreadHandle th = StartThread(MkFunc0(BatchThread, j), StrL("BatchProcess"));
    if (!th) {
        AtomicIntDec(&gDangerousThreadCount);
        job = nullptr;
        delete j;
        SetDlgButtonEnabled(btnRun, DlgButtonStyle::Filled, true);
        SetStatus(StrL("can't start a thread"));
        return;
    }
    SafeCloseThreadHandle(&th);
}

static void OnBatchProgressPosted(BatchJob* job) {
    if (job->wnd) {
        job->wnd->OnProgress();
    }
}

// many posts can be queued, but the job outlives them: it is freed by the
// last post, after RunBatchJob returns
static void PostBatchProgress(BatchJob* job) {
    if (job->fromCmdLine) {
        return;
    }
    uitask::Post(MkFunc0(OnBatchProgressPosted, job), "BatchProgress");
}

void BatchWnd::OnProgress() {
    if (!job || closeWhenDone) {
        return;
    }
    int i = AtomicIntGet(&job->curFile);
    int n = len(job->files);
    if (i >= n) {
        return;
    }
    progress->SetCurrent(i);
    for (int k = 0; k < i; k++) {
        if (len(model->meta[k]) == 0) {
            Str m = job->status[k] == BatchStatus::Done ? Tr("done") : Tr("error");
            model->meta.SetAt(k, m);
        }
    }
    list->Invalidate();
    TempStr name = path::GetBaseNameTemp(job->files[i]);
    int page = AtomicIntGet(&job->curPage);
    TempStr s = fmt("%d / %d: %s", i + 1, n, name);
    if (page >= 0) {
        s = fmt(Tr("%d / %d: %s, page %d").s, i + 1, n, name, page + 1);
    }
    SetStatus(s);
}

void BatchWnd::OnJobDone() {
    BatchJob* j = job;
    job = nullptr;
    j->wnd = nullptr;
    SaveBatesProgress(j);
    if (j->action == BatchAction::Bates && j->nOk > 0) {
        editBatesStart->SetText(fmt("%d", j->batesNext));
        if (HasPermission(Perm::SavePreferences)) {
            ScheduleSaveSettings();
        }
    }
    if (closeWhenDone) {
        ScheduleDelete();
        return;
    }

    str::Builder errs;
    int nErrs = 0;
    for (int i = 0; i < len(j->files); i++) {
        if (j->status[i] == BatchStatus::Done) {
            model->meta.SetAt(i, Tr("done"));
            continue;
        }
        if (j->status[i] == BatchStatus::Pending) {
            model->meta.SetAt(i, Tr("cancelled"));
            continue;
        }
        model->meta.SetAt(i, fmt("%s: %s", Tr("error"), j->errors[i]));
        if (nErrs++ < kBatchMaxErrorsShown) {
            errs.Append(fmt("%s: %s\n", path::GetBaseNameTemp(j->files[i]), j->errors[i]));
        }
    }
    list->Invalidate();
    progress->SetCurrent(len(j->files));
    TempStr s = fmt(Tr("Done: %d succeeded, %d failed").s, j->nOk, j->nFailed);
    if (AtomicBoolGet(&j->cancel)) {
        s = fmt(Tr("Cancelled: %d succeeded, %d failed").s, j->nOk, j->nFailed);
    }
    SetStatus(s);
    SetDlgButtonEnabled(btnRun, DlgButtonStyle::Filled, true);
    btnClose->SetText(Tr("Close"));
    SetLayoutShown(btnOpenFolder, j->nOk > 0);
    DoLayout();
    if (nErrs > 0) {
        MessageBoxW(hwnd, CWStrTemp(ToWStrTemp(ToStr(errs))), CWStrTemp(ToWStrTemp(Tr("Batch Process errors"))),
                    MB_OK | MB_ICONWARNING | (IsUIRtl() ? MB_RTLREADING | MB_RIGHT : 0));
    }
}

static void OnBatchClose(WindowBase::CloseEvent*) {
    if (gBatchWnd) {
        gBatchWnd->OnClose();
    }
}

// e.g. its owner, the main window, closed: a running job carries on alone
static void OnBatchDestroy(WindowBase::DestroyEvent*) {
    BatchWnd* w = gBatchWnd;
    if (!w) {
        return;
    }
    if (w->job) {
        AtomicBoolSet(&w->job->cancel, true);
        w->job->wnd = nullptr;
        w->job = nullptr;
    }
    w->ScheduleDelete();
}

static void DrawBatchItem(BatchWnd* w, VirtListBox::DrawItemEvent* ev) {
    int i = ev->itemIndex;
    if (i < 0 || i >= len(w->model->paths)) {
        return;
    }
    DrawDlgListItem(ev->listBox, ev->gfx, ev->itemRect, ev->selected, path::GetBaseNameTemp(w->model->paths[i]),
                    w->model->meta[i]);
}

bool BatchWnd::Create(MainWindow* mainWin) {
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
        args.title = Tr("Batch Process");
        args.visible = false;
        args.style = WS_POPUPWINDOW | WS_CAPTION | WS_MINIMIZEBOX;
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
    auto addRow = [&](VBox* box, Str label, ILayout* ctrl, int flex) {
        HBox* row = NewDlgFieldRow();
        VirtText* t = NewDlgLabel(label, fontText, colMuted, kToolDlgRowDy);
        VecAppend(labels, t);
        row->AddChild(t);
        row->AddChild(ctrl, flex);
        box->AddChild(row);
    };
    auto addEdit = [&](VBox* box, Str label, int nChars) {
        Edit* e = NewDlgEdit(hwnd, fontText, {}, nChars);
        addRow(box, label, NewDlgUnderlined(e), nChars >= kBatchTextChars ? 1 : 0);
        return e;
    };
    auto addNote = [&](VBox* box, Str s) { box->AddChild(NewDlgLabel(s, fontMeta, colMuted, kToolDlgRowDy)); };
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
    auto addButton = [&](HBox* row, Str text) {
        auto* b = NewDlgButton(hwnd, text, fontText, DlgButtonStyle::Ghost, false);
        row->AddChild(b);
        return b;
    };

    auto* vbox = new VBox();
    vbox->alignCross = CrossAxisAlign::Stretch;

    // the files
    list = NewDlgList(GetDpi(), fontText);
    list->multiSelect = true;
    list->idealSizeLines = kBatchListLines;
    list->idealSizeDx = DpiScale(kBatchDlgDx - (2 * kToolDlgPadDx));
    list->onDrawItem = MkFunc1(DrawBatchItem, this);
    model = new BatchFilesModel();
    list->SetModel(model);
    vbox->AddChild(NewDlgListBox(list));
    {
        HBox* row = NewDlgRow();
        VirtButton* b = addButton(row, Tr("Add Files..."));
        b->onClick = MkMethod1<BatchWnd, VirtMouseEvent*, &BatchWnd::OnAddFiles>(this);
        b = addButton(row, Tr("Add Folder..."));
        b->onClick = MkMethod1<BatchWnd, VirtMouseEvent*, &BatchWnd::OnAddFolder>(this);
        b = addButton(row, Tr("Remove"));
        b->onClick = MkMethod1<BatchWnd, VirtMouseEvent*, &BatchWnd::OnRemove>(this);
        vbox->AddChild(new Padding(row, DpiScaledInsets(0, kToolDlgPadDx)));
    }
    vbox->AddChild(new VirtLine());

    // the action and its rows
    VBox* main = newSection();
    ddAction = makeDropDown(kBatchActionNames, dimofi(kBatchActionNames));
    ddAction->onSelectionChanged = MkMethod0<BatchWnd, &BatchWnd::ShowActionRows>(this);
    addRow(main, Tr("Action:"), ddAction, 1);
    for (int i = 0; i < dimofi(actionRows); i++) {
        VBox* box = newSection();
        actionRows[i] = box;
        main->AddChild(box);
        switch ((BatchAction)i) {
            case BatchAction::Stamp: {
                ddStamp = new DropDown();
                DropDown::CreateArgs args;
                args.parent = hwnd;
                args.font = fontText;
                args.isRtl = isRtl;
                ddStamp->Create(args);
                addRow(box, Tr("Stamp:"), ddStamp, 1);
                ddStampPos = makeDropDown(kMarkPositionNames, kMarkPositionCount);
                addRow(box, Tr("Position:"), ddStampPos, 1);
                ddStampPages = makeDropDown(kStampPagesNames, dimofi(kStampPagesNames));
                addRow(box, Tr("Pages:"), ddStampPages, 1);
                chkLocked =
                    NewDlgCheckbox(hwnd, Tr("Lock stamps (can't be moved, edited or deleted)"), fontText, false);
                addRow(box, {}, chkLocked, 1);
                break;
            }
            case BatchAction::Watermark:
                addNote(box, Tr("Uses the last values of Add Watermark... (Document menu)"));
                break;
            case BatchAction::HeaderFooter:
                addNote(box, Tr("Uses the last values of Add Header and Footer... (Document menu)"));
                break;
            case BatchAction::PageNumbers:
                addNote(box, Tr("Uses the last values of Add Page Numbers... (Document menu)"));
                break;
            case BatchAction::Bates:
                editBatesStart = addEdit(box, Tr("Start at:"), kBatchNumChars);
                addNote(box, Tr("Numbers continue from file to file. Other values: Add Bates Numbering..."));
                break;
            case BatchAction::Compress:
                chkImages = NewDlgCheckbox(hwnd, Tr("Downsample and re-encode images"), fontText, true);
                addRow(box, {}, chkImages, 1);
                editDpi = addEdit(box, Tr("Image resolution (DPI):"), kBatchNumChars);
                editQuality = addEdit(box, Tr("JPEG quality (10-100):"), kBatchNumChars);
                break;
            case BatchAction::Ocr:
                editLang = addEdit(box, Tr("Languages:"), kBatchTextChars);
                addNote(box, fmt(Tr("e.g. fas+eng. Needs <lang>.traineddata in %s").s,
                                 GetPathInAppDataDirTemp(StrL(kTessdataDirName))));
                break;
        }
    }
    vbox->AddChild(NewDlgSection(main));
    vbox->AddChild(new VirtLine());

    // the output
    VBox* out = newSection();
    {
        HBox* row = NewDlgRow();
        radioDir = NewDlgRadio(hwnd, Tr("Save in folder:"), fontText, false, true);
        row->AddChild(radioDir);
        editDir = NewDlgEdit(hwnd, fontText, {}, kBatchTextChars);
        row->AddChild(NewDlgUnderlined(editDir), 1);
        VirtButton* b = addButton(row, Tr("Browse..."));
        b->onClick = MkMethod1<BatchWnd, VirtMouseEvent*, &BatchWnd::OnBrowseDir>(this);
        out->AddChild(row);
    }
    {
        HBox* row = NewDlgRow();
        radioSuffix = NewDlgRadio(hwnd, Tr("Save next to each file, adding to its name:"), fontText, true, false);
        row->AddChild(radioSuffix);
        editSuffix = NewDlgEdit(hwnd, fontText, {}, kBatchNumChars * 2);
        row->AddChild(NewDlgUnderlined(editSuffix), 1);
        out->AddChild(row);
    }
    {
        HBox* row = NewDlgRow();
        Progress::CreateArgs args;
        args.parent = hwnd;
        args.isRtl = isRtl;
        progress = new Progress();
        progress->Create(args);
        progress->idealDx = DpiScale(kBatchDlgDx / 4);
        progress->idealDy = DpiScale(kToolDlgRowDy / 2);
        row->AddChild(progress);
        status = NewDlgLabel({}, fontText, colMuted, kToolDlgRowDy);
        status->ellipsis = true;
        row->AddChild(status, 1);
        out->AddChild(row);
    }
    vbox->AddChild(NewDlgSection(out));
    AlignDlgLabels(labels);

    btnOpenFolder = NewDlgButton(hwnd, Tr("Open Folder"), fontText, DlgButtonStyle::Ghost, false);
    btnOpenFolder->onClick = MkMethod1<BatchWnd, VirtMouseEvent*, &BatchWnd::OnOpenFolder>(this);
    btnClose = NewDlgButton(hwnd, Tr("Close"), fontText, DlgButtonStyle::Outline, false);
    btnClose->onClick = MkMethod1<BatchWnd, VirtMouseEvent*, &BatchWnd::OnClose>(this);
    btnRun = NewDlgButton(hwnd, Tr("Run"), fontText, DlgButtonStyle::Filled, true);
    btnRun->onClick = MkMethod1<BatchWnd, VirtMouseEvent*, &BatchWnd::OnRun>(this);
    vbox->AddChild(NewDlgFooter(btnClose, btnRun, btnOpenFolder));
    layout = vbox;

    LoadFromPrefs();
    SetLayoutShown(btnOpenFolder, false);
    UpdateTheme();
    ShowActionRows();
    HwndCenterDialog(hwnd, win ? win->hwndFrame : nullptr);

    // starts with the PDFs open in the window
    StrVec paths;
    Vec<WindowTab*> tabs = win ? win->Tabs() : Vec<WindowTab*>{};
    for (WindowTab* tab : tabs) {
        if (tab && str::EndsWithI(tab->filePath, StrL(".pdf"))) {
            paths.Append(tab->filePath);
        }
    }
    AddPaths(paths);
    SetIsVisible(true);
    return true;
}

void ShowBatchProcessDialog(MainWindow* win) {
    if (gBatchWnd) {
        HwndSetFocus(gBatchWnd->hwnd);
        return;
    }
    if (!CanAccessDisk()) {
        return;
    }
    auto* wnd = new BatchWnd();
    wnd->closeOnEsc = true;
    wnd->onBeforeDelete = MkFunc0Void(ClearBatchWnd);
    wnd->onClose = MkFunc1Void<WindowBase::CloseEvent*>(OnBatchClose);
    wnd->onDestroy = MkFunc1Void<WindowBase::DestroyEvent*>(OnBatchDestroy);
    wnd->SetFont(GetAppFont());
    if (!wnd->Create(win)) {
        delete wnd;
        return;
    }
    gBatchWnd = wnd;
}
