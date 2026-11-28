/* Copyright 2022 the SumatraPDF project authors (see AUTHORS file).
   License: GPLv3 */

enum class FileType : u8;
struct Annotation;
enum class AnnotationType;
struct PasswordUI;
struct FileArgs;
struct AnnotCreateArgs;
struct PropValue;
struct djvu_text_zone;

bool IsEngineDjVuSupportedFileType(FileType kind);
EngineBase* CreateEngineDjvuDecFromFile(Str path);
EngineBase* CreateEngineDjvuDecFromData(Str data);
PageText DjvuZonesToPageText(djvu_text_zone* root, float dpiF);
extern bool gMemoryMapLargeFiles;

EngineBase* CreateEngineEpubFromFile(Str fileName);
EngineBase* CreateEngineEpubFromData(Str data);
EngineBase* CreateEngineFb2FromFile(Str fileName);
EngineBase* CreateEngineFb2FromData(Str data);
EngineBase* CreateEngineMobiFromFile(Str fileName);
EngineBase* CreateEngineMobiFromData(Str data);
Str ExtractPdfFromPrintReplicaFile(Str path);
Str ExtractPdfFromPrintReplicaData(Str data);
EngineBase* CreateEnginePdbFromFile(Str fileName);
EngineBase* CreateEngineChmFromFile(Str fileName);
EngineBase* CreateEngineHtmlFromFile(Str fileName);

void SetDefaultEbookFont(Str name, float size);
void SetDefaultChmFont(Str name);
// Reject characters that would break out of a quoted CSS font-family value.
inline bool IsSafeEbookFontName(Str name) {
    if (len(name) == 0) {
        return false;
    }
    for (int i = 0; i < len(name); i++) {
        unsigned char c = (unsigned char)name.s[i];
        if (c < 32 || c == '"' || c == '\'' || c == ';' || c == '{' || c == '}' || c == '\\') {
            return false;
        }
    }
    return true;
}
// Drop one matching pair of wrapping ' or " quotes, then check IsSafeEbookFontName.
inline Str EbookFontNameFromSetting(Str name) {
    int n = len(name);
    if (n >= 2) {
        char q = name.s[0];
        if ((q == '"' || q == '\'') && name.s[n - 1] == q) {
            name = Str(name.s + 1, n - 2);
        }
    }
    if (!IsSafeEbookFontName(name)) {
        return {};
    }
    return name;
}
void EngineEbookCleanup();

// the ebook font this reflowable document asked for and we couldn't load, so
// the text came out in the default font; null if that didn't happen (#4600)
Str EngineEbookFontUnavailable(EngineBase* engine);

// the user CSS generated from ebook settings (font family + line height), so
// the Ebook Settings dialog can show exactly what the engine will apply
TempStr EbookGeneratedCssTemp(Str fontName, const Vec<float>* margin, float lineSpacing, int displayDPI);

/* EngineImages.cpp */

// how many leading bytes of an image file are enough, in practice, to parse the
// image size out of its header (JPEG SOF can sit past EXIF / ICC segments)
constexpr int kImageSizeFromDataPartialSize = 64 * 1024;

bool IsEngineImageSupportedFileType(FileType);
EngineBase* CreateEngineImageFromFile(Str path);
EngineBase* CreateEngineImageFromData(Str data);

bool IsEngineImageDirSupportedFile(Str fileName, bool sniff = false);
EngineBase* CreateEngineImageDirFromFile(Str fileName);

bool IsEngineCbxSupportedFileType(FileType kind);
EngineBase* CreateEngineCbxFromFile(Str path, PasswordUI* pwdUI = nullptr, FileType hintType = FileType::Unknown,
                                    Str realPath = {});
EngineBase* CreateEngineCbxFromData(Str data);
bool EngineCbxHasComicInfoToc(EngineBase*);

bool IsEngineImages(EngineBase*);
void EngineImagesGetImageProperties(EngineBase*, int pageNo, Vec<PropValue>& propsOut);
bool EngineImagesGetPageFileInfo(EngineBase*, int pageNo, TempStr* nameOut, i64* sizeOut);
// Non-owning raw image bytes for a page (valid until engine is destroyed). Empty if
// not an image-collection engine or the page has no extractable file data.
Str EngineImagesGetImageData(EngineBase*, int pageNo);

/* EngineMupdf.cpp */

using ShowErrorCb = Func1<Str>;

bool IsEngineMupdfSupportedFileType(FileType);
int EngineMupdfCount();
EngineBase* CreateEngineMupdfFromFile(Str path, FileType kind, int displayDPI, PasswordUI* pwdUI = nullptr);
EngineBase* CreateEngineMupdfFromData(Str data, Str nameHint, PasswordUI* pwdUI);
Str LoadEmbeddedPDFFile(Str path);
TempStr ParseEmbeddedStreamNumber(Str path, int* streamNoOut);
Annotation* EngineMupdfCreateAnnotation(EngineBase*, int pageNo, PointF pos, AnnotCreateArgs* args);
struct MeasureScale;
bool EngineMupdfPageMeasureScale(EngineBase*, int pageNo, PointF pt, MeasureScale& out);
void EngineMupdfGetAnnotations(EngineBase*, Vec<Annotation*>&);
void EngineMupdfGetLoadedAnnotations(EngineBase*, Vec<Annotation*>&);
bool EngineMupdfTryGetLoadedAnnotations(EngineBase*, Vec<Annotation*>&);
bool EngineMupdfAnnotsLoadDone(EngineBase*);
void EngineMupdfStartLoadAllAnnotations(EngineBase*, const Vec<int>& firstPages, const Func0& onProgress);
void EngineMupdfLoadAnnotsForPage(EngineBase*, int pageNo);
void EngineMupdfCancelLoadAllAnnotations(EngineBase*);
bool EngineMupdfHasUnsavedAnnotations(EngineBase*);
bool EngineMupdfHasRedactMarks(EngineBase*);
bool EngineMupdfHasRedactMarksNoWait(EngineBase*);
bool EngineMupdfHasUserRedactMarks(EngineBase*);
bool EngineMupdfApplyRedactions(EngineBase*, Vec<Annotation*>& deletedOut);

// page marks (watermark, header / footer, page number, Bates number), written
// into the page content. Anchors are in reading order, 3 per row
enum class PdfMarkAnchor {
    TopLeft,
    Top,
    TopRight,
    Left,
    Center,
    Right,
    BottomLeft,
    Bottom,
    BottomRight,
};
enum class PdfMarkLayer {
    Over,
    Behind,
};
struct PdfPageMark {
    // with {page}, {pages}, {bates}, {date}, {file}; ignored if imagePath is set
    Str text;
    Str imagePath;
    Str fontName;
    float fontSize = 12;
    float rgb[3]{};
    float opacity = 1;
    // degrees counter-clockwise, about the mark's center
    float rotation = 0;
    // image width as a fraction of the page width
    float imageScale = 0.5f;
    PdfMarkAnchor anchor = PdfMarkAnchor::Center;
    // distance from the page edges, in points
    float margin = 36;
    PdfMarkLayer layer = PdfMarkLayer::Over;
};
struct PdfPageMarks {
    Vec<PdfPageMark> marks;
    // 1-based, all if empty
    Vec<int> pages;
    // {page} on the first marked page
    int pageNumberStart = 1;
    // {bates} on the first marked page is batesPrefix + batesStart (batesDigits wide) + batesSuffix
    Str batesPrefix;
    Str batesSuffix;
    int batesStart = 1;
    int batesDigits = 6;
    Str date;
    Str fileName;
};
bool EngineMupdfAddPageMarks(EngineBase*, const PdfPageMarks& marks, TempStr* errOut);
bool PdfFileAddPageMarks(Str srcPath, Str destPath, const PdfPageMarks& marks, TempStr* errOut,
                         int* nPagesOut = nullptr);

// batch tools: read srcPath, write destPath (not srcPath)
struct PdfCompressArgs {
    // downsample and re-encode lossy images
    bool images = true;
    int imageDpi = 150;
    int jpegQuality = 75;
};
bool PdfFileCompress(Str srcPath, Str destPath, const PdfCompressArgs& args, TempStr* errOut);

struct PdfOcrArgs {
    // tesseract languages, e.g. "fas+eng"
    Str language;
    // folder with <lang>.traineddata; an ASCII path (tesseract uses fopen)
    Str dataDir;
    int dpi = 300;
    // pages that already have text are left alone
    bool skipPagesWithText = true;
    AtomicBool* cancel = nullptr;
    // gets the 0-based page about to be recognized
    Func1<int> onPage;
};
bool PdfFileOcr(Str srcPath, Str destPath, const PdfOcrArgs& args, TempStr* errOut, int* nOcrPagesOut);

void EngineMupdfBeginOperation(EngineBase*, const char* name);
void EngineMupdfEndOperation(EngineBase*);
bool EngineMupdfCanUndo(EngineBase*);
bool EngineMupdfCanRedo(EngineBase*);
bool EngineMupdfCanUndoNoWait(EngineBase*);
bool EngineMupdfCanRedoNoWait(EngineBase*);
bool EngineMupdfUndo(EngineBase*, Vec<Annotation*>& removedOut);
bool EngineMupdfRedo(EngineBase*, Vec<Annotation*>& removedOut);
void EngineMupdfRefreshModifiedState(EngineBase*);
// a PDF EngineMupdfMergePdfs() reads pages from
struct PdfMergeSource {
    Str path;
    Str password;
};
// page pageNo (1-based) of source src
struct PdfMergePage {
    int src = 0;
    int pageNo = 0;
    // degrees clockwise, on top of the page's own /Rotate
    int rotation = 0;
};
bool EngineMupdfMergePdfs(const Vec<PdfMergeSource>& srcs, const Vec<PdfMergePage>& pages, Str destPath);

// page structure edits, applied to a copy of the document in memory
enum class PdfPageEditKind {
    Rotate,
    Crop,
    Uncrop,
    InsertBlank,
    InsertFile,
};
struct PdfPageEdit {
    PdfPageEditKind kind = PdfPageEditKind::Rotate;
    // Rotate / Crop / Uncrop: 1-based pages
    Vec<int> pages;
    // Rotate: degrees clockwise
    int degrees = 0;
    // Crop: left, top, right, bottom in points, of the page as shown
    float margins[4]{};
    // Insert*: 0-based index of the first new page
    int at = 0;
    // InsertBlank: how many, sized like page sizeLikePageNo
    int count = 1;
    int sizeLikePageNo = 1;
    // InsertFile: the PDF and its 1-based pages, all if empty
    Str srcPath;
    Vec<int> srcPages;
};
Str EngineMupdfSnapshot(EngineBase*);
EngineBase* EngineMupdfNewEdited(EngineBase* like, Str bytes);
EngineBase* EngineMupdfEditPages(EngineBase*, const PdfPageEdit& edit, TempStr* errOut);
bool EngineMupdfWritePdfPages(EngineBase* like, Str bytes, const Vec<int>& pages, Str destPath);
int EngineMupdfPdfPageCount(Str path);
bool EngineMupdfPagesEdited(EngineBase*);

// bookmarks (the PDF outline). An entry is named by its object number
enum class OutlineEditKind {
    Add,
    Rename,
    Delete,
    Move,
    SetDest,
};
struct OutlineEdit {
    OutlineEditKind kind = OutlineEditKind::Add;
    // the entry; not for Add
    int obj = 0;
    // Add / Move: the new parent (0: top level) and previous sibling (0: first)
    int parent = 0;
    int after = 0;
    // Add / Rename
    Str title;
    // Add / SetDest: 1-based page and the point at the top-left of the view
    int pageNo = 0;
    PointF pos;
};
bool EngineMupdfCanEditOutline(EngineBase*);
void EngineMupdfOutlineEntries(EngineBase*, Vec<TocItem*>& itemsOut, Vec<int>& objsOut);
bool EngineMupdfEditOutline(EngineBase*, const OutlineEdit& edit, int* objOut);
void EngineMupdfReloadOutline(EngineBase*, const Func0& tocChanged);
bool EngineMupdfOutlineEdited(EngineBase*);

bool EngineMupdfSupportsAnnotations(EngineBase*);
bool EngineMupdfIsPdf(EngineBase* engine);
bool EngineMupdfIsEncrypted(EngineBase* engine);
bool EngineMupdfHeadingTocPending(EngineBase* engine);
// IfEnabled: only when the AutoGenerateTOC setting is on; Always: on demand
enum class HeadingTocStart {
    IfEnabled,
    Always
};
void EngineMupdfStartHeadingToc(EngineBase* engine, const Func0& onDone, HeadingTocStart start);
void EngineMupdfCancelHeadingToc(EngineBase* engine);
TempStr EngineMupdfToolPasswordTemp(EngineBase* engine, Str srcPath);
bool EngineMupdfSaveUpdated(EngineBase* engine, Str path, const ShowErrorCb& showErrorFunc);
bool EngineMupdfSaveCopy(EngineBase* engine, Str path);

// digitally signing a PDF (SignDocumentDialog.cpp drives this)
// appearance flag bits match mupdf's PDF_SIGNATURE_SHOW_* (logo is never used)
constexpr int kPdfSignShowLabels = 1;
constexpr int kPdfSignShowDN = 2;
constexpr int kPdfSignShowDate = 4;
constexpr int kPdfSignShowTextName = 8;
constexpr int kPdfSignShowGraphicName = 16;
constexpr int kPdfSignDefaultAppearance =
    kPdfSignShowLabels | kPdfSignShowDN | kPdfSignShowDate | kPdfSignShowTextName | kPdfSignShowGraphicName;

struct PdfSignArgs {
    Str certPath;             // .pfx / .p12 holding the certificate + private key
    Str certPassword;         // password protecting it, may be empty
    Str certThumbprint;       // SHA-1 of a CurrentUser\MY cert; if set, used instead of certPath
    Str reason;               // optional, shown in the signature
    Str location;             // optional, shown in the signature
    Str fieldName;            // existing unsigned signature field to fill in
    int pageNo = 1;           // page for a new field, when fieldName is empty
    RectF rect;               // where the new field goes; empty uses mupdf's default box
    int appearanceFlags = -1; // -1 = kPdfSignDefaultAppearance
    Str imagePath;            // optional PNG/JPEG drawn on the left of the appearance
    // 0: approval signature; else a certifying signature with this DocMDP
    // permission (kPdfCertify*), which must be the document's first signature
    int certifyLevel = 0;
    // the field's /Lock /Action /All: form fields can't change after signing
    bool lockFields = false;
    // PDF 2.0 "lock document after signing": /Lock /P 1 and /P 1 in the
    // FieldMDP transform; the last signer's counterpart of certifying
    bool lockDocument = false;
};

// DocMDP /P: what a certified document still allows
constexpr int kPdfCertifyNoChanges = 1;
constexpr int kPdfCertifyFormsAndSigning = 2;
constexpr int kPdfCertifyFormsSigningAndAnnots = 3;

void EngineMupdfGetUnsignedSignatureFields(EngineBase*, StrVec& names, Vec<int>& pageNos);
int EngineMupdfCountSignedSignatures(EngineBase*);
bool IsUnsignedSignatureWidget(Annotation*, TempStr* fieldNameOut);
bool EngineMupdfSignDocument(EngineBase*, const PdfSignArgs&, Str* errOut);
void ListWindowsSigningCertificates(StrVec& thumbprints, StrVec& labels);

enum class SigVerdict {
    ValidQualified,
    Valid,
    Unknown,
    Invalid,
};
// one signature, for showing without going back to the engine
struct PdfSigEntry {
    SigVerdict verdict = SigVerdict::Unknown;
    bool isDocTimestamp = false;
    int pageNo = 0;
    // in page coordinates; empty for a signature that isn't visible
    RectF rect;
    Str signer;
    Str status;
    // the lines of details that say why that's the status
    Str validity;
    Str details;
    Str certDer;
    ~PdfSigEntry();
};
struct PdfSigSummary {
    // not counting document timestamps
    int nSigned = 0;
    int nQualified = 0;
    bool anyInvalid = false;
    bool anyUnknown = false;
};
struct PdfSigResult {
    PdfSigSummary sum;
    Vec<PdfSigEntry*> entries;
    // closed for this tab
    bool barDismissed = false;
    ~PdfSigResult();
};

#if OS_WIN
struct EutlLookup;
void SetEutlLookup(const EutlLookup* lookup);
void EngineMupdfFetchRevocation(EngineBase* engine);
PdfSigResult* EngineMupdfCheckSignatures(EngineBase* engine);
struct PdfSigCert {
    PdfSigCert* next = nullptr;
    Str label;
    Str der;
    ~PdfSigCert();
};
PdfSigCert* EngineMupdfGetSignatureCerts(EngineBase*);
void FreePdfSigCerts(PdfSigCert*);
#endif
Annotation* EngineMupdfGetAnnotationAtPos(EngineBase*, int pageNo, PointF pos, float padding, Annotation*);
IPageElement* EngineMupdfElementAtPosWait(EngineBase* engine, int pageNo, PointF pt);
Annotation* EngineMupdfGetWidgetAtPos(EngineBase*, int pageNo, PointF pos);
void EngineMupdfGetPageWidgets(EngineBase*, int pageNo, Vec<Annotation*>& out);
Annotation* EngineMupdfGetAdjacentWidget(EngineBase*, Annotation* cur, bool forward);
void EngineMupdfGetFormFieldHighlightRects(EngineBase*, int pageNo, Annotation* skip, Vec<RectF>& out);
void EngineMupdfSetDisableJavaScript(bool disable);
float EngineMupdfSetEbookLayoutAspect(float dyOverDx);
void EngineMupdfSetAllowExternalImages(bool allow);
void EngineMupdfSetAutoHeadingToc(bool enable);
enum class AnnotAuthorVisibility {
    Hide,
    Show
};
void EngineMupdfSetAnnotAuthorInTooltip(AnnotAuthorVisibility);
void EngineMupdfToggleCadEnhance(EngineBase* engine);
bool EngineMupdfCadEnhanceActive(EngineBase* engine);
void EngineMupdfInvalidateDarkMode(EngineBase* engine);
Str EngineMupdfLoadAttachment(EngineBase*, int attachmentNo);
Str EngineMupdfLoadAnnotAttachment(EngineBase*, int objNum);
Str EngineMupdfLoadEmbedded(EngineBase*, PageDestination*);
TempStr EngineMupdfGetPdfInfo(Str path, Str password);
TempStr EngineMupdfGetPdfOutline(Str path);
int EngineMupdfEbookToPdf(Str srcPath, Str dstPath, float pageDx, float pageDy, float fontSize);
#if !OS_WIN
struct Pixmap;
struct IPageElement;
Pixmap* EngineMupdfPageImagePixmap(EngineBase*, IPageElement*);
#endif

bool IsEnginePsAvailable();
bool IsEnginePsSupportedFileType(FileType);
EngineBase* CreateEnginePsFromFile(Str fileName);
TempStr GetGhostscriptPathTemp();

bool IsEngineDviAvailable();
bool IsEngineDviSupportedFileType(FileType);
EngineBase* CreateEngineDviFromFile(Str fileName);
void DeleteStaleDviCache();

/* EngineCaj.cpp */
enum class CajError {
    None,
    NoConverter,
    DownloadFailed,
    ConverterDidNotRun,
    ConversionFailed,
    TimedOut,
};

bool IsEngineCajAvailable();
bool IsEngineCajSupportedFileType(FileType);
CajError GetCajError(Str path, u32* codeOut);
bool ConvertCajToPdf(Str src, Str dst);
EngineBase* CreateEngineCajFromFile(Str fileName, PasswordUI* pwdUI);
void DeleteStaleCajCache();

bool IsSupportedFileType(FileType kind, bool enableEngineEbooks);

EngineBase* CreateEngineFromFile(Str filePath, PasswordUI* pwdUI, bool enableChmEngine);
EngineBase* CreateEngineFromData(Str data, Str nameHint, PasswordUI* pwdUI);

bool IsOpenCachePath(Str path);
TempStr MaybeCopyEphemeralHostFile(Str path);
void DeleteOpenCacheCopy(Str path);
bool IsTemporaryFile(Str path);
TempStr TemporaryFileDestDirTemp();
TempStr TemporaryFileCopyPathTemp(Str src, Str dir, bool* reuse);
TempStr CopyTemporaryFileTo(Str src, Str dir);
TempStr MaybeAutoCopyTemporaryFile(Str path);

bool EngineSupportsAnnotations(EngineBase*);
bool EngineGetAnnotations(EngineBase*, Vec<Annotation*>&);
bool EngineHasUnsavedAnnotations(EngineBase*);
bool EngineHasRedactMarks(EngineBase*);
bool EngineHasRedactMarksNoWait(EngineBase*);
bool EngineHasUserRedactMarks(EngineBase*);
Annotation* EngineGetAnnotationAtPos(EngineBase*, int pageNo, PointF pos, float padding, Annotation*);
Annotation* EngineGetWidgetAtPos(EngineBase*, int pageNo, PointF pos);
