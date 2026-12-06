#include <sdk_compat.h>
#include <kernel.h>
#include <paf.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <ctype.h>
#include <psp2/rtc.h>
#include <psp2/touch.h>
#include <psp2/io/dirent.h>

#include "common.h"
#include "dialog.h"
#include "format.h"
#include "option_menu.h"
#include "text_input.h"
#include "browser_menu.h"
#include "core/fileops.h"
#include "settings.h"
#include "settings_menu.h"
#include "preview_menu.h"
#include "ftp.h"
#include "ftp_menu.h"
#include "text_view.h"
#include "diagnostic_view.h"
#include "info_menu.h"
#include "notice_menu.h"
#include "music_menu.h"
#include "qr_menu.h"
#include "usb.h"
#include "usb_menu.h"
#include "core/music.h"
#include "core/install.h"
#include "core/install_queue.h"
#include "core/update_version.h"
#include "core/bubble.h"
#include "core/pfs.h"
#include "core/psarc.h"
#include "core/download.h"
#include "core/archive_ops.h"
#include "core/media_export.h"
extern "C" {
#include "legacy/sha1.h"
}
#include <psp2/net/http.h>
#include <psp2/libssl.h>
#include <psp2/sysmodule.h>
#include <taihen.h>
#include <new>
#include <set>
#include <string>

// Second option menu ("More..."): its own page, since the first is still fading out.
#define page_option_menu_sub (0xcd2afa0du)
#define page_option_menu_sort (0x9d6a31c2u)

using namespace paf;

namespace {

	// Progress and cancellation reach the C core through plain function pointers.
	volatile bool s_cancel = false;
	BrowserMenu *s_liveBrowser = NULL;
	job::JobQueue *s_vpkIconQueue = NULL;
	const char *const k_vpkCacheDir = FM_DATA_DIR "/vpk-icons";

	uint64_t VpkCacheKey(const paf::string &path, const fs::Entry &entry)
	{
		uint64_t hash = 14695981039346656037ULL;
		for (const char *p = path.c_str(); *p; ++p)
			hash = (hash ^ (uint8_t)*p) * 1099511628211ULL;
		hash = (hash ^ entry.size) * 1099511628211ULL;
		return (hash ^ entry.modified) * 1099511628211ULL;
	}

	class VpkIconJob : public job::JobItem
	{
	public:
		VpkIconJob(const paf::string &path, uint64_t key)
			: job::JobItem("FM::VpkIcon", NULL), m_path(path), m_key(key) {}

		int32_t Run() override
		{
			struct Result { uint64_t key; void *png; uint32_t size; };
			Result *result = new Result{m_key, NULL, 0};
			const paf::string cache = common::FormatString("%s/%016llx.png", k_vpkCacheDir,
				(unsigned long long)m_key);
			bool cached = false;
			SceUID fd = sceIoOpen(cache.c_str(), SCE_O_RDONLY, 0);
			if (fd >= 0)
			{
				const SceOff size = sceIoLseek(fd, 0, SCE_SEEK_END);
				if (size > 0 && size <= 4 * 1024 * 1024)
				{
					result->png = malloc(size);
					if (result->png && sceIoLseek(fd, 0, SCE_SEEK_SET) >= 0 &&
						sceIoRead(fd, result->png, size) == size)
					{
						result->size = size;
						cached = true;
					}
					else { free(result->png); result->png = NULL; }
				}
				sceIoClose(fd);
			}
			if (!cached)
			{
				void *icon = NULL;
				uint32_t size = 0;
				if (readVpkIcon(m_path.c_str(), &icon, &size) >= 0 && icon)
					makeBubblePng(icon, size, &result->png, &result->size);
				free(icon);
				if (result->png && result->size)
				{
					const paf::string temporary = cache + ".tmp";
					fd = sceIoOpen(temporary.c_str(), SCE_O_CREAT | SCE_O_TRUNC | SCE_O_WRONLY, 0666);
					if (fd >= 0)
					{
						const int written = sceIoWrite(fd, result->png, result->size);
						sceIoClose(fd);
						if (written == (int)result->size) sceIoRename(temporary.c_str(), cache.c_str());
						sceIoRemove(temporary.c_str());
					}
				}
			}
			DeferCall([](void *userdata)
			{
				Result *result = static_cast<Result *>(userdata);
				if (s_liveBrowser) s_liveBrowser->CommitVpkIcon(result->key, result->png, result->size);
				free(result->png);
				delete result;
			}, result);
			return SCE_PAF_OK;
		}
		void Finish(int32_t) override {}

	private:
		paf::string m_path;
		uint64_t m_key;
	};
	uint32_t s_lastPercent = 0;

	void OnProgress(uint64_t value, uint64_t max)
	{
		uint32_t percent = max ? (uint32_t)(value * 100 / max) : 0;
		if (percent != s_lastPercent)
		{
			s_lastPercent = percent;
			dialog::SetProgress((float)percent);
		}
	}

	int IsCancelled()
	{
		return s_cancel ? 1 : 0;
	}

	void BackgroundInstallLog(const char *stage, int32_t result)
	{
		const SceUID fd = sceIoOpen(FM_BG_LOG, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
		if (fd < 0) return;
		char line[128];
		const int length = snprintf(line, sizeof(line), "%s: 0x%08X\n", stage, (unsigned)result);
		if (length > 0) sceIoWrite(fd, line, length);
		sceIoClose(fd);
	}

	bool BackgroundJobBusy(const char *command, const char *statusPath)
	{
		SceIoStat stat;
		if (sceIoGetstat(command, &stat) >= 0) return true;
		const SceUID fd = sceIoOpen(statusPath, SCE_O_RDONLY, 0);
		if (fd < 0) return false;
		char status[128] = {};
		const int n = sceIoRead(fd, status, sizeof(status) - 1);
		sceIoClose(fd);
		return n > 0 && strstr(status, "state=promoting");
	}

	bool BackgroundInstallBusy()
	{
		return BackgroundJobBusy(FM_BG_COMMAND, FM_BG_STATUS) ||
			BackgroundJobBusy(FM_DATA_DIR "/bginstall-v4.command", FM_DATA_DIR "/bginstall-v4.status") ||
			BackgroundJobBusy(FM_DATA_DIR "/bginstall-v3.command", FM_DATA_DIR "/bginstall-v3.status") ||
			BackgroundJobBusy(FM_DATA_DIR "/bginstall-v2.command", FM_DATA_DIR "/bginstall-v2.status") ||
			BackgroundJobBusy(FM_DATA_DIR "/bginstall.command", FM_DATA_DIR "/bginstall.status");
	}

	int32_t EnsureBackgroundInstaller()
	{
		static volatile int starting = 0;
		while (__sync_lock_test_and_set(&starting, 1)) sceKernelDelayThread(1000);
		struct UnlockStartup { volatile int *flag; ~UnlockStartup() { __sync_lock_release(flag); } } unlock = { &starting };
		sceIoMkdir(FM_BG_DIR, 0777);
		int32_t result = sceIoRemove(FM_BG_READY);
		if (result < 0 && (uint32_t)result != SCE_ERROR_ERRNO_ENOENT)
			return result;
		// Request a fresh reply first. LoadStartModuleForPid permits duplicate
		// instances: blindly loading again creates competing command consumers.
		for (unsigned attempt = 0; attempt < 5; ++attempt) {
			sceKernelDelayThread(100000);
			SceUID fd = sceIoOpen(FM_BG_READY, SCE_O_RDONLY, 0);
			if (fd < 0) continue;
			char reply[64] = {};
			int count = sceIoRead(fd, reply, sizeof(reply));
			sceIoClose(fd);
			if (count == sizeof(FM_BG_READY_TAG) - 1 && !memcmp(reply, FM_BG_READY_TAG, count)) {
				BackgroundInstallLog("reuse-resident-helper", 0);
				return 0;
			}
		}
		SceUID shellPid = -1;
		result = sceAppMgrGetIdByName(&shellPid, "NPXS19999");
		BackgroundInstallLog("shell-pid", result < 0 ? result : shellPid);
		if (result < 0) return result;
		result = taiLoadStartModuleForPid(shellPid, FM_BG_MODULE, 0, NULL, 0);
		BackgroundInstallLog("load-helper", result);
		// An already resident helper can return a load error and still reply.
		for (unsigned attempt = 0; attempt < 30; ++attempt)
		{
			const SceUID fd = sceIoOpen(FM_BG_READY, SCE_O_RDONLY, 0);
			if (fd >= 0)
			{
				char reply[64] = {};
				const int count = sceIoRead(fd, reply, sizeof(reply));
				sceIoClose(fd);
				if (count == sizeof(FM_BG_READY_TAG) - 1 &&
					memcmp(reply, FM_BG_READY_TAG, count) == 0)
				{
					BackgroundInstallLog("helper-ready", 0);
					return 0;
				}
			}
			sceKernelDelayThread(100000);
		}
		result = result < 0 ? result : (int32_t)0x8001006E;
		BackgroundInstallLog("helper-not-ready", result);
		return result;
	}

	bool BackgroundQueuePending()
	{
		SceUID dir = sceIoDopen(FM_QUEUE_ROOT);
		if (dir < 0) return false;
		SceIoDirent item = {};
		bool pending = false;
		while (sceIoDread(dir, &item) > 0) {
			uint32_t token = 0;
			char name[32];
			snprintf(name, sizeof(name), "fm-%s.vpk", item.d_name);
			FmInstallJob job = {};
			if (fm_queue_token(name, &token) && fm_queue_read(token, &job) >= 0 &&
				(job.state == FM_QUEUE_QUEUED || job.state == FM_QUEUE_INSTALLING)) {
				pending = true; break;
			}
		}
		sceIoDclose(dir);
		return pending;
	}

	class ResumeNativeQueueJob : public job::JobItem
	{
	public:
		ResumeNativeQueueJob() : job::JobItem("FM::ResumeNativeQueue", NULL) {}
		int32_t Run() override { return EnsureBackgroundInstaller(); }
		void Finish(int32_t result) override { BackgroundInstallLog("resume-native-queue", result); }
	};

	class LoadJob : public job::JobItem
	{
	public:

		LoadJob(BrowserMenu *menu, BrowserMenu::BrowserPage *page, bool refresh) :
			job::JobItem("FM::LoadJob", NULL), m_menu(menu), m_page(page), m_refresh(refresh) {}

		int32_t Run()
		{
			m_menu->LoadPage(m_page, m_refresh);
			return SCE_PAF_OK;
		}

		void Finish(int32_t result) {}

	private:

		BrowserMenu *m_menu;
		BrowserMenu::BrowserPage *m_page;
		bool m_refresh;
	};

	class CallJob : public job::JobItem
	{
	public:

		typedef void (BrowserMenu::*Method)();

		CallJob(BrowserMenu *menu, Method method) :
			job::JobItem("FM::CallJob", NULL), m_menu(menu), m_method(method) {}

		int32_t Run()
		{
			(m_menu->*m_method)();
			return SCE_PAF_OK;
		}

		void Finish(int32_t result) {}

	private:

		BrowserMenu *m_menu;
		Method m_method;
	};

	void Enqueue(job::JobItem *item)
	{
		common::SharedPtr<job::JobItem> param(item);
		g_jobQueue->Enqueue(param);
	}

	void ResetNavigationFrame(ui::Widget *frame)
	{
		frame->KillAnim(ui::Widget::ANIM_MOVE);
		frame->KillAnim(ui::Widget::ANIM_ROT);
		frame->KillAnim(ui::Widget::ANIM_SCALE);
		frame->SetPos(0.0f, 0.0f, 0.0f);
		frame->SetRot(0.0f, 0.0f, 0.0f);
		frame->SetScale(1.0f, 1.0f, 1.0f);
	}

	uint32_t IconFor(const fs::Entry *entry, const paf::string &parent)
	{
		if (entry->iconHash) return entry->iconHash;
		if (!fs::IsRootStyle(parent) && shortcuts::Contains(fs::Join(parent, entry->name)))
			return entry->isDir ? tex_ui_favorite_folder : tex_ui_favorite_file;
		const char *ext = strrchr(entry->name.c_str(), '.');
		if (!entry->isDir && ext && strcasecmp(ext, ".zip") == 0) return tex_ui_archive;
		if (!entry->isDir && ext && strcasecmp(ext, ".bin") == 0) return tex_ui_root;
		if (!entry->isDir && ext && strcasecmp(ext, ".suprx") == 0) return tex_ui_suprx;
		if (!entry->isDir && entry->kind != fs::Kind_Image && entry->kind != fs::Kind_Vpk &&
			entry->kind != fs::Kind_Sfo && fs::IsGameFormat(entry->name.c_str()))
			return tex_ui_game_iso;
		switch (entry->kind)
		{
		case fs::Kind_Folder:
			// FMVita marks download folders with their own icon
			return tex_new_folder;
		case fs::Kind_Image:   return tex_ui_image;
		case fs::Kind_Music:   return tex_ui_musical;
		case fs::Kind_Video:   return tex_file_icon_video;
		case fs::Kind_Text:    return tex_ui_text;
		case fs::Kind_Package: return tex_ui_vpk;
		case fs::Kind_Vpk:     return tex_ui_vpk_package;
		case fs::Kind_Game:    return tex_ui_game_iso;
		case fs::Kind_Sfo:     return tex_ui_sfo;
		default:               return tex_ui_file;
		}	}

	paf::string FileDetails(const fs::Entry *entry)
	{
		if (entry->isDir || !settings::Get().showDetails) return paf::string();
		char type[16] = "FILE";
		const char *dot = strrchr(entry->name.c_str(), '.');
		if (dot && dot[1])
		{
			uint32_t i = 0;
			for (++dot; *dot && i + 1 < sizeof(type); ++dot)
				type[i++] = (char)toupper((unsigned char)*dot);
			type[i] = 0;
		}
		const uint64_t modified = entry->modified;
		if (!modified) return type;

		// File timestamps are stored in UTC. Convert at display time using
		// the Vita's system time zone while keeping UTC for sorting.
		SceDateTime utc = {};
		utc.year = (modified >> 48) & 0xFFFF;
		utc.month = (modified >> 40) & 0xFF;
		utc.day = (modified >> 32) & 0xFF;
		utc.hour = (modified >> 24) & 0xFF;
		utc.minute = (modified >> 16) & 0xFF;
		utc.second = (modified >> 8) & 0xFF;
		SceRtcTick utcTick, localTick;
		SceDateTime local = {};
		if (sceRtcGetTick(&utc, &utcTick) < 0 ||
			sceRtcConvertUtcToLocalTime(&utcTick, &localTick) < 0 ||
			sceRtcSetTick(&local, &localTick) < 0)
		{
			return type;
		}
		return common::FormatString("%s - %02u/%02u/%04u - %02u:%02u",
			type, (unsigned)local.day, (unsigned)local.month, (unsigned)local.year,
			(unsigned)local.hour, (unsigned)local.minute);
	}

	bool Previewable(const fs::Entry *entry)
	{
		if (entry->kind == fs::Kind_Image)
		{
			return true;
		}
		return entry->kind == fs::Kind_Video;
	}

	bool IsArchive(const fs::Entry *entry)
	{
		if (!entry || entry->isDir || entry->kind != fs::Kind_Package) return false;
		const char *dot = strrchr(entry->name.c_str(), '.');
		return dot && (strcasecmp(dot, ".zip") == 0 || strcasecmp(dot, ".rar") == 0 ||
			strcasecmp(dot, ".7z") == 0 || strcasecmp(dot, ".tar") == 0 ||
			strcasecmp(dot, ".gz") == 0);
	}

	bool IsExportableMedia(const fs::Entry *entry)
	{
		if (!entry || entry->isDir) return false;
		const char *dot = strrchr(entry->name.c_str(), '.');
		return dot && (strcasecmp(dot, ".mp3") == 0 || strcasecmp(dot, ".mp4") == 0);
	}

	bool HasAppSfo(const paf::string &path)
	{
		SceIoStat stat;
		return sceIoGetstat((path + "/sce_sys/param.sfo").c_str(), &stat) >= 0;
	}

	bool ContainsNoCase(const char *text, const char *needle)
	{
		size_t n = strlen(needle);
		for (; *text; text++)
		{
			if (strncasecmp(text, needle, n) == 0)
			{
				return true;
			}
		}
		return n == 0;
	}

	void OnInstallAnswerCb(bool accepted, void *userdata);
	void OnArchiveAnswerCb(bool accepted, void *userdata);

	const float k_rowFile = 80.0f;
	const float k_rowRoot = 96.0f;
	const float k_barWidth = 220.0f;

	void OnSettingsChanged(void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->ApplySettings();
	}

	void BackgroundTask(void *userdata)
	{
		BrowserMenu *menu = reinterpret_cast<BrowserMenu *>(userdata);
		if (!menu) return;
		menu->UpdateBackground();
		menu->PollSearch();
	}

	void AlphaIndexTask(void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->UpdateAlphaIndex();
	}

	// Timings to tell slow storage from slow UI on the real console.
	void PerfLog(const char *path, uint32_t count, uint32_t usRead)
	{
		SceUID fd = sceIoOpen(FM_DATA_DIR "/perf.log", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0777);
		if (fd >= 0)
		{
			paf::string line = common::FormatString("%s: %u items, listing %u ms\n", path, count, usRead / 1000);
			sceIoWrite(fd, line.c_str(), line.length());
			sceIoClose(fd);
		}
	}

	paf::wstring ToWide(const paf::string &text)
	{
		paf::wstring out;
		common::Utf8ToUtf16(text, &out);
		return out;
	}
}

BrowserMenu::BrowserMenu() : m_clipboardIsMove(false), m_pending(Pending_None), m_opType(Op_Copy), m_operationRunning(false), m_finishPending(false), m_operationResult(0), m_inputAction(Action_Rename),
	m_iconCount(0), m_vpkIconCount(0), m_ftpShown(false), m_ftpBusy(false), m_musicShown(false), m_backPending(false), m_backPage(NULL), m_markPending(false), m_focusedButton(NULL), m_selectAllPending(false), m_selectAllPage(NULL), m_itemPending(false), m_itemPage(NULL), m_itemIndex(-1), m_optionsPending(false), m_selectButtonPending(false), m_selectionActionPending(false), m_selectionAction(Action_Select), m_searchVisible(false), m_alphaTouch(false), m_alphaVisible(false), m_qrDownload(false), m_alphaCurrent(-1), m_bgInstallPoll(0), m_optionTarget(-1), m_undoType(Undo_None)
{
	sce_paf_memset(&m_qrInfo, 0, sizeof(m_qrInfo));
	m_qrInspectResult = 0;
	Plugin::PageOpenParam openParam;
	openParam.graphics_flag = 0x80;
	m_root = g_appPlugin->PageOpen(page_browser, openParam);

	m_browserRoot = m_root->FindChild(plane_browser_root_page_browser);
	m_busy = static_cast<ui::BusyIndicator *>(m_root->FindChild(busyindicator_loader_page_browser));
	m_topText = static_cast<ui::Text *>(m_root->FindChild(text_top));
	m_emptyText = static_cast<ui::Text *>(m_root->FindChild(text_empty_page_browser));

	m_background = m_root->FindChild(plane_base_bg_page_browser);
	ApplySettings();
	common::MainThreadCallList::Register(BackgroundTask, this);

	m_emptyText->Hide(common::transition::Type_Reset);
	paf::wstring empty = g_appPlugin->GetString(msg_empty_folder);
	m_emptyText->SetString(empty);

	m_backButton = m_root->FindChild(button_back_page_browser);
	m_backButton->SetKeycode(inputdevice::pad::Data::PAD_ESCAPE);
	m_backButton->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->OnBack();
	}, this);

	m_optionsButton = m_root->FindChild(button_options_page_browser);
	m_optionsButton->SetKeycode(inputdevice::pad::Data::PAD_MENU);
	m_optionsButton->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->OnOptions(Options_Files);
	}, this);

	// Square marks the focused item. Invisible 1x1 button: only its keycode matters.
	ui::Widget *markButton = m_root->FindChild(button_mark_page_browser);
	markButton->SetKeycode(inputdevice::pad::Data::PAD_DISPLAY);
	markButton->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		BrowserMenu *menu = reinterpret_cast<BrowserMenu *>(userdata);
		menu->OnMarkToggle(-1);
	}, this);

	// D-pad left goes back like Circle, right opens the focused folder.
	ui::Widget *leftButton = m_root->FindChild(button_left_page_browser);
	leftButton->SetKeycode(inputdevice::pad::Data::PAD_LEFT);
	leftButton->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->OnBack();
	}, this);
	ui::Widget *rightButton = m_root->FindChild(button_right_page_browser);
	rightButton->SetKeycode(inputdevice::pad::Data::PAD_RIGHT);
	rightButton->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->OnForward();
	}, this);

	// Select: FTP or QR code, as chosen in the settings (FMVita's Select action).
	ui::Widget *ftpButton = m_root->FindChild(button_ftp_page_browser);
	ftpButton->SetKeycode(inputdevice::pad::Data::PAD_SELECT);
	ftpButton->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->OnSelectButton();
	}, this);

	// Start opens search; L and R jump to the first and last item.
	ui::Widget *startButton = m_root->FindChild(button_start_page_browser);
	startButton->SetKeycode(inputdevice::pad::Data::PAD_START);
	startButton->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->ToggleSearch();
	}, this);
	ui::Widget *lButton = m_root->FindChild(button_l_page_browser);
	lButton->SetKeycode(inputdevice::pad::Data::PAD_L);
	lButton->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->JumpTo(false);
	}, this);
	ui::Widget *rButton = m_root->FindChild(button_r_page_browser);
	rButton->SetKeycode(inputdevice::pad::Data::PAD_R);
	rButton->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->JumpTo(true);
	}, this);

	// The lower-right corner opens the quick menu. Triangle opens Organize.
	m_searchButton = m_root->FindChild(button_search_page_browser);
	m_searchButton->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->OnOptions(Options_Main);
	}, this);

	m_ftpIndicator = m_root->FindChild(plane_ftp_indicator_page_browser);
	m_ftpIndicator->SetColor(1.0f, 1.0f, 1.0f, 0.5f);
	m_ftpIndicator->Hide(common::transition::Type_Reset);
	m_musicIndicator = m_root->FindChild(button_music_indicator_page_browser);
	m_musicIndicator->Hide(common::transition::Type_Reset);
	m_musicIndicator->SetActivate(false);
	m_musicIndicator->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t, ui::Handler *, ui::Event *, void *) { MusicMenu::RestoreMinimized(); }, NULL);
	m_alphaIndex = m_root->FindChild(text_alpha_index_page_browser);
	m_alphaBubble = m_root->FindChild(plane_alpha_bubble_page_browser);
	m_alphaLetter = m_root->FindChild(text_alpha_letter_page_browser);
	m_alphaButton = m_root->FindChild(button_alpha_page_browser);
	m_alphaButton->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->ToggleAlphaIndex();
	}, this);
	m_alphaIndex->SetString(ToWide(paf::string("A\nB\nC\nD\nE\nF\nG\nH\nI\nJ\nK\nL\nM\nN\nO\nP\nQ\nR\nS\nT\nU\nV\nW\nX\nY\nZ\n#")));
	m_alphaIndex->Hide(common::transition::Type_Reset);
	m_alphaBubble->Hide(common::transition::Type_Reset);
	m_alphaButton->Hide(common::transition::Type_Reset);
	m_selectionBar = m_root->FindChild(plane_selection_bar_page_browser);
	m_selectionBar->Hide(common::transition::Type_Reset);
	m_selectionAllButton = m_root->FindChild(button_all_selection_page_browser);
	ui::Widget *selectionCopy = m_root->FindChild(button_copy_selection_page_browser);
	ui::Widget *selectionMove = m_root->FindChild(button_move_selection_page_browser);
	ui::Widget *selectionDelete = m_root->FindChild(button_delete_selection_page_browser);
	m_selectionAllButton->SetString(g_appPlugin->GetString(msg_select_all));
	selectionCopy->SetString(g_appPlugin->GetString(msg_opt_copy));
	selectionMove->SetString(g_appPlugin->GetString(msg_opt_move));
	selectionDelete->SetString(g_appPlugin->GetString(msg_opt_delete));
	m_selectionAllButton->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata)
	{
		if (userdata) reinterpret_cast<BrowserMenu *>(userdata)->SelectAll();
	}, this);
	selectionCopy->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata)
	{
		if (userdata) reinterpret_cast<BrowserMenu *>(userdata)->DoActionPublic(Action_Copy);
	}, this);
	selectionMove->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata)
	{
		if (userdata) reinterpret_cast<BrowserMenu *>(userdata)->DoActionPublic(Action_Move);
	}, this);
	selectionDelete->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata)
	{
		if (userdata) reinterpret_cast<BrowserMenu *>(userdata)->DoActionPublic(Action_Delete);
	}, this);
	// No Music alphabetical index worker.

	// Search box: the PAF RE header does not expose a reliable string-changed
	// event ID, so PollSearch reads it on the registered main-thread tick.
	m_search = static_cast<ui::TextBox *>(m_root->FindChild(text_box_search_page_browser));
	m_search->Hide(common::transition::Type_Reset);
	m_search->AddEventCallback(ui::TextBox::CB_TEXT_BOX_ENTER_PRESSED,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->OnSearch();
	}, this);

	m_root->AddEventCallback(dialog::DialogEvent,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->OnDialog(e->GetValue(0));
	}, this);

	m_root->AddEventCallback(OptionMenu::OptionMenuEvent,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		if (e->GetValue(2) == 0)
		{
			BrowserMenu *menu = reinterpret_cast<BrowserMenu *>(userdata);
			menu->HighlightOptionTarget(false);
			if (e->GetValue(0) == OptionMenu::OptionMenuEvent_Button)
				menu->OnOption(e->GetValue(1));
		}
	}, this);

	s_liveBrowser = this;
	sceIoMkdir(k_vpkCacheDir, 0777);
	job::JobQueue::Option iconQueue;
	iconQueue.num_thread = 1;
	iconQueue.worker_opt = NULL;
	iconQueue.priority = SCE_KERNEL_COMMON_QUEUE_HIGHEST_PRIORITY + 1;
	iconQueue.stack_size = SCE_KERNEL_256KiB;
	s_vpkIconQueue = new job::JobQueue("FM::VpkIcons", &iconQueue);
	PushPage(paf::string());
}

BrowserMenu::~BrowserMenu()
{
	if (s_liveBrowser == this) s_liveBrowser = NULL;
	if (s_vpkIconQueue)
	{
		s_vpkIconQueue->CancelAllItems();
		s_vpkIconQueue->WaitEmpty();
		delete s_vpkIconQueue;
		s_vpkIconQueue = NULL;
	}
	if (usb::IsActive()) usb::Stop();
	// Index worker not registered.
	common::MainThreadCallList::Unregister(BackgroundTask, this);
	// Force immediate cleanup on shutdown, including still-animating pages.
	while (!m_pages.empty())
	{
		BrowserPage *page = m_pages.back();
		m_pages.pop_back();
		FreePage(page);
	}
	g_appPlugin->PageClose(page_browser, Plugin::PageCloseParam());
}

void BrowserMenu::UpdateBackground()
{
	UpdateNavigation();
	PollRowTouch();
	if (++m_vpkIconPoll % 6 == 0) PumpVpkIcons();
	theme::UpdateBackground(m_background);
	const bool playing = MusicMenu::HasMinimized();
	const bool ftpActive = ftp::IsRunning();
	// Only change PAF visibility when the actual service state changes.
	if (playing != m_musicShown)
	{
		m_musicShown = playing;
		m_musicIndicator->SetActivate(playing);
		if (playing)
		{
			ui::Widget *picture = m_musicIndicator->FindChild(plane_music_indicator_page_browser);
			intrusive_ptr<graph::Surface> cover = MusicMenu::MinimizedCover();
			if (picture)
			{
				const bool hasCover = MusicMenu::MinimizedHasCover();
				if (hasCover && cover.get()) picture->SetTexture(cover, 0, 0);
				else picture->SetTexture(Icon(tex_ui_musical), 0, 0);
				picture->SetSize(hasCover ? 48.0f : 40.0f, hasCover ? 48.0f : 40.0f, 0.0f);
				graph::PlaneObj *art = static_cast<graph::PlaneObj *>(picture->GetDrawObj(ui::Plane::OBJ_PLANE));
				if (art)
				{
					art->SetScaleMode(graph::PlaneObj::SCALE_ASPECT_SIZE, graph::PlaneObj::SCALE_ASPECT_SIZE);
					const float inset = hasCover ? 0.02f : 0.0f;
					art->SetTexRegion(math::v4(inset, inset, 1.0f - 2.0f * inset, 1.0f - 2.0f * inset));
				}
			}
			m_musicIndicator->SetScale(0.10f, 0.10f, 1.0f);
			m_musicIndicator->SetColor(1.0f, 1.0f, 1.0f, 0.35f);
			m_musicIndicator->Show(common::transition::Type_Reset);
			m_musicIndicator->SetScale(1.0f, 1.0f, 1.0f, new Timer(0.48f, Timer::FUNC_ELASTIC_OUT));
			m_musicIndicator->SetColor(1.0f, 1.0f, 1.0f, 1.0f, new Timer(0.22f, Timer::FUNC_SINE_OUT));
		}
		else m_musicIndicator->Hide(common::transition::Type_Reset);
	}
	if (ftpActive != m_ftpShown)
	{
		m_ftpShown = ftpActive;
		if (ftpActive) m_ftpIndicator->Show(common::transition::Type_Reset);
		else
		{
			m_ftpBusy = false;
			m_ftpIndicator->SetScale(1.0f, 1.0f, 1.0f);
			m_ftpIndicator->SetColor(1.0f, 1.0f, 1.0f, 0.5f);
			m_ftpIndicator->Hide(common::transition::Type_Reset);
		}
	}
	bool ftpBusy = false;
	if (ftpActive)
	{
		ftp::Status status;
		ftp::GetStatus(&status);
		ftpBusy = status.activity == ftp::Activity_Sending || status.activity == ftp::Activity_Receiving;
	}
	if (ftpBusy != m_ftpBusy)
	{
		m_ftpBusy = ftpBusy;
		if (ftpBusy)
		{
			m_ftpIndicator->SetScale(0.86f, 0.86f, 1.0f);
			m_ftpIndicator->SetColor(0.45f, 0.78f, 1.0f, 0.42f);
			m_ftpIndicator->SetScale(1.14f, 1.14f, 1.0f,
				new Timer(0.55f, Timer::FUNC_SINE_INOUT, Timer::REPEAT_ROUND));
			m_ftpIndicator->SetColor(0.45f, 0.78f, 1.0f, 1.0f,
				new Timer(0.55f, Timer::FUNC_SINE_INOUT, Timer::REPEAT_ROUND));
		}
		else
		{
			m_ftpIndicator->SetScale(1.0f, 1.0f, 1.0f);
			m_ftpIndicator->SetColor(1.0f, 1.0f, 1.0f, 0.5f);
		}
	}

	// The SceShell helper survives File Manager. Check its small status file at
	// a low frequency so completion is reported now or on the next app launch.
	if (++m_bgInstallPoll % 120 == 0 && !m_operationRunning && !dialog::IsActive() &&
		!g_appPlugin->PageRoot(page_notice))
	{
		if (!m_backgroundResumeChecked && m_root->IsActivated() && !m_pages.empty() && Top()->loaded) {
			m_backgroundResumeChecked = true;
			// Finished job folders must not cause a cold Shell module injection
			// ahead of the initial listing or during the native launch gate.
			if (BackgroundQueuePending()) Enqueue(new ResumeNativeQueueJob());
		}
		if (!m_updateStatusChecked && m_root->IsActivated()) {
			m_updateStatusChecked = true;
			FmUpdateReceipt receipt = {};
			FmInstallJob update = {};
			if (fmReadUpdateReceipt(&receipt) >= 0 && fm_queue_read(receipt.token, &update) >= 0) {
				FmBuildInfo running = {};
				fmReadBuildInfo("app0:" FM_BUILD_FILE, &running);
				uint32_t message = msg_self_pending;
				if (update.state == FM_QUEUE_DONE) {
					message = fmCompareBuilds(&receipt.expected, &running) == FM_VERSION_SAME ? msg_self_verified : msg_self_unverified;
					fmArchiveUpdateReceipt();
				} else if (update.state == FM_QUEUE_ERROR) {
					message = msg_self_failed;
					fmArchiveUpdateReceipt();
				}
				paf::wstring text = g_appPlugin->GetString(message);
				text += L"\n";
				paf::string pattern;
				common::Utf16ToUtf8(g_appPlugin->GetString(msg_self_installed_version), &pattern);
				text += ToWide(common::FormatString(pattern.c_str(), running.version[0] ? running.version : "?", running.build[0] ? running.build : "-"));
				// Keep the one-shot startup receipt inside our PAF page stack.
				// Do not open a system common dialog while Shell's native updater
				// is finishing its launch/install transition.
				new NoticeMenu(m_root, msg_self_update_title, message, msg_ok, 0,
					NULL, NULL, text.c_str());
				return;
			}
		}
		SceUID fd = sceIoOpen(FM_BG_STATUS, SCE_O_RDONLY, 0);
		if (fd >= 0)
		{
			char status[128];
			int length = sceIoRead(fd, status, sizeof(status) - 1);
			sceIoClose(fd);
			if (length > 0)
			{
				status[length] = 0;
				if (strstr(status, "state=done"))
				{
					sceIoRemove(FM_BG_STATUS);
					dialog::OpenOk(g_appPlugin, g_appPlugin->GetString(msg_bg_install_title),
						g_appPlugin->GetString(msg_bg_install_done));
				}
				else if (strstr(status, "state=error"))
				{
					const char *value = strstr(status, "result=");
					int32_t error = value ? atoi(value + 7) : (int32_t)0x80010016;
					BackgroundInstallLog(status, error);
					sceIoRemove(FM_BG_STATUS);
					dialog::OpenError(g_appPlugin, error);
				}
			}
		}
	}
}

// ------------------------------------------------------------------ pages

void BrowserMenu::UpdateChrome()
{
	BrowserPage *page = Top();

	paf::wstring title;
	if (page->path.empty())
	{
		title = g_appPlugin->GetString(msg_app_title);
	}
	else if (fs::IsRootStyle(page->logicalPath))
	{
		title = g_appPlugin->GetString(page->logicalPath == fs::k_recentPath ?
			msg_recent : msg_system_partitions);
	}
	else
	{
		common::Utf8ToUtf16(page->logicalPath, &title);
	}
	m_topText->SetString(title);

	if (m_pages.size() > 1)
	{
		m_backButton->Show(common::transition::Type_Reset);
	}
	else
	{
		m_backButton->Hide(common::transition::Type_Reset);
	}

	m_searchButton->Show(common::transition::Type_Reset);
	m_selectionBar->Hide(common::transition::Type_Reset);
	UpdateSelectionToolbar(page);
	// Alphabetical index removed from Music and all other folders.
	m_alphaButton->Hide(common::transition::Type_Reset);
	m_alphaIndex->Hide(common::transition::Type_Reset);
	m_alphaBubble->Hide(common::transition::Type_Reset);
	m_alphaTouch = false;
	m_alphaVisible = false;
	m_alphaCurrent = -1;
	// Each page starts without the search box; the corner button opens it.
	SetSearchVisible(false);
}

void BrowserMenu::ToggleAlphaIndex()
{
	BrowserPage *page = Top();
	if (!page || !page->loaded) return;
	m_alphaVisible = !m_alphaVisible;
	if (m_alphaVisible) m_alphaIndex->Show(common::transition::Type_FadeinFast);
	else
	{
		m_alphaIndex->Hide(common::transition::Type_Reset);
		m_alphaBubble->Hide(common::transition::Type_Reset);
		m_alphaTouch = false;
		m_alphaCurrent = -1;
	}
}

void BrowserMenu::UpdateAlphaIndex()
{
	if (!m_alphaVisible || !m_alphaIndex || !m_alphaIndex->IsVisible() || m_pages.empty()) return;
	BrowserPage *page = Top();
	if (!page || !page->loaded || page->entries.empty() || !page->list || !page->list->IsVisible()) return;
	SceTouchData touch;
	sce_paf_memset(&touch, 0, sizeof(touch));
	sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
	if (!touch.reportNum)
	{
		if (m_alphaTouch) m_alphaBubble->Hide(common::transition::Type_FadeinFast);
		m_alphaTouch = false;
		m_alphaCurrent = -1;
		return;
	}
	const int x = touch.report[0].x;
	const int y = touch.report[0].y;
	if (x > 170 || y < 105 || y > 1015) return;
	int letter = (y - 105) * 27 / 910;
	if (letter < 0) letter = 0;
	if (letter > 26) letter = 26;
	m_alphaTouch = true;
	if (letter == m_alphaCurrent) return;
	m_alphaCurrent = letter;
	char shown[2] = { letter < 26 ? (char)('A' + letter) : '#', 0 };
	m_alphaLetter->SetString(ToWide(paf::string(shown)));
	m_alphaBubble->Show(common::transition::Type_Popup1);
	for (uint32_t i = 0; i < page->entries.size(); i++)
	{
		const char *name = page->entries.at(i)->name.c_str();
		unsigned char first = name[0] ? (unsigned char)toupper((unsigned char)name[0]) : 0;
		bool match = letter < 26 ? first == (unsigned char)('A' + letter) : !isalpha(first);
		if (match)
		{
			// The page may have changed while the touch report was being handled.
			// Never send focus to a list that is no longer the active page.
			if (m_pages.empty() || Top() != page || !page->list->IsVisible()) return;
			page->focused = i;
			page->list->SetFocus(0, i, ui::ListView::FOCUS_ALIGN_TYPE_HEAD, NULL);
			break;
		}
	}
}

void BrowserMenu::SetSearchVisible(bool visible)
{
	BrowserPage *page = Top();
	const bool target = visible && !fs::IsRootStyle(page->path);
	// UpdateChrome runs for every push/pop. Reapplying SetPos/SetSize while
	// ScePaf owns a 3D transition mixes the transition transform with the
	// list geometry and can leave the restored page half outside the screen.
	if (target == m_searchVisible) return;
	m_searchVisible = target;
	if (m_searchVisible)
	{
		m_navigationStarted = 0;
		if (page->frame != page->list) ResetNavigationFrame(page->frame);
		m_search->Show(common::transition::Type_Reset);
		UpdateListViewport(page);
		if (page->cellCount > 0)
		{
			page->focused = 0;
			page->list->SetFocus(0, 0, ui::ListView::FOCUS_ALIGN_TYPE_HEAD, NULL);
		}
		m_search->SetFocusedState(true);
		m_search->BeginEdit();
	}
	else
	{
		m_search->ReleaseFocus();
		m_search->Hide(common::transition::Type_Reset);
		UpdateListViewport(page);
		if (page->focused >= 0 && page->focused < (int32_t)page->entries.size())
		{
			page->list->SetFocus(0, page->focused, ui::ListView::FOCUS_ALIGN_TYPE_CENTER, NULL);
		}
	}
}

void BrowserMenu::ToggleSearch()
{
	if (m_pages.empty()) return;
	BrowserPage *page = Top();
	if (!page->loaded || fs::IsRootStyle(page->path))
	{
		return;
	}
	if (m_searchVisible)
	{
		// closing the search shows the whole folder again
		paf::wstring empty;
		m_search->SetString(empty);
		OnSearch();
	}
	SetSearchVisible(!m_searchVisible);
}

void BrowserMenu::CloseSearchForNavigation()
{
	CloseSearch();
}

bool BrowserMenu::CloseSearch()
{
	if (!m_searchVisible) return false;
	paf::wstring empty;
	m_search->SetString(empty);
	FilterSearch(true);
	SetSearchVisible(false);
	return true;
}

void BrowserMenu::SetRowIcon(BrowserPage *page, int32_t index, ui::Widget *button)
{
	if (index < 0 || index >= (int32_t)page->entries.size())
	{
		return;
	}
	if (!button) {
		ui::ListItem *item = page->list->GetListItem(0, index);
		if (item) button = item->FindChild(image_button_list_item);
	}
	if (!button)
	{
		return;
	}
	intrusive_ptr<graph::Surface> tex = Icon(page->opened == index ? tex_ui_parent : IconFor(page->entries.at(index), page->path));
	const fs::Entry *entry = page->entries.at(index);
	if (!page->archiveRoot && entry->kind == fs::Kind_Vpk && settings::Get().showVpkIcons && !fs::IsRootStyle(page->path))
	{
		intrusive_ptr<graph::Surface> bubble = VpkIcon(fs::Join(page->path, entry->name), *entry);
		if (bubble.get()) tex = bubble;
	}
	if (tex.get())
	{
		button->SetTexture(tex);
	}
}

void BrowserMenu::UpdateFtpIndicator()
{
	m_ftpShown = !ftp::IsRunning();
	UpdateBackground();
}

void BrowserMenu::PushPage(const paf::string &path, bool forceDecrypt, bool ownsPsarc, bool browseArchive)
{
	m_focusedButton = NULL;
	// Close search while the list that owns its geometry is still current.
	CloseSearchForNavigation();
	m_navigationStarted = 0;

	paf::string physicalPath = path;
	paf::string logicalPath = path;
	bool ownsMount = false;
	BrowserPage *archiveRoot = m_pages.empty() ? NULL : Top()->archiveRoot;

	if (!m_pages.empty())
	{
		BrowserPage *current = m_pages.back();
		if (strcmp(current->logicalPath.c_str(), current->path.c_str()) != 0 &&
			strncmp(path.c_str(), current->path.c_str(), current->path.size()) == 0)
		{
			logicalPath = current->logicalPath;
			logicalPath += path.c_str() + current->path.size();
		}

		// Manual Open decrypted is not gated by a sce_pfs marker; the old
		// condition skipped valid game containers without that directory.
		const bool supportedPfsRoot = pfsIsProtectedContainer(current->logicalPath.c_str()) != 0;
		if (forceDecrypt && !supportedPfsRoot)
		{
			dialog::OpenError(g_appPlugin, SCE_ERROR_ERRNO_EINVAL);
			return;
		}
		if (!browseArchive && !archiveRoot && supportedPfsRoot && (forceDecrypt ||
			(settings::Get().autoDecrypt && pfsShouldMount(path.c_str()))))
		{
			int32_t mountResult = pfsMount(path.c_str());
			// VitaShell patch fallback: use the base game mount for this title.
			if (mountResult < 0 &&
				(!strncasecmp(current->logicalPath.c_str(), "ux0:patch", 9) ||
				 !strncasecmp(current->logicalPath.c_str(), "grw0:patch", 10)))
			{
				const char *slash = strrchr(path.c_str(), '/');
				paf::string title = slash ? slash + 1 : path.c_str();
				mountResult = pfsMount((paf::string("ux0:app/") + title).c_str());
				if (mountResult < 0)
					mountResult = pfsMount((paf::string("gro0:app/") + title).c_str());
			}
			if (mountResult >= 0 && pfsMountPoint()[0])
			{
				physicalPath = pfsMountPoint();
				ownsMount = true;
			}
			else if (forceDecrypt)
			{
				// Never pretend that an unsuccessful PFS mount is decrypted.
				dialog::OpenError(g_appPlugin,
					mountResult < 0 ? mountResult : SCE_ERROR_ERRNO_EINVAL);
				return;
			}
		}
	}

	// The folder being opened shows the "open" icon in the list it came from.
	if (!m_pages.empty())
	{
		BrowserPage *from = m_pages.back();
		from->opened = from->focused;
		SetRowIcon(from, from->opened);
	}

	BrowserPage *page = new BrowserPage();
	page->opened = -1;
	page->path = physicalPath;
	page->logicalPath = logicalPath;
	page->ownsMount = ownsMount;
	page->ownsPsarc = ownsPsarc;
	page->archiveRoot = browseArchive ? page : archiveRoot;
	page->archiveIndex = NULL;
	page->archiveOutputAdded = false;
	if (archiveRoot) page->archiveSubpath = path.c_str() + archiveRoot->path.size() + 1;
	page->cellCount = 0;
	page->focused = -1;
	page->loaded = false;

	CreatePageList(page);

	const int32_t animation = settings::Get().navigation3D;
	if (!m_pages.empty())
	{
		BrowserPage *current = Top();
		current->list->SetActivate(false);
		if (animation == settings::Navigation_Slider)
		{
			// Slider animates only the incoming page.
			for (uint32_t i = 0; i < m_pages.size(); ++i)
				m_pages.at(i)->frame->Hide(common::transition::Type_Reset);
			page->frame->Hide(common::transition::Type_Reset);
		}
		else
		{
			if (m_pages.size() > 1)
			{
				BrowserPage *older = m_pages.rbegin()[1];
				older->frame->Hide(common::transition::Type_Reset);
				older->frame->SetTransitionComplete(false);
			}
			if (animation == settings::Navigation_Native)
			{
				current->nativeBackPlane = true;
				current->list->Show(common::transition::Type_3D_SlideToBack1);
			}
			else current->frame->Hide(common::transition::Type_FadeinFast);
			current->frame->SetTransitionComplete(false);
		}
	}
	// Do not expose a freshly created PAF list until its cells are committed
	// on the real UI thread. Otherwise the factory may run on the worker.
	page->list->SetActivate(false);

	m_pages.push_back(page);
	UpdateChrome();
	m_emptyText->Hide(common::transition::Type_Reset);
	m_busy->Start();

	Enqueue(new LoadJob(this, page, false));
}

void BrowserMenu::CreatePageList(BrowserPage *page)
{
	const bool native = settings::Get().navigation3D == settings::Navigation_Native;
	Plugin::TemplateOpenParam tmpParam;
	g_appPlugin->TemplateOpen(m_browserRoot, native ? template_list_view_native : template_list_view_generic, tmpParam);
	page->frame = m_browserRoot->GetChild(m_browserRoot->GetChildrenNum() - 1);
	page->list = static_cast<ui::ListView *>(native ? page->frame : page->frame->FindChild(list_view_generic));
	page->nativeBackPlane = false;
	page->nativeGeometryDirty = false;
	page->selectionSpace = false;
	page->list->SetItemFactory(new ListViewCb(this));
	page->list->InsertSegment(0, 1);
	math::v4 cellSize(960.0f, fs::IsRootStyle(page->path) ? k_rowRoot : k_rowFile);
	page->list->SetCellSizeDefault(0, cellSize);
	page->list->SetSegmentLayoutType(0, ui::ListView::LAYOUT_TYPE_LIST);
}

void BrowserMenu::EnsurePageLayout(BrowserPage *page, bool rebuild)
{
	const bool native = settings::Get().navigation3D == settings::Navigation_Native;
	if (!rebuild && native == (page->frame == page->list)) return;

	const bool selectionSpace = page->selectionSpace;
	m_focusedButton = NULL;
	for (uint32_t i = 0; i < m_markRequests.size(); ++i) m_markRequests[i].button = NULL;
	DestroyPageList(page);
	CreatePageList(page);
	page->selectionSpace = selectionSpace;
	page->list->SetActivate(false);
	UpdateListViewport(page);
	if (page->cellCount > 0)
	{
		page->list->InsertCell(0, 0, page->cellCount);
		if (page->focused >= 0)
			page->list->SetFocus(0, page->focused, ui::ListView::FOCUS_ALIGN_TYPE_CENTER, NULL);
	}
	page->list->SetActivate(page->loaded);
}

void BrowserMenu::DestroyPageList(BrowserPage *page)
{
	page->liveRows.clear();
	m_longPressButton = NULL;
	m_touchHold.Cancel();
	m_touchHoldButton = NULL;
	m_touchHoldPage = NULL;
	if (page->list)
	{
		page->list->SetName(static_cast<uint32_t>(0));
		page->list->SetActivate(false);
		page->frame->Hide(common::transition::Type_Reset);
		page->frame->DestroyWidget();
		page->list = NULL;
		page->frame = NULL;
	}
}

void BrowserMenu::FreePage(BrowserPage *page)
{
	if (!page) return;
	DestroyPageList(page);
	fs::FreeList(&page->all);
	page->entries.clear();
	if (page->ownsMount) pfsUmount();
	if (page->ownsPsarc) psarcClose();
	archiveIndexClose(page->archiveIndex);
	delete page;
}

bool BrowserMenu::PopPage()
{
	if (m_pages.empty()) return false;
	m_focusedButton = NULL;
	CloseSearchForNavigation();
	BrowserPage *outgoing = m_pages.back();
	if (!outgoing->loaded) return false;
	const bool refreshParent = outgoing->archiveOutputAdded;
	const bool isLast = m_pages.size() == 1;
	const int32_t animation = settings::Get().navigation3D;
	m_navigationStarted = 0;
	m_pages.pop_back();
	if (!isLast && animation == settings::Navigation_Native && outgoing->frame == outgoing->list)
	{
		outgoing->list->SetName(static_cast<uint32_t>(0));
		outgoing->list->SetActivate(false);
		// ScePaf destroys the outgoing widget when the reverse transition finishes.
		common::transition::DoReverse(-100.0f, outgoing->list, common::transition::Type_3D_SlideFromFront, true, false);
		outgoing->list = NULL;
		outgoing->frame = NULL;
	}
	FreePage(outgoing);

	if (!isLast)
	{
		BrowserPage *current = m_pages.back();
		EnsurePageLayout(current);
		const int32_t wasOpened = current->opened;
		current->opened = -1;
		SetRowIcon(current, wasOpened);
		if (animation == settings::Navigation_Native)
		{
			if (current->nativeBackPlane)
			{
				current->list->Hide(common::transition::Type_3D_SlideToBack1);
				current->nativeGeometryDirty = true;
			}
			current->nativeBackPlane = false;
			current->list->Show(common::transition::Type_Reset);
			current->list->SetTransitionComplete(false);
			if (m_pages.size() > 1 && m_pages.rbegin()[1]->nativeBackPlane)
			{
				ui::ListView *older = m_pages.rbegin()[1]->list;
				older->Show(common::transition::Type_Reset);
				older->SetTransitionComplete(false);
			}
		}
		else if (animation == settings::Navigation_Slider) RevealPage(current, -1);
		else current->frame->Show(common::transition::Type_FadeinFast);
		current->list->SetActivate(current->loaded);
		UpdateChrome();
		if (current->entries.empty()) m_emptyText->Show(common::transition::Type_Reset);
		else m_emptyText->Hide(common::transition::Type_Reset);
		if (refreshParent) Refresh();
	}
	return true;
}

void BrowserMenu::RevealPage(BrowserPage *page, int direction)
{
	ResetNavigationFrame(page->frame);
	m_navigationDirection = direction;
	m_navigationStarted = sceKernelGetProcessTimeWide();
	page->frame->Show(common::transition::Type_Reset);
	page->frame->SetPos(82.0f * direction, 0.0f, 0.0f);
	page->frame->SetScale(0.94f, 0.94f, 1.0f);
}

void BrowserMenu::UpdateNavigation()
{
	if (!m_navigationStarted || m_pages.empty()) return;
	ui::Widget *frame = Top()->frame;
	const uint64_t elapsed = sceKernelGetProcessTimeWide() - m_navigationStarted;
	const uint64_t duration = 220000;
	if (elapsed >= duration)
	{
		ResetNavigationFrame(frame);
		m_navigationStarted = 0;
		return;
	}
	const float remaining = 1.0f - (float)elapsed / duration;
	const float offset = remaining * remaining * remaining;
	frame->SetPos(82.0f * m_navigationDirection * offset, 0.0f, 0.0f);
	const float scale = 1.0f - 0.06f * offset;
	frame->SetScale(scale, scale, 1.0f);
}

void BrowserMenu::Refresh()
{
	if (m_pages.empty() || !Top()->loaded) return;
	BrowserPage *page = Top();
	page->loaded = false;
	m_busy->Start();
	Enqueue(new LoadJob(this, page, true));
}

void BrowserMenu::LoadPage(BrowserPage *page, bool refresh)
{
	// Worker thread does filesystem I/O only. Previously InsertCell/DeleteCell,
	// animations and PAF widget creation ran on FM::JobQueue under a mutex.
	// PAF still saw a foreign thread and crashed in Music and Select.
	fs::EntryList fresh;
	const uint32_t startTime = sceKernelGetProcessTimeLow();
	int32_t ret = 0;
	if (page->path.empty()) fs::ListRoot(&fresh);
	else if (page->path == fs::k_recentPath) fs::ListRecent(&fresh);
	else if (fs::IsRootStyle(page->path)) fs::ListSystem(&fresh);
	else if (page->archiveRoot)
	{
		BrowserPage *archive = page->archiveRoot;
		if (!archive->archiveIndex) ret = archiveIndexOpen(archive->path.c_str(), &archive->archiveIndex);
		if (ret >= 0) ret = fs::ListArchive(archive->archiveIndex, page->archiveSubpath.c_str(), &fresh);
	}
	else ret = fs::ListDirectory(page->path.c_str(), &fresh);
	PerfLog(page->path.c_str(), fresh.size(), sceKernelGetProcessTimeLow() - startTime);
	if (ret < 0)
		PerfLog(common::FormatString("%s [I/O 0x%08X]", page->path.c_str(), (unsigned)ret).c_str(), 0, 0);

	struct PendingLoad
	{
		BrowserMenu *menu;
		BrowserPage *page;
		fs::EntryList fresh;
		int32_t result;
		bool refresh;
	};
	PendingLoad *state = new (std::nothrow) PendingLoad();
	if (!state)
	{
		fs::FreeList(&fresh);
		return;
	}
	state->menu = this;
	state->page = page;
	state->fresh = fresh;
	state->result = ret;
	state->refresh = refresh;
	DeferCall([](void *userdata)
	{
		PendingLoad *state = static_cast<PendingLoad *>(userdata);
		if (!state) return;
		bool stillOwned = false;
		for (uint32_t i = 0; i < state->menu->m_pages.size(); ++i)
			if (state->menu->m_pages.at(i) == state->page) { stillOwned = true; break; }
		if (stillOwned) state->menu->CommitLoad(state->page, &state->fresh, state->result, state->refresh);
		fs::FreeList(&state->fresh);
		delete state;
	}, state);
}

void BrowserMenu::CommitLoad(BrowserPage *page, fs::EntryList *fresh, int32_t ret, bool refresh)
{
	// Runs on PAF MainThreadCallList, after the previous button callback.
	if (!m_pages.empty() && page == Top()) m_focusedButton = NULL;
	paf::string previous;
	std::set<std::string> markedNames;
	if (refresh)
		for (uint32_t i = 0; i < page->all.size(); ++i)
			if (page->all.at(i)->marked) markedNames.insert(page->all.at(i)->name.c_str());
	if (page->focused >= 0 && page->focused < (int32_t)page->entries.size())
		previous = page->entries.at(page->focused)->name;
	if (page->cellCount > 0)
	{
		page->list->DeleteCell(0, 0, page->cellCount);
		page->cellCount = 0;
	}
	page->entries.clear();
	fs::FreeList(&page->all);
	page->all = *fresh;
	fresh->clear(); // ownership of Entry* transferred
	for (uint32_t i = 0; i < page->all.size(); ++i)
		page->all.at(i)->marked = markedNames.count(page->all.at(i)->name.c_str()) != 0;
	page->entries = page->all;
	page->focused = -1;

	if (!m_pages.empty() && page == m_pages.back() && !m_focusAfterRefresh.empty())
	{
		previous = m_focusAfterRefresh;
		m_focusAfterRefresh.clear();
	}
	if (!previous.empty())
		for (uint32_t i = 0; i < page->entries.size(); ++i)
			if (!strcasecmp(page->entries.at(i)->name.c_str(), previous.c_str()))
			{ page->focused = i; break; }

	if (ret < 0)
	{
		if (!m_pages.empty() && page == m_pages.back())
			dialog::OpenError(g_appPlugin, ret);
	}
	else if (!page->entries.empty())
	{
		page->cellCount = page->entries.size();
		page->list->InsertCell(0, 0, page->cellCount);
		if (page->focused >= 0)
			page->list->SetFocus(0, page->focused, ui::ListView::FOCUS_ALIGN_TYPE_CENTER, NULL);
	}
	if (!m_pages.empty() && page == m_pages.back())
	{
		m_busy->Stop();
		if (ret >= 0 && page->entries.empty())
			m_emptyText->Show(common::transition::Type_Reset);
		else m_emptyText->Hide(common::transition::Type_Reset);
		if (!page->loaded)
		{
			const int32_t animation = settings::Get().navigation3D;
			if (animation == settings::Navigation_Slider && !refresh && m_pages.size() > 1)
				RevealPage(page, 1);
			else if (animation == settings::Navigation_Simple)
				page->frame->Show(common::transition::Type_FadeinFast);
			page->list->SetActivate(true);
		}
	}
	page->loaded = true;
	if (!m_pages.empty() && page == Top()) UpdateSelectionToolbar(page);
}

intrusive_ptr<graph::Surface> BrowserMenu::Icon(uint32_t hash)
{
	for (uint32_t i = 0; i < m_iconCount; i++)
	{
		if (m_icons[i].hash == hash)
		{
			return m_icons[i].tex;
		}
	}
	intrusive_ptr<graph::Surface> tex = g_appPlugin->GetTexture(hash);
	if (m_iconCount < sizeof(m_icons) / sizeof(m_icons[0]))
	{
		m_icons[m_iconCount].hash = hash;
		m_icons[m_iconCount].tex = tex;
		m_iconCount++;
	}
	return tex;
}

intrusive_ptr<graph::Surface> BrowserMenu::VpkIcon(const paf::string &path, const fs::Entry &entry)
{
	const uint64_t key = VpkCacheKey(path, entry);
	for (uint32_t i = 0; i < m_vpkIconCount; ++i)
		if (m_vpkIcons[i].key == key) {
			m_vpkIcons[i].lastUsed = ++m_vpkIconClock;
			return m_vpkIcons[i].tex;
		}
	// A fast scroll must not enqueue hundreds of archive reads, bubble renders
	// and UI texture decodes ahead of the currently displayed rows.
	unsigned pending = 0;
	for (uint32_t i = 0; i < m_vpkIconCount; ++i) pending += m_vpkIcons[i].pending;
	if (!s_vpkIconQueue || pending >= 2) return intrusive_ptr<graph::Surface>();

	const uint32_t capacity = sizeof(m_vpkIcons) / sizeof(m_vpkIcons[0]);
	uint32_t slot = m_vpkIconCount;
	if (slot < capacity) ++m_vpkIconCount;
	else
	{
		uint64_t oldest = UINT64_MAX;
		for (uint32_t i = 0; i < capacity; ++i)
		{
			if (m_vpkIcons[i].pending || m_vpkIcons[i].lastUsed >= oldest) continue;
			oldest = m_vpkIcons[i].lastUsed;
			slot = i;
		}
		if (slot == capacity) return intrusive_ptr<graph::Surface>();
	}
	m_vpkIcons[slot].key = key;
	m_vpkIcons[slot].lastUsed = ++m_vpkIconClock;
	m_vpkIcons[slot].pending = true;
	m_vpkIcons[slot].tex.clear();
	if (s_vpkIconQueue)
	{
		common::SharedPtr<job::JobItem> job(new VpkIconJob(path, key));
		if (s_vpkIconQueue->Enqueue(job) < 0) m_vpkIcons[slot].pending = false;
	}
	else m_vpkIcons[slot].pending = false;
	return intrusive_ptr<graph::Surface>();
}

void BrowserMenu::CommitVpkIcon(uint64_t key, const void *png, uint32_t size)
{
	for (uint32_t i = 0; i < m_vpkIconCount; ++i)
	{
		CachedVpkIcon &icon = m_vpkIcons[i];
		if (icon.key != key) continue;
		icon.pending = false;
		if (png && size)
		{
			int32_t res = -1;
			auto file = MemFile::Open(const_cast<void *>(png), size, &res);
			if (res == SCE_PAF_OK)
				icon.tex = graph::Surface::Load(gutil::GetDefaultSurfacePool(), (common::SharedPtr<File> &)file);
		}
		if (!icon.tex.get() || !settings::Get().showVpkIcons) return;
		// GetListItem can refer to a placeholder until the next scroll. Bind the
		// decoded texture to every matching live button, including initial cells
		// and a parent page visible during a native navigation transition.
		for (uint32_t p = 0; p < m_pages.size(); ++p) {
			BrowserPage *page = m_pages.at(p);
			if (page->archiveRoot || fs::IsRootStyle(page->path)) continue;
			for (uint32_t row = 0; row < page->liveRows.size(); ++row) {
				ui::Widget *button = page->liveRows.at(row);
				const int32_t index = (int32_t)button->GetName().GetIDHash();
				if (index < 0 || index >= (int32_t)page->entries.size()) continue;
				const fs::Entry *entry = page->entries.at(index);
				if (entry->kind != fs::Kind_Vpk || VpkCacheKey(fs::Join(page->path, entry->name), *entry) != key) continue;
				button->SetTexture(icon.tex);
			}
		}
		return;
	}
}

void BrowserMenu::PumpVpkIcons()
{
	if (m_pages.empty() || !settings::Get().showVpkIcons) return;
	BrowserPage *page = Top();
	if (!page->loaded || page->archiveRoot || fs::IsRootStyle(page->path)) return;
	// Cache misses deferred by the small work window are retried without any
	// scroll event. Visible rows always get first choice of the available jobs.
	for (uint32_t i = 0; i < page->liveRows.size(); ++i) {
		ui::Widget *button = page->liveRows.at(i);
		const int32_t index = (int32_t)button->GetName().GetIDHash();
		if (index < 0 || index >= (int32_t)page->entries.size()) continue;
		const fs::Entry *entry = page->entries.at(index);
		if (entry->kind == fs::Kind_Vpk) VpkIcon(fs::Join(page->path, entry->name), *entry);
	}
}

void BrowserMenu::ApplyRowHighlight(BrowserPage *page, int32_t index, ui::Widget *button)
{
	if (!page || !button || index < 0 || index >= (int32_t)page->entries.size()) return;
	fs::Entry *entry = page->entries.at(index);
	const bool marked = entry->marked;
	// Never place an overlay above the row or reach into ImageButton's internal
	// draw objects: recycled PAF rows may not have those objects constructed yet.
	// The native checkbox owns the persistent visual state. Keep the filename,
	// details and icon in their normal colors regardless of focus animation.
	ui::Widget *name = button->FindChild(text_list_item_name);
	ui::Widget *info = button->FindChild(text_list_item_info);
	if (name) name->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	if (info) info->SetColor(0.75f, 0.78f, 0.82f, 1.0f);
	ui::Widget *selection = button->GetParent() ? button->GetParent()->FindChild(plane_list_item_selection) : NULL;
	if (selection)
	{
		selection->Hide(common::transition::Type_Reset);
	}
	ui::CheckBox *check = static_cast<ui::CheckBox *>(button->FindChild(check_box_file_selection));
	if (check) {
		bool selecting = marked;
		for (uint32_t i = 0; i < page->entries.size() && !selecting; ++i)
			selecting = page->entries.at(i)->marked;
		// Display only: the full row handles touch, pad and long press. It must
		// never toggle its own state independently of the entry model.
		check->SetActivate(false);
		check->SetCheck(marked, 0.0f, false);
		if (selecting) check->Show(common::transition::Type_Reset);
		else check->Hide(common::transition::Type_Reset);
	}
	ui::Widget *choiceCheck = button->GetParent() ? button->GetParent()->FindChild(plane_list_item_check) : NULL;
	if (choiceCheck) choiceCheck->Hide(common::transition::Type_Reset);
}

void BrowserMenu::StartRowSelection(ListViewCb::StartParam &param)
{
	ui::Widget *button = param.list_item->FindChild(image_button_list_item);
	if (!button) return;
	for (uint32_t i = 0; i < m_pages.size(); ++i)
	{
		BrowserPage *page = m_pages.at(i);
		if (page->list != param.list_view) continue;
		if (param.cell_index < 0 || param.cell_index >= (int32_t)page->entries.size()) return;
		button->SetName(param.cell_index);
		fs::Entry *entry = page->entries.at(param.cell_index);
		if (fs::IsRootStyle(page->path)) FillRootItem(page, button, entry);
		else FillFileItem(button, entry);
		SetRowIcon(page, param.cell_index, button);
		bool registered = false;
		for (uint32_t row = 0; row < page->liveRows.size(); ++row) registered |= page->liveRows.at(row) == button;
		if (!registered) page->liveRows.push_back(button);
		if (!fs::IsRootStyle(page->path)) ApplyRowHighlight(page, param.cell_index, button);
		return;
	}
}

void BrowserMenu::StopRowSelection(ui::ListItem *item)
{
	ui::Widget *selection = item->FindChild(plane_list_item_selection);
	if (selection) selection->SetColor(0.20f, 0.58f, 1.0f, 0.0f);
	ui::Widget *button = item->FindChild(image_button_list_item);
	if (!button) return;
	if (m_focusedButton == button) m_focusedButton = NULL;
	for (uint32_t i = 0; i < m_markRequests.size(); ++i) if (m_markRequests[i].button == button) m_markRequests[i].button = NULL;
	ForgetRow(button);
}

void BrowserMenu::ForgetRow(ui::Widget *button)
{
	if (m_touchHoldButton == button) { m_touchHold.Cancel(); m_touchHoldButton = NULL; m_touchHoldPage = NULL; }
	if (m_longPressButton == button) m_longPressButton = NULL;
	if (m_focusedButton == button) m_focusedButton = NULL;
	for (uint32_t i = 0; i < m_markRequests.size(); ++i) if (m_markRequests[i].button == button) m_markRequests[i].button = NULL;
	for (uint32_t p = 0; p < m_pages.size(); ++p) {
		auto &rows = m_pages.at(p)->liveRows;
		for (uint32_t i = 0; i < rows.size(); ++i) {
			if (rows.at(i) != button) continue;
			rows.erase(rows.begin() + i);
			break;
		}
	}
}

void BrowserMenu::RepaintVisibleRows(BrowserPage *page, ui::Widget *root)
{
	if (!page || !root) return;
	// FindChild searches descendants. Treating a list/container as a row can
	// repaint its first child's label using that container's numeric ID.
	// Only factory-registered row buttons may receive selection updates.
	for (uint32_t i = 0; i < page->liveRows.size(); ++i) {
		ui::Widget *button = page->liveRows.at(i);
		ApplyRowHighlight(page, (int32_t)button->GetName().GetIDHash(), button);
	}
}

void BrowserMenu::BeginRowTouch(ui::Widget *button)
{
	m_longPressButton = NULL;
	m_touchHold.Cancel();
	if (!button || m_pages.empty() || !Top()->loaded || fs::IsRootStyle(Top()->path)) return;
	SceTouchData touch = {};
	if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1) <= 0 || touch.reportNum != 1) return;
	m_touchHoldButton = button;
	m_touchHoldPage = Top();
	m_touchHoldIndex = (int32_t)button->GetName().GetIDHash();
	m_touchHold.Begin(touch.report[0].id, touch.report[0].x, touch.report[0].y, sceKernelGetProcessTimeWide());
}

void BrowserMenu::PollRowTouch()
{
	if (!m_touchHold.active) return;
	if (m_pages.empty() || Top() != m_touchHoldPage || !Top()->loaded || dialog::IsActive() ||
		m_operationRunning || m_searchVisible || !m_root->IsVisible() || !m_root->IsActivated() || !Top()->list->IsVisible()) {
		m_touchHold.Cancel(); return;
	}
	SceTouchData touch = {};
	if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1) <= 0) { m_touchHold.Cancel(); return; }
	if (!m_touchHold.Update(touch.reportNum, touch.report[0].id, touch.report[0].x, touch.report[0].y,
		sceKernelGetProcessTimeWide())) return;
	ui::Widget *button = m_touchHoldButton;
	if (!button) return;
	const int32_t index = (int32_t)button->GetName().GetIDHash();
	if (index != m_touchHoldIndex || index < 0 || index >= (int32_t)Top()->entries.size()) return;
	m_longPressButton = button; // Suppress the release tap, even if already marked.
	if (!Top()->entries.at(index)->marked) OnMarkToggle(index, button);
}

void BrowserMenu::FillFileItem(ui::Widget *button, fs::Entry *entry)
{
	paf::wstring label = ToWide(entry->name);
	button->SetString(L"");
	ui::Widget *nameWidget = button->FindChild(text_list_item_name);
	nameWidget->SetString(label);
	graph::TextObj *labelObj = static_cast<graph::TextObj *>(nameWidget->GetDrawObj(ui::Text::OBJ_TEXT));
	if (labelObj && !label.empty())
	{
		labelObj->SetStyleAttribute(graph::TextStyleAttribute_Point, 0, label.size(), settings::FileFontSize());
	}

	paf::wstring infoWide = ToWide(FileDetails(entry));
	button->FindChild(text_list_item_info)->SetString(infoWide);
}

void BrowserMenu::FillRootItem(BrowserPage *page, ui::Widget *button, fs::Entry *entry)
{
	paf::wstring name;
	if (entry->labelHash)
	{
		name = g_appPlugin->GetString(entry->labelHash);
	}
	else
	{
		// user shortcuts are named after their folder
		const char *path = entry->target.c_str();
		const char *slash = strrchr(path, '/');
		const char *colon = strrchr(path, ':');
		const char *base = slash ? slash + 1 : (colon && colon[1] ? colon + 1 : path);
		name = ToWide(paf::string(base));
	}
	button->FindChild(text_device_name)->SetString(name);

	paf::string info = entry->name;
	if (strcmp(entry->target.c_str(), fs::k_ftpPath) == 0 && ftp::IsRunning())
	{
		ftp::Status st;
		ftp::GetStatus(&st);
		info = common::FormatString("ftp://%s:%u", st.ip, st.port);
	}
	if (entry->capacity)
	{
		// The string table holds the wording ("%s livres de %s"), so format it in UTF-8.
		paf::string pattern;
		paf::wstring patternWide = g_appPlugin->GetString(msg_free_of);
		common::Utf16ToUtf8(patternWide, &pattern);
		paf::string freeSize = format::Size(entry->size);
		paf::string totalSize = format::Size(entry->capacity);
		info += "  -  ";
		info += common::FormatString(pattern.c_str(), freeSize.c_str(), totalSize.c_str());
	}
	paf::wstring infoWide = ToWide(info);
	button->FindChild(text_device_info)->SetString(infoWide);

	ui::Widget *bar = button->FindChild(plane_device_bar);
	if (!entry->capacity)
	{
		bar->Hide(common::transition::Type_Reset);
		return;
	}

	const float used = 1.0f - (float)((double)entry->size / (double)entry->capacity);
	ui::Widget *fill = bar->FindChild(plane_device_bar_fill);
	fill->SetSize(k_barWidth * used, 8.0f, 0.0f);
	if (used > 0.9f)
	{
		fill->SetColor(1.0f, 0.35f, 0.3f, 1.0f); // nearly full
	}
	else
	{
		const float *accent = theme::Accent();
		fill->SetColor(accent[0], accent[1], accent[2], 1.0f);
	}
}

bool BrowserMenu::VolumeBusy(const char *path, void *userdata)
{
	const BrowserMenu *menu = static_cast<BrowserMenu *>(userdata);
	if (menu->m_operationRunning || BackgroundInstallBusy()) return true;
	const size_t length = strlen(path);
	for (uint32_t i = 0; i < menu->m_pages.size(); ++i)
	{
		const BrowserPage *page = menu->m_pages.at(i);
		if (!strncasecmp(page->path.c_str(), path, length) ||
			!strncasecmp(page->logicalPath.c_str(), path, length))
			return true;
	}
	return false;
}

void BrowserMenu::ApplySettings()
{
	theme::ApplyBackground(m_background);
	if (!m_pages.empty())
	{
		BrowserPage *current = Top();
		const bool native = settings::Get().navigation3D == settings::Navigation_Native;
		if (native != (current->frame == current->list))
		{
			CloseSearchForNavigation();
			m_navigationStarted = 0;
			for (uint32_t i = 0; i + 1 < m_pages.size(); ++i)
			{
				BrowserPage *ancestor = m_pages.at(i);
				ancestor->frame->Hide(common::transition::Type_Reset);
				ancestor->nativeBackPlane = false;
			}
			m_focusedButton = NULL;
			EnsurePageLayout(current);
		}
	}
	if (!m_pages.empty() && Top()->loaded) Refresh();
	if (m_pages.size() > 1) ReloadRoot();
}

void BrowserMenu::OnPreviewChanged()
{
	if (m_pages.empty()) return;
	if (Top()->loaded) Refresh();
	if (m_pages.size() > 1) ReloadRoot();
}

void BrowserMenu::OpenPreview(int32_t index)
{
	BrowserPage *page = Top();
	paf::vector<paf::string> paths;
	int32_t start = 0;
	for (int32_t i = 0; i < (int32_t)page->entries.size(); i++)
	{
		fs::Entry *entry = page->entries.at(i);
		if (Previewable(entry))
		{
			if (i == index)
			{
				start = paths.size();
			}
			paths.push_back(fs::Join(page->path, entry->name));
		}
	}
	new PreviewMenu(m_root, paths, start,
		[](void *user) { reinterpret_cast<BrowserMenu *>(user)->OnPreviewChanged(); }, this);
}

ui::ListItem *BrowserMenu::CreateListItem(ui::listview::ItemFactory::CreateParam &param)
{
	Plugin::TemplateOpenParam tmpParam;

	// A list being destroyed is renamed to 0: give it an empty placeholder.
	if (!param.list_view->GetName().GetIDHash())
	{
		return new ui::ListItem(param.parent, 0);
	}

	// Lists under the top page can still request cells during a transition, so
	// resolve the page from the list itself, never from the top of the stack.
	BrowserPage *page = NULL;
	for (uint32_t i = 0; i < m_pages.size(); i++)
	{
		if (m_pages.at(i)->list == param.list_view)
		{
			page = m_pages.at(i);
			break;
		}
	}
	if (!page || param.cell_index < 0 || param.cell_index >= (int32_t)page->entries.size())
	{
		return new ui::ListItem(param.parent, 0);
	}

	fs::Entry *entry = page->entries.at(param.cell_index);

	const bool rootStyle = fs::IsRootStyle(page->path);

	ui::Widget *targetRoot = param.parent;
	g_appPlugin->TemplateOpen(targetRoot, rootStyle ? template_list_item_device : template_list_item_file, tmpParam);
	ui::Widget *item = targetRoot->GetChild(targetRoot->GetChildrenNum() - 1);

	ui::Widget *button = item->FindChild(image_button_list_item);
	button->SetName(param.cell_index);

	const float rowH = rootStyle ? k_rowRoot : k_rowFile;
	item->SetSize(960.0f, rowH, 0.0f);
	button->SetSize(840.0f, rowH, 0.0f);

	if (rootStyle)
	{
		FillRootItem(page, button, entry);
	}
	else
	{
		FillFileItem(button, entry);
		button->FindChild(text_list_item_name)->SetSize(530.0f, 34.0f, 0.0f);
		button->FindChild(text_list_item_info)->SetSize(530.0f, 26.0f, 0.0f);
		page->liveRows.push_back(button);
		ApplyRowHighlight(page, param.cell_index, button);
	}
	button->AddEventCallback(ui::Handler::CB_STATE_TERM,
	[](int32_t, ui::Handler *self, ui::Event *, void *userdata) {
		if (userdata && self) static_cast<BrowserMenu *>(userdata)->ForgetRow(static_cast<ui::Widget *>(self));
	}, this);

	intrusive_ptr<graph::Surface> tex;
	const bool vpk = !rootStyle && entry->kind == fs::Kind_Vpk;
	if (vpk && !page->archiveRoot && settings::Get().showVpkIcons)
		tex = VpkIcon(fs::Join(page->path, entry->name), *entry);
	if (!tex.get()) tex = Icon(page->opened == param.cell_index ? tex_ui_parent : IconFor(entry, page->path));
	if (tex.get())
	{
		button->SetTexture(tex);
	}
	if (vpk)
	{
		math::v3 iconSize;
		float iconValues[4] = { 122.4f, 84.0f, 0.0f, 0.0f };
		memcpy(&iconSize, iconValues, sizeof(iconSize));
		static_cast<ui::ImageButton *>(button)->SetTextureSize(iconSize);
	}

	button->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		if (!userdata || !self) return;
		reinterpret_cast<BrowserMenu *>(userdata)->OnItemDecide(static_cast<ui::Widget *>(self));
	}, this);

	button->AddEventCallback(ui::Handler::CB_FOCUS_IN,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		if (!userdata || !self) return;
		reinterpret_cast<BrowserMenu *>(userdata)->OnItemFocus(static_cast<ui::Widget *>(self));
	}, this);

	// Touch has no focus, so a press also picks the item the options act on.
	button->AddEventCallback(ui::Button::CB_BTN_PRESS,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		if (!userdata || !self) return;
		reinterpret_cast<BrowserMenu *>(userdata)->BeginRowTouch(static_cast<ui::Widget *>(self));
		reinterpret_cast<BrowserMenu *>(userdata)->OnItemFocus(static_cast<ui::Widget *>(self));
	}, this);

	// Some native list rows never emit CB_GESTURE_LONG_PRESS. Start the hold
	// from the actual touch and check duration/movement on the UI frame.
	button->AddEventCallback(ui::Handler::CB_TOUCH_PRESS,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		if (!userdata || !self) return;
		static_cast<BrowserMenu *>(userdata)->BeginRowTouch(static_cast<ui::Widget *>(self));
	}, this);

	return static_cast<ui::ListItem *>(item);
}

// ------------------------------------------------------------------ input

void BrowserMenu::OnBack()
{
	// Circle dismisses the keyboard/search layer and must not also pop a page.
	if (CloseSearch()) return;
	if (!m_pages.empty() && Top()->loaded)
	{
		bool marked = false;
		for (uint32_t i = 0; i < Top()->entries.size(); ++i)
			marked |= Top()->entries.at(i)->marked;
		if (marked)
		{
			DoAction(Action_ClearSelection);
			return;
		}
	}
	// The button itself belongs to a PAF dispatch in progress. Destroying the
	// outgoing ListView within that callback can invalidate its current handler.
	if (m_backPending || m_pages.size() <= 1 || !Top()->loaded) return;
	m_backPending = true;
	m_backPage = Top();
	DeferCall([](void *userdata)
	{
		BrowserMenu *menu = static_cast<BrowserMenu *>(userdata);
		const bool samePage = !menu->m_pages.empty() && menu->Top() == menu->m_backPage;
		menu->m_backPending = false;
		menu->m_backPage = NULL;
		if (samePage && menu->m_pages.size() > 1 && menu->Top()->loaded)
			menu->PopPage();
	}, this);
}

void BrowserMenu::DoActionPublic(Action action)
{
	// Click handlers must not mutate selection or create confirmation dialogs
	// during PAF's CB_BTN_DECIDE dispatch.
	if (m_selectionActionPending || m_pages.empty() || !Top()->loaded) return;
	m_selectionAction = action;
	m_selectionActionPending = true;
	// This action is only issued by the selection toolbar.
	DeferCall([](void *userdata)
	{
		BrowserMenu *menu = static_cast<BrowserMenu *>(userdata);
		menu->m_selectionActionPending = false;
		if (!menu->m_pages.empty() && menu->Top()->loaded)
			menu->DoAction(menu->m_selectionAction);
	}, this);
}

void BrowserMenu::OnSelectButton()
{
	if (m_selectButtonPending) return;
	m_selectButtonPending = true;
	DeferCall([](void *userdata)
	{
		BrowserMenu *menu = static_cast<BrowserMenu *>(userdata);
		menu->m_selectButtonPending = false;
		if (!menu->m_pages.empty()) menu->ApplySelectButton();
	}, this);
}

void BrowserMenu::ApplySelectButton()
{
	if (dialog::IsActive())
	{
		return;
	}
	settings::Config &config = settings::Get();
	if (config.selectFunction == 2)
	{
		if (config.usbDevice < 0)
		{
			new SettingsMenu(m_root, OnSettingsChanged, this, true, VolumeBusy);
			return;
		}
		if (ftp::IsRunning())
		{
			dialog::OpenOk(g_appPlugin, g_appPlugin->GetString(msg_usb),
				g_appPlugin->GetString(msg_usb_ftp_conflict));
			return;
		}
		if (!UsbMenu::Open(m_root, (usb::Device)config.usbDevice))
			dialog::OpenError(g_appPlugin, SCE_ERROR_ERRNO_ENOMEM);
		return;
	}
	DoAction(config.selectFunction == 1 ? Action_Qr : Action_Ftp);
}

void BrowserMenu::JumpTo(bool end)
{
	BrowserPage *page = Top();
	if (!page->loaded || page->entries.empty())
	{
		return;
	}
	int32_t index = end ? (int32_t)page->entries.size() - 1 : 0;
	page->list->SetFocus(0, index, end ? ui::ListView::FOCUS_ALIGN_TYPE_TAIL : ui::ListView::FOCUS_ALIGN_TYPE_HEAD, NULL);
	page->focused = index;
}

void BrowserMenu::OnSearch()
{
	FilterSearch(true);
}

void BrowserMenu::PollSearch()
{
	if (!m_searchVisible || m_pages.empty() || !Top()->loaded) return;
	paf::wstring text;
	m_search->GetString(text);
	paf::string query;
	common::Utf16ToUtf8(text, &query);
	if (query == m_lastSearchQuery) return;
	m_lastSearchQuery = query;
	FilterSearch(false);
}

void BrowserMenu::FilterSearch(bool finishEditing)
{
	BrowserPage *page = Top();
	if (!page->loaded)
	{
		return;
	}
	paf::wstring text;
	m_search->GetString(text);
	paf::string query;
	common::Utf16ToUtf8(text, &query);
	m_lastSearchQuery = query;
	if (finishEditing)
		m_search->EndEdit();
	m_focusedButton = NULL;

	if (page->cellCount > 0)
	{
		page->list->DeleteCell(0, 0, page->cellCount);
	}
	page->entries.clear();
	for (uint32_t i = 0; i < page->all.size(); i++)
	{
		fs::Entry *e = page->all.at(i);
		if (query.empty() || ContainsNoCase(e->name.c_str(), query.c_str()))
		{
			page->entries.push_back(e);
		}
	}
	page->focused = -1;
	page->cellCount = page->entries.size();
	if (page->cellCount > 0)
	{
		page->list->InsertCell(0, 0, page->cellCount);
		// Always display search results starting at their first row,
		// even when the original folder was scrolled far down.
		page->list->SetFocus(0, 0, ui::ListView::FOCUS_ALIGN_TYPE_HEAD, NULL);
		page->focused = 0;
		m_emptyText->Hide(common::transition::Type_Reset);
	}
	else
	{
		m_emptyText->Show(common::transition::Type_Reset);
	}
}

void BrowserMenu::OnForward()
{
	BrowserPage *page = Top();
	if (!page->loaded || page->focused < 0 || page->focused >= (int32_t)page->entries.size())
	{
		return;
	}
	fs::Entry *entry = page->entries.at(page->focused);
	if (entry->isDir) RequestItemDecide(page->focused);
}

void BrowserMenu::OnItemFocus(ui::Widget *wdg)
{
	if (m_pages.empty() || !wdg || !Top()->loaded) return;
	ui::Widget *owner = wdg;
	while (owner && owner != Top()->list) owner = owner->GetParent();
	if (owner != Top()->list) return;
	int32_t idx = wdg->GetName().GetIDHash();
	if (idx >= 0 && idx < (int32_t)Top()->entries.size())
	{
		Top()->focused = idx;
		m_focusedButton = wdg;
	}
}

void BrowserMenu::OnItemDecide(ui::Widget *wdg)
{
	if (m_pages.empty() || !wdg || !Top()->loaded) return;
	if (m_longPressButton == wdg) { m_longPressButton = NULL; return; }
	BrowserPage *page = Top();
	ui::Widget *owner = wdg;
	while (owner && owner != page->list) owner = owner->GetParent();
	if (owner != page->list) return;
	int32_t index = wdg->GetName().GetIDHash();
	bool selectionMode = false;
	for (uint32_t i = 0; i < page->entries.size() && !selectionMode; ++i)
		selectionMode = page->entries.at(i)->marked;
	if (selectionMode && !fs::IsRootStyle(page->path))
	{
		OnMarkToggle(index, wdg);
		return;
	}
	RequestItemDecide(index);
}

void BrowserMenu::RequestItemDecide(int32_t index)
{
	if (m_itemPending || m_pages.empty() || !Top()->loaded ||
		index < 0 || index >= (int32_t)Top()->entries.size()) return;
	m_itemPending = true;
	m_itemPage = Top();
	m_itemIndex = index;
	DeferCall([](void *userdata)
	{
		BrowserMenu *menu = static_cast<BrowserMenu *>(userdata);
		BrowserPage *expected = menu->m_itemPage;
		const int32_t index = menu->m_itemIndex;
		menu->m_itemPending = false;
		menu->m_itemPage = NULL;
		if (!menu->m_pages.empty() && menu->Top() == expected && expected->loaded)
			menu->ApplyItemDecide(index);
	}, this);
}

void BrowserMenu::ApplyItemDecide(int32_t index)
{
	BrowserPage *page = Top();
	if (!page->loaded || index < 0 || index >= (int32_t)page->entries.size()) return;
	page->focused = index;
	bool selectionMode = false;
	for (uint32_t i = 0; i < page->entries.size() && !selectionMode; ++i)
		selectionMode = page->entries.at(i)->marked;
	// Native multi-select behavior: once selection mode is active, a regular
	// tap toggles the touched row instead of opening it.
	if (selectionMode && !fs::IsRootStyle(page->path))
	{
		OnMarkToggle(index);
		return;
	}
	fs::Entry *entry = page->entries.at(index);
	if (entry->isShortcut && !entry->target.empty())
	{
		SceIoStat stat;
		if (sceIoGetstat(entry->target.c_str(), &stat) < 0)
		{
			shortcuts::Remove(entry->target);
			Refresh();
			return;
		}
	}

	const bool rootStyle = fs::IsRootStyle(page->path);
	const paf::string opened = rootStyle ? entry->target : fs::Join(page->path, entry->name);
	if (page->archiveRoot)
	{
		if (entry->isDir) PushPage(opened);
		else OnMarkToggle(index);
		return;
	}
	if (entry->kind != fs::Kind_Device && !page->ownsMount && !psarcContainsPath(opened.c_str()))
		fs::RecordRecent(opened);

	if (strcmp(entry->target.c_str(), fs::k_ftpPath) == 0)
	{
		StartFtp();
	}
	else if (!entry->isDir && DiagnosticView::IsDump(opened.c_str()) && !psarcContainsPath(opened.c_str()))
	{
		DiagnosticView::Open(m_root, opened.c_str(), true);
	}
	else if (rootStyle && entry->kind == fs::Kind_Package && !IsArchive(entry))
	{
		const int32_t result = psarcOpen(opened.c_str());
		if (result >= 0) PushPage(opened, false, true);
		else dialog::OpenError(g_appPlugin, result);
	}
	else if (IsArchive(entry))
	{
		if (!PrepareArchiveExtraction(opened)) return;
		InfoMenu *menu = new InfoMenu(m_root, InfoMenu::Mode_Archive, opened, entry, OnArchiveAnswerCb, this);
		menu->SetArchiveBrowseCallback([](bool accepted, void *userdata)
		{
			BrowserMenu *browser = static_cast<BrowserMenu *>(userdata);
			if (accepted && !browser->m_opSources.empty())
				browser->PushPage(browser->m_opSources.at(0), false, false, true);
		});
	}
	else if (rootStyle && !entry->isDir)
	{
		paf::vector<paf::string> single;
		single.push_back(entry->target);
		if (Previewable(entry)) new PreviewMenu(m_root, single, 0,
			[](void *user) { reinterpret_cast<BrowserMenu *>(user)->OnPreviewChanged(); }, this);
		else if (entry->kind == fs::Kind_Music && musicSupported(entry->name.c_str()))
			MusicMenu::Open(m_root, single, 0);
		else if (entry->kind == fs::Kind_Vpk && !m_operationRunning)
		{
			m_opSources.clear();
			m_opSources.push_back(opened);
			OpenVpkInstallInfo(page, index, opened);
		}
		else if (entry->kind == fs::Kind_Text || entry->kind == fs::Kind_Plugin || entry->kind == fs::Kind_Other)
			new TextView(m_root, opened.c_str());
		else DoAction(Action_Info);
	}
	else if (entry->isDir)
	{
		PushPage(fs::IsRootStyle(page->path) ? entry->target : fs::Join(page->path, entry->name));
	}
	else if (entry->kind == fs::Kind_Package && strcasecmp(strrchr(entry->name.c_str(), '.') ? strrchr(entry->name.c_str(), '.') : "", ".psarc") == 0)
	{
		paf::string archivePath = fs::Join(page->path, entry->name);
		int32_t result = psarcOpen(archivePath.c_str());
		if (result >= 0)
			PushPage(archivePath, false, true);
		else
			dialog::OpenError(g_appPlugin, result);
	}
	else if (Previewable(entry))
	{
		OpenPreview(index);
	}
	else if (entry->kind == fs::Kind_Music && musicSupported(entry->name.c_str()))
	{
		// the folder's songs, starting at this one
		paf::vector<paf::string> songs;
		int32_t start = 0;
		for (int32_t i = 0; i < (int32_t)page->entries.size(); i++)
		{
			fs::Entry *e = page->entries.at(i);
			if (e->kind == fs::Kind_Music && musicSupported(e->name.c_str()))
			{
				if (i == index)
				{
					start = songs.size();
				}
				songs.push_back(fs::Join(page->path, e->name));
			}
		}
		MusicMenu::Open(m_root, songs, start);
	}
	else if (entry->kind == fs::Kind_Vpk)
	{
		if (m_operationRunning) return;
		m_opSources.clear();
		m_opSources.push_back(fs::Join(page->path, entry->name));
		OpenVpkInstallInfo(page, index, m_opSources.at(0));
	}
	else if (entry->kind == fs::Kind_Sfo)
	{
		DoAction(Action_Info);
	}
	else if (entry->kind == fs::Kind_Text || entry->kind == fs::Kind_Other || entry->kind == fs::Kind_Plugin)
	{
		new TextView(m_root, fs::Join(page->path, entry->name).c_str());
	}
	else
	{
		DoAction(Action_Info);
	}
}

void BrowserMenu::OnMarkToggle(int32_t index, ui::Widget *button)
{
	if (m_pages.empty() || !Top()->loaded) return;
	BrowserPage *page = Top();
	if (index < 0) index = page->focused;
	if (index < 0 || index >= (int32_t)page->entries.size()) return;
	if (!button && m_focusedButton && m_focusedButton->GetName().GetIDHash() == index)
		button = m_focusedButton;
	// Native input may report the same press twice before the next UI frame.
	// Coalesce that duplicate, but retain marks on DIFFERENT rows.
	for (uint32_t i = 0; i < m_markRequests.size(); ++i)
		if (m_markRequests[i].page == page && m_markRequests[i].index == index) return;
	MarkRequest request = { page, page->entries.at(index), index, button };
	m_markRequests.push_back(request);
	if (m_markPending) return;
	m_markPending = true;
	DeferCall([](void *userdata)
	{
		BrowserMenu *menu = static_cast<BrowserMenu *>(userdata);
		paf::vector<MarkRequest> requests = menu->m_markRequests;
		menu->m_markRequests.clear();
		menu->m_markPending = false;
		for (uint32_t i = 0; i < requests.size(); ++i) {
			const MarkRequest &request = requests[i];
			if (menu->m_pages.empty() || menu->Top() != request.page || !request.page->loaded ||
				request.index >= (int32_t)request.page->entries.size() ||
				request.page->entries.at(request.index) != request.entry) continue;
			// Applying an earlier mark can rebuild the selection viewport and
			// destroy captured widgets. Resolve the live row again for each mark.
			ui::Widget *live = NULL;
			for (uint32_t r = 0; r < request.page->liveRows.size(); ++r)
				if (request.page->liveRows[r]->GetName().GetIDHash() == request.index) {
					live = request.page->liveRows[r]; break;
				}
			menu->ApplyMarkToggle(request.index, live);
		}
	}, this);
}
void BrowserMenu::ApplyMarkToggle(int32_t index, ui::Widget *button)
{
	if (m_pages.empty() || !Top()->loaded) return;
	BrowserPage *page = Top();
	if (index < 0)
	{
		index = page->focused;
	}
	if (index < 0 || index >= (int32_t)page->entries.size())
	{
		return;
	}

	fs::Entry *entry = page->entries.at(index);
	if (fs::IsRootStyle(page->path))
	{
		return;
	}
	entry->marked = !entry->marked;
	page->focused = index;

	// GetListItem() may return a recycled placeholder until the list scrolls.
	// The callback's button is the real displayed cell, so repaint it directly.
	if (button)
	{
		ui::Widget *owner = button;
		while (owner && owner != page->list) owner = owner->GetParent();
		if (owner != page->list || button->GetName().GetIDHash() != index)
			button = NULL;
	}
	if (button) ApplyRowHighlight(page, index, button);

	RepaintVisibleRows(page, page->list);
	UpdateSelectionToolbar(page);
	// Viewport changes may recreate the initial cells on native navigation.
	RepaintVisibleRows(page, page->list);
}

bool BrowserMenu::AllSelected(const BrowserPage *page) const
{
	if (!page || page->entries.empty()) return false;
	for (uint32_t i = 0; i < page->entries.size(); ++i)
		if (!page->entries.at(i)->marked) return false;
	return true;
}

void BrowserMenu::UpdateSelectionToolbar(BrowserPage *page)
{
	if (!m_selectionAllButton) return;
	bool anyMarked = false;
	if (page && !fs::IsRootStyle(page->path))
		for (uint32_t i = 0; i < page->entries.size() && !anyMarked; ++i)
			anyMarked = page->entries.at(i)->marked;
	if (anyMarked) m_selectionBar->Show(common::transition::Type_Reset);
	else m_selectionBar->Hide(common::transition::Type_Reset);
	if (page && page->selectionSpace != anyMarked)
	{
		page->selectionSpace = anyMarked;
		UpdateListViewport(page);
		if (anyMarked && page->focused >= 0 && page->focused < (int32_t)page->entries.size())
			page->list->SetFocus(0, page->focused, ui::ListView::FOCUS_ALIGN_TYPE_CENTER, NULL);
	}
	m_selectionAllButton->SetString(g_appPlugin->GetString(AllSelected(page) ? msg_deselect_all : msg_select_all));
	const bool archive = page && page->archiveRoot;
	ui::Widget *copy = m_root->FindChild(button_copy_selection_page_browser);
	ui::Widget *move = m_root->FindChild(button_move_selection_page_browser);
	ui::Widget *remove = m_root->FindChild(button_delete_selection_page_browser);
	copy->SetString(g_appPlugin->GetString(archive ? msg_opt_extract : msg_opt_copy));
	move->SetActivate(!archive);
	remove->SetActivate(!archive);
	if (archive)
	{
		move->Hide(common::transition::Type_Reset);
		remove->Hide(common::transition::Type_Reset);
	}
	else
	{
		move->Show(common::transition::Type_Reset);
		remove->Show(common::transition::Type_Reset);
	}
}

void BrowserMenu::UpdateListViewport(BrowserPage *page)
{
	// The native reverse transition retains its layout origin on the restored
	// ListView. Rebuild its widgets once before resizing, retaining the model
	// and marks, so SetPos uses the original template coordinate system.
	if (page->nativeGeometryDirty) EnsurePageLayout(page, true);
	if (page->frame != page->list)
	{
		m_navigationStarted = 0;
		ResetNavigationFrame(page->frame);
	}
	// Both search and selection reserve space in the same viewport.
	const float topInset = m_searchVisible ? 80.0f : 0.0f;
	const float bottomInset = page->selectionSpace ? 68.0f : 0.0f;
	page->list->SetSize(960.0f, 448.0f - topInset - bottomInset, 0.0f);
	page->list->SetPos(0.0f, -272.0f + topInset * 0.5f + bottomInset * 0.5f, 0.0f);
}

void BrowserMenu::SelectAll()
{
	if (m_selectAllPending || m_pages.empty() || !Top()->loaded) return;
	m_selectAllPending = true;
	m_selectAllPage = Top();
	DeferCall([](void *userdata)
	{
		BrowserMenu *menu = static_cast<BrowserMenu *>(userdata);
		BrowserPage *original = menu->m_selectAllPage;
		menu->m_selectAllPending = false;
		menu->m_selectAllPage = NULL;
		if (!menu->m_pages.empty() && menu->Top() == original && original->loaded)
			menu->ApplySelectAll();
	}, this);
}

void BrowserMenu::ApplySelectAll()
{
	if (m_pages.empty() || !Top()->loaded) return;
	BrowserPage *page = Top();
	if (fs::IsRootStyle(page->path)) return;
	const bool select = !AllSelected(page);
	for (uint32_t i = 0; i < page->entries.size(); i++)
		page->entries.at(i)->marked = select;
	// Update instantiated rows in place. Rebuilding every cell on Select All
	// produces heavy PAF allocations for Music-sized directories.
	RepaintVisibleRows(page, page->list);
	UpdateSelectionToolbar(page);
}

void BrowserMenu::OnOptions(OptionGroup group)
{
	if (m_optionsPending || m_pages.empty() || !Top()->loaded) return;
	m_optionsPending = true;
	m_pendingOptionGroup = group;
	DeferCall([](void *userdata)
	{
		BrowserMenu *menu = static_cast<BrowserMenu *>(userdata);
		menu->m_optionsPending = false;
		if (menu->m_pages.empty() || !menu->Top()->loaded) return;
		menu->OpenOptionMenu(menu->m_pendingOptionGroup);
	}, this);
}

void BrowserMenu::OpenOptionMenu(OptionGroup group)
{
	BrowserPage *page = Top();
	const bool atRoot = fs::IsRootStyle(page->path);
	const bool inArchive = page->archiveRoot != NULL;
	const bool hasTarget = page->focused >= 0 && page->focused < (int32_t)page->entries.size();
	const fs::Entry *target = hasTarget ? page->entries.at(page->focused) : NULL;
	bool anyMarked = false;
	uint32_t markedVpks = 0;
	uint32_t markedCount = 0;
	const fs::Entry *markedTarget = NULL;
	for (uint32_t i = 0; i < page->entries.size(); i++)
	{
		const fs::Entry *entry = page->entries.at(i);
		if (!entry->marked) continue;
		anyMarked = true;
		++markedCount;
		markedTarget = entry;
		if (entry->kind == fs::Kind_Vpk && !entry->isDir) ++markedVpks;
	}
	if (hasTarget)
	{
		m_optionTarget = page->focused;
		HighlightOptionTarget(true);
	}

	m_optionActions.clear();
	const bool singleTarget = target && !anyMarked;
	const bool special = target && (target->target == fs::k_systemPath ||
		target->target == fs::k_ftpPath || target->target == fs::k_recentPath);
	m_installFolderPath.clear();
	const fs::Entry *folderTarget = markedCount == 1 ? markedTarget : !anyMarked ? target : NULL;
	if (!atRoot && !inArchive && folderTarget && folderTarget->isDir) {
		paf::string path = folderTarget->target.empty() ? fs::Join(page->path, folderTarget->name) : folderTarget->target;
		if (HasAppSfo(path)) m_installFolderPath = path;
	}
	// Also offer installation while browsing inside an extracted app folder.
	if (!atRoot && !inArchive && !anyMarked && m_installFolderPath.empty() && HasAppSfo(page->path))
		m_installFolderPath = page->path;
	const bool appFolder = !m_installFolderPath.empty();
	switch (group)
	{
	case Options_Main:
		if (inArchive)
		{
			if (target || anyMarked) m_optionActions.push_back(Action_ExtractArchiveMembers);
		}
		else
		{
			if (!atRoot && !m_operationRunning && markedVpks)
				m_optionActions.push_back(markedVpks == 1 ? Action_InstallMarked : Action_InstallQueue);
			else if (appFolder) m_optionActions.push_back(Action_InstallFolder);
			else if (singleTarget && IsArchive(target)) m_optionActions.push_back(Action_Extract);
			else if (!atRoot && singleTarget && IsExportableMedia(target)) m_optionActions.push_back(Action_ExportMedia);
			if (page->path == "ux0:") m_optionActions.push_back(Action_RefreshLiveArea);
			if (!atRoot && !m_clipboard.empty()) m_optionActions.push_back(Action_Paste);
			if (m_undoType != Undo_None) m_optionActions.push_back(Action_Undo);
		}
		m_optionActions.push_back(Action_FileOptions);
		if (!inArchive) m_optionActions.push_back(Action_Connections);
		m_optionActions.push_back(Action_Settings);
		break;

	case Options_Files:
		if (inArchive)
		{
			if (target || anyMarked) m_optionActions.push_back(Action_ExtractArchiveMembers);
			if (anyMarked) m_optionActions.push_back(Action_ClearSelection);
		}
		else if (!atRoot)
		{
			if (appFolder && !m_operationRunning) m_optionActions.push_back(Action_InstallFolder);
			if (!m_clipboard.empty()) m_optionActions.push_back(Action_Paste);
			if (target || anyMarked)
			{
				m_optionActions.push_back(Action_Copy);
				m_optionActions.push_back(Action_Move);
				m_optionActions.push_back(Action_Delete);
			}
			if (singleTarget) m_optionActions.push_back(Action_Rename);
			m_optionActions.push_back(Action_NewFolder);
			if (anyMarked) m_optionActions.push_back(Action_ClearSelection);
		}
		else if (target && target->isShortcut) m_optionActions.push_back(Action_RemoveShortcut);
		m_optionActions.push_back(Action_FileTools);
		m_optionActions.push_back(Action_QuickBack);
		break;

	case Options_Tools:
		if (!inArchive && singleTarget && !special)
		{
			m_optionActions.push_back(Action_Info);
			if (!target->isDir)
			{
				m_optionActions.push_back(Action_Sha1);
				const paf::string path = atRoot ? target->target : fs::Join(page->path, target->name);
				if (!psarcContainsPath(path.c_str())) m_optionActions.push_back(Action_HexViewer);
			}
			if (!atRoot && !target->isShortcut) m_optionActions.push_back(Action_AddShortcut);
			if (!atRoot && target->isDir && pfsIsProtectedContainer(page->logicalPath.c_str()))
				m_optionActions.push_back(Action_Decrypt);
		}
		if (!atRoot && !inArchive && (target || anyMarked)) m_optionActions.push_back(Action_CompressZip);
		if (appFolder && page->path == "ux0:app")
			m_optionActions.push_back(Action_RefreshLiveArea);
		m_optionActions.push_back(Action_Sort);
		m_optionActions.push_back(Action_ToolsBack);
		break;

	case Options_Connections:
		m_optionActions.push_back(Action_Ftp);
		m_optionActions.push_back(Action_Qr);
		m_optionActions.push_back(Action_QuickBack);
	}

	static const uint32_t k_labels[] = {
		msg_opt_select, msg_opt_clear_selection, msg_opt_copy, msg_opt_move, msg_opt_paste,
		msg_opt_delete, msg_opt_rename, msg_opt_new_folder, msg_opt_info, msg_opt_settings,
		msg_quick_files, msg_opt_add_shortcut, msg_opt_remove_shortcut, msg_ftp_server, msg_qr_code,
		msg_sort, msg_sort_date, msg_sort_name, msg_sort_type, msg_decrypt, msg_undo,
		msg_opt_extract, msg_opt_compress_zip, msg_opt_export_media, msg_opt_install_folder,
		msg_opt_refresh_livearea, msg_sort_size, msg_calc_sha1, msg_install_button, msg_install_all
	};

	paf::vector<OptionMenu::Button> buttons;
	for (uint32_t i = 0; i < m_optionActions.size(); i++)
	{
		OptionMenu::Button bt;
		const Action action = m_optionActions.at(i);
		uint32_t label;
		if (action == Action_ExtractArchiveMembers) label = msg_archive_extract_selection;
		else if (action == Action_HexViewer) label = msg_diag_hex;
		else if (action == Action_FileTools) label = msg_quick_tools;
		else if (action == Action_Connections) label = msg_quick_connections;
		else if (action == Action_QuickBack || action == Action_ToolsBack) label = msg_quick_back;
		else label = k_labels[action];
		bt.label = g_appPlugin->GetString(label);
		buttons.push_back(bt);
	}

	OptionMenu *menu = OptionMenu::Create(g_appPlugin, m_root, &buttons,
		group == Options_Main ? 0xd098335eu : page_option_menu_sub);
	if (!menu)
	{
		HighlightOptionTarget(false);
		m_root->SetActivate(true);
	}
}

void BrowserMenu::HighlightOptionTarget(bool highlighted)
{
	if (m_pages.empty() || m_optionTarget < 0) return;
	BrowserPage *page = Top();
	const int32_t index = m_optionTarget;
	if (!highlighted) m_optionTarget = -1;
	ui::ListItem *item = page->list->GetListItem(0, index);
	if (!item) return;
	ui::Widget *button = item->FindChild(image_button_list_item);
	if (!button || (int32_t)button->GetName().GetIDHash() != index) return;
	if (!highlighted)
	{
		button->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
		ApplyRowHighlight(page, index, button);
		return;
	}
	button->SetColor(0.72f, 0.38f, 0.92f, 1.0f);
}

void BrowserMenu::OpenSortMenu()
{
	m_optionActions.clear();
	m_optionActions.push_back(Action_SortDate);
	m_optionActions.push_back(Action_SortName);
	m_optionActions.push_back(Action_SortType);
	m_optionActions.push_back(Action_SortSize);
	m_optionActions.push_back(Action_SortBack);
	static const uint32_t labels[] = { msg_sort_date, msg_sort_name, msg_sort_type, msg_sort_size, msg_quick_back };
	paf::vector<OptionMenu::Button> buttons;
	for (uint32_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++)
	{
		OptionMenu::Button button;
		button.label = g_appPlugin->GetString(labels[i]);
		buttons.push_back(button);
	}
	OptionMenu *menu = OptionMenu::Create(g_appPlugin, m_root, &buttons, page_option_menu_sort);
	if (!menu) m_root->SetActivate(true);
}

void BrowserMenu::OnOption(int32_t index)
{
	if (index >= 0 && index < (int32_t)m_optionActions.size())
	{
		DoAction(m_optionActions.at(index));
	}
}

// ------------------------------------------------------------------ actions

void BrowserMenu::CollectSelection(paf::vector<paf::string> *out)
{
	BrowserPage *page = Top();
	for (uint32_t i = 0; i < page->entries.size(); i++)
	{
		if (page->entries.at(i)->marked)
		{
			out->push_back(fs::Join(page->path, page->entries.at(i)->name));
		}
	}
	if (out->empty() && page->focused >= 0 && page->focused < (int32_t)page->entries.size())
	{
		out->push_back(fs::Join(page->path, page->entries.at(page->focused)->name));
	}
}

void BrowserMenu::SetClipboard(bool isMove)
{
	m_clipboard.clear();
	CollectSelection(&m_clipboard);
	m_clipboardIsMove = isMove;
}

namespace {
	void OnInstallAnswerCb(bool accepted, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->OnInstallAnswer(accepted);
	}

	void OnArchiveAnswerCb(bool accepted, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->OnArchiveAnswer(accepted);
	}

	void OnBackgroundInstallChoiceCb(int32_t choice, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->OnBackgroundInstallChoice(choice);
	}
}

void BrowserMenu::OnInstallAnswer(bool accepted)
{
	if (!accepted || m_opSources.empty()) return;
	char titleid[12] = {};
	const int result = readVpkTitleId(m_opSources.at(0).c_str(), titleid);
	if (result < 0) { dialog::OpenError(g_appPlugin, result); return; }
	if (!strcmp(titleid, FM_BG_APP_TITLEID))
	{
		StartOperation(Op_SelfUpdate);
		return;
	}

	SceIoStat stat;
	memset(&stat, 0, sizeof(stat));
	if (sceIoGetstat(m_opSources.at(0).c_str(), &stat) >= 0 &&
		stat.st_size > 100LL * 1024LL * 1024LL)
	{
		new NoticeMenu(m_root, msg_bg_install_title, msg_bg_install_question,
			msg_bg_install_button, msg_bg_install_now, OnBackgroundInstallChoiceCb, this);
		return;
	}
	StartOperation(Op_Install);
}

void BrowserMenu::OpenVpkInstallInfo(BrowserPage *page, int32_t index, const paf::string &path)
{
	m_installCustomTitle.clear();
	fs::Entry download = {};
	download.kind = fs::Kind_Vpk;
	if (!page)
	{
		SceIoStat stat;
		if (sceIoGetstat(path.c_str(), &stat) >= 0) download.size = stat.st_size;
	}
	const fs::Entry *entry = page ? page->entries.at(index) : &download;
	InfoMenu::IconOrigin origin = {};
	const InfoMenu::IconOrigin *start = NULL;
	if (page && settings::Get().showVpkIcons)
	{
		ui::ListItem *item = page->list->GetListItem(0, index);
		ui::Widget *button = item ? item->FindChild(image_button_list_item) : NULL;
		if (button)
		{
			// The left-aligned ImageButton draws the 122.4-px icon box with a
			// margin of 10 px inside its 840-px row. Its center is the bubble's.
			const float offset = -420.0f + 10.0f + 122.4f * 0.5f;
			const math::v4 center = button->GetPosCenter(0, m_root, math::v4(0.0f, 0.0f, 0.0f, 0.0f));
			origin = { center.x() + offset, center.y(), 84.0f / 120.0f };
			if (origin.x >= -480.0f && origin.x <= 480.0f && origin.y >= -272.0f && origin.y <= 272.0f)
				start = &origin;
		}
	}
	InfoMenu *menu = new InfoMenu(m_root, InfoMenu::Mode_Install, path, entry, OnInstallAnswerCb, this, start);
	if (!menu) return;
	menu->SetInstallTitleCallback([](const paf::string &title, void *userdata)
	{
		static_cast<BrowserMenu *>(userdata)->m_installCustomTitle = title;
	});
}

void BrowserMenu::OnArchiveAnswer(bool accepted)
{
	if (accepted && !m_opSources.empty()) StartOperation(Op_Extract);
}

bool BrowserMenu::PrepareArchiveExtraction(const paf::string &path)
{
	if (m_operationRunning) return false;
	const char *name = strrchr(path.c_str(), '/');
	const bool hasSlash = name != NULL;
	if (!name) name = strrchr(path.c_str(), ':');
	if (!name || !name[1]) return false;
	const paf::string directory(path.c_str(), name - path.c_str() + (hasSlash ? 0 : 1));
	++name;
	const char *dot = strrchr(name, '.');
	paf::string stem = dot && dot != name ? paf::string(name, dot - name) : paf::string(name);
	m_opTargetDir = fs::Join(directory, fs::UniqueName(directory, stem));
	m_opSources.clear();
	m_opSources.push_back(path);
	m_archiveMembers.clear();
	m_archivePassword.clear();
	return true;
}

void BrowserMenu::ExtractArchiveSelection(BrowserPage *page)
{
	if (!page->archiveRoot || !PrepareArchiveExtraction(page->archiveRoot->path)) return;
	for (uint32_t i = 0; i < page->entries.size(); ++i)
	{
		const fs::Entry *entry = page->entries.at(i);
		if (entry->marked) m_archiveMembers.push_back(fs::Join(page->archiveSubpath, entry->name));
	}
	if (m_archiveMembers.empty() && page->focused >= 0 && page->focused < (int32_t)page->entries.size())
		m_archiveMembers.push_back(fs::Join(page->archiveSubpath, page->entries.at(page->focused)->name));
	if (!m_archiveMembers.empty()) StartOperation(Op_Extract);
}

void BrowserMenu::OnBackgroundInstallChoice(int32_t choice)
{
	if (choice != 0)
	{
		StartOperation(Op_Install);
		return;
	}
	StartBackgroundInstall();
}

void BrowserMenu::StartBackgroundInstall()
{
	if (m_opSources.empty()) return;
	BackgroundInstallLog("request-livearea-v3", 0);
	StartOperation(Op_InstallBackground);
}
namespace {
	void OnInputDone(const paf::wstring &text, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->OnNameEntered(text);
	}
}

void BrowserMenu::DoAction(Action action)
{
	BrowserPage *page = Top();
	if (page->archiveRoot)
	{
		if (action == Action_Copy) action = Action_ExtractArchiveMembers;
		if (action != Action_ExtractArchiveMembers && action != Action_ClearSelection &&
			action != Action_Select && action != Action_Settings && action != Action_Sort &&
			action != Action_FileOptions && action != Action_FileTools &&
			action != Action_QuickBack && action != Action_ToolsBack && action != Action_SortBack &&
			action != Action_SortDate && action != Action_SortName && action != Action_SortType &&
			action != Action_SortSize) return;
	}
	if (m_operationRunning && (action == Action_Paste || action == Action_Delete || action == Action_Rename ||
		action == Action_NewFolder || action == Action_Extract || action == Action_CompressZip ||
		action == Action_ExportMedia || action == Action_InstallFolder || action == Action_RefreshLiveArea))
		return;

	switch (action)
	{
	case Action_ExtractArchiveMembers:
		ExtractArchiveSelection(page);
		break;
	case Action_HexViewer:
		if (page->focused >= 0 && page->focused < (int32_t)page->entries.size())
		{
			const fs::Entry *entry = page->entries.at(page->focused);
			const paf::string path = fs::IsRootStyle(page->path) ? entry->target : fs::Join(page->path, entry->name);
			if (!entry->isDir && !psarcContainsPath(path.c_str()))
				DiagnosticView::Open(m_root, path.c_str(), false);
		}
		break;
	case Action_Sha1:
		if (m_operationRunning || page->focused < 0 ||
			page->focused >= (int32_t)page->entries.size()) break;
		{
			const fs::Entry *entry = page->entries.at(page->focused);
			if (entry->isDir) break;
			m_opSources.clear();
			m_opSources.push_back(fs::IsRootStyle(page->path) ? entry->target : fs::Join(page->path, entry->name));
			StartOperation(Op_Sha1);
		}
		break;

	case Action_InstallMarked:
	case Action_InstallQueue:
		if (m_operationRunning || fs::IsRootStyle(page->path)) break;
		{
			m_opSources.clear();
			int32_t first = -1;
			for (uint32_t i = 0; i < page->entries.size(); ++i)
			{
				const fs::Entry *entry = page->entries.at(i);
				if (!entry->marked) continue;
				if (entry->isDir || entry->kind != fs::Kind_Vpk) continue;
				if (first < 0) first = i;
				m_opSources.push_back(fs::Join(page->path, entry->name));
			}
			if (m_opSources.size() == 1)
			{
				OpenVpkInstallInfo(page, first, m_opSources.at(0));
			}
			else if (m_opSources.size() > 1)
			{
				paf::string pattern;
				common::Utf16ToUtf8(g_appPlugin->GetString(msg_install_queue_confirm), &pattern);
				m_pending = Pending_ConfirmInstallQueue;
				dialog::OpenTwoButton(g_appPlugin, g_appPlugin->GetString(msg_install_all),
					ToWide(common::FormatString(pattern.c_str(), (unsigned)m_opSources.size())).c_str(),
					msg_install_button, msg_cancel);
			}
		}
		break;

	case Action_Select:
		OnMarkToggle(-1);
		break;

	case Action_ClearSelection:
		// Clear every mark in one deferred pass. The prior loop called
		// OnMarkToggle for each row, but its pending guard processed only
		// the first mark and left the remaining files selected.
		if (m_selectAllPending || !page->loaded) break;
		m_selectAllPending = true;
		m_selectAllPage = page;
		DeferCall([](void *userdata)
		{
			BrowserMenu *menu = static_cast<BrowserMenu *>(userdata);
			BrowserPage *page = menu->m_selectAllPage;
			menu->m_selectAllPending = false;
			menu->m_selectAllPage = NULL;
			if (menu->m_pages.empty() || menu->Top() != page || !page->loaded)
				return;
			for (uint32_t i = 0; i < page->entries.size(); ++i)
				page->entries.at(i)->marked = false;
			menu->RepaintVisibleRows(page, page->list);
			menu->UpdateSelectionToolbar(page);
		}, this);
		break;

	case Action_Copy:
	case Action_Move:
		// Capture all source paths first, then return to normal navigation so
		// the user can choose the destination folder for Paste.
		SetClipboard(action == Action_Move);
		for (uint32_t i = 0; i < page->entries.size(); ++i)
		{
			page->entries.at(i)->marked = false;
			ui::ListItem *item = page->list->GetListItem(0, i);
			if (!item) continue;
			ui::Widget *button = item->FindChild(image_button_list_item);
			if (button) ApplyRowHighlight(page, i, button);
		}
		UpdateSelectionToolbar(page);
		break;

	case Action_Paste:
		m_opSources = m_clipboard;
		m_opTargetDir = page->path;
		StartOperation(m_clipboardIsMove ? Op_Move : Op_Copy);
		break;

	case Action_Delete:
		m_opSources.clear();
		CollectSelection(&m_opSources);
		if (dialog::OpenDelete(g_appPlugin, m_root, m_opSources))
			m_pending = Pending_ConfirmDelete;
		break;

	case Action_Rename:
	{
		fs::Entry *entry = page->entries.at(page->focused);
		m_inputAction = Action_Rename;
		m_inputTarget = entry->name;
		new TextInput(m_root, g_appPlugin->GetString(msg_rename_title), ToWide(entry->name), OnInputDone, this);
		break;
	}

	case Action_NewFolder:
		m_inputAction = Action_NewFolder;
		new TextInput(m_root, g_appPlugin->GetString(msg_new_folder_title), paf::wstring(), OnInputDone, this);
		break;

	case Action_Extract:
		if (page->focused >= 0 && page->focused < (int32_t)page->entries.size())
		{
			fs::Entry *entry = page->entries.at(page->focused);
			const paf::string path = fs::IsRootStyle(page->path) ? entry->target : fs::Join(page->path, entry->name);
			if (IsArchive(entry) && PrepareArchiveExtraction(path)) StartOperation(Op_Extract);
		}
		break;

	case Action_CompressZip:
		m_opSources.clear();
		CollectSelection(&m_opSources);
		if (!m_opSources.empty())
		{
			const char *path = m_opSources.at(0).c_str();
			const char *slash = strrchr(path, '/');
			paf::string suggested = slash ? slash + 1 : path;
			const char *dot = strrchr(suggested.c_str(), '.');
			if (dot) suggested = paf::string(suggested.c_str(), dot - suggested.c_str());
			suggested += ".zip";
			m_inputAction = Action_CompressZip;
			new TextInput(m_root, g_appPlugin->GetString(msg_opt_compress_zip), ToWide(suggested), OnInputDone, this);
		}
		break;

	case Action_ExportMedia:
		if (page->focused >= 0)
		{
			m_opSources.clear();
			m_opSources.push_back(fs::Join(page->path, page->entries.at(page->focused)->name));
			StartOperation(Op_ExportMedia);
		}
		break;

	case Action_InstallFolder:
	case Action_RefreshLiveArea:
		if (action == Action_RefreshLiveArea && strcmp(page->path.c_str(), "ux0:") == 0)
		{
			m_opSources.clear();
			m_opSources.push_back("ux0:app");
			StartOperation(Op_RefreshLiveArea);
		}
		else if (action == Action_InstallFolder && !m_installFolderPath.empty())
		{
			m_opSources.clear();
			m_opSources.push_back(m_installFolderPath);
			StartOperation(Op_InstallFolder);
		}
		else if (page->focused >= 0)
		{
			m_opSources.clear();
			m_opSources.push_back(fs::Join(page->path, page->entries.at(page->focused)->name));
			StartOperation(Op_RefreshLiveArea);
		}
		break;

	case Action_Settings:
		new SettingsMenu(m_root, OnSettingsChanged, this, false, VolumeBusy);
		break;

	case Action_FileOptions:
		OpenOptionMenu(Options_Files);
		break;

	case Action_FileTools:
		OpenOptionMenu(Options_Tools);
		break;

	case Action_Connections:
		OpenOptionMenu(Options_Connections);
		break;

	case Action_QuickBack:
		OpenOptionMenu(Options_Main);
		break;

	case Action_ToolsBack:
		OpenOptionMenu(Options_Files);
		break;

	case Action_SortBack:
		OpenOptionMenu(Options_Tools);
		break;

	case Action_AddShortcut:
		if (page->focused >= 0)
		{
			shortcuts::Add(fs::Join(page->path, page->entries.at(page->focused)->name));
			SetRowIcon(page, page->focused);
			ReloadRoot();
		}
		break;

	case Action_RemoveShortcut:
		if (page->focused >= 0)
		{
			shortcuts::Remove(page->entries.at(page->focused)->target);
			Refresh();
		}
		break;

	case Action_Ftp:
		StartFtp();
		break;

	case Action_Qr:
		if (!QrMenu::Open(m_root,
		[](const paf::string &payload, void *userdata)
		{
			reinterpret_cast<BrowserMenu *>(userdata)->OnQrResult(payload);
		}, this)) dialog::OpenError(g_appPlugin, SCE_ERROR_ERRNO_ENOMEM);
		break;

	case Action_Undo:
		dialog::OpenPleaseWait(g_appPlugin, NULL, g_appPlugin->GetString(msg_undoing));
		Enqueue(new CallJob(this, &BrowserMenu::RunUndo));
		break;

	case Action_Sort:
		OpenSortMenu();
		break;

	case Action_SortDate:
	case Action_SortName:
	case Action_SortType:
	case Action_SortSize:
		settings::Get().sortMode = action == Action_SortDate ? 1 :
			(action == Action_SortType ? 2 : (action == Action_SortSize ? 3 : 0));
		settings::Save();
		Refresh();
		break;

	case Action_Decrypt:
		if (page->focused >= 0)
			PushPage(fs::Join(page->path, page->entries.at(page->focused)->name), true);
		break;

	case Action_Info:
		if (page->focused >= 0 && page->focused < (int32_t)page->entries.size() &&
			!page->entries.at(page->focused)->isDir)
		{
			fs::Entry *entry = page->entries.at(page->focused);
			const paf::string path = fs::IsRootStyle(page->path) ? entry->target : fs::Join(page->path, entry->name);
			InfoMenu::ResultCallback onSha1 = [](bool accepted, void *userdata)
			{
				if (accepted) static_cast<BrowserMenu *>(userdata)->DoAction(Action_Sha1);
			};
			new InfoMenu(m_root, InfoMenu::Mode_Info, path, entry,
				psarcContainsPath(path.c_str()) ? NULL : onSha1, this);
			break;
		}
		m_pending = Pending_Message;
		dialog::OpenPleaseWait(g_appPlugin, NULL, g_appPlugin->GetString(msg_wait));
		Enqueue(new CallJob(this, &BrowserMenu::RunInfo));
		break;
	}
}

void BrowserMenu::OnNameEntered(const paf::wstring &text)
{
	if (text.empty())
	{
		return;
	}

	paf::string name;
	common::Utf16ToUtf8(text, &name);
	if (!fs::IsValidName(name.c_str()))
	{
		dialog::OpenError(g_appPlugin, SCE_ERROR_ERRNO_EINVAL);
		return;
	}

	BrowserPage *page = Top();
	int32_t ret;
	if (m_inputAction == Action_CompressZip)
	{
		if (name.length() < 4 || strcasecmp(name.c_str() + name.length() - 4, ".zip") != 0)
			name += ".zip";
		m_opTargetDir = fs::Join(page->path, name);
		SceIoStat existing;
		if (sceIoGetstat(m_opTargetDir.c_str(), &existing) >= 0)
		{
			dialog::OpenError(g_appPlugin, SCE_ERROR_ERRNO_EEXIST);
			return;
		}
		StartOperation(Op_CreateZip);
		return;
	}
	if (m_inputAction == Action_Rename)
	{
		if (name == m_inputTarget) return;
		SceIoStat existing;
		if (sceIoGetstat(fs::Join(page->path, name).c_str(), &existing) >= 0)
		{
			m_pendingRenameName = name;
			m_pending = Pending_RenameConflict;
			dialog::OpenTwoButton(g_appPlugin, g_appPlugin->GetString(msg_rename_conflict_title),
				g_appPlugin->GetString(msg_rename_conflict_text), msg_keep_both, msg_cancel);
			return;
		}
		RenameTo(name);
		return;
	}
	else
	{
		ret = sceIoMkdir(fs::Join(page->path, name).c_str(), 0777);
	}

	if (ret < 0)
	{
		dialog::OpenError(g_appPlugin, ret);
		return;
	}
	Refresh();
}

void BrowserMenu::RenameTo(const paf::string &requestedName)
{
	if (m_pages.empty() || !Top()->loaded) return;
	BrowserPage *page = Top();
	const paf::string name = fs::UniqueName(page->path, requestedName);
	const paf::string oldPath = fs::Join(page->path, m_inputTarget);
	const paf::string newPath = fs::Join(page->path, name);
	const int32_t ret = sceIoRename(oldPath.c_str(), newPath.c_str());
	if (ret < 0) { dialog::OpenError(g_appPlugin, ret); return; }
	m_undoType = Undo_Rename;
	m_undoFrom.clear(); m_undoTo.clear();
	m_undoFrom.push_back(oldPath); m_undoTo.push_back(newPath);
	m_focusAfterRefresh = name;
	shortcuts::RenamePath(oldPath, newPath);
	if (m_pages.size() > 1) ReloadRoot();
	Refresh();
}

void BrowserMenu::RunInfo()
{
	BrowserPage *page = Top();
	fs::Entry *entry = page->entries.at(page->focused);

	paf::string text;
	const paf::string fullPath = fs::IsRootStyle(page->path) ? entry->target : fs::Join(page->path, entry->name);
	text = fullPath;
	text += "\n";

	paf::wstring message = ToWide(text);
	if (entry->kind == fs::Kind_Device)
	{
		message += g_appPlugin->GetString(msg_info_size);
		message += L": ";
		message += ToWide(format::Size(entry->capacity));
		message += L"\n";
		message += g_appPlugin->GetString(msg_info_free);
		message += L": ";
		message += ToWide(format::Size(entry->size));
	}
	else
	{
		uint64_t size = 0;
		uint32_t folders = 0, files = 0;
		getPathInfo(fullPath.c_str(), &size, &folders, &files, NULL);

		message += g_appPlugin->GetString(msg_info_size);
		message += L": ";
		message += ToWide(format::Size(size));
		if (entry->isDir)
		{
			message += L"\n";
			message += g_appPlugin->GetString(msg_info_folders);
			message += L": ";
			message += ToWide(common::FormatString("%u", folders ? folders - 1 : 0));
			message += L"\n";
			message += g_appPlugin->GetString(msg_info_files);
			message += L": ";
			message += ToWide(common::FormatString("%u", files));
		}
	}

	dialog::Close();
	dialog::OpenOk(g_appPlugin, g_appPlugin->GetString(msg_info_title), message.c_str());
}

void BrowserMenu::StartOperation(int32_t type)
{
	if (m_operationRunning) return;
	if ((type == Op_Install || type == Op_InstallQueue || type == Op_InstallFolder ||
		type == Op_InstallBackground || type == Op_SelfUpdate || type == Op_RefreshLiveArea) && BackgroundInstallBusy())
	{
		if (type == Op_InstallBackground || type == Op_SelfUpdate)
			BackgroundInstallLog("background-busy", (int32_t)0x80010010);
		dialog::OpenError(g_appPlugin, (int32_t)0x80010010);
		return;
	}
	uint32_t title = msg_deleting;
	if (type == Op_Copy) title = msg_copying;
	else if (type == Op_Move) title = msg_moving;
	else if (type == Op_Install || type == Op_InstallBackground || type == Op_InstallFolder || type == Op_InstallQueue) title = msg_installing;
	else if (type == Op_Sha1) title = msg_calc_sha1;
	else if (type == Op_Extract) title = msg_extracting;
	else if (type == Op_CreateZip) title = msg_compressing;
	else if (type == Op_ExportMedia) title = msg_exporting_media;
	else if (type == Op_RefreshLiveArea) title = msg_refreshing_livearea;
	else if (type == Op_SelfUpdate) title = msg_self_update_title;

	m_opType = type;
	m_operationSummary.clear();
	m_operationRunning = true;
	const bool backgroundInstall = type == Op_InstallFolder;
	m_pending = backgroundInstall ? Pending_None : Pending_Operation;
	s_cancel = false;
	s_lastPercent = 0;

	paf::wstring progressText = g_appPlugin->GetString(title);
	if ((type == Op_Copy || type == Op_Move) && !m_opSources.empty())
	{
		const char *path = m_opSources.at(0).c_str();
		const char *slash = strrchr(path, '/');
		paf::string pattern;
		common::Utf16ToUtf8(paf::wstring(g_appPlugin->GetString(type == Op_Move ? msg_moving_file : msg_copying_file)), &pattern);
		progressText = ToWide(common::FormatString(pattern.c_str(), slash ? slash + 1 : path));
		m_undoFrom.clear();
		m_undoTo.clear();
		m_undoType = Undo_None;
	}
	else if ((type == Op_Install || type == Op_InstallBackground || type == Op_InstallFolder) && !m_opSources.empty())
	{
		const char *path = m_opSources.at(0).c_str();
		const char *slash = strrchr(path, '/');
		progressText += L"\n";
		const bool renamed = type != Op_InstallFolder && !m_installCustomTitle.empty();
		progressText += ToWide(renamed ? m_installCustomTitle.c_str() : (slash ? slash + 1 : path));
	}
	if (!backgroundInstall)
		dialog::OpenProgress(g_appPlugin, NULL, progressText.c_str());
	if (type == Op_Install && !m_opSources.empty())
	{
		VpkInfo info;
		memset(&info, 0, sizeof(info));
		if (readVpkInfo(m_opSources.at(0).c_str(), &info) >= 0 && info.icon)
		{
			void *bubble = NULL;
			uint32_t bubbleSize = 0;
			if (makeBubblePng(info.icon, info.iconSize, &bubble, &bubbleSize) >= 0)
			{
				int32_t res = -1;
				common::SharedPtr<MemFile> file = MemFile::Open(bubble, bubbleSize, &res);
				if (res == SCE_PAF_OK)
					dialog::SetProgressIcon(graph::Surface::Load(gutil::GetDefaultSurfacePool(), (common::SharedPtr<File> &)file));
				free(bubble);
			}
			free(info.icon);
		}
	}
	Enqueue(new CallJob(this, &BrowserMenu::RunOperation));
}

void BrowserMenu::RunOperation()
{
	if (m_opType == Op_Sha1)
	{
		const char *path = m_opSources.at(0).c_str();
		const SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
		if (fd < 0) { QueueFinishOperation(fd); return; }
		SceIoStat stat = {};
		const uint64_t total = sceIoGetstat(path, &stat) >= 0 && stat.st_size > 0 ? stat.st_size : 1;
		uint8_t *buffer = (uint8_t *)malloc(TRANSFER_SIZE);
		if (!buffer)
		{
			sceIoClose(fd);
			QueueFinishOperation((int32_t)0x8001000C);
			return;
		}
		SHA1_CTX context;
		sha1_init(&context);
		uint64_t readBytes = 0;
		int result = 0;
		while (!IsCancelled())
		{
			const int n = sceIoRead(fd, buffer, TRANSFER_SIZE);
			if (n <= 0) { result = n < 0 ? n : 1; break; }
			sha1_update(&context, buffer, n);
			readBytes += n;
			OnProgress(readBytes, total);
		}
		free(buffer);
		sceIoClose(fd);
		if (result > 0)
		{
			uint8_t digest[SHA1_BLOCK_SIZE];
			sha1_final(&context, digest);
			char hex[SHA1_BLOCK_SIZE * 2 + 1];
			for (unsigned i = 0; i < sizeof(digest); ++i)
				snprintf(hex + i * 2, 3, "%02x", (unsigned)digest[i]);
			m_operationSummary = hex;
		}
		QueueFinishOperation(result);
		return;
	}
	if (m_opType == Op_InstallQueue)
	{
		const unsigned count = m_opSources.size();
		unsigned installed = 0, failed = 0;
		paf::string failures;
		for (unsigned i = 0; i < count && !IsCancelled(); ++i)
		{
			const paf::string &path = m_opSources.at(i);
			uint64_t value = 0;
			FileProcessParam param = { &value, 1, NULL, IsCancelled };
			char titleid[12] = {};
			const int result = installVpk(path.c_str(), &param, titleid);
			if (!result) break;
			if (result > 0) ++installed;
			else
			{
				++failed;
				const char *slash = strrchr(path.c_str(), '/');
				if (failed <= 4)
					failures += common::FormatString("\n%s (0x%08X)", slash ? slash + 1 : path.c_str(), (unsigned)result);
			}
			OnProgress(i + 1, count);
		}
		m_queueInstalled = installed;
		m_queueFailed = failed;
		m_operationSummary = failures;
		QueueFinishOperation(1);
		return;
	}
	if (m_opType == Op_InstallBackground || m_opType == Op_SelfUpdate)
	{
		int32_t result = EnsureBackgroundInstaller();
		if (result < 0) { QueueFinishOperation(result); return; }
		FmInstallJob job = {};
		job.magic = FM_QUEUE_MAGIC; job.version = 2; job.task_id = -1;
		job.token = (uint32_t)sceKernelGetSystemTimeWide();
		sceIoMkdir(FM_QUEUE_ROOT, 0777);
		char root[192], source[192], stage[192], icon[256], url[128], filename[32];
		for (unsigned attempt = 0; attempt < 32; ++attempt, ++job.token) {
			fm_queue_path(root, sizeof(root), job.token, "");
			result = sceIoMkdir(root, 0777);
			if (result >= 0 || (uint32_t)result != SCE_ERROR_ERRNO_EEXIST) break;
		}
		if (result < 0) { QueueFinishOperation(result); return; }
		fm_queue_path(source, sizeof(source), job.token, "source.vpk");
		fm_queue_path(stage, sizeof(stage), job.token, "package");
		SceIoStat sourceStat;
		result = sceIoGetstat(m_opSources.at(0).c_str(), &sourceStat);
		job.source_size = result >= 0 ? sourceStat.st_size : 0;
		if (result >= 0) {
			int64_t unpacked = archiveTotalSize(m_opSources.at(0).c_str());
			uint64_t capacity = 0, available = 0;
			result = unpacked < 0 ? (int32_t)unpacked : sceAppMgrGetDevInfo("ux0:", &capacity, &available);
			if (result >= 0 && (job.source_size > UINT64_MAX - (uint64_t)unpacked - 8 * 1024 * 1024 ||
				available < job.source_size + (uint64_t)unpacked + 8 * 1024 * 1024)) result = (int32_t)0x8001001c;
		}
		uint64_t value = 0;
		FileProcessParam param = { &value, 64 * 1024 * 1024, OnProgress, IsCancelled };
		// SceDownload makes its own durable copy. Keep the selected source path
		// instead of copying/extracting the complete VPK inside File Manager.
		if (result >= 0 && m_opSources.at(0).length() >= sizeof(job.source_path)) result = (int32_t)0x80010016;
		if (result >= 0) {
			strcpy(job.source_path, m_opSources.at(0).c_str());
			result = prepareVpkMetadata(job.source_path, &param, job.titleid,
				m_installCustomTitle.c_str(), &job.sfo_crc32);
		}
		if (result > 0 && !IsCancelled()) {
			if ((m_opType == Op_SelfUpdate) != (!strcmp(job.titleid, FM_BG_APP_TITLEID))) result = (int32_t)0x80010016;
			else result = sceIoRename(FM_PACKAGE_DIR, stage);
			if (result >= 0) {
				SfoInfo info = {};
				char sfo[256]; snprintf(sfo, sizeof(sfo), "%s/sce_sys/param.sfo", stage);
				result = readSfoInfo(sfo, &info);
				strncpy(job.title, info.title, sizeof(job.title) - 1);
				job.state = FM_QUEUE_QUEUED;
				if (result >= 0) result = fm_queue_write(&job);
			}
			if (result >= 0) {
				snprintf(filename, sizeof(filename), "fm-%08x.vpk", (unsigned)job.token);
				snprintf(url, sizeof(url), "http://127.0.0.1:%d/%s", FM_QUEUE_PORT, filename);
				snprintf(icon, sizeof(icon), "%s/sce_sys/icon0.png", stage);
				result = fm_bgdl_register(url, job.title, icon, filename, &job.task_id);
			}
			if (result >= 0) result = fm_queue_write(&job);
			if (result >= 0 && m_opType == Op_SelfUpdate) result = fmWriteUpdateReceipt(job.token, stage);
			if (result >= 0) result = 1;
		} else if (IsCancelled()) result = 0;
		if (result <= 0) {
			if (job.task_id >= 0) {
				int cancelled = fm_bgdl_cancel(job.task_id);
				BackgroundInstallLog("cancel-native-task", cancelled);
				job.state = FM_QUEUE_ERROR; job.result = result; fm_queue_write(&job);
				if (cancelled >= 0) removePath(root, NULL);
			} else removePath(root, NULL);
			removePath(FM_PACKAGE_DIR, NULL);
		}
		BackgroundInstallLog("register-native-task", result < 0 ? result : job.task_id);
		QueueFinishOperation(result);
		return;
	}

	if (m_opType == Op_Install)
	{
		uint64_t value = 0;
		FileProcessParam param;
		param.value = &value;
		int64_t total = archiveTotalSize(m_opSources.at(0).c_str());
		param.max = total > 0 ? (uint64_t)total : 1;
		param.SetProgress = OnProgress;
		param.cancelHandler = IsCancelled;
		char titleid[12] = { 0 };
		int32_t result = installVpkWithTitle(m_opSources.at(0).c_str(), &param, titleid, m_installCustomTitle.c_str());
		m_installedTitle = titleid;
		QueueFinishOperation(result);
		return;
	}
	if (m_opType == Op_Extract)
	{
		const unsigned count = m_archiveMembers.size();
		const char **members = count ? (const char **)malloc(count * sizeof(*members)) : NULL;
		if (count && !members) { QueueFinishOperation((int32_t)0x8001000C); return; }
		for (unsigned i = 0; i < count; ++i) members[i] = m_archiveMembers.at(i).c_str();
		const char *source = m_opSources.at(0).c_str();
		ArchiveIndex *index = NULL;
		if (!IsCancelled()) archiveIndexOpen(source, &index);
		const uint64_t total = archiveIndexSize(index, members, count);
		archiveIndexClose(index);
		uint64_t value = 0;
		FileProcessParam param = { &value, total ? total : 1, OnProgress, IsCancelled };
		int32_t result = IsCancelled() ? 0 : archiveExtractSelected(source, m_opTargetDir.c_str(),
			members, count, m_archivePassword.c_str(), &param);
		free(members);
		QueueFinishOperation(result);
		return;
	}
	if (m_opType == Op_CreateZip)
	{
		uint64_t total = 0; uint32_t folders = 0, files = 0;
		for (uint32_t i = 0; i < m_opSources.size(); ++i)
			getPathInfo(m_opSources.at(i).c_str(), &total, &folders, &files, NULL);
		uint64_t value = 0;
		FileProcessParam param = { &value, total ? total : 1, OnProgress, IsCancelled };
		const char **sources = (const char **)malloc(sizeof(char *) * m_opSources.size());
		if (!sources) { QueueFinishOperation((int32_t)0x8001000C); return; }
		for (uint32_t i = 0; i < m_opSources.size(); ++i) sources[i] = m_opSources.at(i).c_str();
		int32_t result = archiveCreateZip(m_opTargetDir.c_str(), sources, m_opSources.size(), &param);
		free(sources);
		QueueFinishOperation(result);
		return;
	}
	if (m_opType == Op_ExportMedia)
	{
		SceIoStat stat; memset(&stat, 0, sizeof(stat));
		sceIoGetstat(m_opSources.at(0).c_str(), &stat);
		uint64_t value = 0;
		FileProcessParam param = { &value, stat.st_size ? stat.st_size : 1, OnProgress, IsCancelled };
		const char *dot = strrchr(m_opSources.at(0).c_str(), '.');
		QueueFinishOperation(exportMediaFile(m_opSources.at(0).c_str(), dot && strcasecmp(dot, ".mp4") == 0, &param));
		return;
	}
	if (m_opType == Op_InstallFolder)
	{
		uint64_t total = 0; uint32_t folders = 0, files = 0;
		getPathInfo(m_opSources.at(0).c_str(), &total, &folders, &files, NULL);
		uint64_t value = 0;
		FileProcessParam param = { &value, total + (uint64_t)folders * DIRECTORY_SIZE, NULL, IsCancelled };
		char titleid[12] = { 0 };
		int32_t result = installAppFolder(m_opSources.at(0).c_str(), &param, titleid);
		m_installedTitle = titleid;
		QueueFinishOperation(result);
		return;
	}
	if (m_opType == Op_RefreshLiveArea)
	{
		char titleid[12] = { 0 };
		uint32_t refreshed = 0;
		int32_t result = strcmp(m_opSources.at(0).c_str(), "ux0:app") == 0 ?
			refreshLiveAreaAll(m_opSources.at(0).c_str(), &refreshed) :
			refreshLiveAreaApp(m_opSources.at(0).c_str(), titleid);
		m_installedTitle = titleid;
		QueueFinishOperation(result);
		return;
	}

	// Copies and deletions report against a total measured up front.
	uint64_t total = 0;
	uint32_t folders = 0, files = 0;
	for (uint32_t i = 0; i < m_opSources.size() && m_opType != Op_Move; i++)
	{
		getPathInfo(m_opSources.at(i).c_str(), &total, &folders, &files, NULL);
	}

	uint64_t value = 0;
	FileProcessParam param;
	param.value = &value;
	param.max = m_opType == Op_Delete ? (uint64_t)(folders + files) : total + (uint64_t)folders * DIRECTORY_SIZE;
	param.SetProgress = OnProgress;
	param.cancelHandler = IsCancelled;

	int32_t result = 1;
	for (uint32_t i = 0; i < m_opSources.size() && result > 0 && !s_cancel; i++)
	{
		const char *src = m_opSources.at(i).c_str();

		if (m_opType == Op_Delete)
		{
			result = removePath(src, &param);
			continue;
		}

		const char *slash = strrchr(src, '/');
		const char *colon = strrchr(src, ':');
		const char *base = slash ? slash + 1 : (colon ? colon + 1 : src);
		paf::string dst = fs::Join(m_opTargetDir, fs::UniqueName(m_opTargetDir, paf::string(base)));

		if (m_opType == Op_Copy)
		{
			result = copyPath(src, dst.c_str(), &param);
		}
		else
		{
			result = movePath(src, dst.c_str(), 0, &param);
			if (result == 1)
			{
				SceIoStat stat;
				if (sceIoGetstat(src, &stat) >= 0)
				{
					// sceIoRename cannot cross devices: copy, then remove the source.
					result = copyPath(src, dst.c_str(), &param);
					if (result > 0)
					{
						result = removePath(src, NULL);
					}
				}
			}
		}
		if (result > 0)
		{
			m_undoFrom.push_back(src);
			m_undoTo.push_back(dst);
		}
	}

	QueueFinishOperation(result);
}

void BrowserMenu::QueueFinishOperation(int32_t result)
{
	// RunOperation executes on the job queue. PAF dialogs, ListView refreshes and
	// page transitions must be completed on the UI thread; doing them on the
	// worker left the browser invalid after LiveArea synchronization.
	m_operationResult = result;
	if (m_finishPending) return;
	m_finishPending = true;
	DeferCall([](void *userdata)
	{
		BrowserMenu *menu = reinterpret_cast<BrowserMenu *>(userdata);
		menu->m_finishPending = false;
		menu->FinishOperation(menu->m_operationResult);
	}, this);
}

void BrowserMenu::FinishOperation(int32_t result)
{
	const int32_t completedType = m_opType;
	m_pending = Pending_None;
	const bool backgroundInstall = completedType == Op_InstallFolder;
	if (!backgroundInstall) dialog::Close();
	if (completedType == Op_SelfUpdate && result > 0)
	{
		BackgroundInstallLog("exit-for-self-update", 0);
		sceKernelExitProcess(0);
		return;
	}
	if (completedType == Op_Extract)
	{
		const bool hadPassword = !m_archivePassword.empty();
		m_archivePassword.clear();
		if (result == FM_ARCHIVE_PASSWORD_REQUIRED)
		{
			m_operationRunning = false;
			TextInput *input = new TextInput(m_root,
				g_appPlugin->GetString(hadPassword ? msg_archive_wrong_password : msg_archive_password),
				paf::wstring(), [](const paf::wstring &text, void *userdata)
			{
				if (text.empty()) return;
				BrowserMenu *menu = static_cast<BrowserMenu *>(userdata);
				common::Utf16ToUtf8(text, &menu->m_archivePassword);
				menu->StartOperation(Op_Extract);
			}, this);
			input->SetPasswordMode();
			return;
		}
		m_archiveMembers.clear();
		if (result > 0 && !m_pages.empty() && Top()->archiveRoot)
			Top()->archiveRoot->archiveOutputAdded = true;
	}

	if (result >= 0 && completedType == Op_Move)
	{
		m_clipboard.clear();
	}
	if (result > 0 && (completedType == Op_Move || completedType == Op_Copy) && !m_undoTo.empty())
		m_undoType = completedType == Op_Move ? Undo_Move : Undo_Copy;

	if (result > 0 && completedType == Op_Delete)
	{
		for (uint32_t i = 0; i < m_opSources.size(); ++i)
			shortcuts::RemovePath(m_opSources.at(i));
	}
	if (result > 0 && completedType == Op_Move)
	{
		for (uint32_t i = 0; i < m_undoFrom.size() && i < m_undoTo.size(); ++i)
			shortcuts::RenamePath(m_undoFrom.at(i), m_undoTo.at(i));
	}
	if (result < 0)
	{
		dialog::OpenError(g_appPlugin, result);
	}
	else if (result > 0 && completedType == Op_InstallBackground)
	{
		BackgroundInstallLog("queued-for-livearea", 0);
		dialog::OpenOk(g_appPlugin, g_appPlugin->GetString(msg_bg_install_title),
			g_appPlugin->GetString(msg_bg_install_queued));
	}
	else if (result > 0 && completedType == Op_Sha1)
	{
		m_pending = Pending_Sha1;
		dialog::OpenTwoButton(g_appPlugin, g_appPlugin->GetString(msg_calc_sha1),
			ToWide(m_operationSummary).c_str(), msg_sha1_compare, msg_exit);
	}
	else if (result > 0 && completedType == Op_InstallQueue)
	{
		paf::string pattern;
		common::Utf16ToUtf8(g_appPlugin->GetString(msg_install_queue_result), &pattern);
		const unsigned incomplete = m_opSources.size() - m_queueInstalled - m_queueFailed;
		paf::string summary = common::FormatString(pattern.c_str(), m_queueInstalled, m_queueFailed, incomplete);
		summary += m_operationSummary;
		dialog::OpenOk(g_appPlugin, g_appPlugin->GetString(msg_install_all), ToWide(summary).c_str());
	}
	else if (result > 0 && (completedType == Op_Install || completedType == Op_InstallFolder))
	{
		// Same panel as the prompt: the bubble, the app's name, OK / Run.
		fs::Entry entry;
		entry.kind = fs::Kind_Vpk;
		entry.isDir = completedType == Op_InstallFolder;
		entry.marked = false;
		SceIoStat stat;
		entry.size = sceIoGetstat(m_opSources.at(0).c_str(), &stat) >= 0 ? stat.st_size : 0;
		if (entry.isDir)
		{
			uint32_t folders = 0, files = 0;
			entry.size = 0;
			getPathInfo(m_opSources.at(0).c_str(), &entry.size, &folders, &files, NULL);
		}
		entry.capacity = 0;
		entry.labelHash = 0;
		entry.iconHash = 0;
		entry.isShortcut = false;
		new InfoMenu(m_root, InfoMenu::Mode_Installed, m_opSources.at(0), &entry,
		[](bool run, void *userdata)
		{
			BrowserMenu *menu = reinterpret_cast<BrowserMenu *>(userdata);
			if (run && !menu->InstalledTitle().empty())
			{
				// As FMVita: start the new app and leave.
				paf::string uri = common::FormatString("psgm:play?titleid=%s", menu->InstalledTitle().c_str());
				sceAppMgrLaunchAppByUri(0xFFFFF, uri.c_str());
				sceKernelExitProcess(0);
			}
		}, this, NULL, completedType == Op_Install ? m_installCustomTitle.c_str() : NULL);
	}
	else if (result > 0 && completedType == Op_ExportMedia)
	{
		dialog::OpenOk(g_appPlugin, g_appPlugin->GetString(msg_opt_export_media), g_appPlugin->GetString(msg_export_media_done));
	}
	else if (result > 0 && completedType == Op_RefreshLiveArea)
	{
		dialog::OpenOk(g_appPlugin, g_appPlugin->GetString(msg_opt_refresh_livearea), g_appPlugin->GetString(msg_refresh_livearea_done));
	}
	// Extraction writes beside the archive; its open virtual listing is unchanged.
	if (completedType != Op_Extract || m_pages.empty() || !Top()->archiveRoot) Refresh();
	if (m_pages.size() > 1) ReloadRoot();
	m_operationRunning = false;
}

void BrowserMenu::RunUndo()
{
	int32_t result = 1;
	for (int32_t i = (int32_t)m_undoTo.size() - 1; i >= 0 && result > 0; i--)
	{
		if (m_undoType == Undo_Copy)
			result = removePath(m_undoTo.at(i).c_str(), NULL);
		else
			result = movePath(m_undoTo.at(i).c_str(), m_undoFrom.at(i).c_str(), 0, NULL);
	}
	FinishUndo(result);
}

void BrowserMenu::FinishUndo(int32_t result)
{
	thread::RMutex::MainThreadMutex()->Lock();
	dialog::Close();
	if (result < 0)
		dialog::OpenError(g_appPlugin, result);
	else
	{
		if (m_undoType == Undo_Move || m_undoType == Undo_Rename)
			for (uint32_t i = 0; i < m_undoTo.size() && i < m_undoFrom.size(); ++i)
				shortcuts::RenamePath(m_undoTo.at(i), m_undoFrom.at(i));
		m_undoType = Undo_None;
		m_undoFrom.clear();
		m_undoTo.clear();
		Refresh();
		if (m_pages.size() > 1) ReloadRoot();
	}
	thread::RMutex::MainThreadMutex()->Unlock();
}

namespace {
	void OnFtpMenuClosed(bool stopped, void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->OnFtpClosed(stopped);
	}
}

void BrowserMenu::StartFtp()
{
	if (dialog::IsActive())
	{
		return;
	}
	int32_t ret = ftp::Start();
	if (ret < 0)
	{
		new NoticeMenu(m_root, msg_wifi_off_title, msg_wifi_off, msg_network_settings, msg_cancel,
		[](int32_t choice, void *userdata)
		{
			if (choice == 0)
			{
				// Opens the system Settings, where Network holds the Wi-Fi options.
				sceAppMgrLaunchAppByUri(0xFFFFF, "settings_dlg:");
			}
		}, this);
		return;
	}
	UpdateFtpIndicator();
	new FtpMenu(m_root, OnFtpMenuClosed, this);
}

void BrowserMenu::OnFtpClosed(bool stopped)
{
	// Files may have changed over FTP; the root also shows whether the server runs.
	UpdateFtpIndicator();
	Refresh();
	if (m_pages.size() > 1)
	{
		ReloadRoot();
	}
}

void BrowserMenu::OnQrResult(const paf::string &payload)
{
	m_scratch = payload;
	if (!strncasecmp(payload.c_str(), "http://", 7) || !strncasecmp(payload.c_str(), "https://", 8))
	{
		m_qrDownload = false;
		m_pending = Pending_None;
		dialog::OpenPleaseWait(g_appPlugin, NULL, g_appPlugin->GetString(msg_qr_checking));
		Enqueue(new CallJob(this, &BrowserMenu::RunQrInspect));
	}
	else
	{
		paf::wstring text = ToWide(payload);
		dialog::OpenOk(g_appPlugin, g_appPlugin->GetString(msg_qr_result), text.c_str());
	}
}

void BrowserMenu::RunQrInspect()
{
	m_qrInspectResult = ftp::EnsureNetwork();
	if (m_qrInspectResult >= 0)
		m_qrInspectResult = inspectDownloadUrl(m_scratch.c_str(), &m_qrInfo);
	DeferCall([](void *userdata)
	{
		reinterpret_cast<BrowserMenu *>(userdata)->FinishQrInspect();
	}, this);
}

void BrowserMenu::FinishQrInspect()
{
	dialog::Close();
	if (m_qrInspectResult < 0)
	{
		dialog::OpenError(g_appPlugin, m_qrInspectResult);
		return;
	}
	m_qrDownload = m_qrInfo.isFile != 0;
	m_pending = Pending_QrOpen;
	if (m_qrDownload)
	{
		paf::string text = m_qrInfo.filename;
		if (m_qrInfo.contentLength)
		{
			text += "\n";
			text += format::Size(m_qrInfo.contentLength);
		}
		dialog::OpenYesNo(g_appPlugin, g_appPlugin->GetString(msg_qr_download_title), ToWide(text).c_str());
	}
	else
	{
		dialog::OpenYesNo(g_appPlugin, g_appPlugin->GetString(msg_qr_open_title), ToWide(m_scratch).c_str());
	}
}

void BrowserMenu::RunQrDownload()
{
	const char *url = m_scratch.c_str();
	paf::string name = m_qrInfo.filename[0] ? m_qrInfo.filename : "download.bin";
	sceIoMkdir("ux0:Downloads", 0777);
	paf::string destination = paf::string("ux0:Downloads/") + name;
	SceIoStat stat;
	for (int n = 1; sceIoGetstat(destination.c_str(), &stat) >= 0; n++)
	{
		const char *dot = strrchr(name.c_str(), '.');
		paf::string stem = dot ? paf::string(name.c_str(), dot - name.c_str()) : name;
		destination = common::FormatString("ux0:Downloads/%s (%d)%s", stem.c_str(), n, dot ? dot : "");
	}
	paf::string part = destination + ".part";
	sceIoRemove(part.c_str());
	int result = ftp::EnsureNetwork();
	if (result >= 0)
	{
		s_cancel = false;
		s_lastPercent = 0;
		result = downloadUrlEx(url, part.c_str(), OnProgress, IsCancelled);
		if (result == 0) result = sceIoRename(part.c_str(), destination.c_str());
	}
	if (result != 0) sceIoRemove(part.c_str());
	m_qrInspectResult = result;
	m_inputTarget = destination;
	DeferCall([](void *userdata)
	{
		BrowserMenu *menu = reinterpret_cast<BrowserMenu *>(userdata);
		dialog::Close();
		if (menu->m_qrInspectResult < 0)
			dialog::OpenError(g_appPlugin, menu->m_qrInspectResult);
		else if (!s_cancel)
		{
			const char *dot = strrchr(menu->m_inputTarget.c_str(), '.');
			if (dot && strcasecmp(dot, ".vpk") == 0)
			{
				menu->m_opSources.clear();
				menu->m_opSources.push_back(menu->m_inputTarget);
				menu->OpenVpkInstallInfo(NULL, -1, menu->m_inputTarget);
			}
			else dialog::OpenOk(g_appPlugin, g_appPlugin->GetString(msg_qr_result), ToWide(menu->m_inputTarget).c_str());
		}
	}, this);
}

void BrowserMenu::ReloadRoot()
{
	if (m_pages.empty()) return;
	BrowserPage *rootPage = m_pages.at(0);
	if (!rootPage->loaded) return;
	rootPage->loaded = false;
	Enqueue(new LoadJob(this, rootPage, true));
}

void BrowserMenu::OnDialog(int32_t buttonCode)
{
	PendingDialog pending = m_pending;

	switch (pending)
	{
	case Pending_ConfirmInstall:
		m_pending = Pending_None;
		if (buttonCode == dialog::ButtonCode_Yes)
		{
			StartOperation(Op_Install);
		}
		break;

	case Pending_ConfirmInstallQueue:
		m_pending = Pending_None;
		if (buttonCode == dialog::ButtonCode_Yes && m_opSources.size() > 1)
			StartOperation(Op_InstallQueue);
		break;

	case Pending_Sha1:
		m_pending = Pending_None;
		if (buttonCode == dialog::ButtonCode_Yes)
		{
			new TextInput(m_root, g_appPlugin->GetString(msg_sha1_expected), paf::wstring(),
				[](const paf::wstring &text, void *userdata)
				{
					if (text.empty()) return;
					BrowserMenu *menu = static_cast<BrowserMenu *>(userdata);
					paf::string input, normalized;
					common::Utf16ToUtf8(text, &input);
					for (const char *p = input.c_str(); *p; ++p)
						if (!isspace((unsigned char)*p)) normalized += paf::string(p, 1);
					bool valid = normalized.size() == SHA1_BLOCK_SIZE * 2;
					for (uint32_t i = 0; valid && i < normalized.size(); ++i)
						valid = isxdigit((unsigned char)normalized.c_str()[i]) != 0;
					const uint32_t message = !valid ? msg_sha1_invalid :
						(strcasecmp(normalized.c_str(), menu->m_operationSummary.c_str()) == 0 ?
							msg_sha1_match : msg_sha1_mismatch);
					dialog::OpenOk(g_appPlugin, g_appPlugin->GetString(msg_calc_sha1),
						g_appPlugin->GetString(message));
				}, this);
		}
		break;

	case Pending_ConfirmDelete:
		m_pending = Pending_None;
		if (buttonCode == dialog::ButtonCode_Yes)
		{
			StartOperation(Op_Delete);
		}
		break;

	case Pending_QrOpen:
		m_pending = Pending_None;
		if (buttonCode == dialog::ButtonCode_Yes && !m_scratch.empty())
		{
			if (m_qrDownload)
			{
				m_pending = Pending_Operation;
				dialog::OpenProgress(g_appPlugin, NULL, g_appPlugin->GetString(msg_qr_downloading));
				Enqueue(new CallJob(this, &BrowserMenu::RunQrDownload));
			}
			else sceAppMgrLaunchAppByUri(0xFFFFF, m_scratch.c_str());
		}
		break;


	case Pending_RenameConflict:
		m_pending = Pending_None;
		if (buttonCode == dialog::ButtonCode_Yes && !m_pendingRenameName.empty())
			RenameTo(m_pendingRenameName);
		m_pendingRenameName.clear();
		break;

	case Pending_Operation:
		// The dialog's only button is Cancel; the worker stops at the next block.
		s_cancel = true;
		break;

	default:
		m_pending = Pending_None;
		break;
	}
}
