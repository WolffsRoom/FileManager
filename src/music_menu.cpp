#include <sdk_compat.h>
#include <paf.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <psp2/musicexport.h>
#include <psp2/sysmodule.h>

#include "common.h"
#include "settings.h"
#include "display_input.h"
#include "music_menu.h"
#include "core/music.h"
#include "core/audio_tags.h"
#include "core/music_order.h"
#include "core/vinyl_gesture.h"
#include <psp2/touch.h>
#include "budgeted_image.h"
#include "dialog.h"
#include "option_menu.h"

using namespace paf;

namespace {
	MusicMenu *s_minimizedPlayer = NULL;
	const uint32_t k_musicOrders[]={msg_music_order_none,msg_music_order_one,msg_music_order_all,msg_music_order_shuffle};

	void UpdateTask(void *userdata)
	{
		static_cast<MusicMenu *>(userdata)->Update();
	}

	void SetText(ui::Widget *w, const char *utf8)
	{
		paf::wstring text;
		common::Utf8ToUtf16(utf8, &text);
		w->SetString(text);
	}

	paf::string Utf8(uint32_t id)
	{
		paf::string s;
		common::Utf16ToUtf8(paf::wstring(g_appPlugin->GetString(id)), &s);
		return s;
	}

	void AddKey(ui::Widget *button, uint32_t key, ui::HandlerCB cb, void *userdata)
	{
		if (key)
		{
			button->SetKeycode(key);
		}
		button->AddEventCallback(ui::Button::CB_BTN_DECIDE, cb, userdata);
	}
}

void MusicMenu::Open(ui::Widget *parentRoot, const paf::vector<paf::string> &paths, int32_t index)
{
	if (index < 0 || index >= (int32_t)paths.size()) return;
	if (s_minimizedPlayer && !s_minimizedPlayer->m_closing)
	{
		MusicMenu *menu = s_minimizedPlayer;
		menu->m_parentRoot = parentRoot;
		menu->m_paths = paths;
		menu->Play(index);
		RestoreMinimized();
		return;
	}
	new MusicMenu(parentRoot, paths, index);
}

MusicMenu::MusicMenu(ui::Widget *parentRoot, const paf::vector<paf::string> &paths, int32_t index) :
	m_parentRoot(parentRoot), m_paths(paths), m_index(index), m_seconds(0), m_frame(0), m_playing(false), m_closing(false), m_seekChanging(false), m_minimized(false), m_minimizePending(false), m_restorePending(false), m_waveformVisible(false), m_hasCover(false), m_screenOff(false), m_screenTapTick(0), m_screenTapCount(0)
{
	Plugin::PageOpenParam openParam;
	openParam.graphics_flag = 0x80;
	openParam.overwrite_draw_priority = 8;
	m_root = g_appPlugin->PageOpen(page_music, openParam);
	m_parentRoot->SetActivate(false);

	m_background = m_root->FindChild(plane_base_bg_page_music);
	theme::ApplyBackground(m_background);
	const theme::Info &overlayTheme = theme::At(settings::Get().theme);
	// Music keeps a solid, readable canvas; only a subtle amount of the browser
	// background remains visible regardless of the image-preview preference.
	m_background->SetColor(overlayTheme.bg[0], overlayTheme.bg[1], overlayTheme.bg[2], 0.92f);
	SetText(m_root->FindChild(text_top), Utf8(msg_music_title).c_str());

	m_cover = m_root->FindChild(plane_cover_page_music);
	m_vinylHolder=m_root->FindChild(plane_vinyl_holder);
	m_coverShadow = m_root->FindChild(plane_cover_shadow_page_music);
	m_geniusLayer = m_root->FindChild(plane_genius_page_music);
	SetGeniusVisible(false);
	// The old common glow texture produced a white frame around album covers.
	// Keep the artwork clean, like the native Music application.
	m_coverShadow->Hide(common::transition::Type_Reset);
	graph::PlaneObj *po = static_cast<graph::PlaneObj *>(m_cover->GetDrawObj(ui::Plane::OBJ_PLANE));
	po->SetScaleMode(graph::PlaneObj::SCALE_ASPECT_SIZE, graph::PlaneObj::SCALE_ASPECT_SIZE);
	m_controls = m_root->FindChild(plane_controls_page_music);
	m_transport = m_controls->FindChild(plane_transport_page_music);
	m_title = m_controls->FindChild(text_song_page_music);
	m_artist = m_controls->FindChild(text_artist_page_music);
	m_album = m_controls->FindChild(text_album_page_music);
	m_elapsed = m_transport->FindChild(text_elapsed_page_music);
	m_total = m_transport->FindChild(text_total_page_music);
	m_seekSlider = static_cast<ui::ProgressBarTouch *>(m_transport->FindChild(progressbar_seek_page_music));
	m_seekSlider->SetMinValue(0.0f);
	m_seekSlider->SetMaxValue(100.0f);
	m_seekSlider->AddEventCallback(ui::ProgressBarTouch::CB_PROGRESSBAR_CHANGED,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata)
	{
		reinterpret_cast<MusicMenu *>(userdata)->OnSeekChanged();
	}, this);
	m_waveform = m_controls->FindChild(plane_waveform_page_music);
	const uint32_t waveIds[WaveBars] = {
		plane_wave_00_page_music, plane_wave_01_page_music, plane_wave_02_page_music, plane_wave_03_page_music,
		plane_wave_04_page_music, plane_wave_05_page_music, plane_wave_06_page_music, plane_wave_07_page_music,
		plane_wave_08_page_music, plane_wave_09_page_music, plane_wave_10_page_music, plane_wave_11_page_music,
		plane_wave_12_page_music, plane_wave_13_page_music, plane_wave_14_page_music, plane_wave_15_page_music,
		plane_wave_16_page_music, plane_wave_17_page_music, plane_wave_18_page_music, plane_wave_19_page_music,
		plane_wave_20_page_music, plane_wave_21_page_music, plane_wave_22_page_music, plane_wave_23_page_music,
		plane_wave_24_page_music, plane_wave_25_page_music, plane_wave_26_page_music, plane_wave_27_page_music,
		plane_wave_28_page_music, plane_wave_29_page_music, plane_wave_30_page_music, plane_wave_31_page_music,
		plane_wave_32_page_music, plane_wave_33_page_music, plane_wave_34_page_music, plane_wave_35_page_music,
		plane_wave_36_page_music, plane_wave_37_page_music, plane_wave_38_page_music, plane_wave_39_page_music,
		plane_wave_40_page_music, plane_wave_41_page_music, plane_wave_42_page_music, plane_wave_43_page_music,
		plane_wave_44_page_music, plane_wave_45_page_music, plane_wave_46_page_music, plane_wave_47_page_music,
		plane_wave_48_page_music, plane_wave_49_page_music, plane_wave_50_page_music, plane_wave_51_page_music,
		plane_wave_52_page_music, plane_wave_53_page_music, plane_wave_54_page_music, plane_wave_55_page_music,
		plane_wave_56_page_music, plane_wave_57_page_music, plane_wave_58_page_music, plane_wave_59_page_music,
		plane_wave_60_page_music, plane_wave_61_page_music, plane_wave_62_page_music, plane_wave_63_page_music,
		plane_wave_64_page_music, plane_wave_65_page_music, plane_wave_66_page_music, plane_wave_67_page_music,
		plane_wave_68_page_music, plane_wave_69_page_music, plane_wave_70_page_music, plane_wave_71_page_music,
		plane_wave_72_page_music, plane_wave_73_page_music, plane_wave_74_page_music, plane_wave_75_page_music,
		plane_wave_76_page_music, plane_wave_77_page_music, plane_wave_78_page_music, plane_wave_79_page_music
	};
	for (int32_t i = 0; i < WaveBars; ++i)
	{
		m_waveBars[i] = m_waveform->FindChild(waveIds[i]);
		m_waveLevels[i] = 0.0f;
	}
	m_waveform->Hide(common::transition::Type_Reset);
	m_screenOffButton = m_root->FindChild(button_screen_off_page_music);
	m_screenOffButton->Hide(common::transition::Type_Reset);
	m_screenOffButton->SetActivate(false);
	m_screenOffButton->AddEventCallback(ui::Button::CB_BTN_PRESS,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata)
	{
		reinterpret_cast<MusicMenu *>(userdata)->OnScreenTap();
	}, this);
	m_playButton = m_transport->FindChild(button_play_page_music);
	m_playGlyph = m_playButton->FindChild(glyph_play_page_music);
	m_pauseGlyph = m_playButton->FindChild(glyph_pause_page_music);

	m_playGlyph->Hide(common::transition::Type_Reset);
	ui::Widget *options = m_root->FindChild(button_options_page_music);
	options->SetKeycode(inputdevice::pad::Data::PAD_MENU);
	options->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata)
	{
		reinterpret_cast<MusicMenu *>(userdata)->OnOptions();
	}, this);
	m_root->AddEventCallback(OptionMenu::OptionMenuEvent,
	[](int32_t, ui::Handler *, ui::Event *e, void *userdata)
	{
		if(e->GetValue(2)!=MusicMenu::OptionTag)return;
		MusicMenu *menu=static_cast<MusicMenu *>(userdata);
		menu->m_optionsOpen=false;
		menu->m_simpleIdle=sceKernelGetProcessTimeWide();
		if (e->GetValue(0) == OptionMenu::OptionMenuEvent_Button)menu->OnOption(e->GetValue(1));
	}, this);

	AddKey(m_root->FindChild(button_back_page_music), inputdevice::pad::Data::PAD_ESCAPE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		MusicMenu *menu = static_cast<MusicMenu *>(userdata);
		if (settings::Get().autoMinimizeMusic && musicIsPlaying() && !musicIsPaused())
			menu->ListenInBackground();
		else
			menu->Close();
	}, this);
	AddKey(m_playButton, inputdevice::pad::Data::PAD_ENTER,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<MusicMenu *>(userdata)->TogglePause();
	}, this);
	AddKey(m_transport->FindChild(button_prev_page_music), inputdevice::pad::Data::PAD_L,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<MusicMenu *>(userdata)->Step(-1);
	}, this);
	AddKey(m_transport->FindChild(button_next_page_music), inputdevice::pad::Data::PAD_R,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<MusicMenu *>(userdata)->Step(1);
	}, this);
	AddKey(m_root->FindChild(button_rewind_page_music), inputdevice::pad::Data::PAD_LEFT,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<MusicMenu *>(userdata)->Seek(-10);
	}, this);
	AddKey(m_root->FindChild(button_forward_page_music), inputdevice::pad::Data::PAD_RIGHT,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<MusicMenu *>(userdata)->Seek(10);
	}, this);
	Play(index);
	m_restorePending=true;StartGenie(true);
	common::MainThreadCallList::Register(UpdateTask, this);
}

MusicMenu::~MusicMenu()
{
	if (s_minimizedPlayer == this) s_minimizedPlayer = NULL;
	Plugin::PageCloseParam closeParam;
	closeParam.fade = true;
	closeParam.fade_time_ms = 200.0f;
	g_appPlugin->PageClose(page_music, closeParam);
	m_parentRoot->SetActivate(true);
}

void MusicMenu::Close()
{
	if (m_closing)
	{
		return;
	}
	m_closing = true;
	if (s_minimizedPlayer == this) s_minimizedPlayer = NULL;
	common::MainThreadCallList::Unregister(UpdateTask, this);
	musicClose();
	m_root->SetActivate(false);
	DeferDelete(this);
}

void MusicMenu::ShowCover(const char *path, int32_t type, int32_t offset, int32_t length)
{
	intrusive_ptr<graph::Surface> tex;
	void *front=NULL;uint32_t frontSize=0;
	if(fm_audio_cover_read(path,&front,&frontSize)==FM_TAG_OK){tex=fmgraph::LoadImageBuffer(front,frontSize,4ull*1024*1024);free(front);}
	if (!tex.get() && (type == 1 || type == 2) && length > 0 && length < 4 * 1024 * 1024)
	{
		SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
		if (fd >= 0)
		{
			void *buf = malloc(length);
			if (buf)
			{
				sceIoLseek32(fd, offset, SCE_SEEK_SET);
				if (sceIoRead(fd, buf, length) == length)
				{
					int32_t res = -1;
					common::SharedPtr<MemFile> file = MemFile::Open(buf, length, &res);
					if (res == SCE_PAF_OK)
					{
						tex = fmgraph::LoadImageBuffer(buf,length,4ull*1024*1024);
					}
				}
				free(buf);
			}
			sceIoClose(fd);
		}
	}
	m_hasCover = tex.get() != NULL;
	if (!m_hasCover)
	{
		// Use the real file-type artwork, not the monochrome corner glyph.
		tex = g_appPlugin->GetTexture(tex_ui_musical);
	}
	m_cover->SetSize(m_hasCover ? 374.0f : 176.0f, m_hasCover ? 370.0f : 176.0f, 0.0f);
	m_cover->SetTexture(tex, 0, 0);
	m_coverSurface = tex;
	DestroyVinyl(true);
	m_vinylReveal=0;m_vinylEnabled=false;RestartVinyl();
}

void MusicMenu::StartGenie(bool expanding)
{
	if(!expanding)m_genieVinyl=m_vinylEnabled&&m_vinylReveal>0.5f&&m_vinylSurface.get();
	SetVinylVisible(false);m_vinylTick=0;m_vinylTouch=false;musicScratch(0);
	m_cover->SetTexture(m_genieVinyl?m_vinylSurface:m_coverSurface,0,0);
	m_cover->SetSize(m_genieVinyl?355.3f:(m_hasCover?374.0f:176.0f),m_genieVinyl?355.3f:(m_hasCover?370.0f:176.0f),0);
	m_cover->SetPos(-260.0f,6.0f,0);
	m_musicAnimation = settings::Get().musicAnimation;
	m_cover->Show(common::transition::Type_Reset);
	m_coverShadow->Hide(common::transition::Type_Reset);
	m_controls->Hide(common::transition::Type_Reset);
	if (m_musicAnimation == settings::Music_Genius)
	{
		if (PrepareGenius())
		{
			m_cover->Hide(common::transition::Type_Reset);
			SetGeniusVisible(true);
		}
		else m_musicAnimation = settings::Music_Normal;
	}
	m_genieStarted = sceKernelGetProcessTimeWide();
	AnimateGenie(0.0f, expanding);
}

bool MusicMenu::PrepareGenius()
{
	if (!m_coverSurface.get()) return false;
	for (unsigned i = 0; i < GeniusBands; ++i)
	{
		if (!m_geniusBands[i])
		{
			const int children = m_geniusLayer->GetChildrenNum();
			Plugin::TemplateOpenParam param;
			g_appPlugin->TemplateOpen(m_geniusLayer, template_music_genius_band, param);
			if (m_geniusLayer->GetChildrenNum() <= children) return false;
			m_geniusBands[i] = m_geniusLayer->GetChild(children);
		}
		ui::Widget *band = m_geniusBands[i];
		band->SetTexture(m_genieVinyl?m_vinylSurface:m_coverSurface, 0, 0);
		graph::PlaneObj *plane = static_cast<graph::PlaneObj *>(band->GetDrawObj(ui::Plane::OBJ_PLANE));
		if (!plane) return false;
		plane->SetScaleMode(graph::PlaneObj::SCALE_SIZE, graph::PlaneObj::SCALE_SIZE);
		plane->SetTexRegion(math::v4(0.0f, (float)i / GeniusBands, 1.0f, 1.0f / GeniusBands));
	}
	return true;
}

void MusicMenu::AnimateGeniusBands(float collapse)
{
	float width = m_genieVinyl?355.3f:(m_hasCover?374.0f:176.0f);
	float height = m_genieVinyl?355.3f:(m_hasCover ? 370.0f : 176.0f);
	float miniWidth = (m_hasCover||m_genieVinyl) ? 48.0f : 40.0f, miniHeight = miniWidth;
	const float aspect = m_genieVinyl?1.0f:(float)m_coverSurface->GetWidth() / m_coverSurface->GetHeight();
	if (aspect > width / height) height = width / aspect;
	else width = height * aspect;
	if (aspect > 1.0f) miniHeight /= aspect;
	else miniWidth *= aspect;

	const float centerY = 6.0f + 202.0f * collapse;
	const float bandHeight = (height + (miniHeight - height) * collapse) / GeniusBands;
	for (unsigned i = 0; i < GeniusBands; ++i)
	{
		const float row = (i + 0.5f) / GeniusBands;
		const float taper = collapse + (0.5f - row) * 2.0f * collapse * (1.0f - collapse);
		const float x = -260.0f - 168.0f * taper;
		const float y = centerY + (GeniusBands * 0.5f - i - 0.5f) * bandHeight;
		m_geniusBands[i]->SetPos(x, y, 0.0f);
		m_geniusBands[i]->SetSize(width + (miniWidth - width) * taper,
			bandHeight + 0.25f * collapse * (1.0f - collapse), 0.0f);
	}
}

void MusicMenu::AnimateGenie(float progress, bool expanding)
{
	const float eased = progress * progress * (3.0f - 2.0f * progress);
	const float collapse = expanding ? 1.0f - eased : eased;
	const float bend = 38.0f * collapse * (1.0f - collapse);
	const float fullSize = m_genieVinyl?355.3f:(m_hasCover?374.0f:176.0f);
	const float miniScale = ((m_hasCover||m_genieVinyl) ? 48.0f : 40.0f) / fullSize;
	const float scale = 1.0f + (miniScale - 1.0f) * collapse;
	if (m_musicAnimation == settings::Music_Genius)
		AnimateGeniusBands(collapse);
	else if (m_musicAnimation == settings::Music_Fade)
	{
		m_cover->SetPos(-260.0f, 6.0f, 0.0f);
		m_cover->SetScale(1.0f, 1.0f, 1.0f);
		m_cover->SetColor(1.0f, 1.0f, 1.0f, 1.0f - collapse);
	}
	else
	{
		m_cover->SetPos(-260.0f - 168.0f * collapse - bend, 6.0f + 202.0f * collapse, 0.0f);
		m_cover->SetScale(scale, scale, 1.0f);
		m_cover->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	}
	const float alpha = 0.92f * (expanding ? progress : 1.0f - progress);
	const theme::Info &color = theme::At(settings::Get().theme);
	m_background->SetColor(color.bg[0], color.bg[1], color.bg[2], alpha);
}

void MusicMenu::Play(int32_t index)
{
	m_simpleIdle=sceKernelGetProcessTimeWide();
	m_index = index;
	m_trackPass=0;m_seekDue=0;musicScratch(0);
	const char *path = m_paths.at(index).c_str();
	MusicInfo info;
	const char *slash = strrchr(path, '/');
	const char *name = slash ? slash + 1 : path;

	if (musicOpen(path, &info) < 0)
	{
		SetText(m_title, name);
		SetText(m_artist, Utf8(msg_preview_error).c_str());
		SetText(m_album, "");
		m_playing = false;
		m_seconds = 0;
		SetText(m_total, "00:00");
		SetText(m_elapsed, "00:00");
		m_seekSlider->SetValue(0.0f, false);
		m_pauseGlyph->Hide(common::transition::Type_Reset);
		m_playGlyph->Show(common::transition::Type_Reset);
		ShowCover(path, 0, 0, 0);
		return;
	}

	SetText(m_title, info.title[0] ? info.title : name);
	SetText(m_artist, info.artist[0] ? info.artist : Utf8(msg_music_unknown_artist).c_str());
	SetText(m_album, info.album);
	SetText(m_total, info.length);
	SetText(m_elapsed, "00:00");
	m_seconds = info.seconds;
	m_playing = true;
	m_seekSlider->SetValue(0.0f, false);
	m_playGlyph->Hide(common::transition::Type_Reset);
	m_pauseGlyph->Show(common::transition::Type_Reset);
	ShowCover(path, info.coverType, info.coverOffset, info.coverLength);
	musicSetWaveformEnabled(m_waveformVisible ? 1 : 0);
}

void MusicMenu::Step(int32_t delta)
{
	int32_t n = m_paths.size();
	const int next=delta>0?fm_music_next_index(settings::Get().musicOrder,m_index,n,0,(uint32_t)sceKernelGetSystemTimeWide()):(m_index+n-1)%n;
	if(next>=0)Play(next);
}

void MusicMenu::Seek(int32_t seconds)
{
	if (!m_playing || m_seconds <= 0)
	{
		return;
	}
	double now = musicPercent() / 100.0 * (double)m_seconds;
	m_pendingSeek=now+seconds;if(m_pendingSeek<0)m_pendingSeek=0;if(m_pendingSeek>m_seconds)m_pendingSeek=m_seconds;
	m_seekDue=sceKernelGetProcessTimeWide()+180000;musicScratch(seconds<0?-3.0f:3.0f);
	UpdateSeekPreview(m_pendingSeek/m_seconds);
}

void MusicMenu::TogglePause()
{
	musicTogglePause();
	bool playing = musicIsPlaying();
	if (playing) { m_playGlyph->Hide(common::transition::Type_Reset); m_pauseGlyph->Show(common::transition::Type_Reset); }
	else { m_pauseGlyph->Hide(common::transition::Type_Reset); m_playGlyph->Show(common::transition::Type_Reset); }
}

int32_t MusicMenu::ExportCurrent(bool notify)
{
	const char *path = m_paths.at(m_index).c_str();
	int32_t res = sceSysmoduleLoadModule(SCE_SYSMODULE_MUSIC_EXPORT);
	if (res >= 0)
	{
		void *work = malloc(64 * 1024);
		if (work)
		{
			MusicExportParam param;
			char out[1024];
			memset(&param, 0, sizeof(param));
			memset(out, 0, sizeof(out));
			res = sceMusicExportFromFile(path, &param, work, NULL, NULL, NULL, out, sizeof(out));
			// The native library reports this when the song is already present.
			if ((uint32_t)res == 0x8010530A)
				res = 0;
			free(work);
		}
	}
	if (res < 0)
		dialog::OpenError(g_appPlugin, res);
	else if (notify)
		dialog::OpenOk(g_appPlugin, g_appPlugin->GetString(msg_music_export), g_appPlugin->GetString(msg_music_export_done));
	return res;
}

void MusicMenu::ExportToMusic()
{
	ExportCurrent(true);
}

void MusicMenu::ToggleWaveform()
{
	m_waveformVisible = !m_waveformVisible;
	musicSetWaveformEnabled(m_waveformVisible ? 1 : 0);
	if (m_waveformVisible) m_waveform->Show(common::transition::Type_FadeinFast);
	else m_waveform->Hide(common::transition::Type_FadeinFast);
}

void MusicMenu::EnableScreenOff()
{
	if (m_screenOff || m_minimizePending || m_restorePending) return;
	m_screenOff = true;
    SetGeniusVisible(false);
    m_coverShadow->Hide(common::transition::Type_Reset);
	if(!m_vinylEnabled)SetVinylVisible(false);
	m_simpleWakeArmed = false;
	m_simpleFrom = m_simpleAmount;
	m_simpleStarted = sceKernelGetProcessTimeWide();
	m_screenTapCount = 0;
	m_screenTapTick = 0;
	m_screenOffButton->SetColor(1.0f, 1.0f, 1.0f, m_simpleAmount);
	m_screenOffButton->Show(common::transition::Type_Reset);
	m_screenOffButton->SetActivate(true);
	m_root->FindChild(button_back_page_music)->Hide(common::transition::Type_Reset);
	m_root->FindChild(button_options_page_music)->Hide(common::transition::Type_Reset);
}

void MusicMenu::OnScreenTap()
{
	if (m_screenOff && m_simpleWakeArmed) DisableScreenOff();
}

void MusicMenu::DisableScreenOff()
{
	if (!m_screenOff) return;
	m_screenOff = false;
    m_cover->SetTexture(m_coverSurface,0,0);
    if(m_vinylLabel)m_vinylLabel->SetTexture(m_coverSurface,0,0);
    if(m_vinyl)if(auto*disc=m_vinyl->FindChild(plane_vinyl_disc))disc->SetTexture(g_appPlugin->GetTexture(tex_music_vinyl),0,0);
    m_cover->Show(common::transition::Type_Reset);
	m_autoSimple = false;
	m_simpleIdle=sceKernelGetProcessTimeWide();
	m_simpleFrom = m_simpleAmount;
	m_simpleStarted = sceKernelGetProcessTimeWide();
	m_screenOffButton->SetActivate(false);
	m_screenTapCount = 0;
	m_screenTapTick = 0;
}

void MusicMenu::ApplySimpleLayout(float amount)
{
	m_simpleAmount = amount;
    if(amount>=1.0f && m_screenOff){
        SetVinylVisible(false);
        m_cover->Hide(common::transition::Type_Reset);
        SetGeniusVisible(false);
    }
	m_screenOffButton->SetColor(1.0f, 1.0f, 1.0f, amount);
	m_cover->SetColor(1.0f, 1.0f, 1.0f, 1.0f - amount);
	m_album->SetColor(1.0f, 1.0f, 1.0f, 1.0f - amount);
	m_root->FindChild(text_top)->SetColor(1.0f, 1.0f, 1.0f, 1.0f - amount);
	m_controls->SetPos(-210.0f * amount, 15.0f * amount, 0.0f);
	m_transport->SetPos(0.0f, -35.0f * amount, 0.0f);
	m_waveform->SetSize(480.0f, 40.0f + 68.0f * amount, 0.0f);
	m_waveform->SetScale(1.0f + 0.22f * amount, 1.0f, 1.0f);
	m_waveform->SetPos(440.0f,-20.0f+18.0f*amount,0);
	if (!m_screenOff && amount <= 0.0f)
	{
		m_screenOffButton->Hide(common::transition::Type_Reset);
		m_root->FindChild(button_back_page_music)->Show(common::transition::Type_Reset);
		m_root->FindChild(button_options_page_music)->Show(common::transition::Type_Reset);
	}
}

void MusicMenu::UpdateSimpleLayout()
{
	if (!m_simpleStarted) return;
	const uint64_t elapsed = sceKernelGetProcessTimeWide() - m_simpleStarted;
	const float t = elapsed >= 400000 ? 1.0f : elapsed / 400000.0f;
	const float ease = t * t * (3.0f - 2.0f * t);
	const float target = m_screenOff ? 1.0f : 0.0f;
	ApplySimpleLayout(m_simpleFrom + (target - m_simpleFrom) * ease);
	if (t == 1.0f) m_simpleStarted = 0;
}

void MusicMenu::UpdateAutoSimple()
{
	const uint64_t now=sceKernelGetProcessTimeWide();
	if(m_minimized || m_minimizePending || m_restorePending){m_simpleIdle=now;return;}
	const bool input=DisplayWakeInput();
	const bool enabled=settings::Get().autoDimScreen!=0;
	if(m_screenOff){
		// Opening Simple from a held touch/button must not immediately close it.
		if(!input)m_simpleWakeArmed=true;
		if((input&&m_simpleWakeArmed)||(m_autoSimple&&!enabled))DisableScreenOff();
		return;
	}
	const bool playing=m_playing && musicIsPlaying() && !musicIsPaused() && !m_optionsOpen && !dialog::IsActive();
	if(fm_display_idle_due(enabled,playing,input,now,&m_simpleIdle)){
		EnableScreenOff();m_autoSimple=true;m_simpleWakeArmed=true;
	}
}

void MusicMenu::ListenInBackground()
{
	if (m_closing || m_minimized || m_minimizePending) return;
	DisableScreenOff();
	if (m_simpleStarted)
	{
		m_simpleStarted = 0;
		ApplySimpleLayout(0.0f);
	}
	m_minimizePending = true;
	StartGenie(false);
}

void MusicMenu::OnOptions()
{
	if(m_screenOff){DisableScreenOff();return;}
	paf::vector<OptionMenu::Button> buttons;
	OptionMenu::Button exportSong, minimize, waveform, screenOff, order,vinyl;
	exportSong.label = g_appPlugin->GetString(msg_music_export);
	minimize.label = g_appPlugin->GetString(msg_music_background);
	waveform.label = g_appPlugin->GetString(msg_music_waveform);
	screenOff.label = g_appPlugin->GetString(msg_music_screen_off);
	buttons.push_back(exportSong);
	buttons.push_back(minimize);
	buttons.push_back(waveform);
	buttons.push_back(screenOff);
	order.label=g_appPlugin->GetString(k_musicOrders[settings::Get().musicOrder]);
	buttons.push_back(order);
	vinyl.label=g_appPlugin->GetString(settings::Get().musicView?msg_music_view_normal:msg_music_vinyl);buttons.push_back(vinyl);
	m_optionsOpen=OptionMenu::Create(g_appPlugin, m_root, &buttons, 0xd098335eu, OptionTag)!=NULL;
}

void MusicMenu::OnOption(int32_t index)
{
	if(index==5){settings::Get().musicView=!settings::Get().musicView;settings::Save();RestartVinyl();}
	else if (index == 0) ExportToMusic();
	else if (index == 1) ListenInBackground();
	else if (index == 2) ToggleWaveform();
	else if(index==4){settings::Get().musicOrder=(settings::Get().musicOrder+1)%FM_MUSIC_ORDER_COUNT;m_trackPass=0;settings::Save();}
	else if (index == 3)
	{
		if (m_screenOff) DisableScreenOff();
		else EnableScreenOff();
	}
}

void MusicMenu::OnSeekChanged()
{
	if (!m_playing || m_seconds <= 0) return;
	m_seekChanging = true;
	float percent = m_seekSlider->GetValue() / 100.0f;
	if (percent < 0.0f) percent = 0.0f;
	if (percent > 1.0f) percent = 1.0f;
	UpdateSeekPreview(percent);
	m_pendingSeek=percent*m_seconds;m_seekDue=sceKernelGetProcessTimeWide()+120000;
	musicScratch(m_pendingSeek<musicPercent()*m_seconds/100.0?-3.0f:3.0f);
	m_seekChanging = false;
}

bool MusicMenu::HasMinimized()
{
	return s_minimizedPlayer != NULL && musicIsOpen();
}

intrusive_ptr<graph::Surface> MusicMenu::MinimizedCover()
{
	return s_minimizedPlayer ? (s_minimizedPlayer->m_genieVinyl?s_minimizedPlayer->m_vinylSurface:s_minimizedPlayer->m_coverSurface) : intrusive_ptr<graph::Surface>();
}

bool MusicMenu::MinimizedHasCover()
{
	return s_minimizedPlayer && (s_minimizedPlayer->m_hasCover||s_minimizedPlayer->m_genieVinyl);
}

void MusicMenu::RestoreMinimized()
{
	if (!s_minimizedPlayer) return;
	MusicMenu *menu = s_minimizedPlayer;
	s_minimizedPlayer = NULL;
	menu->m_minimized = false;
	menu->m_minimizePending = false;
	menu->m_restorePending = true;
	menu->m_parentRoot->SetActivate(false);
	menu->StartGenie(true);
	menu->m_root->Show(common::transition::Type_Reset);
	menu->m_root->SetActivate(true);
}

void MusicMenu::Update()
{
	FM_PROTO_GUARD;
	if (!fm_proto_foreground()) return;
	if (m_closing) return;
	const unsigned epoch=fm_proto_epoch();
	if(m_lifecycleEpoch!=epoch){
		m_lifecycleEpoch=epoch;
		m_simpleIdle=sceKernelGetProcessTimeWide();
		m_vinylTick=0;m_vinylTouch=false;m_seekDue=0;musicScratch(0);
		if(m_screenOff)DisableScreenOff();
	}
	if(m_seekDue&&sceKernelGetProcessTimeWide()>=m_seekDue){m_seekDue=0;musicScratch(0);musicSeek(m_pendingSeek);}
	UpdateAutoSimple();
	UpdateSimpleLayout();
	UpdateVinyl();
	float progress = 0.0f;
	if (m_restorePending || m_minimizePending)
	{
		const uint64_t elapsed = sceKernelGetProcessTimeWide() - m_genieStarted;
		progress = elapsed >= 720000 ? 1.0f : elapsed / 720000.0f;
		AnimateGenie(progress, m_restorePending);
	}
	if (m_restorePending && progress >= 1.0f)
	{
		m_restorePending = false;
        m_cover->SetTexture(m_coverSurface,0,0);
        m_cover->SetSize(m_hasCover?374.0f:176.0f,m_hasCover?370.0f:176.0f,0);
        if(m_genieVinyl){m_vinylReveal=1;m_vinylFrom=1;m_vinylRevealStart=0;}
        else{m_vinylReveal=0;m_vinylFrom=0;m_vinylRevealStart=sceKernelGetProcessTimeWide()+350000;}

		SetGeniusVisible(false);
		m_cover->SetPos(-260.0f, 6.0f, 0.0f);
		m_cover->SetScale(1.0f, 1.0f, 1.0f);
		m_cover->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
		m_cover->Show(common::transition::Type_Reset);
		m_controls->Show(common::transition::Type_Reset);
		m_coverShadow->Hide(common::transition::Type_Reset);
		m_root->SetActivate(true);
        UpdateVinyl(); // Swap the animated disc and live disc in this frame.
	}
	if (m_minimizePending && progress >= 1.0f)
	{
		m_minimizePending = false;
		SetGeniusVisible(false);
		m_minimized = true;
		s_minimizedPlayer = this;
		m_root->SetActivate(false);
		m_root->Hide(common::transition::Type_Reset);
		m_parentRoot->SetActivate(true);
	}
	++m_frame;
	if (!m_minimized&&!m_minimizePending&&!m_restorePending&&m_waveformVisible&&m_frame%2==0)UpdateWaveform();
	if (!m_playing || m_frame % 15 != 0)
	{
		return;
	}
	if (musicEnded())
	{
		if(m_vinylTouch||m_seekDue)return;
        const int next=fm_music_ended_index(settings::Get().musicOrder,m_index,(int)m_paths.size(),&m_trackPass,(uint32_t)sceKernelGetSystemTimeWide());
        const int pass=m_trackPass;
		if (next>=0)
		{
			Play(next);
			m_trackPass=pass;
		}
		else
		{
			m_playing = false;
			musicClose();
			m_pauseGlyph->Hide(common::transition::Type_Reset);
			m_playGlyph->Show(common::transition::Type_Reset);
		}
		return;
	}
	char now[16];
	musicTime(now);
	if(!m_vinylTouch&&!m_seekDue)SetText(m_elapsed, now);
	float pct = musicPercent();
	if (pct < 0.0f) pct = 0.0f;
	if (pct > 100.0f) pct = 100.0f;
	if (!m_seekChanging&&!m_seekDue&&!m_vinylTouch) m_seekSlider->SetValue(pct, false);
}

void MusicMenu::UpdateWaveform()
{
	float current[WaveBars];
	const bool hasPcm = musicIsPlaying() && musicWaveform(current, WaveBars);
	const float *accent=theme::Accent();
	m_waveform->FindChild(plane_waveform_baseline_page_music)->SetColor(accent[0],accent[1],accent[2],0.2f);
	for (int32_t i = 0; i < WaveBars; ++i)
	{
		// Preserve separate PCM transients instead of flattening adjacent bars.
		float sample = hasPcm ? current[i] : 0.0f;
		float target = (sample-0.006f)*2.3f;
		if (target < 0.0f) target = 0.0f;
		if (target > 1.0f) target = 1.0f;
		const float response = target > m_waveLevels[i] ? 0.72f : 0.25f;
		m_waveLevels[i] += (target - m_waveLevels[i]) * response;
		m_waveBars[i]->SetSize(2.0f, 2.0f + m_waveLevels[i] * (34.0f + 66.0f * m_simpleAmount), 0.0f);
		float tone=0.58f+0.32f*m_waveLevels[i]+0.10f*(i%5)/4.0f;
		m_waveBars[i]->SetColor(accent[0]*tone,accent[1]*tone,accent[2]*tone,0.75f+0.25f*m_waveLevels[i]);
	}
}

void MusicMenu::UpdateSeekPreview(float percent)
{
	if (m_seconds <= 0) return;
	long target = (long)(percent * m_seconds);
	char text[16];
	snprintf(text, sizeof(text), "%02ld:%02ld", target / 60, target % 60);
	SetText(m_elapsed, text);
}

void MusicMenu::SetGeniusVisible(bool visible){
    if(m_geniusLayer){if(visible)m_geniusLayer->Show(common::transition::Type_Reset);else m_geniusLayer->Hide(common::transition::Type_Reset);}
    for(unsigned i=0;i<GeniusBands;++i)if(m_geniusBands[i]){if(visible)m_geniusBands[i]->Show(common::transition::Type_Reset);else m_geniusBands[i]->Hide(common::transition::Type_Reset);}
}
void MusicMenu::SetVinylVisible(bool visible){
    if(!m_vinyl)return;
    ui::Widget*parts[]={m_vinyl,m_vinylLabel,m_vinyl->FindChild(plane_vinyl_disc)};
    for(auto*part:parts)if(part){if(visible)part->Show(common::transition::Type_Reset);else part->Hide(common::transition::Type_Reset);}
}
void MusicMenu::EnsureVinyl(){
    if(m_vinyl||!m_vinylHolder)return;
    Plugin::TemplateOpenParam p;int before=m_vinylHolder->GetChildrenNum();
    g_appPlugin->TemplateOpen(m_vinylHolder,template_music_vinyl,p);
    if(m_vinylHolder->GetChildrenNum()<=before)return;
    m_vinyl=m_vinylHolder->GetChild(before);m_vinylLabel=m_vinyl->FindChild(plane_vinyl_label);
    if(m_vinylLabel)m_vinylLabel->SetTexture(m_coverSurface,0,0);
    SetVinylVisible(false);
}
void MusicMenu::DestroyVinyl(bool dropArtwork){
    SetVinylVisible(false);
    if(m_vinyl){m_vinyl->SetName(0x71646973);m_vinyl->SetActivate(false);m_vinyl->DestroyWidget();}
    m_vinyl=NULL;m_vinylLabel=NULL;m_genieVinyl=false;if(dropArtwork)m_vinylSurface.clear();
    SetGeniusVisible(false);
    for(auto*band:m_geniusBands)if(band)band->SetTexture(intrusive_ptr<graph::Surface>());
    m_vinylTap=1;m_vinylTapStart=0;
}
void MusicMenu::RestartVinyl(){
    m_vinylFrom=m_vinylReveal;m_vinylEnabled=settings::Get().musicView!=0;
    m_vinylRevealStart=sceKernelGetProcessTimeWide();m_vinylTick=0;m_vinylTouch=false;musicScratch(0);
    if(m_vinylEnabled){EnsureVinyl();if(!m_vinylSurface.get())m_vinylSurface=fmgraph::VinylArtwork(m_paths.at(m_index).c_str());if(!m_vinylSurface.get())m_vinylSurface=g_appPlugin->GetTexture(tex_music_vinyl);}
    else m_genieVinyl=false; // Keep the live disc behind the returning sleeve.
}
void MusicMenu::UpdateVinyl(){
    if(m_vinylEnabled!=(settings::Get().musicView!=0))RestartVinyl();
    if(m_minimized||m_minimizePending||m_restorePending){m_vinylTick=0;m_vinylTouch=false;musicScratch(0);return;}
    uint64_t now=sceKernelGetProcessTimeWide();float dt=m_vinylTick?(now-m_vinylTick)/1000000.0f:0;
    if(dt>0.1f)dt=0;m_vinylTick=now;
    if(m_vinylRevealStart){
        float t=now<=m_vinylRevealStart?0:(now-m_vinylRevealStart)/800000.0f;if(t>1)t=1;
        float ease=t*t*(3-2*t);m_vinylReveal=m_vinylFrom+((m_vinylEnabled?1.0f:0.0f)-m_vinylFrom)*ease;
        if(t==1)m_vinylRevealStart=0;
    }
    if(!m_vinylEnabled&&m_vinylReveal<=0&&!m_vinylRevealStart&&m_vinyl)DestroyVinyl();
    // Sleeves and disc leave together in the screen saver, reversing on wake.
    m_cover->SetPos(-260.0f-440.0f*m_vinylReveal-440.0f*m_simpleAmount,6,0);
    m_cover->SetColor(1,1,1,(m_screenOff&&m_simpleAmount>=1.0f)?0.0f:1.0f);
    if(m_vinylTapStart){float t=(now-m_vinylTapStart)/380000.0f;if(t>1)t=1;
        float u=t-1;float ease=m_vinylTapTo>m_vinylTapFrom?1+2.70158f*u*u*u+1.70158f*u*u:t*t*(3-2*t);
        m_vinylTap=m_vinylTapFrom+(m_vinylTapTo-m_vinylTapFrom)*ease;if(t==1)m_vinylTapStart=0;
    }
    if(m_vinyl&&(m_vinylEnabled||m_vinylRevealStart)&&m_vinylReveal>0&&m_simpleAmount<1.0f){
        SetVinylVisible(true);
        m_vinyl->SetPos(-260.0f-440.0f*m_simpleAmount,6,0);m_vinyl->SetScale(0.95f*m_vinylTap,0.95f*m_vinylTap,1);
        m_vinyl->SetColor(1,1,1,1-m_simpleAmount);
    }else SetVinylVisible(false);
    if(!m_vinylTouch&&m_playing&&!musicIsPaused()&&m_vinylReveal>=1&&!m_screenOff)m_vinylAngle-=dt*1.2566371f; // 12 RPM
    if(fabsf(m_vinylAngle)>6.2831853f)m_vinylAngle=fmodf(m_vinylAngle,6.2831853f);
    if(m_vinyl)m_vinyl->SetRot(0,0,m_vinylAngle);
    if(m_vinylReveal<1||m_optionsOpen||dialog::IsActive()||m_simpleAmount>0||m_screenOff){m_vinylTouch=false;if(!m_seekDue)musicScratch(0);return;}
    SceTouchData touch={};if(sceTouchPeek(SCE_TOUCH_PORT_FRONT,&touch,1)<=0){m_vinylTouch=false;if(!m_seekDue)musicScratch(0);return;}
    if(touch.reportNum==1){
        const auto&r=touch.report[0];float x=r.x*0.5f-220.0f,y=r.y*0.5f-266.0f;float radius=x*x+y*y;
        if(!m_vinylTouch){if(radius>177.65f*177.65f)return;m_vinylTouch=true;m_vinylTouchId=r.id;m_vinylPressedAt=now;m_vinylLastAngle=atan2f(y,x);m_vinylDrag=m_vinylTravel=0;m_scrubRate=0;m_vinylSeekStart=musicPercent()*0.01*m_seconds;m_scrubTick=now;}
        else if(r.id==m_vinylTouchId){float angle=atan2f(y,x),delta=fm_vinyl_delta(angle,m_vinylLastAngle);m_vinylLastAngle=angle;
            if(radius>18.0f*18.0f){m_vinylDrag+=delta;m_vinylTravel+=fabsf(delta);m_vinylAngle-=delta;
                if(m_vinylTravel>0.15f){float rate=dt>0?delta*4.7746483f/dt:0;if(rate>4)rate=4;if(rate< -4)rate=-4;
                    if(fabsf(delta)<0.0015f){m_scrubRate=0;musicScratchHold();}
                    else{m_scrubRate+=(rate-m_scrubRate)*0.35f;musicScratch(m_scrubRate);}if(m_seconds>0)UpdateSeekPreview(fm_vinyl_seek(m_vinylSeekStart,m_vinylDrag,m_seconds)/m_seconds);}}
        }else{m_vinylTouch=false;musicScratch(0);}
    }else if(m_vinylTouch){
        m_vinylTouch=false;musicScratch(0);if(touch.reportNum>1)return;
        if(m_vinylTravel>0.15f){if(m_seconds>0&&m_playing)musicSeek(fm_vinyl_seek(m_vinylSeekStart,m_vinylDrag,m_seconds));}
        else if(now-m_vinylPressedAt<600000){TogglePause();m_vinylTapFrom=m_vinylTap;m_vinylTapTo=musicIsPaused()?0.92f:1.0f;m_vinylTapStart=now;}
    }
}
