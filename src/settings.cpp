#include <sdk_compat.h>
#include <paf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "common.h"
#include "settings.h"
extern "C" {
#include "legacy/strnatcmp.h"
}

using namespace paf;

namespace {

	settings::Config s_config = { 0, settings::View_List, 0, 0, -1, 0, 1, 0, 1, 70, 1, 1, 0, 0, 0, 0, 0, settings::Music_Normal };

	const theme::Info k_themes[] = {
		{ msg_theme_default,  { 0.34f, 0.36f, 0.40f }, { 0.85f, 0.88f, 0.92f } },
		{ msg_theme_midnight, { 0.10f, 0.10f, 0.13f }, { 0.55f, 0.75f, 1.00f } },
		{ msg_theme_graphite, { 0.34f, 0.36f, 0.40f }, { 0.85f, 0.88f, 0.92f } },
		{ msg_theme_ocean,    { 0.05f, 0.42f, 0.55f }, { 0.45f, 0.95f, 1.00f } },
		{ msg_theme_purple,   { 0.33f, 0.16f, 0.58f }, { 0.82f, 0.68f, 1.00f } },
		{ msg_theme_emerald,  { 0.05f, 0.40f, 0.27f }, { 0.55f, 1.00f, 0.72f } },
		{ msg_theme_wine,     { 0.46f, 0.08f, 0.18f }, { 1.00f, 0.62f, 0.68f } },
		{ msg_theme_pink,     { 0.68f, 0.22f, 0.48f }, { 1.00f, 0.75f, 0.88f } },
		{ msg_theme_custom,   { 1.00f, 1.00f, 1.00f }, { 1.00f, 1.00f, 1.00f } },
		{ msg_theme_sony_blue,{ 0.04f, 0.25f, 0.55f }, { 0.35f, 0.72f, 1.00f } },
	};
	const uint32_t k_themeCount = sizeof(k_themes) / sizeof(k_themes[0]);
	paf::vector<paf::string> s_backgrounds;
	uint32_t s_backgroundIndex = 0;
	uint64_t s_backgroundTick = 0;
	int32_t s_customEnabled = -1;
	intrusive_ptr<graph::Surface> s_customImage;
	intrusive_ptr<graph::Surface> s_liveAreaImage;

	bool IsNumberedBackground(const char *name)
	{
		if (!strcasecmp(name, "background.png")) return true;
		const bool prefixed = strncasecmp(name, "background", 10) == 0;
		const char *digits = prefixed ? name + 10 : name;
		const char *end = digits;
		while (*end >= '0' && *end <= '9') ++end;
		return end != digits && (!strcasecmp(end, ".png") || (!prefixed && !*end));
	}

	const char *BackgroundOrder(const paf::string &path)
	{
		const char *slash = strrchr(path.c_str(), '/');
		const char *name = slash ? slash + 1 : path.c_str();
		return strncasecmp(name, "background", 10) == 0 ? name + 10 : name;
	}

	void ScanBackgroundDirectory(const char *directory, bool numbered)
	{
		SceUID dir = sceIoDopen(directory);
		if (dir >= 0)
		{
			SceIoDirent ent;
			while (memset(&ent, 0, sizeof(ent)), sceIoDread(dir, &ent) > 0)
			{
				const char *dot = strrchr(ent.d_name, '.');
				if (SCE_S_ISREG(ent.d_stat.st_mode) &&
					(numbered ? IsNumberedBackground(ent.d_name) : (dot && !strcasecmp(dot, ".png"))))
					s_backgrounds.push_back(paf::string(directory) + "/" + ent.d_name);
			}
			sceIoDclose(dir);
		}
	}

	void FindBackgrounds()
	{
		s_backgrounds.clear();
		ScanBackgroundDirectory(FM_CUSTOM_BACKGROUND_DIR, true);
		if (s_backgrounds.empty())
		{
			SceIoStat stat;
			if (sceIoGetstat(FM_BACKGROUND_PATH, &stat) >= 0 && SCE_S_ISREG(stat.st_mode))
				s_backgrounds.push_back(FM_BACKGROUND_PATH);
			ScanBackgroundDirectory(FM_BACKGROUNDS_DIR, false);
		}
		for (uint32_t i = 1; i < s_backgrounds.size(); ++i)
		{
			const paf::string item = s_backgrounds.at(i);
			uint32_t j = i;
			while (j && strnatcasecmp(BackgroundOrder(item), BackgroundOrder(s_backgrounds.at(j - 1))) < 0)
			{
				s_backgrounds.at(j) = s_backgrounds.at(j - 1);
				--j;
			}
			s_backgrounds.at(j) = item;
		}
		s_backgroundIndex = 0;
		s_backgroundTick = sceKernelGetProcessTimeWide();
	}

	intrusive_ptr<graph::Surface> LoadBackground(const paf::string &path)
	{
		int32_t res = -1;
		auto file = LocalFile::Open(path.c_str(), SCE_O_RDONLY, 0, &res);
		return res == 0 ? graph::Surface::Load(gutil::GetDefaultSurfacePool(), (common::SharedPtr<File> &)file) : intrusive_ptr<graph::Surface>();
	}

	bool AdvanceCustomImage(uint32_t first)
	{
		const uint32_t count = s_backgrounds.size();
		for (uint32_t i = 0; i < count; ++i)
		{
			const uint32_t index = (first + i) % count;
			intrusive_ptr<graph::Surface> image = LoadBackground(s_backgrounds.at(index));
			if (!image.get()) continue;
			s_backgroundIndex = index;
			s_customImage = image;
			return true;
		}
		return false;
	}

	struct Backdrop
	{
		intrusive_ptr<graph::Surface> texture;
		const theme::Info *themeInfo;
		float opacity;
	};

	Backdrop s_presented = {};
	Backdrop s_outgoing = {};
	uint64_t s_fadeStarted = 0;
	const uint64_t k_fadeDuration = 1100000;

	void Paint(ui::Widget *plane, const Backdrop &background, float opacity, Timer *timer = NULL)
	{
		const float *color = background.themeInfo->bg;
		plane->SetColor(color[0], color[1], color[2], opacity, timer);
	}

	void PresentBrowserBackground(ui::Widget *base, const Backdrop &target)
	{
		ui::Widget *oldLayer = base->GetParent()->FindChild(plane_old_bg_page_browser);
		ui::Widget *newLayer = base->GetParent()->FindChild(plane_fade_bg_page_browser);
		if (!oldLayer || !newLayer) return;
		if (s_presented.texture.get() == target.texture.get() &&
			s_presented.themeInfo == target.themeInfo && s_presented.opacity == target.opacity) return;

		const Backdrop solid = { g_appPlugin->GetTexture(tex_bg_neutral), target.themeInfo, 1.0f };
		base->SetTexture(solid.texture, 0, 0);
		Paint(base, solid, 1.0f);
		const Backdrop defaultTheme = {
			s_liveAreaImage.get() ? s_liveAreaImage : solid.texture, &k_themes[0], 1.0f
		};
		s_outgoing = s_presented.themeInfo ? s_presented : defaultTheme;
		oldLayer->SetTexture(s_outgoing.texture, 0, 0);
		Paint(oldLayer, s_outgoing, s_outgoing.opacity);
		newLayer->SetTexture(target.texture, 0, 0);
		Paint(newLayer, target, 0.0f);
		s_presented = target;
		s_fadeStarted = sceKernelGetProcessTimeWide();
	}

	void UpdateBrowserFade(ui::Widget *base, uint64_t now)
	{
		if (!s_fadeStarted) return;
		const uint64_t elapsed = now - s_fadeStarted;
		const float t = elapsed >= k_fadeDuration ? 1.0f : (float)elapsed / k_fadeDuration;
		const float fade = t * t * (3.0f - 2.0f * t);
		ui::Widget *oldLayer = base->GetParent()->FindChild(plane_old_bg_page_browser);
		ui::Widget *newLayer = base->GetParent()->FindChild(plane_fade_bg_page_browser);
		if (!oldLayer || !newLayer) return;
		Paint(newLayer, s_presented, s_presented.opacity * fade);
		if (s_presented.opacity < 1.0f)
			Paint(oldLayer, s_outgoing, s_outgoing.opacity * (1.0f - fade));
		if (t >= 1.0f)
		{
			Paint(oldLayer, s_outgoing, 0.0f);
			s_fadeStarted = 0;
		}
	}
}

void settings::Load()
{
	sceIoMkdir(FM_DATA_DIR, 0777);
	sceIoMkdir(FM_CUSTOM_BACKGROUND_DIR, 0777);
	sceIoRemove(FM_DATA_DIR "/perf.log"); // holds the timings of this session only

	SceUID fd = sceIoOpen(FM_DATA_DIR "/config.txt", SCE_O_RDONLY, 0);
	if (fd < 0)
	{
		return;
	}

	char buf[512];
	int32_t size = sceIoRead(fd, buf, sizeof(buf) - 1);
	sceIoClose(fd);
	if (size <= 0)
	{
		return;
	}
	buf[size] = 0;

	const char *p = strstr(buf, "theme=");
	if (p)
	{
		int32_t v = atoi(p + 6);
		if (v >= 0 && v < (int32_t)k_themeCount)
		{
			s_config.theme = v;
		}
	}
	p = strstr(buf, "language=");
	if (p)
	{
		int32_t v = atoi(p + 9);
		if (v >= 0 && v <= 5)
		{
			s_config.language = v;
		}
	}
	p = strstr(buf, "select=");
	if (p)
	{
		int32_t v = atoi(p + 7);
		if (v >= 0 && v <= 2)
		{
			s_config.selectFunction = v;
		}
	}
	p = strstr(buf, "usb_device=");
	if (p)
	{
		int32_t v = atoi(p + 11);
		if (v >= -1 && v <= 3) s_config.usbDevice = v;
	}
	p = strstr(buf, "view=");
	if (p)
	{
		int32_t v = atoi(p + 5);
		if (v >= 0 && v < View_Count)
		{
			s_config.view = v;
		}
	}
	p = strstr(buf, "font=");
	if (p)
	{
		int32_t v = atoi(p + 5);
		if (v >= 0 && v <= 2)
		{
			s_config.fontSize = v == 2 ? 1 : v;
		}
	}
	p = strstr(buf, "auto_decrypt=");
	if (p)
	{
		int32_t v = atoi(p + 13);
		if (v >= 0 && v <= 1)
		{
			s_config.autoDecrypt = v;
		}
	}
	p = strstr(buf, "sort=");
	if (p)
	{
		int32_t v = atoi(p + 5);
		if (v >= 0 && v <= 3) s_config.sortMode = v;
	}
	p = strstr(buf, "navigation_3d=");
	if (p)
	{
		int32_t v = atoi(p + 14);
		if (v >= 0 && v < Navigation_Count) s_config.navigation3D = v;
	}
	p = strstr(buf, "preview_opacity=");
	if (p)
	{
		int32_t v = atoi(p + 16);
		if (v < 25 || v > 90) v = 70;
		s_config.previewOpacity = v;
	}
	p = strstr(buf, "show_details=");
	if (p)
	{
		int32_t v = atoi(p + 13);
		if (v == 0 || v == 1) s_config.showDetails = v;
	}
	p = strstr(buf, "show_vpk_icons=");
	if (p)
	{
		int32_t v = atoi(p + 15);
		if (v == 0 || v == 1) s_config.showVpkIcons = v;
	}
	p = strstr(buf, "custom_background=");
	if (p)
	{
		int32_t v = atoi(p + 18);
		if (v == 0 || v == 1) s_config.customBackground = v;
	}
	p = strstr(buf, "show_recent=");
	if (p) s_config.showRecent = atoi(p + sizeof("show_recent=") - 1) == 1;
	p = strstr(buf, "manual_volumes=");
	if (p) s_config.manualVolumes = atoi(p + sizeof("manual_volumes=") - 1) == 1;
	p = strstr(buf, "solid_theme=");
	if (p) s_config.solidTheme = atoi(p + sizeof("solid_theme=") - 1) == 1;
	p = strstr(buf, "auto_minimize_music=");
	if (p) s_config.autoMinimizeMusic = atoi(p + sizeof("auto_minimize_music=") - 1) == 1;
	p = strstr(buf, "music_animation=");
	if (p)
	{
		const int mode = atoi(p + sizeof("music_animation=") - 1);
		if (mode >= 0 && mode < MusicAnimation_Count) s_config.musicAnimation = mode;
	}
	// v0.6 stored Custom as a mutually exclusive theme. Preserve that choice
	// while moving it to an independent overlay toggle in v0.7.
	if (s_config.theme == (int32_t)theme::CustomIndex())
	{
		s_config.theme = 0;
		s_config.customBackground = 1;
	}
}

void settings::Save()
{
	SceUID fd = sceIoOpen(FM_DATA_DIR "/config.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
	if (fd < 0)
	{
		return;
	}
	char buf[512];
	int32_t n = snprintf(buf, sizeof(buf), "theme=%d\nview=%d\nlanguage=%d\nselect=%d\nusb_device=%d\nfont=%d\nauto_decrypt=%d\nsort=%d\nnavigation_3d=%d\npreview_opacity=%d\nshow_details=%d\nshow_vpk_icons=%d\ncustom_background=%d\nshow_recent=%d\nmanual_volumes=%d\nsolid_theme=%d\nauto_minimize_music=%d\nmusic_animation=%d\n",
		(int)s_config.theme, (int)s_config.view, (int)s_config.language, (int)s_config.selectFunction,
		(int)s_config.usbDevice, (int)s_config.fontSize, (int)s_config.autoDecrypt, (int)s_config.sortMode, (int)s_config.navigation3D,
		(int)s_config.previewOpacity, (int)s_config.showDetails, (int)s_config.showVpkIcons,
		(int)s_config.customBackground, (int)s_config.showRecent, (int)s_config.manualVolumes,
		(int)s_config.solidTheme, (int)s_config.autoMinimizeMusic, (int)s_config.musicAnimation);
	sceIoWrite(fd, buf, n);
	sceIoClose(fd);
}

void settings::ApplyLanguage()
{
	// "pt" carries the Brazilian strings in this resource.
	static const Locale k_locales[] = { Locale_Default, Locale_PT, Locale_EN, Locale_ES, Locale_FR, Locale_DE };
	Locale locale = k_locales[s_config.language];
	if (locale == Locale_Default)
	{
		locale = Framework::Instance()->GetLocale();
	}
	g_appPlugin->SetLocale(locale);
}

settings::Config &settings::Get()
{
	return s_config;
}

float settings::FileFontSize()
{
	static const float k_sizes[] = { 22.0f, 28.0f };
	int32_t index = s_config.fontSize;
	return k_sizes[index >= 0 && index <= 1 ? index : 0];
}

float settings::PreviewOpacity()
{
	if (s_config.previewOpacity < 25 || s_config.previewOpacity > 90) return 0.70f;
	return s_config.previewOpacity / 100.0f;
}

uint32_t theme::Count()
{
	return k_themeCount;
}

const theme::Info &theme::At(uint32_t index)
{
	return k_themes[index < k_themeCount ? index : 0];
}

uint32_t theme::CustomIndex()
{
	// Sony Blue was appended after Custom to preserve theme=8 in existing configs.
	return k_themeCount - 2;
}

const float *theme::Accent()
{
	return At(settings::Get().theme).accent;
}

void theme::ApplyBackground(ui::Widget *plane)
{
	if (!plane) return;
	const settings::Config &config = settings::Get();
	if (!s_liveAreaImage.get())
		s_liveAreaImage = LoadBackground("app0:sce_sys/livearea/contents/labg.png");
	if (s_customEnabled != config.customBackground)
	{
		s_customEnabled = config.customBackground;
		s_customImage.clear();
		s_backgrounds.clear();
		if (s_customEnabled)
		{
			FindBackgrounds();
			AdvanceCustomImage(0);
		}
	}
	const bool custom = s_customImage.get() != NULL;
	Backdrop target = { custom ? s_customImage : s_liveAreaImage, &At(config.theme),
		custom ? settings::PreviewOpacity() : 1.0f };
	if (!target.texture.get() || (!custom && config.solidTheme))
		target.texture = g_appPlugin->GetTexture(tex_bg_neutral);
	if (plane->GetName().GetIDHash() == plane_base_bg_page_browser)
	{
		PresentBrowserBackground(plane, target);
		return;
	}
	plane->SetTexture(target.texture, 0, 0);
	Paint(plane, target, plane->GetName().GetIDHash() == plane_base_bg_page_settings ? 0.90f : target.opacity);
}

void theme::UpdateBackground(ui::Widget *plane)
{
	if (!plane) return;
	uint64_t now = sceKernelGetProcessTimeWide();
	UpdateBrowserFade(plane, now);
	if (!settings::Get().customBackground || s_backgrounds.size() < 2) return;
	if (now - s_backgroundTick < 8000000ULL)
		return;
	s_backgroundTick = now;
	if (!AdvanceCustomImage(s_backgroundIndex + 1)) return;
	ApplyBackground(plane);
	ui::Widget *settingsRoot = g_appPlugin->PageRoot(page_settings);
	if (settingsRoot) ApplyBackground(settingsRoot->FindChild(plane_base_bg_page_settings));
}
