#include <sdk_compat.h>
#include <paf.h>
#include <string.h>
#include <psp2/power.h>
#include <psp2/io/stat.h>
#include <psp2/io/dirent.h>
#include <psp2/kernel/processmgr.h>

#include "dialog.h"

#include "common.h"
#include "settings.h"
#include "settings_menu.h"
#include "budgeted_image.h"
#include "core/fs.h"
#include "notice_menu.h"
#include "ftp.h"
#include "usb.h"
#include "install_diagnostic.h"

using namespace paf;

extern "C" int vshIoUmount(int id, int mode, int zero1, int zero2);
extern "C" int _vshIoMount(int id, const char *path, int permission, void *options);

namespace {
	struct Volume { const char *path; int32_t id; int32_t permission; };
	const Volume k_secondaryVolumes[] = {
		{ "uma0:", 0xF00, 0 },
		{ "imc0:", 0xD00, 2 },
		{ "xmc0:", 0xE00, 2 }
	};
	const int32_t k_volumeActionStart = 2;

	bool IsMounted(const Volume &volume)
	{
		const SceUID fd = sceIoDopen(volume.path);
		if (fd < 0) return false;
		sceIoDclose(fd);
		return true;
	}

	const uint32_t k_switchOffOn[] = { tex_switch_off_on_00, tex_switch_off_on_01, tex_switch_off_on_02, tex_switch_off_on_03, tex_switch_off_on_04, tex_switch_off_on_05, tex_switch_off_on_06, tex_switch_off_on_07, tex_switch_off_on_08, tex_switch_off_on_09, tex_switch_off_on_10, tex_switch_off_on_11, tex_switch_off_on_12, tex_switch_off_on_13, tex_switch_off_on_14, tex_switch_off_on_15, tex_switch_off_on_16 };
	const uint32_t k_switchOnOff[] = { tex_switch_on_off_00, tex_switch_on_off_01, tex_switch_on_off_02, tex_switch_on_off_03, tex_switch_on_off_04, tex_switch_on_off_05, tex_switch_on_off_06, tex_switch_on_off_07, tex_switch_on_off_08, tex_switch_on_off_09, tex_switch_on_off_10, tex_switch_on_off_11, tex_switch_on_off_12, tex_switch_on_off_13, tex_switch_on_off_14, tex_switch_on_off_15, tex_switch_on_off_16 };

	void SwitchAnimationTask(void *userdata)
	{
		static_cast<SettingsMenu *>(userdata)->AdvanceSwitchAnimation();
	}

	// Main level rows
	struct SettingsLink { SettingsMenu::Level level; uint32_t label; uint32_t icon; };
	const SettingsLink k_main[] = {
		{ SettingsMenu::Level_Themes, msg_set_themes, tex_new_theme },
		{ SettingsMenu::Level_Interface, msg_set_interface, tex_new_gears },
		{ SettingsMenu::Level_Select, msg_set_select, tex_ui_ftp },
		{ SettingsMenu::Level_AutoDecrypt, msg_set_auto_decrypt, tex_ui_locked },
		{ SettingsMenu::Level_ManualVolumes, msg_set_manual_volumes, tex_ui_usb },
		{ SettingsMenu::Level_InstallPolicy, msg_vpk_livearea, tex_ui_vpk },
        { SettingsMenu::Level_InstallDiagnostic, msg_install_diagnostic, tex_new_gears },
        { SettingsMenu::Level_Commands, msg_set_commands, tex_new_gears },
		{ SettingsMenu::Level_Main, msg_set_about, tex_about }
	};
	const SettingsLink k_interface[] = {
		{ SettingsMenu::Level_FontSize, msg_set_font_size, tex_ui_font_size },
		{ SettingsMenu::Level_InterfaceMode, msg_set_interface_mode, tex_ui_font_size },
		{ SettingsMenu::Level_Gallery, msg_gallery_mode, tex_ui_image },
        { SettingsMenu::Level_PreviewAnimation, msg_preview_animation, tex_ui_anim_options },
		{ SettingsMenu::Level_PreviewOpacity, msg_set_preview_opacity, tex_ui_image },
		{ SettingsMenu::Level_AutoDim, msg_set_auto_dim, tex_ui_image },
		{ SettingsMenu::Level_ShowDetails, msg_set_show_details, tex_ui_text },
		{ SettingsMenu::Level_ShowVpkIcons, msg_set_vpk_icons, tex_ui_vpk },
        { SettingsMenu::Level_ImagePreviews, msg_image_previews, tex_ui_image },
		{ SettingsMenu::Level_MusicCovers, msg_music_covers, tex_ui_musical },
		{ SettingsMenu::Level_Shortcuts, msg_set_shortcuts, tex_ui_favorite_folder },
		{ SettingsMenu::Level_Language, msg_set_language, tex_ui_language },
		{ SettingsMenu::Level_Navigation, msg_set_navigation, tex_ui_anim_options },
		{ SettingsMenu::Level_Recent, msg_set_recent, tex_ui_history },
		{ SettingsMenu::Level_Mp3, msg_set_mp3_player, tex_ui_musical }
	};
	const SettingsLink k_mp3[] = {
		{ SettingsMenu::Level_AutoMinimizeMusic, msg_set_auto_minimize_music, tex_ui_musical },
		{ SettingsMenu::Level_MusicAnimation, msg_set_music_animation, tex_ui_anim_options },
		{ SettingsMenu::Level_MusicOrder, msg_music_order, tex_ui_musical },
		{ SettingsMenu::Level_MusicView, msg_music_view, tex_ui_musical }
	};
	const uint32_t k_installPolicies[]={msg_vpk_livearea_large,msg_vpk_livearea_all,msg_disabled};
    const uint32_t k_installDiagnostics[]={msg_install_diag_service,msg_install_diag_queue,msg_liveareaplus};
	const uint32_t k_musicOrders[] = {msg_music_order_none,msg_music_order_one,msg_music_order_all,msg_music_order_shuffle};
	const uint32_t k_previewAnimations[]={msg_preview_anim_none,msg_transition_fade,msg_preview_anim_scale,msg_music_anim_genius};
	const uint32_t k_musicAnimations[] = { msg_music_anim_normal, msg_music_anim_genius, msg_music_anim_fade };
	enum ThemeRow { Theme_Color, Theme_Solid, Theme_Custom, Theme_Assets, Theme_Count };

	uint32_t ColorIndex(uint32_t row)
	{
		return row >= theme::CustomIndex() ? row + 1 : row;
	}

	const uint32_t k_languages[] = { msg_lang_system, msg_lang_ptbr, msg_lang_en, msg_lang_es, msg_lang_fr, msg_lang_de };
	const uint32_t k_selectFunctions[] = { msg_ftp_server, msg_qr_code, msg_usb };
	const uint32_t k_usbDevices[] = { msg_usb_memory_card, msg_usb_game_card, msg_usb_sd2vita, msg_usb_psvsd };
	const uint32_t k_interfaceModes[] = { msg_interface_normal, msg_interface_reduced, msg_interface_compact };
	const uint32_t k_fontSizes[] = { msg_font_small, msg_font_normal };
	const uint32_t k_enabled[] = { msg_disabled, msg_enabled };
	const uint32_t k_autoDim[] = { msg_auto_dim_no, msg_auto_dim_yes };
	const uint32_t k_navigation[] = { msg_navigation_simple, msg_navigation_native, msg_navigation_slider };
	const settings::NavigationAnimation k_navigationOrder[] = {
		settings::Navigation_Native, settings::Navigation_Slider, settings::Navigation_Simple
	};
	const uint32_t k_themeIcons[] = { tex_theme_graphite, tex_theme_midnight, tex_theme_graphite,
		tex_theme_ocean, tex_theme_purple, tex_theme_emerald, tex_theme_wine, tex_theme_pink,
		tex_ui_image, tex_theme_sony };

	// Button, then what it does
	const uint32_t k_commands[][3] = {
		{ msg_btn_cross, msg_cmd_open, tex_control_cross },
		{ msg_btn_circle, msg_cmd_back, tex_control_circle },
		{ msg_btn_triangle, msg_cmd_options, tex_control_triangle },
		{ msg_btn_square, msg_cmd_mark, tex_control_square },
		{ msg_btn_select, msg_cmd_select, tex_control_select },
		{ msg_btn_start, msg_cmd_search, tex_button_start },
		{ msg_btn_l, msg_cmd_first, tex_control_l },
		{ msg_btn_r, msg_cmd_last, tex_control_r },
		{ msg_btn_left, msg_cmd_parent, tex_control_left },
		{ msg_btn_right, msg_cmd_enter, tex_control_right },
		{ msg_btn_hold, msg_cmd_mark, tex_button_touch },
	};
	const int32_t k_commandCount = sizeof(k_commands) / sizeof(k_commands[0]);

	paf::wstring Str(uint32_t id)
	{
		// Through UTF-8 so the PAF builds the string itself.
		paf::string s;
		common::Utf16ToUtf8(paf::wstring(g_appPlugin->GetString(id)), &s);
		paf::wstring w;
		common::Utf8ToUtf16(s, &w);
		return w;
	}

	paf::wstring Wide(const char *s)
	{
		paf::wstring w;
		common::Utf8ToUtf16(s, &w);
		return w;
	}
}

SettingsMenu::SettingsMenu(ui::Widget *parentRoot, ChangeCallback cb, void *userdata, bool openUsbDevice,
	VolumeBusyCallback volumeBusy) :
	m_parentRoot(parentRoot), m_cb(cb), m_userdata(userdata), m_volumeBusy(volumeBusy), m_level(Level_Main), m_rows(0),
	m_levelQueued(false), m_queuedLevel(Level_Main), m_pendingPower(-1),
	m_switchAnimating(false), m_switchOldRow(-1), m_switchNewRow(-1), m_switchFrame(0), m_switchTick(0)
{
	Plugin::PageOpenParam openParam;
	openParam.graphics_flag = 0x80;
	openParam.overwrite_draw_priority = 8;
	m_root = g_appPlugin->PageOpen(page_settings, openParam);

	m_parentRoot->SetActivate(false);

	ui::Widget *settingsBackground = m_root->FindChild(plane_base_bg_page_settings);
	theme::ApplyBackground(settingsBackground);

	ui::Widget *back = m_root->FindChild(button_back_page_settings);
	back->SetKeycode(inputdevice::pad::Data::PAD_ESCAPE);
	back->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<SettingsMenu *>(userdata)->OnBack();
	}, this);

	m_powerBar = m_root->FindChild(plane_power_actions_page_settings);
	static const uint32_t powerButtons[] = {
		button_power_off_page_settings, button_power_restart_page_settings,
		button_power_sleep_page_settings
	};
	static const uint32_t powerLabels[] = { msg_power_off, msg_power_restart, msg_power_sleep };
	for (int32_t i = 0; i < 3; ++i)
	{
		ui::Widget *button = m_root->FindChild(powerButtons[i]);
		button->SetString(Str(powerLabels[i]));
		button->AddEventCallback(ui::Button::CB_BTN_DECIDE,
		[](int32_t, ui::Handler *self, ui::Event *, void *user)
		{
			uint32_t id = static_cast<ui::Widget *>(self)->GetName().GetIDHash();
			int action = id == button_power_off_page_settings ? 0 :
				(id == button_power_restart_page_settings ? 1 : 2);
			reinterpret_cast<SettingsMenu *>(user)->OnPowerRequested(action);
		}, this);
	}
	m_root->AddEventCallback(dialog::DialogEvent,
	[](int32_t, ui::Handler *, ui::Event *e, void *user)
	{
		reinterpret_cast<SettingsMenu *>(user)->OnPowerDialog(e->GetValue(0));
	}, this);

	m_emptyShortcuts = m_root->FindChild(text_shortcuts_empty_page_settings);
	m_emptyShortcuts->SetString(Str(msg_shortcuts_empty));
	m_emptyShortcuts->Hide(common::transition::Type_Reset);
	m_fontPreview = m_root->FindChild(text_font_preview_page_settings);
	m_fontPreview->SetString(Str(msg_font_preview));
	m_fontPreview->Hide(common::transition::Type_Reset);
	m_fontPreviewLead = m_root->FindChild(text_font_preview_lead_page_settings);
	m_fontPreviewLead->SetString(Str(msg_font_preview_lorem));
	m_fontPreviewLead->Hide(common::transition::Type_Reset);
	m_fontPreviewBody = m_root->FindChild(text_font_preview_body_page_settings);
	m_fontPreviewBody->SetString(Str(msg_font_preview_body));
	m_fontPreviewBody->Hide(common::transition::Type_Reset);
	m_opacitySlider = static_cast<ui::ProgressBarTouch *>(m_root->FindChild(progressbar_preview_opacity_page_settings));
	m_opacityLabel = static_cast<ui::Text *>(m_root->FindChild(text_preview_opacity_page_settings));
	m_opacitySlider->SetMinValue(25);
	m_opacitySlider->SetMaxValue(90);
	m_opacitySlider->AddEventCallback(ui::ProgressBarTouch::CB_PROGRESSBAR_CHANGED,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata)
	{
		reinterpret_cast<SettingsMenu *>(userdata)->OnOpacityChanged();
	}, this);
	m_opacitySlider->Hide(common::transition::Type_Reset);
	m_opacityLabel->Hide(common::transition::Type_Reset);
	m_root->FindChild(button_settings_help)->AddEventCallback(ui::Button::CB_BTN_DECIDE,[](int32_t,ui::Handler*,ui::Event*,void *user){
		if(dialog::IsActive())return;
		SettingsMenu *menu=static_cast<SettingsMenu*>(user);
		dialog::OpenOk(g_appPlugin,Str(msg_help).c_str(),Str(menu->m_hintId).c_str());
	},this);
	m_list = static_cast<ui::ListView *>(m_root->FindChild(list_view_page_settings));
	m_list->SetItemFactory(new ListViewCb(this));
	m_list->InsertSegment(0, 1);
	math::v4 cellSize(960.0f,80.0f*settings::InterfaceScale());
	m_list->SetCellSizeDefault(0, cellSize);
	m_list->SetSegmentLayoutType(0, ui::ListView::LAYOUT_TYPE_LIST);

	ShowLevel(openUsbDevice ? Level_UsbDevice : Level_Main);
	common::MainThreadCallList::Register(SwitchAnimationTask, this);
}

SettingsMenu::~SettingsMenu()
{
	m_root->SetActivate(false);
	m_root->FindChild(button_settings_help)->Hide(common::transition::Type_Reset);
	common::MainThreadCallList::Unregister(SwitchAnimationTask, this);
	m_list->SetName(static_cast<uint32_t>(0));
	Plugin::PageCloseParam closeParam;
	closeParam.fade = true;
	closeParam.fade_time_ms = 200.0f;
	g_appPlugin->PageClose(page_settings, closeParam);
	m_parentRoot->SetActivate(true);
	if (m_cb) m_cb(m_userdata);
}

void SettingsMenu::OnBack()
{
	if (m_level == Level_AutoMinimizeMusic || m_level == Level_MusicAnimation || m_level == Level_MusicOrder || m_level == Level_MusicView)
	{
		QueueLevel(Level_Mp3);
		return;
	}
	if (m_level == Level_ThemeColors)
	{
		QueueLevel(Level_Themes);
		return;
	}
	if(m_level==Level_Background||m_level==Level_AssetTheme){QueueLevel(Level_Themes);return;}
	if(m_level==Level_BackgroundOpacity||m_level==Level_BackgroundTransition){QueueLevel(Level_Background);return;}
	if (m_level == Level_UsbDevice)
	{
		QueueLevel(Level_Select);
		return;
	}
	for (const SettingsLink &link : k_interface)
	{
		if (m_level == link.level)
		{
			QueueLevel(Level_Interface);
			return;
		}
	}
	if (m_level != Level_Main)
	{
		QueueLevel(Level_Main);
		return;
	}
	m_root->SetActivate(false);
	DeferDelete(this);
}

void SettingsMenu::QueueLevel(Level level)
{
	// PAF is still dispatching the selected ListView row callback. Changing
	// its cells synchronously can invalidate the current widget and crash.
	m_queuedLevel = level;
	if (m_levelQueued) return;
	m_levelQueued = true;
	DeferCall([](void *user)
	{
		SettingsMenu *menu = static_cast<SettingsMenu *>(user);
		menu->m_levelQueued = false;
		menu->ShowLevel(menu->m_queuedLevel);
	}, this);
}

void SettingsMenu::OnPowerRequested(int32_t action)
{
	if (m_pendingPower >= 0 || action < 0 || action > 2 || dialog::IsActive()) return;
	static const uint32_t k_prompts[] = {
		msg_power_confirm_off, msg_power_confirm_restart, msg_power_confirm_sleep
	};
	m_pendingPower = action;
	dialog::OpenYesNo(g_appPlugin, g_appPlugin->GetString(msg_opt_settings),
		g_appPlugin->GetString(k_prompts[action]));
}

void SettingsMenu::OnPowerDialog(int32_t buttonCode)
{
	if (m_pendingPower < 0) return;
	const int32_t action = m_pendingPower;
	m_pendingPower = -1;
	if (buttonCode != dialog::ButtonCode_Yes) return;
	// User-level ScePower functions are exactly those used by FMVita.
	// Standby requests shutdown; Suspend enters sleep mode.
	int32_t result = 0;
	if (action == 0) result = scePowerRequestStandby();
	else if (action == 1) result = scePowerRequestColdReset();
	else result = scePowerRequestSuspend();
	if (result < 0) dialog::OpenError(g_appPlugin, result);
}

int32_t SettingsMenu::RowCount(Level level)
{
	switch (level)
	{
	case Level_Main: return sizeof(k_main) / sizeof(k_main[0]);
	case Level_Interface: return sizeof(k_interface) / sizeof(k_interface[0]);
	case Level_Mp3: return sizeof(k_mp3) / sizeof(k_mp3[0]);
	case Level_MusicAnimation: return settings::MusicAnimation_Count;
    case Level_PreviewAnimation:return settings::PreviewAnimation_Count;
	case Level_MusicOrder: return 4;
	case Level_LiveAreaPlus: return 3;
    case Level_InstallPolicy: return 3;
    case Level_InstallDiagnostic: return 3;
	case Level_Themes: return Theme_Count;
	case Level_ThemeColors: return theme::Count() - 1;
	case Level_InterfaceMode: return settings::Interface_Count;
	case Level_Background: return 6;
	case Level_BackgroundOpacity: return 0;
	case Level_BackgroundTransition: return settings::BackgroundTransition_Count;
	case Level_AssetTheme: return theme::AssetCount()+1;
	case Level_FontSize: return 2;
	case Level_PreviewOpacity: return 0;
	case Level_ShowDetails: return 2;
	case Level_MusicCovers: return 2;
	case Level_ShowVpkIcons: return 2;
    case Level_ImagePreviews: return 2;
	case Level_Gallery: return 2;
	case Level_MusicView: return 2;
	case Level_Language: return sizeof(k_languages) / sizeof(k_languages[0]);
	case Level_Select: return 3;
	case Level_UsbDevice: return 4;
	case Level_AutoDecrypt: return 2;
	case Level_Navigation: return settings::Navigation_Count;
	case Level_Shortcuts: return m_shortcuts.size();
	case Level_Commands: return k_commandCount;
	case Level_Recent:
	case Level_AutoMinimizeMusic:
	case Level_AutoDim: return 2;
	case Level_ManualVolumes:
		return k_volumeActionStart + (settings::Get().manualVolumes ?
			sizeof(k_secondaryVolumes) / sizeof(k_secondaryVolumes[0]) : 0);
	}
	return 0;
}

void SettingsMenu::ShowLevel(Level level)
{
	// Rebuilding the page invalidates the list widgets used by an animation.
	m_switchAnimating = false;
	m_switchOldRow = -1;
	m_switchNewRow = -1;
	if (m_rows > 0)
	{
		m_list->DeleteCell(0, 0, m_rows);
	}
	m_level = level;
    m_list->SetCellSizeDefault(0,math::v4(960.0f,80.0f*settings::InterfaceScale()));
	if (level == Level_Main)
	{
		static const uint32_t ids[] = {
			button_power_off_page_settings, button_power_restart_page_settings, button_power_sleep_page_settings
		};
		static const uint32_t texts[] = { msg_power_off, msg_power_restart, msg_power_sleep };
		for (int i = 0; i < 3; ++i)
			m_root->FindChild(ids[i])->SetString(Str(texts[i]));
		m_powerBar->Show(common::transition::Type_Reset);
		// Leave a visible neutral gap between power actions and list rows.
		m_list->SetSize(960.0f, 304.0f, 0.0f);
		m_list->SetPos(0.0f, -254.0f, 0.0f);
	}
	else
	{
		m_powerBar->Hide(common::transition::Type_Reset);
		m_list->SetSize(960.0f, 448.0f, 0.0f);
		m_list->SetPos(0.0f, -272.0f, 0.0f);
	}
	if (level == Level_FontSize)
	{
		m_list->SetSize(960.0f, 160.0f, 0.0f);
		m_list->SetPos(0.0f, 40.0f, 0.0f);
		m_fontPreview->Show(common::transition::Type_Reset);
		m_fontPreviewLead->Show(common::transition::Type_Reset);
		m_fontPreviewBody->Show(common::transition::Type_Reset);
		UpdateFontPreview();
	}
	else
	{
		m_fontPreview->Hide(common::transition::Type_Reset);
		m_fontPreviewLead->Hide(common::transition::Type_Reset);
		m_fontPreviewBody->Hide(common::transition::Type_Reset);
	}
	if (level == Level_PreviewOpacity || level == Level_BackgroundOpacity)
	{
		m_list->Hide(common::transition::Type_Reset);
		m_opacitySlider->SetMinValue(level==Level_BackgroundOpacity?0.0f:25.0f);
		m_opacitySlider->SetMaxValue(level==Level_BackgroundOpacity?100.0f:90.0f);
		m_opacitySlider->SetValue(level==Level_BackgroundOpacity?settings::Get().backgroundOpacity:settings::Get().previewOpacity, false);
		m_opacitySlider->Show(common::transition::Type_Reset);
		m_opacityLabel->Show(common::transition::Type_Reset);
		UpdateOpacityLabel();
	}
	else
	{
		m_list->Show(common::transition::Type_Reset);
		m_opacitySlider->Hide(common::transition::Type_Reset);
		m_opacityLabel->Hide(common::transition::Type_Reset);
	}

	if (level == Level_Shortcuts)
	{
		// A working copy: unticking removes at once, ticking again restores.
		m_shortcuts = shortcuts::List();
		m_shortcutKept.clear();
		for (uint32_t i = 0; i < m_shortcuts.size(); i++)
		{
			m_shortcutKept.push_back(1);
		}
	}

	static const uint32_t k_titles[] = { msg_opt_settings, msg_set_themes, msg_set_font_size, msg_set_preview_opacity, msg_set_show_details, msg_set_vpk_icons, msg_set_language, msg_set_select, msg_usb_device, msg_set_auto_decrypt, msg_set_navigation, msg_set_shortcuts, msg_set_commands, msg_set_recent, msg_set_manual_volumes, msg_set_interface, msg_set_theme_color, msg_set_auto_minimize_music, msg_set_mp3_player, msg_set_music_animation, msg_liveareaplus,msg_set_interface_mode,msg_background_config,msg_background_opacity,msg_background_transition,msg_asset_theme,msg_set_auto_dim,msg_music_order,msg_gallery_mode,msg_music_view,msg_music_covers,msg_preview_animation,msg_image_previews,msg_vpk_livearea,msg_install_diagnostic };
	m_root->FindChild(text_top)->SetString(Str(k_titles[level]));
	{
		uint32_t hint=msg_settings_hint;
		switch(level){
		case Level_AssetTheme:hint=msg_asset_theme_hint;break;
		case Level_Background:case Level_BackgroundTransition:case Level_BackgroundOpacity:hint=msg_background_hint;break;
		case Level_ShowVpkIcons:hint=msg_cache_hint;break;
        case Level_InstallPolicy:hint=msg_hint_install_route;break;
        case Level_InstallDiagnostic:hint=msg_hint_install_diagnostic;break;
        case Level_ImagePreviews:hint=msg_hint_image_previews;break;
		case Level_InterfaceMode:hint=msg_hint_density;break;
        case Level_PreviewAnimation:hint=msg_hint_preview_animation;break;
		case Level_PreviewOpacity:hint=msg_hint_menu_opacity;break;
		case Level_ShowDetails:hint=msg_hint_details;break;
		case Level_Recent:hint=msg_hint_recent;break;
		case Level_AutoDecrypt:hint=msg_hint_decrypt;break;
		case Level_Select:case Level_UsbDevice:hint=msg_hint_select;break;
		case Level_Navigation:hint=msg_hint_navigation;break;
		case Level_ManualVolumes:hint=msg_hint_volumes;break;
		case Level_AutoMinimizeMusic:hint=msg_hint_minimize;break;
		case Level_MusicAnimation:hint=msg_hint_music_animation;break;
		case Level_AutoDim:hint=msg_hint_auto_dim;break;
		default:break;
		}
		m_hintId=hint;
	}

	if (level == Level_Shortcuts && m_shortcuts.empty())
		m_emptyShortcuts->Show(common::transition::Type_Reset);
	else m_emptyShortcuts->Hide(common::transition::Type_Reset);

	m_rows = RowCount(level);
	if (m_rows > 0)
	{
		m_list->InsertCell(0, 0, m_rows);
	}
}

bool SettingsMenu::IsSelected(int32_t row)
{
	settings::Config &c = settings::Get();
	switch (m_level)
	{
	case Level_Themes: return row == Theme_Solid && c.solidTheme != 0;
	case Level_Background: return row==0?c.customBackground!=0:row==1&&c.backgroundSlideshow!=0;
	case Level_BackgroundTransition: return c.backgroundTransition==row;
	case Level_ThemeColors: return (uint32_t)c.theme == ColorIndex(row);
	case Level_InterfaceMode: return c.interfaceMode == row;
	case Level_FontSize: return c.fontSize == row;
    case Level_InstallPolicy: return c.vpkLiveArea == row;
	case Level_ShowDetails: return c.showDetails == row;
	case Level_MusicCovers: return c.showMusicCovers == row;
	case Level_ShowVpkIcons: return c.showVpkIcons == row;
    case Level_ImagePreviews: return c.showImagePreviews == row;
	case Level_Gallery: return c.galleryMode == row;
	case Level_MusicView: return c.musicView == row;
	case Level_Recent: return c.showRecent == row;
	case Level_AutoMinimizeMusic: return c.autoMinimizeMusic == row;
	case Level_MusicAnimation: return c.musicAnimation == row;
    case Level_PreviewAnimation:return c.previewAnimation==row;
	case Level_MusicOrder: return c.musicOrder == row;
	case Level_AutoDim: return c.autoDimScreen == row;
	case Level_ManualVolumes: return c.manualVolumes == row;
	case Level_Language: return c.language == row;
	case Level_Select: return c.selectFunction == row;
	case Level_UsbDevice: return c.usbDevice == row;
	case Level_AutoDecrypt: return c.autoDecrypt == row;
	case Level_Navigation: return c.navigation3D == k_navigationOrder[row];
	case Level_Shortcuts: return row >= 0 && row < (int32_t)m_shortcuts.size() &&
		shortcuts::Contains(m_shortcuts.at(row));
	default: return false;
	}
}

bool SettingsMenu::ShowsToggle() const
{
	return m_level != Level_InstallDiagnostic && m_level != Level_Main && m_level != Level_Interface && m_level != Level_Mp3 &&
		m_level != Level_Commands && m_level != Level_PreviewOpacity && m_level != Level_LiveAreaPlus && m_level!=Level_BackgroundOpacity && m_level!=Level_AssetTheme;
}

bool SettingsMenu::ShowsToggle(int32_t row) const
{
	return ShowsToggle() && (m_level != Level_Themes || row == Theme_Solid) && (m_level!=Level_Background||row<2) &&
		(m_level != Level_ManualVolumes || row < k_volumeActionStart);
}

ui::ListItem *SettingsMenu::CreateItem(ui::listview::ItemFactory::CreateParam &param)
{
	if (!param.list_view->GetName().GetIDHash() || param.cell_index >= m_rows)
	{
		return new ui::ListItem(param.parent, 0);
	}

	Plugin::TemplateOpenParam tmpParam;
	const int32_t row = param.cell_index;

	ui::Widget *targetRoot = param.parent;
	g_appPlugin->TemplateOpen(targetRoot, template_list_item_file, tmpParam);
	ui::Widget *item = targetRoot->GetChild(targetRoot->GetChildrenNum() - 1);
	ui::Widget *marker=item->FindChild(plane_context_row_arrow);if(marker)marker->Hide(common::transition::Type_Reset);

	ui::Widget *button = item->FindChild(image_button_list_item);
	ui::Widget *context=button->FindChild(button_file_context);
	if(context){context->Hide(common::transition::Type_Reset);context->SetActivate(false);}
	ui::Widget *selection = item->FindChild(plane_list_item_selection);
	if (selection) selection->Hide(common::transition::Type_Reset);
	button->SetName(row);
	// The switch sits at x=401 with a 72 px hit area. Settings rows extend the
	// touch target over it while browser rows retain their original width.
    const float density=settings::InterfaceScale();
    item->SetSize(960.0f,80.0f*density,0.0f);
    // Retain the physical row/touch width while scaling contents and height.
    button->SetSize(920.0f/density,80.0f,0.0f);
    button->SetScale(density,density,1.0f);
    button->FindChild(text_list_item_name)->SetSize(600.0f+920.0f/density-920.0f,34.0f,0.0f);
    button->FindChild(text_list_item_info)->SetSize(600.0f+920.0f/density-920.0f,26.0f,0.0f);

	paf::wstring label, info;
	uint32_t icon = tex_new_settings;
	settings::Config &c = settings::Get();

	switch (m_level)
	{
	case Level_PreviewOpacity:
		break;
	case Level_InstallPolicy:
        label=Str(k_installPolicies[row]);icon=tex_ui_vpk;break;
    case Level_InstallDiagnostic:
        label=Str(k_installDiagnostics[row]);icon=tex_new_gears;break;
	case Level_LiveAreaPlus:
		label = Str(row == 0 ? msg_lp_status : row == 1 ? msg_lp_install : msg_lp_configure);
		icon = tex_new_gears;
		break;
	case Level_Main:
	case Level_Interface:
	case Level_Mp3:
	{
		const SettingsLink &link = m_level == Level_Main ? k_main[row] :
			(m_level == Level_Interface ? k_interface[row] : k_mp3[row]);
		label = Str(link.label);
		icon = link.icon;
		if (link.level == Level_Select) icon = c.selectFunction == 2 ? tex_ui_usb :
			(c.selectFunction == 1 ? tex_ui_qr : tex_ui_ftp);
		else if (link.level == Level_AutoDecrypt) icon = c.autoDecrypt ? tex_ui_unlock : tex_ui_locked;
		if (link.level == Level_Themes) info = Str(theme::At(c.theme).nameHash);
		else if (link.level == Level_Interface) info = Str(msg_interface_desc);
        else if(link.level==Level_InstallPolicy)info=Str(k_installPolicies[c.vpkLiveArea]);
        else if(link.level==Level_InstallDiagnostic)info=Str(msg_install_diag_desc);
		else if (link.level == Level_LiveAreaPlus) info = Str(msg_lp_description);
		else if (link.level == Level_Commands) info = Str(msg_commands_desc);
		else if (link.level == Level_FontSize) info = Str(k_fontSizes[c.fontSize]);
		else if (link.level == Level_InterfaceMode) info = Str(k_interfaceModes[c.interfaceMode]);
		else if (link.level == Level_PreviewOpacity) info = Wide(common::FormatString("%d%%", c.previewOpacity).c_str());
		else if (link.level == Level_ShowDetails) info = Str(k_enabled[c.showDetails]);
		else if (link.level == Level_MusicCovers) info = Str(k_enabled[c.showMusicCovers]);
		else if (link.level == Level_ShowVpkIcons) info = Str(k_enabled[c.showVpkIcons]);
        else if(link.level==Level_ImagePreviews)info=Str(k_enabled[c.showImagePreviews]);
		else if (link.level == Level_Gallery) info = Str(k_enabled[c.galleryMode]);
		else if (link.level == Level_Recent) info = Str(k_enabled[c.showRecent]);
		else if (link.level == Level_AutoMinimizeMusic) info = Str(k_enabled[c.autoMinimizeMusic]);
		else if (link.level == Level_MusicAnimation) info = Str(k_musicAnimations[c.musicAnimation]);
        else if(link.level==Level_PreviewAnimation)info=Str(k_previewAnimations[c.previewAnimation]);
		else if (link.level == Level_MusicOrder) info = Str(k_musicOrders[c.musicOrder]);
		else if(link.level==Level_MusicView)info=Str(c.musicView?msg_music_vinyl:msg_music_view_normal);
		else if (link.level == Level_AutoDim) info = Str(k_autoDim[c.autoDimScreen]);
		else if (link.level == Level_ManualVolumes) info = Str(k_enabled[c.manualVolumes]);
		else if (link.level == Level_Language) info = Str(k_languages[c.language]);
		else if (link.level == Level_Select)
		{
			info = Str(k_selectFunctions[c.selectFunction]);
			if (c.selectFunction == 2 && c.usbDevice >= 0 && c.usbDevice < 4)
			{
				info += L" - ";
				info += Str(k_usbDevices[c.usbDevice]);
			}
		}
		else if (link.level == Level_AutoDecrypt) info = Str(k_enabled[c.autoDecrypt]);
		else if (link.level == Level_Navigation) info = Str(k_navigation[c.navigation3D]);
		else if (link.level == Level_Shortcuts) info = Wide(common::FormatString("%u", (uint32_t)shortcuts::List().size()).c_str());
		break;
	}
	case Level_Themes:
		label = Str(row == Theme_Color ? msg_set_theme_color :
			(row == Theme_Solid ? msg_set_solid_theme : row==Theme_Custom?msg_background_config:msg_asset_theme));
		icon = row == Theme_Custom ? tex_ui_paint : k_themeIcons[c.theme];
		if (row == Theme_Color) info = Str(theme::At(c.theme).nameHash);
		break;
	case Level_Background: {
		static const uint32_t labels[]={msg_background_enable,msg_background_slideshow,msg_background_images,msg_background_opacity,msg_background_transition,msg_background_reload};
		label=Str(labels[row]);icon=row==4?tex_ui_moving:tex_ui_paint;
		if(row==3)info=Wide(common::FormatString("%d%%",c.backgroundOpacity).c_str());
		break;
	}
	case Level_BackgroundTransition: {
		static const uint32_t labels[]={msg_transition_fade,msg_transition_slide,msg_transition_zoom,msg_transition_vertical,msg_transition_zoom_out,msg_transition_tilt};label=Str(labels[row]);icon=tex_ui_anim_options;break;
	}
	case Level_AssetTheme:label=Str(row==(int)theme::AssetCount()?msg_custom_assets_folder:theme::AssetLabel(row));icon=row==(int)theme::AssetCount()?tex_ui_paint:tex_new_theme;break;
	case Level_ThemeColors:
		label = Str(theme::At(ColorIndex(row)).nameHash);
		icon = k_themeIcons[ColorIndex(row)];
		break;
	case Level_InterfaceMode:
		label = Str(k_interfaceModes[row]);
		icon = tex_ui_font_size;
		break;
	case Level_FontSize:
		label = Str(k_fontSizes[row]);
		icon = tex_ui_font_size;
		break;
	case Level_ShowDetails:
		label = Str(k_enabled[row]);
		icon = tex_ui_text;
		break;
    case Level_ImagePreviews:
        label=Str(k_enabled[row]);icon=tex_ui_image;break;
	case Level_MusicCovers:
	case Level_Gallery:
	case Level_ShowVpkIcons:
		label = Str(k_enabled[row]);
		icon = tex_ui_vpk;
		break;
	case Level_Recent:
	case Level_AutoMinimizeMusic:
		label = Str(k_enabled[row]);
		icon = m_level == Level_Recent ? tex_ui_history : tex_ui_musical;
		break;
	case Level_ManualVolumes:
		icon = tex_ui_usb;
		if (row < k_volumeActionStart) label = Str(k_enabled[row]);
		else
		{
			const Volume &volume = k_secondaryVolumes[row - k_volumeActionStart];
			label = Str(IsMounted(volume) ? msg_volume_unmount : msg_volume_mount);
			label += L" ";
			label += Wide(volume.path);
		}
		break;
	case Level_MusicView:label=Str(row?msg_music_vinyl:msg_music_view_normal);icon=tex_ui_musical;break;
	case Level_MusicOrder:
		label=Str(k_musicOrders[row]);icon=tex_ui_musical;break;
	case Level_PreviewAnimation:label=Str(k_previewAnimations[row]);icon=tex_ui_anim_options;break;
	case Level_MusicAnimation:
		label = Str(k_musicAnimations[row]);
		icon = tex_ui_anim_options;
		break;
	case Level_AutoDim:
		label = Str(k_autoDim[row]);
		icon = tex_ui_image;
		break;
	case Level_Language:
		label = Str(k_languages[row]);
		icon = tex_ui_language;
		break;
	case Level_Select:
		label = Str(k_selectFunctions[row]);
		icon = row == 2 ? tex_ui_usb : (row == 1 ? tex_ui_qr : tex_ui_ftp);
		break;
	case Level_UsbDevice:
		label = Str(k_usbDevices[row]);
		icon = tex_ui_usb;
		break;
	case Level_AutoDecrypt:
		label = Str(k_enabled[row]);
		icon = row ? tex_ui_unlock : tex_ui_locked;
		break;
	case Level_Navigation:
		label = Str(k_navigation[k_navigationOrder[row]]);
		icon = tex_ui_anim_options;
		break;
	case Level_Shortcuts:
		label = Wide(m_shortcuts.at(row).c_str());
		SceIoStat stat;
		icon = sceIoGetstat(m_shortcuts.at(row).c_str(), &stat) >= 0 &&
			!SCE_S_ISDIR(stat.st_mode) ? tex_ui_favorite_file : tex_ui_favorite_folder;
		break;
	case Level_Commands:
		label = Str(k_commands[row][1]);
		icon = k_commands[row][2];
		break;
	}

	button->SetString(L"");
    ui::Widget *name=button->FindChild(text_list_item_name);
    name->SetString(label);
    graph::TextObj *nameObj=static_cast<graph::TextObj*>(name->GetDrawObj(ui::Text::OBJ_TEXT));
    if(nameObj&&!label.empty())nameObj->SetStyleAttribute(graph::TextStyleAttribute_Point,0,label.size(),settings::FileFontSize());
	button->FindChild(text_list_item_info)->SetString(info);

	ui::Widget *check = item->FindChild(plane_list_item_check);
    if(check)check->SetScale(density,density,1.0f);
	ui::Widget *fileSelection = button->FindChild(check_box_file_selection);
	if (fileSelection) { fileSelection->SetActivate(false); fileSelection->Hide(common::transition::Type_Reset); }
	ui::Widget *themePreview = button->FindChild(plane_theme_preview);
	if (themePreview) themePreview->Hide(common::transition::Type_Reset);
	if (check && ShowsToggle(row))
	{
		check->SetTexture(g_appPlugin->GetTexture(IsSelected(row) ? tex_switch_off_on_16 : tex_switch_off_on_00), 0, 0);
		check->Show(common::transition::Type_Reset);
	}
	else if (check) check->Hide(common::transition::Type_Reset);

	intrusive_ptr<graph::Surface> tex = g_appPlugin->GetTexture(icon);
	const bool assetRow=m_level==Level_AssetTheme&&row<(int)theme::AssetCount();
	const bool activeAsset=m_level==Level_Themes && row==Theme_Assets;
	if(assetRow||activeAsset){
		intrusive_ptr<graph::Surface> &cached=activeAsset?m_activeIcon:m_assetIcons[row];
		if(!cached.get()){
			paf::string path=activeAsset?paf::string("app0:sce_sys/icon0.png"):theme::IsCustomAsset(row)?paf::string(FM_CUSTOM_ASSET_DIR "/icon0.png"):paf::string("app0:resource/themes/")+theme::AssetName(row)+"/icon0.png";
            if(!activeAsset&&theme::IsCustomAsset(row))cached=fmgraph::LoadThumbnail(path.c_str(),64,64);
			int32_t result=-1;auto file=LocalFile::Open(path.c_str(),SCE_O_RDONLY,0,&result);
			if(result>=0&&(activeAsset||!theme::IsCustomAsset(row)))cached=graph::Surface::Load(gutil::GetDefaultSurfacePool(),(common::SharedPtr<File>&)file);
		}
		if(cached.get())tex=cached;
	}
	if(themePreview && (assetRow||m_level==Level_ThemeColors||(m_level==Level_Themes && row!=Theme_Custom)) && tex.get()){
		themePreview->SetTexture(tex);themePreview->SetColor(1,1,1,1);
		themePreview->SetSize(64,64,0);themePreview->SetPos(-460.0f/density+56.0f,0,0);themePreview->Show(common::transition::Type_Reset);
	}else
	if (tex.get()) button->SetTexture(tex);
	// Settings list icons are uniformly 10% smaller than the shared file-row
	// default. Power actions are separate widgets and keep their own size.
	math::v3 iconSize;
	float iconValues[4] = {
		m_level == Level_Commands ? 64.0f : 91.8f,
		m_level == Level_Commands ? 44.0f : 63.0f, 0.0f, 0.0f
	};
	memcpy(&iconSize, iconValues, sizeof(iconSize));
	static_cast<ui::ImageButton *>(button)->SetTextureSize(iconSize);

	button->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<SettingsMenu *>(userdata)->OnRow(static_cast<ui::Widget *>(self)->GetName().GetIDHash());
	}, this);

	return static_cast<ui::ListItem *>(item);
}

void SettingsMenu::UpdateChecks()
{
	for (int32_t row = 0; row < m_rows; row++)
	{
		ui::ListItem *item = m_list->GetListItem(0, row);
		if (!item)
		{
			continue;
		}
		ui::Widget *check = item->FindChild(plane_list_item_check);
		if (!check) continue;
		if (ShowsToggle(row))
		{
			if (!(m_switchAnimating && (row == m_switchOldRow || row == m_switchNewRow)))
				check->SetTexture(g_appPlugin->GetTexture(IsSelected(row) ? tex_switch_off_on_16 : tex_switch_off_on_00), 0, 0);
			check->Show(common::transition::Type_Reset);
		}
		else
		{
			check->Hide(common::transition::Type_Reset);
		}
	}
}

void SettingsMenu::StartSwitchAnimation(int32_t oldRow, int32_t newRow)
{
	if (m_switchAnimating) return;
	ui::ListItem *oldItem = oldRow >= 0 ? m_list->GetListItem(0, oldRow) : NULL;
	ui::ListItem *newItem = newRow >= 0 ? m_list->GetListItem(0, newRow) : NULL;
	ui::Widget *oldCheck = oldItem ? oldItem->FindChild(plane_list_item_check) : NULL;
	ui::Widget *newCheck = newItem ? newItem->FindChild(plane_list_item_check) : NULL;
	if (!oldCheck && !newCheck) return;
	m_switchAnimating = true;
	m_switchOldRow = oldRow;
	m_switchNewRow = newRow;
	m_switchFrame = 0;
	m_switchTick = sceKernelGetProcessTimeWide();
	if (oldCheck) oldCheck->SetTexture(g_appPlugin->GetTexture(k_switchOnOff[0]), 0, 0);
	if (newCheck) newCheck->SetTexture(g_appPlugin->GetTexture(k_switchOffOn[0]), 0, 0);
}

void SettingsMenu::AdvanceSwitchAnimation()
{
	if (!m_switchAnimating) return;
	const uint64_t now = sceKernelGetProcessTimeWide();
	if (now - m_switchTick < 25000ULL) return;
	m_switchTick = now;
	if (++m_switchFrame > 16) m_switchFrame = 16;
	ui::ListItem *oldItem = m_switchOldRow >= 0 ? m_list->GetListItem(0, m_switchOldRow) : NULL;
	ui::ListItem *newItem = m_switchNewRow >= 0 ? m_list->GetListItem(0, m_switchNewRow) : NULL;
	ui::Widget *oldCheck = oldItem ? oldItem->FindChild(plane_list_item_check) : NULL;
	ui::Widget *newCheck = newItem ? newItem->FindChild(plane_list_item_check) : NULL;
	if (oldCheck) oldCheck->SetTexture(g_appPlugin->GetTexture(k_switchOnOff[m_switchFrame]), 0, 0);
	if (newCheck) newCheck->SetTexture(g_appPlugin->GetTexture(k_switchOffOn[m_switchFrame]), 0, 0);
	if (m_switchFrame >= 16)
	{
		m_switchAnimating = false;
		m_switchOldRow = -1;
		m_switchNewRow = -1;
		UpdateChecks();
	}
}

void SettingsMenu::UpdateFontPreview()
{
	if (!m_fontPreview) return;
	const float scale = settings::FileFontSize()/28.0f*settings::InterfaceScale();
	m_fontPreview->SetScale(scale, scale, 1.0f);
	if (m_fontPreviewLead) m_fontPreviewLead->SetScale(scale, scale, 1.0f);
	if (m_fontPreviewBody) m_fontPreviewBody->SetScale(scale, scale, 1.0f);
}

void SettingsMenu::UpdateOpacityLabel()
{
	if (!m_opacityLabel) return;
	paf::string format;
	common::Utf16ToUtf8(paf::wstring(g_appPlugin->GetString(msg_preview_opacity_hint)), &format);
	paf::string value = common::FormatString(format.c_str(), m_level==Level_BackgroundOpacity?settings::Get().backgroundOpacity:settings::Get().previewOpacity);
	m_opacityLabel->SetString(Wide(value.c_str()));
}

void SettingsMenu::OnOpacityChanged()
{
	int32_t value = (int32_t)(m_opacitySlider->GetValue() + 0.5f);
	const bool background=m_level==Level_BackgroundOpacity;
	if(value<(background?0:25))value=background?0:25;
	if(value>(background?100:90))value=background?100:90;
	if(background)settings::Get().backgroundOpacity=value;else settings::Get().previewOpacity=value;
	settings::Save();
	if(background)theme::ApplyBackground(m_root->FindChild(plane_base_bg_page_settings));
	UpdateOpacityLabel();
}

void SettingsMenu::OnRow(int32_t row)
{
	if (row < 0 || row >= m_rows) return;
	if (m_switchAnimating) return;
	settings::Config &c = settings::Get();
	if (m_level == Level_ManualVolumes)
	{
		if (row >= k_volumeActionStart) ToggleVolume(row);
		else if (c.manualVolumes != row)
		{
			c.manualVolumes = row;
			settings::Save();
			QueueLevel(Level_ManualVolumes);
		}
		return;
	}
	if (m_level == Level_Themes)
	{
		if (row == Theme_Color) { QueueLevel(Level_ThemeColors); return; }
		if(row==Theme_Custom){QueueLevel(Level_Background);return;}
		if(row==Theme_Assets){QueueLevel(Level_AssetTheme);return;}
		int32_t &value = c.solidTheme;
		value = !value;
		settings::Save();
		theme::ApplyBackground(m_root->FindChild(plane_base_bg_page_settings));
		StartSwitchAnimation(value ? -1 : row, value ? row : -1);
		return;
	}
	if(m_level==Level_Background){
		if(row<2){int32_t &value=row==0?c.customBackground:c.backgroundSlideshow;value=!value;settings::Save();theme::ApplyBackground(m_root->FindChild(plane_base_bg_page_settings));StartSwitchAnimation(value?-1:row,value?row:-1);}
		else if(row==2){settings::RequestBackgroundFolder();m_root->SetActivate(false);DeferDelete(this);}
		else if(row==3)QueueLevel(Level_BackgroundOpacity);
		else if(row==4)QueueLevel(Level_BackgroundTransition);
		else {theme::ReloadBackgrounds();theme::ApplyBackground(m_root->FindChild(plane_base_bg_page_settings));}
		return;
	}
	if(m_level==Level_AssetTheme){if(row==(int)theme::AssetCount())settings::RequestCustomAssetFolder();else settings::RequestAssetTheme(row);m_root->SetActivate(false);DeferDelete(this);return;}
	int32_t oldRow = -1;
	if (ShowsToggle())
	{
		if (IsSelected(row)) return;
		for (int32_t i = 0; i < m_rows; ++i)
		{
			if (IsSelected(i)) { oldRow = i; break; }
		}
	}
	switch (m_level)
	{
	case Level_PreviewOpacity:
	case Level_BackgroundOpacity:
		return;
	case Level_BackgroundTransition:c.backgroundTransition=row;break;
	case Level_LiveAreaPlus: return; // Reserved level; plugin testing is a separate app.
    case Level_InstallPolicy: c.vpkLiveArea=row;break;
    case Level_InstallDiagnostic:install_diagnostic::Open(m_root,row);return;

	case Level_Main:
		if (k_main[row].level == Level_Main) new AboutMenu(m_root);
		else QueueLevel(k_main[row].level);
		return;
	case Level_Interface:
		QueueLevel(k_interface[row].level);
		return;
	case Level_Mp3:
		QueueLevel(k_mp3[row].level);
		return;
	case Level_Themes:
		return;
	case Level_ThemeColors:
		c.theme = ColorIndex(row);
		theme::ApplyBackground(m_root->FindChild(plane_base_bg_page_settings));
		break;
	case Level_InterfaceMode:
		c.interfaceMode = row;
		break;
	case Level_FontSize:
		c.fontSize = row;
		UpdateFontPreview();
		break;
	case Level_ShowDetails:
		c.showDetails = row;
		break;
	case Level_Gallery:
		c.galleryMode = row;break;
	case Level_MusicCovers:
		c.showMusicCovers=row;break;
    case Level_ImagePreviews:
        c.showImagePreviews=row;break;
	case Level_ShowVpkIcons:
		c.showVpkIcons = row;
		break;
	case Level_Recent:
		c.showRecent = row;
		break;
	case Level_AutoMinimizeMusic:
		c.autoMinimizeMusic = row;
		break;
	case Level_MusicView:c.musicView=row;break;
	case Level_MusicOrder:
		c.musicOrder=row;break;
	case Level_PreviewAnimation:c.previewAnimation=row;break;
	case Level_MusicAnimation:
		c.musicAnimation = row;
		break;
	case Level_AutoDim:
		c.autoDimScreen = row;
		break;
	case Level_ManualVolumes:
		return;
	case Level_Language:
		c.language = row;
		settings::ApplyLanguage();
		// Rows of this page take the new strings when rebuilt.
		QueueLevel(Level_Language);
		break;
	case Level_Select:
		c.selectFunction = row;
		if (row == 2) { settings::Save(); QueueLevel(Level_UsbDevice); return; }
		break;
	case Level_UsbDevice:
		c.usbDevice = row;
		break;
	case Level_AutoDecrypt:
		c.autoDecrypt = row;
		break;
	case Level_Navigation:
		c.navigation3D = k_navigationOrder[row];
		break;
	case Level_Shortcuts:
		if (row >= 0 && row < (int32_t)m_shortcuts.size())
		{
			// A removed favorite must immediately disappear from this page.
			shortcuts::Remove(m_shortcuts.at(row));
			QueueLevel(Level_Shortcuts);
		}
		return;
	case Level_Commands:
		return;
	}
    settings::Save();
    if(m_level==Level_InterfaceMode||m_level==Level_FontSize){QueueLevel(m_level);return;}
	UpdateChecks();
	if (ShowsToggle())
		StartSwitchAnimation(oldRow, row);
}

void SettingsMenu::ToggleVolume(int32_t row)
{
	const Volume &volume = k_secondaryVolumes[row - k_volumeActionStart];
	if (usb::IsActive() || ftp::IsRunning() || (m_volumeBusy && m_volumeBusy(volume.path, m_userdata)))
	{
		new NoticeMenu(m_root, msg_set_manual_volumes, msg_volume_busy, msg_ok, 0, NULL, NULL);
		return;
	}
	if (IsMounted(volume))
	{
		m_pendingUnmount = row;
		new NoticeMenu(m_root, msg_set_manual_volumes, msg_volume_unmount_confirm, msg_volume_unmount, msg_cancel,
		[](int32_t choice, void *userdata)
		{
			SettingsMenu *menu = static_cast<SettingsMenu *>(userdata);
			const int32_t index = menu->m_pendingUnmount - k_volumeActionStart;
			menu->m_pendingUnmount = -1;
			if (choice != 0 || index < 0) return;
			const Volume &volume = k_secondaryVolumes[index];
			if (usb::IsActive() || ftp::IsRunning() ||
				(menu->m_volumeBusy && menu->m_volumeBusy(volume.path, menu->m_userdata)))
				return;
			int32_t result = vshIoUmount(volume.id, 0, 0, 0);
			if (IsMounted(volume)) result = vshIoUmount(volume.id, 1, 0, 0);
			if (IsMounted(volume))
				dialog::OpenError(g_appPlugin, result < 0 ? result : (int32_t)0x80010010);
			menu->QueueLevel(Level_ManualVolumes);
		}, this);
		return;
	}

	uint32_t options[3] = {};
	const int32_t result = _vshIoMount(volume.id, NULL, volume.permission, options);
	if (result < 0 || !IsMounted(volume))
		dialog::OpenError(g_appPlugin, result < 0 ? result : (int32_t)0x80010002);
	QueueLevel(Level_ManualVolumes);
}
