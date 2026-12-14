#ifndef _FM_BROWSER_MENU_H_
#define _FM_BROWSER_MENU_H_

#include <sdk_compat.h>
#include <paf.h>
#include "core/preview_animation.h"

#include "core/fs.h"
#include "core/download.h"
#include "core/selection_hold.h"

/**
 * The main screen: devices first, then folders, each level on its own list view
 * with the system's slide transitions. Page stack adapted from NetStream's
 * GenericServerMenu (GrapheneCt).
 */
class BrowserMenu
{
public:

	enum Action
	{
		Action_HexViewer = 100,
		Action_Select = 0,
		Action_ClearSelection,
		Action_Copy,
		Action_Move,
		Action_Paste,
		Action_Delete,
		Action_Rename,
		Action_NewFolder,
		Action_Info,
		Action_Settings,
		Action_FileOptions,
		Action_AddShortcut,
		Action_RemoveShortcut,
		Action_Ftp,
		Action_Qr,
		Action_Sort,
		Action_SortDate,
		Action_SortName,
		Action_SortType,
		Action_Decrypt,
		Action_Undo,
		Action_Extract,
		Action_CompressZip,
		Action_ExportMedia,
		Action_InstallFolder,
		Action_RefreshLiveArea,
		Action_SortSize,
		Action_Sha1,
		Action_InstallMarked,
		Action_InstallQueue,
		Action_ExtractArchiveMembers = 110,
		Action_FileTools,
		Action_Connections,
		Action_QuickBack,
		Action_SortBack,
		Action_ToolsBack,
		Action_BrowseArchive,
		Action_EditAudioTags,
		Action_MergeCover,
		Action_CancelClipboard, Action_ToggleGallery
	};

	enum PendingDialog
	{
		Pending_None,
		Pending_ConfirmDelete,
		Pending_ConfirmInstall,
		Pending_ConfirmInstallQueue,
		Pending_Sha1,
		Pending_QrOpen,
		Pending_RenameConflict,
		Pending_Operation,
		Pending_Message,
		Pending_Ftp
	};

	class ListViewCb : public paf::ui::listview::ItemFactory
	{
	public:

		ListViewCb(BrowserMenu *parent) : m_parent(parent) {}
		~ListViewCb() {}

		paf::ui::ListItem *Create(CreateParam &param)
		{
			return m_parent->CreateListItem(param);
		}

		void Start(StartParam &param)
		{
			// Match the initial File Manager on every page. Stop() resets a
			// recycled cell before its next Popup1 so transforms never stack.
			param.list_item->Show(m_parent->IsGalleryList(param.list_view)?paf::common::transition::Type_Reset:paf::common::transition::Type_Popup1);
			m_parent->StartRowSelection(param);
		}

		void Stop(StopParam &param)
		{
			m_parent->StopRowSelection(param.list_item);
			// ListView recycles rows. Reset the completed animation before the
			// same cell is started again so Popup1 never accumulates per scroll.
			param.list_item->Hide(paf::common::transition::Type_Reset);
		}

	private:

		BrowserMenu *m_parent;
	};

	struct BrowserPage
	{
		paf::string path;           // empty = the device list
		paf::string logicalPath;    // original path while a protected PFS is mounted
		bool ownsMount;
		bool ownsPsarc;
		BrowserPage *archiveRoot;   // the oldest page of this open archive
		ArchiveIndex *archiveIndex; // owned only by archiveRoot
		bool archiveOutputAdded;
		paf::string archiveSubpath;
		fs::EntryList all;          // owns the entries
		fs::EntryList entries;      // shown: all, or the search matches
		paf::vector<paf::ui::Widget *> liveRows; // actual rendered buttons, including initial cells
		paf::ui::Widget *frame;     // the list itself in native mode
		paf::ui::ListView *list;
		bool nativeBackPlane;
		bool nativeGeometryDirty;
		bool selectionSpace;
		int32_t interfaceMode;
		bool gallery;
        int galleryOverride; // -1 follows settings; 0/1 only this open folder
		uint32_t cellCount;
		int32_t focused;
		int32_t opened;             // row whose folder is open above this page
		float width;                // current list width
		volatile bool loaded;
	};

	BrowserMenu();
	~BrowserMenu();

	paf::ui::ListItem *CreateListItem(paf::ui::listview::ItemFactory::CreateParam &param);

	/** Worker-thread side of opening or refreshing a page. */
	void LoadPage(BrowserPage *page, bool refresh);
	/** Commit ListView changes on the real PAF UI frame; I/O is done by LoadJob. */
	void CommitLoad(BrowserPage *page, fs::EntryList *fresh, int32_t result, bool refresh);
	void CommitVpkIcon(uint64_t key, const void *png, uint32_t size);
	bool ThumbnailVisible(BrowserPage *page,paf::ui::Widget *button) const;
    void CommitThumbnail(uint64_t key, paf::intrusive_ptr<paf::graph::Surface> tex, bool cacheMissing = true);

	/** Worker-thread side of a file operation. */
	void RunOperation();
	void RunUndo();

	/** Worker-thread side of the information dialog. */
	void RunInfo();
	void RunQrInspect();
	void RunQrDownload();
	void FinishQrInspect();

	void OnNameEntered(const paf::wstring &text);

	void OnFtpClosed(bool stopped);
	void OnQrResult(const paf::string &payload);
	const paf::string &InstalledTitle() const { return m_installedTitle; }
	void DoActionPublic(Action action);
	void OnInstallAnswer(bool accepted);
	void OnArchiveAnswer(bool accepted);
	bool PrepareArchiveExtraction(const paf::string &path);
	void ExtractArchiveSelection(BrowserPage *page);
	void OnBackgroundInstallChoice(int32_t choice);
	void OnSearch();
	void FilterSearch(bool finishEditing);
	void PollSearch();
	void JumpTo(bool end);
	void OnSelectButton();
	void ApplySelectButton();
	void SelectAll();
	void ToggleSearch();
	void SetSearchVisible(bool visible);
	bool CloseSearch();
	void CloseSearchForNavigation();
	void SetRowIcon(BrowserPage *page, int32_t index, paf::ui::Widget *button = NULL);
	void OpenVpkInstallInfo(BrowserPage *page, int32_t index, const paf::string &path);
	void UpdateFtpIndicator();
	void OnPreviewChanged();

	/** The theme changed in the settings page. */
	void ApplySettings();
	void ChooseArchiveFormat(int32_t index);
	static bool VolumeBusy(const char *path, void *userdata);
	void UpdateBackground();
	void UpdateAlphaIndex();
	void ToggleAlphaIndex();


private:

	void PushPage(const paf::string &path, bool forceDecrypt = false, bool ownsPsarc = false, bool browseArchive = false);
	bool PopPage();
	void FreePage(BrowserPage *page);
	void CreatePageList(BrowserPage *page);
	int32_t VisibleRowHead(const BrowserPage *page) const;
	float RowCenterY(const BrowserPage *page,int32_t index) const;
	bool ResolveOptionOrigin(float *y);
	void SetNativeContextTail(float x,bool visible);
	void EnsurePageLayout(BrowserPage *page, bool rebuild = false);
	void DestroyPageList(BrowserPage *page);
	void RevealPage(BrowserPage *page, int direction);
	void UpdateNavigation();
	void Refresh();
	BrowserPage *Top() { return m_pages.back(); }
	void UpdateChrome();
	void OpenPreview(int32_t index);
    bool ResolvePreviewOrigin(const paf::string &path,FmPreviewOrigin *origin);
	void FillFileItem(paf::ui::Widget *button, fs::Entry *entry);
	void FillRootItem(BrowserPage *page, paf::ui::Widget *button, fs::Entry *entry);
	void ApplyRowHighlight(BrowserPage *page, int32_t index, paf::ui::Widget *button);
	void StartRowSelection(ListViewCb::StartParam &param);
	void StopRowSelection(paf::ui::ListItem *item);
	void ForgetRow(paf::ui::Widget *button);
	void BeginRowTouch(paf::ui::Widget *button);
	void PollRowTouch();
	void PumpVpkIcons();
	void ConfigureGallery(BrowserPage *page);
    bool IsGalleryList(paf::ui::ListView *list) const;
    paf::ui::Widget *CreateEntryWidget(paf::ui::listview::ItemFactory::CreateParam &param);
    paf::ui::Widget *EntryButton(const BrowserPage *page,int index) const;
    void FocusEntry(BrowserPage *page,int index,paf::ui::ListView::FocusAlignType align);
    void GalleryRowFocus(paf::ui::Widget *host,bool decide);
    void PaintGalleryCursor(BrowserPage *page);
	void NavigateGallery(paf::ui::Widget *button,int delta);
	paf::intrusive_ptr<paf::graph::Surface> Thumbnail(const paf::string &path,const fs::Entry &entry);
	bool MergeSelection(paf::string *image,paf::vector<paf::string> *songs);
	void TrimVpkIcons(uint64_t maximum);
	void RepaintVisibleRows(BrowserPage *page, paf::ui::Widget *root);
	paf::intrusive_ptr<paf::graph::Surface> Icon(uint32_t hash);
	paf::intrusive_ptr<paf::graph::Surface> VpkIcon(const paf::string &path, const fs::Entry &entry);

	void OnBack();
	void OnForward();
    void OnHorizontal(int delta);
	enum OptionGroup { Options_Main, Options_Files, Options_Tools, Options_Connections };
	void OpenOptionMenu(OptionGroup group);
	void OpenSortMenu();
	void StartFtp();
	void ReloadRoot();
	void OnOptions(OptionGroup group);
	void OnItemDecide(paf::ui::Widget *wdg);
	void RequestItemDecide(int32_t index);
	void ApplyItemDecide(int32_t index);
	void OnItemFocus(paf::ui::Widget *wdg);
	void OnMarkToggle(int32_t index, paf::ui::Widget *button = NULL);
	void ApplyMarkToggle(int32_t index, paf::ui::Widget *button);
	void ApplySelectAll();
	bool AllSelected(const BrowserPage *page) const;
	void UpdateSelectionToolbar(BrowserPage *page);
	void UpdateListViewport(BrowserPage *page);
	void OnOption(int32_t index);
	void OnDialog(int32_t buttonCode);
	void RenameTo(const paf::string &name);

	void DoAction(Action action);
	void SetClipboard(bool isMove);
	void ClearSelectionModel();
	void CollectSelection(paf::vector<paf::string> *out);
	void StartOperation(int32_t type);
	void QueueFinishOperation(int32_t result);
	void StartBackgroundInstall();
    int32_t QueueVpkBackground(const paf::string &path,const char *expectedTitle,const char *customTitle,bool selfUpdate,bool deferred=false,uint32_t *queuedToken=NULL);
    unsigned m_queueSent=0;
    bool m_queueSelfUpdate=false;
	void FinishOperation(int32_t result);
	void FinishUndo(int32_t result);
	void HighlightOptionTarget(bool highlighted);

	enum OperationType
	{
		Op_Copy,
		Op_Move,
		Op_Delete,
		Op_Install,
		Op_InstallBackground,
		Op_Extract,
		Op_CreateZip,
		Op_ExportMedia,
		Op_InstallFolder,
		Op_RefreshLiveArea,
		Op_Sha1,
		Op_InstallQueue,
		Op_SelfUpdate
		, Op_ThemeVpk, Op_MergeCover
	};

	enum UndoType
	{
		Undo_None,
		Undo_Rename,
		Undo_Move,
		Undo_Copy
	};

	paf::ui::Scene *m_root;
	paf::ui::Widget *m_browserRoot;
	paf::ui::Widget *m_backButton;
	paf::ui::Widget *m_optionsButton;
	paf::ui::BusyIndicator *m_busy;
	paf::ui::Text *m_topText;
	paf::ui::Text *m_emptyText;
	paf::ui::Widget *m_background;
	paf::ui::TextBox *m_search;
	paf::ui::Widget *m_searchButton;
	paf::ui::Widget *m_ftpIndicator;
	bool m_ftpShown;
	bool m_ftpBusy;
	bool m_musicShown;
	bool m_backPending;
	BrowserPage *m_backPage;
	bool m_markPending;
	struct MarkRequest { BrowserPage *page; fs::Entry *entry; int32_t index; paf::ui::Widget *button; };
	paf::vector<MarkRequest> m_markRequests;
	paf::ui::Widget *m_longPressButton = NULL;
	SelectionHold m_touchHold;
	paf::ui::Widget *m_touchHoldButton = NULL;
	BrowserPage *m_touchHoldPage = NULL;
	int32_t m_touchHoldIndex = -1;
	paf::ui::Widget *m_focusedButton;
	bool m_selectAllPending;
	BrowserPage *m_selectAllPage;
	bool m_itemPending;
	BrowserPage *m_itemPage;
	int32_t m_itemIndex;
	bool m_optionsPending;
	OptionGroup m_pendingOptionGroup = Options_Main;
	bool m_selectButtonPending;
	bool m_selectionActionPending;
	Action m_selectionAction;
	paf::ui::Widget *m_musicIndicator;
	paf::ui::Widget *m_alphaIndex;
	paf::ui::Widget *m_alphaBubble;
	paf::ui::Widget *m_alphaLetter;
	paf::ui::Widget *m_alphaButton;
	paf::ui::Widget *m_selectionBar;
	paf::ui::Widget *m_selectionAllButton;
	bool m_searchVisible;
	paf::string m_lastSearchQuery;
	bool m_alphaTouch;
	bool m_alphaVisible;
	bool m_qrDownload;
	bool m_updateStatusChecked = false;
	bool m_backgroundResumeChecked = false;
	DownloadInfo m_qrInfo;
	int32_t m_qrInspectResult;
	int32_t m_alphaCurrent;
	uint32_t m_bgInstallPoll;

	// Fetching an icon's texture once per list cell is a likely cause of slow lists.
	struct CachedIcon
	{
		uint32_t hash;
		paf::intrusive_ptr<paf::graph::Surface> tex;
	};
	CachedIcon m_icons[16];
	uint32_t m_iconCount;
	struct CachedVpkIcon
	{
		uint64_t key;
		bool pending;
		uint64_t lastUsed;
		paf::intrusive_ptr<paf::graph::Surface> tex;
	};
	CachedVpkIcon m_vpkIcons[32];
	CachedVpkIcon m_thumbnails[32];
    paf::intrusive_ptr<paf::graph::Surface> m_selectionMask;
	uint64_t m_missingArt[16]={};
	uint32_t m_thumbnailCount = 0;
	paf::string m_mergeImage;
	uint32_t m_vpkIconCount;
	uint64_t m_vpkIconClock = 0;
	uint32_t m_vpkIconPoll = 0;
	uint64_t m_vpkIconRetryAt = 0;

	paf::vector<BrowserPage *> m_pages;
	uint64_t m_navigationStarted = 0;
	int32_t m_navigationDirection = 1;
	paf::vector<Action> m_optionActions;

	paf::vector<paf::string> m_clipboard;
	bool m_clipboardIsMove;

	PendingDialog m_pending;
	int32_t m_opType;
	bool m_operationRunning;
	uint64_t m_installDimStarted = 0;
	bool m_installDimmed = false;
	bool m_finishPending;
	int32_t m_operationResult;
	paf::vector<paf::string> m_opSources;
	paf::vector<paf::string> m_deletePending;
	paf::vector<paf::string> m_deleteCompleted;
	paf::string m_opTargetDir;
	paf::vector<paf::string> m_archiveMembers;
	paf::string m_archivePassword;
	int32_t m_archiveFormat = 0;
	int32_t m_themeAsset = -1;
	Action m_inputAction;
	paf::string m_inputTarget;
	paf::string m_pendingRenameName;
	paf::string m_installedTitle;
	paf::string m_installCustomTitle;
	paf::string m_installConfirmedTitleId;
	paf::string m_operationSummary;
	uint32_t m_queueInstalled;
	uint32_t m_queueFailed;
	paf::string m_scratch;
	paf::string m_focusAfterRefresh;
	int32_t m_optionTarget;
    uint64_t m_galleryNavAt=0;
    int m_galleryNavDelta=0;
	paf::string m_installFolderPath;
	UndoType m_undoType;
	paf::vector<paf::string> m_undoFrom;
	paf::vector<paf::string> m_undoTo;
};

#endif
