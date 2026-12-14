#include <sdk_compat.h>
#include <paf.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "common.h"
#include "format.h"
#include "info_menu.h"
#include "settings.h"
#include "text_input.h"
#include "notice_menu.h"
#include "core/bubble.h"
#include "core/install.h"
#include "core/update_version.h"

using namespace paf;

namespace {

	const int64_t k_maxPreviewFile = 12 * 1024 * 1024;

	paf::string Utf8(uint32_t id)
	{
		paf::string s;
		common::Utf16ToUtf8(paf::wstring(g_appPlugin->GetString(id)), &s);
		return s;
	}

	void SetText(ui::Widget *w, const char *utf8)
	{
		paf::wstring text;
		common::Utf8ToUtf16(utf8, &text);
		w->SetString(text);
	}

	intrusive_ptr<graph::Surface> LoadPng(void *data, uint32_t size)
	{
		int32_t res = -1;
		common::SharedPtr<MemFile> file = MemFile::Open(data, size, &res);
		if (res != SCE_PAF_OK)
		{
			return intrusive_ptr<graph::Surface>();
		}
		return graph::Surface::Load(gutil::GetDefaultSurfacePool(), (common::SharedPtr<File> &)file);
	}
}

InfoMenu::InfoMenu(ui::Widget *parentRoot, Mode mode, const paf::string &path, const fs::Entry *entry,
	ResultCallback cb, void *userdata, const IconOrigin *origin, const char *installedName) :
	m_parentRoot(parentRoot), m_cb(cb), m_userdata(userdata), m_accepted(false), m_installBlocked(false)
{
	Plugin::PageOpenParam openParam;
	openParam.graphics_flag = 0x80;
	openParam.overwrite_draw_priority = 8;
	m_root = g_appPlugin->PageOpen(page_info, openParam);
	m_parentRoot->SetActivate(false);

	m_picture = m_root->FindChild(plane_picture_page_info);
	m_flightPicture = m_root->FindChild(plane_vpk_flight_page_info);
	m_flightPicture->Hide(common::transition::Type_Reset);
	m_spinPicture = mode == Mode_Install && settings::Get().showVpkIcons;
	if (origin) m_pictureOrigin = *origin;
	graph::PlaneObj *po = static_cast<graph::PlaneObj *>(m_picture->GetDrawObj(ui::Plane::OBJ_PLANE));
	po->SetScaleMode(graph::PlaneObj::SCALE_ASPECT_SIZE, graph::PlaneObj::SCALE_ASPECT_SIZE);

	const char *slash = strrchr(path.c_str(), '/');
	const char *name = slash ? slash + 1 : path.c_str();
	paf::string title = name;
	paf::string sizeText = format::Size(entry->size);

	// Picture and details by kind
	bool havePicture = false;
	bool canRenameApp = false;
	bool selfUpdate = false;
	int selfRelation = FM_VERSION_UNKNOWN;
	if (entry->kind == fs::Kind_Vpk)
	{
		VpkInfo info;
		memset(&info, 0, sizeof(info));
		if ((entry->isDir ? readAppFolderInfo(path.c_str(), &info) : readVpkInfo(path.c_str(), &info)) >= 0)
		{
			m_installTitleId = info.titleid;
			selfUpdate = mode == Mode_Install && !entry->isDir &&
				strcmp(info.titleid, FM_BG_APP_TITLEID) == 0;
			if (info.title[0])
			{
				title = info.title;
				canRenameApp = mode == Mode_Install && !entry->isDir;
			}
			AddLine(common::FormatString("%s: %s", Utf8(msg_info_version).c_str(), info.version[0] ? info.version : "-").c_str());
			if (!selfUpdate) AddLine(common::FormatString("%s: %s", Utf8(msg_info_titleid).c_str(), info.titleid).c_str());
			if (selfUpdate) {
				FmBuildInfo package = {}, installed = {};
				selfRelation = fmInspectUpdate(path.c_str(), &package, &installed);
				AddLine(common::FormatString(Utf8(msg_self_installed_version).c_str(),
					installed.version[0] ? installed.version : "?", installed.build[0] ? installed.build : "-").c_str());
				AddLine(common::FormatString(Utf8(msg_self_package_build).c_str(), package.build[0] ? package.build : "-").c_str());
				uint32_t relation = selfRelation == FM_VERSION_NEWER ? msg_self_newer :
					selfRelation == FM_VERSION_OLDER ? msg_self_older : selfRelation == FM_VERSION_SAME ? msg_self_same : msg_self_unknown;
				AddLine(Utf8(relation).c_str());
			}
			if (info.icon)
			{
				void *bubble = NULL;
				uint32_t bubbleSize = 0;
				if (makeBubblePng(info.icon, info.iconSize, &bubble, &bubbleSize) >= 0)
				{
					ShowPicture(bubble, bubbleSize);
					free(bubble);
					havePicture = true;
				}
				free(info.icon);
			}
			if (!entry->isDir && info.assets.fixable)
				AddLine(common::FormatString(Utf8(msg_vpk_assets_fixable).c_str(), info.assets.fixable).c_str());
			if (!entry->isDir && info.assets.invalid)
			{
				m_installBlocked = true;
				AddLine(common::FormatString(Utf8(msg_vpk_assets_invalid).c_str(), info.assets.firstInvalid).c_str());
			}
		}
		if (!selfUpdate) AddLine(common::FormatString("%s: %s", Utf8(msg_info_size).c_str(), sizeText.c_str()).c_str());
	}
	else if (entry->kind == fs::Kind_Sfo)
	{
		SfoInfo info;
		if (readSfoInfo(path.c_str(), &info) < 0)
			AddLine(Utf8(msg_sfo_invalid).c_str());
		else
		{
			if (info.title[0]) title = info.title;
			AddLine(common::FormatString("%s: %s", Utf8(msg_info_titleid).c_str(), info.titleid[0] ? info.titleid : "-").c_str());
			AddLine(common::FormatString("%s: %s", Utf8(msg_info_version).c_str(), info.version[0] ? info.version : "-").c_str());
			AddLine(common::FormatString("%s: %s", Utf8(msg_sfo_category).c_str(), info.category[0] ? info.category : "-").c_str());
		}
	}
	else if (entry->kind == fs::Kind_Image && (int64_t)entry->size <= k_maxPreviewFile)
	{
		int32_t res = -1;
		auto file = LocalFile::Open(path.c_str(), SCE_O_RDONLY, 0, &res);
		if (res == 0)
		{
			intrusive_ptr<graph::Surface> tex = graph::Surface::Load(gutil::GetDefaultSurfacePool(), (common::SharedPtr<File> &)file);
			if (tex.get())
			{
				m_picture->SetTexture(tex, 0, 0);
				havePicture = true;
				AddLine(common::FormatString("%s: %d x %d", Utf8(msg_info_dimensions).c_str(), tex->GetWidth(), tex->GetHeight()).c_str());
			}
		}
		AddLine(common::FormatString("%s: %s", Utf8(msg_info_size).c_str(), sizeText.c_str()).c_str());
		AddLine(path.c_str());
	}
	else
	{
		AddLine(common::FormatString("%s: %s", Utf8(msg_info_size).c_str(), sizeText.c_str()).c_str());
		AddLine(path.c_str());
	}

	if (!havePicture)
	{
		// the file's own icon from the list
		uint32_t icon = tex_ui_file;
		if (entry->kind == fs::Kind_Vpk) icon = tex_ui_vpk_package;
		else if (entry->kind == fs::Kind_Sfo) icon = tex_ui_sfo;
		else if (entry->kind == fs::Kind_Package)
		{
			const char *dot = strrchr(entry->name.c_str(), '.');
			icon = dot && strcasecmp(dot, ".zip") == 0 ? tex_ui_archive : tex_ui_vpk;
		}
		m_picture->SetTexture(g_appPlugin->GetTexture(icon), 0, 0);
	}

	if (mode == Mode_Installed)
	{
		// "Installed "<name>". It is now on the home screen."
		paf::string done = common::FormatString(Utf8(msg_install_done_text).c_str(),
			installedName && *installedName ? installedName : title.c_str());
		m_text = done;
		title = Utf8(msg_install_done_title);
	}
	SetText(m_root->FindChild(text_title_page_info), title.c_str());
	SetText(m_root->FindChild(text_details_page_info), m_text.c_str());
	if (selfUpdate) m_root->FindChild(text_details_page_info)->SetSize(540.0f, 124.0f, 0.0f);
	ui::Widget *editTitle = m_root->FindChild(button_edit_title_page_info);
	if (canRenameApp && !m_installBlocked)
	{
		m_displayTitle = title;
		editTitle->AddEventCallback(ui::Button::CB_BTN_DECIDE,
		[](int32_t, ui::Handler *, ui::Event *, void *userdata)
		{
			static_cast<InfoMenu *>(userdata)->EditInstallTitle();
		}, this);
	}
	else
	{
		editTitle->SetActivate(false);
		editTitle->Hide(common::transition::Type_Reset);
	}

	ui::Widget *question = m_root->FindChild(text_question_page_info);
	ui::Widget *ok = m_root->FindChild(button_ok_page_info);
	ui::Widget *cancel = m_root->FindChild(button_cancel_page_info);
	ui::Widget *browse = m_root->FindChild(button_browse_page_info);
	browse->Hide(common::transition::Type_Reset);
	browse->SetActivate(false);
	if (mode == Mode_Installed)
	{
		question->Hide(common::transition::Type_Reset);
		SetText(ok, Utf8(msg_install_run).c_str());
		SetText(cancel, Utf8(msg_exit).c_str());
		cancel->SetPos(-140.0f, -160.0f, 0.0f);
		ok->SetPos(140.0f, -160.0f, 0.0f);
		cancel->SetKeycode(inputdevice::pad::Data::PAD_ESCAPE);
	}
	else if (mode == Mode_Install)
	{
		uint32_t selfQuestion = selfRelation == FM_VERSION_SAME ? msg_self_same_question :
			selfRelation == FM_VERSION_OLDER ? msg_self_older_question : msg_self_update_question;
		SetText(question, Utf8(m_installBlocked ? msg_vpk_assets_blocked :
			(selfUpdate ? selfQuestion : msg_install_question)).c_str());
		uint32_t selfButton = selfRelation == FM_VERSION_SAME ? msg_self_reinstall :
			selfRelation == FM_VERSION_OLDER ? msg_self_revert : msg_self_update_button;
		SetText(ok, Utf8(selfUpdate ? selfButton : msg_install_button).c_str());
		if (selfUpdate) question->SetSize(720.0f, 68.0f, 0.0f);
		SetText(cancel, Utf8(msg_cancel).c_str());
		cancel->SetKeycode(inputdevice::pad::Data::PAD_ESCAPE);
		if (m_installBlocked)
		{
			ok->Hide(common::transition::Type_Reset);
			cancel->SetPos(0.0f, -160.0f, 0.0f);
		}
	}
	else if (mode == Mode_Archive)
	{
		question->Hide(common::transition::Type_Reset);
		SetText(ok, Utf8(msg_extract_here).c_str());
		SetText(cancel, Utf8(msg_cancel).c_str());
		SetText(browse, Utf8(msg_archive_browse).c_str());
		ok->SetSize(225.0f, 60.0f, 0.0f);
		ok->SetPos(-238.0f, -160.0f, 0.0f);
		cancel->SetSize(225.0f, 60.0f, 0.0f);
		cancel->SetPos(238.0f, -160.0f, 0.0f);
		browse->Show(common::transition::Type_Reset);
		browse->SetActivate(true);
		browse->AddEventCallback(ui::Button::CB_BTN_DECIDE,
		[](int32_t, ui::Handler *, ui::Event *, void *userdata)
		{
			InfoMenu *menu = static_cast<InfoMenu *>(userdata);
			menu->m_cb = menu->m_archiveBrowse;
			menu->Close(true);
		}, this);
		cancel->SetKeycode(inputdevice::pad::Data::PAD_ESCAPE);
	}
	else if (mode == Mode_Info && m_cb)
	{
		question->Hide(common::transition::Type_Reset);
		SetText(ok, Utf8(msg_calc_sha1).c_str());
		SetText(cancel, Utf8(msg_exit).c_str());
		cancel->SetKeycode(inputdevice::pad::Data::PAD_ESCAPE);
	}
	else
	{
		question->Hide(common::transition::Type_Reset);
		cancel->Hide(common::transition::Type_Reset);
		SetText(ok, Utf8(msg_ok).c_str());
		ok->SetPos(0.0f, -150.0f, 0.0f);
		ok->SetKeycode(inputdevice::pad::Data::PAD_ESCAPE);
	}

	ok->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<InfoMenu *>(userdata)->Close(true);
	}, this);
	cancel->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<InfoMenu *>(userdata)->Close(false);
	}, this);
	AnimateModal(m_root->FindChild(plane_panel_page_info));
}

InfoMenu::~InfoMenu()
{
	if (m_pictureStart) common::MainThreadCallList::Unregister(AnimatePicture, this);
	Plugin::PageCloseParam closeParam;
	closeParam.fade = true;
	closeParam.fade_time_ms = 200.0f;
	g_appPlugin->PageClose(page_info, closeParam);
	m_parentRoot->SetActivate(true);
}

void InfoMenu::AddLine(const char *text)
{
	if (!m_text.empty())
	{
		m_text += "\n";
	}
	m_text += text;
}

void InfoMenu::ShowPicture(void *png, uint32_t size)
{
	intrusive_ptr<graph::Surface> tex = LoadPng(png, size);
	if (tex.get())
	{
		m_picture->SetTexture(tex, 0, 0);
		if (m_spinPicture)
		{
			m_picture->Hide(common::transition::Type_Reset);
			m_flightPicture->SetTexture(tex, 0, 0);
			m_flightPicture->Show(common::transition::Type_Reset);
			m_pictureStart = sceKernelGetProcessTimeWide();
			common::MainThreadCallList::Register(AnimatePicture, this);
			AnimatePicture(this);
			return;
		}
		m_picture->SetScale(0.18f, 0.18f, 1.0f);
		m_picture->SetScale(1.0f, 1.0f, 1.0f, new Timer(0.34f, Timer::FUNC_SINE_OUT));
	}
}

void InfoMenu::AnimatePicture(void *userdata)
{
	InfoMenu *menu = static_cast<InfoMenu *>(userdata);
	const uint64_t elapsed = sceKernelGetProcessTimeWide() - menu->m_pictureStart;
	const float t = elapsed >= 690000 ? 1.0f : elapsed / 690000.0f;
	const float ease = t * t * (3.0f - 2.0f * t);
	const float angle = (1.0f - ease) * 6.2831853f;
	const IconOrigin &origin = menu->m_pictureOrigin;
	const float scale = origin.scale + (1.0f - origin.scale) * ease;
	// Project the bubble's circular face as it turns around the vertical axis.
	const float face = cosf(angle);
	ui::Widget *flight = menu->m_flightPicture;
	flight->SetScale(scale * (0.08f + 0.92f * fabsf(face)), scale, 1.0f);
	flight->SetPos(origin.x + (-275.0f - origin.x) * ease,
		origin.y + (75.0f - origin.y) * ease, 0.0f);
	const float light = 0.72f + 0.28f * fabsf(face);
	flight->SetColor(light, light, light, 1.0f);
	if (t >= 1.0f)
	{
		common::MainThreadCallList::Unregister(AnimatePicture, menu);
		flight->Hide(common::transition::Type_Reset);
		menu->m_picture->Show(common::transition::Type_Reset);
		menu->m_pictureStart = 0;
	}
}

void InfoMenu::Close(bool accepted)
{
	if (m_closing || m_editingTitle) return;
	m_closing = true;
	m_root->SetActivate(false);
	m_accepted = accepted;
	DeferCall([](void *p)
	{
		InfoMenu *menu = static_cast<InfoMenu *>(p);
		ResultCallback cb = menu->m_cb;
		void *userdata = menu->m_userdata;
		bool accepted = menu->m_accepted;
		if (accepted && menu->m_installTitleCb)
			menu->m_installTitleCb(menu->m_customTitle, userdata);
		delete menu;
		if (cb)
		{
			cb(accepted, userdata);
		}
	}, this);
}

void InfoMenu::EditInstallTitle()
{
	if (m_closing || m_editingTitle) return;
	m_editingTitle = true;
	DeferCall([](void *userdata)
	{
		InfoMenu *menu = static_cast<InfoMenu *>(userdata);
		paf::wstring initial;
		common::Utf8ToUtf16(menu->m_displayTitle, &initial);
		new TextInput(menu->m_root, g_appPlugin->GetString(msg_install_rename), initial,
		[](const paf::wstring &text, void *data)
		{
			InfoMenu *menu = static_cast<InfoMenu *>(data);
			menu->m_editingTitle = false;
			if (text.empty()) return;
			paf::string title;
			common::Utf16ToUtf8(text, &title);
			const char *start = title.c_str();
			while (*start == ' ') ++start;
			size_t length = strlen(start);
			while (length && start[length - 1] == ' ') --length;
			bool valid = length > 0 && length <= FM_VPK_TITLE_MAX_BYTES;
			for (size_t i = 0; valid && i < length; ++i)
			{
				const unsigned char byte = start[i];
				valid = byte >= 0x20 && byte != 0x7f;
			}
			if (!valid)
			{
				new NoticeMenu(menu->m_root, msg_install_rename, msg_install_rename_invalid, msg_ok, 0, NULL, NULL);
				return;
			}
			menu->m_customTitle = paf::string(start, length);
			menu->m_displayTitle = menu->m_customTitle;
			SetText(menu->m_root->FindChild(text_title_page_info), menu->m_displayTitle.c_str());
		}, menu, true);
	}, this);
}
