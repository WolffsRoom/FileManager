#include <sdk_compat.h>
#include <paf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "common.h"
#include "settings.h"
#include "budgeted_image.h"
#include "core/archive_temp.h"
extern "C" {
#include "legacy/strnatcmp.h"
}

using namespace paf;

namespace {

	settings::Config s_config = { 0, settings::View_List, 0, 0, -1, 0, 1, 0, 1, 70, 1, 1, 0, 0, 0, 0, 0, settings::Music_Normal, settings::Interface_Normal, 70, 1, 0, 1, 0, 0, 0, 0, settings::Preview_Scale, 0, 0 };
	bool s_openCustomAssetFolder=false;bool s_openBackgroundFolder=false;int32_t s_assetRequest=-1;
	const char *k_assetNames[]={"default","black","blue","gold","green","lavender","navy","orange","pink","purple","red","teal","white","Custom"};
	const uint32_t k_assetLabels[]={msg_theme_default,msg_asset_black,msg_asset_blue,msg_asset_gold,msg_asset_green,msg_asset_lavender,msg_asset_navy,msg_asset_orange,msg_theme_pink,msg_theme_purple,msg_asset_red,msg_asset_teal,msg_asset_white,msg_asset_custom};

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
				const bool image=dot && (!strcasecmp(dot,".png")||!strcasecmp(dot,".jpg")||!strcasecmp(dot,".jpeg"));
				if (SCE_S_ISREG(ent.d_stat.st_mode) &&
					(numbered ? (IsNumberedBackground(ent.d_name)||image) : image))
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
		return fmgraph::LoadImage(path.c_str(),4ull*1024*1024);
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
		const int mode=settings::Get().backgroundTransition;
		oldLayer->SetPos(mode==1?-960.0f*fade:0.0f,mode==3?544.0f*fade:0.0f,0);
		newLayer->SetPos(mode==1?960.0f*(1.0f-fade):0.0f,mode==3?-544.0f*(1.0f-fade):0.0f,0);
		const float scale=mode==2?0.92f+0.08f*fade:mode==4?1.12f-0.12f*fade:mode==5?0.94f+0.06f*fade:1.0f;
		newLayer->SetScale(scale,scale,1.0f);oldLayer->SetRot(0,0,0);
		newLayer->SetRot(0,0,mode==5?0.08f*(1.0f-fade):0.0f);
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
    theme::EnsureCustomAssetFolder();
	fmArchiveTempCleanup();
	sceIoRemove(FM_DATA_DIR "/perf.log"); // holds the timings of this session only

	SceUID fd = sceIoOpen(FM_DATA_DIR "/config.txt", SCE_O_RDONLY, 0);
	if (fd < 0)
	{
		return;
	}

	char buf[1024];
	int32_t size = sceIoRead(fd, buf, sizeof(buf) - 1);
	sceIoClose(fd);
	if (size <= 0)
	{
		return;
	}
	buf[size] = 0;
	const char *b=strstr(buf,"background_opacity=");if(b){int v=atoi(b+19);if(v>=0&&v<=100)s_config.backgroundOpacity=v;}
	b=strstr(buf,"background_slideshow=");if(b)s_config.backgroundSlideshow=atoi(b+21)==1;
	b=strstr(buf,"background_transition=");if(b){int v=atoi(b+22);if(v>=0&&v<settings::BackgroundTransition_Count)s_config.backgroundTransition=v;}

	s_config.galleryMode = strstr(buf,"gallery_mode=1") != NULL;
	s_config.musicView = strstr(buf,"music_view=1") != NULL;
	s_config.showMusicCovers = strstr(buf,"show_music_covers=1") != NULL;
    s_config.showImagePreviews = strstr(buf,"show_image_previews=1") != NULL;
	const char *route = strstr(buf,"vpk_livearea=");
    if(route){int v=atoi(route+sizeof("vpk_livearea=")-1);if(v>=0&&v<=2)s_config.vpkLiveArea=v;}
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
	p = strstr(buf, "interface_scale=");
	if (p) {
		const int mode=atoi(p+sizeof("interface_scale=")-1);
		if(mode>=0 && mode<Interface_Count)s_config.interfaceMode=mode;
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
	p = strstr(buf, "auto_dim_screen=");
	if (p) s_config.autoDimScreen = atoi(p + sizeof("auto_dim_screen=") - 1) == 1;
	p = strstr(buf, "music_order=");
	if(p){int mode=atoi(p+sizeof("music_order=")-1);if(mode>=0&&mode<4)s_config.musicOrder=mode;}
	p = strstr(buf, "music_animation=");
	if (p)
	{
		const int mode = atoi(p + sizeof("music_animation=") - 1);
		if (mode >= 0 && mode < MusicAnimation_Count) s_config.musicAnimation = mode;
	}
    p=strstr(buf,"image_animation=");
    if(p){int mode=atoi(p+sizeof("image_animation=")-1);if(mode>=0&&mode<PreviewAnimation_Count)s_config.previewAnimation=mode;}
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
	char buf[1024];
	int32_t n = snprintf(buf, sizeof(buf), "theme=%d\nview=%d\nlanguage=%d\nselect=%d\nusb_device=%d\nfont=%d\nauto_decrypt=%d\nsort=%d\nnavigation_3d=%d\npreview_opacity=%d\nshow_details=%d\nshow_vpk_icons=%d\ncustom_background=%d\nshow_recent=%d\nmanual_volumes=%d\nsolid_theme=%d\nauto_minimize_music=%d\nmusic_animation=%d\ninterface_scale=%d\n",
		(int)s_config.theme, (int)s_config.view, (int)s_config.language, (int)s_config.selectFunction,
		(int)s_config.usbDevice, (int)s_config.fontSize, (int)s_config.autoDecrypt, (int)s_config.sortMode, (int)s_config.navigation3D,
		(int)s_config.previewOpacity, (int)s_config.showDetails, (int)s_config.showVpkIcons,
		(int)s_config.customBackground, (int)s_config.showRecent, (int)s_config.manualVolumes,
		(int)s_config.solidTheme, (int)s_config.autoMinimizeMusic, (int)s_config.musicAnimation, (int)s_config.interfaceMode);
	if(n>0&&n<(int)sizeof(buf))n+=snprintf(buf+n,sizeof(buf)-n,"background_opacity=%d\nbackground_slideshow=%d\nbackground_transition=%d\nauto_dim_screen=%d\n",s_config.backgroundOpacity,s_config.backgroundSlideshow,s_config.backgroundTransition,s_config.autoDimScreen);
	if(n>0&&n<(int)sizeof(buf))n+=snprintf(buf+n,sizeof(buf)-n,"music_order=%d\ngallery_mode=%d\nmusic_view=%d\n",s_config.musicOrder,s_config.galleryMode,s_config.musicView);
	if(n>0&&n<(int)sizeof(buf))n+=snprintf(buf+n,sizeof(buf)-n,"show_music_covers=%d\n",s_config.showMusicCovers);
if(n>0&&n<(int)sizeof(buf))n+=snprintf(buf+n,sizeof(buf)-n,"image_animation=%d\n",s_config.previewAnimation);
    if(n>0&&n<(int)sizeof(buf))n+=snprintf(buf+n,sizeof(buf)-n,"show_image_previews=%d\n",s_config.showImagePreviews);
    if(n>0&&n<(int)sizeof(buf))n+=snprintf(buf+n,sizeof(buf)-n,"vpk_livearea=%d\n",s_config.vpkLiveArea);
	if(n>0&&n<(int)sizeof(buf))sceIoWrite(fd, buf, n);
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

namespace {
int seedCustomFile(const char *from,const char *to){
    SceIoStat st={};if(sceIoGetstat(to,&st)>=0)return 0;
    SceUID input=sceIoOpen(from,SCE_O_RDONLY,0);if(input<0)return input;
    SceUID output=sceIoOpen(to,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_EXCL,0666);
    if(output<0){sceIoClose(input);return output;}
    char buffer[32768];int n=0,result=0;
    while((n=sceIoRead(input,buffer,sizeof(buffer)))>0){int at=0;while(at<n){int wrote=sceIoWrite(output,buffer+at,n-at);if(wrote<=0){result=wrote<0?wrote:-1;break;}at+=wrote;}if(result<0)break;}
    if(n<0)result=n;sceIoClose(input);sceIoClose(output);if(result<0)sceIoRemove(to);return result;
}
}
int theme::EnsureCustomAssetFolder(){
    sceIoMkdir(FM_DATA_DIR "/themes",0777);sceIoMkdir(FM_CUSTOM_ASSET_DIR,0777);
    const char*from[]={"app0:sce_sys/icon0.png","app0:sce_sys/livearea/contents/labg.png","app0:sce_sys/pic0.png","app0:sce_sys/livearea/contents/gate.png"};
    const char*to[]={"icon0.png","bg0.png","pic0.png","startup.png"};
    for(unsigned i=0;i<4;++i){paf::string path=paf::string(FM_CUSTOM_ASSET_DIR)+"/"+to[i];int result=seedCustomFile(from[i],path.c_str());if(result<0)return result;}
    const char*guide="Tema Custom / Custom theme\nicon0.png: 128 x 128\nbg0.png: 840 x 500\npic0.png: 960 x 544\nstartup.png: 280 x 158\n\nSubstitua os quatro PNGs. Imagens PNG8 indexadas preservam os arquivos sem conversao.\nRGBA pode ser convertido em copias temporarias para PNG8. Os originais sao mantidos.\nTemas > Alterar cor do icone/LiveArea > Custom gera um VPK e oferece instalar.\nVer pasta Custom abre esta pasta. Nenhum arquivo existente e sobrescrito ao iniciar.\n";
    SceUID fd=sceIoOpen(FM_CUSTOM_ASSET_DIR "/LEIA-ME.txt",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_EXCL,0666);if(fd>=0){sceIoWrite(fd,guide,strlen(guide));sceIoClose(fd);}return 0;
}
bool theme::IsCustomAsset(uint32_t i){return i+1==AssetCount();}
void settings::RequestCustomAssetFolder(){s_openCustomAssetFolder=true;}
bool settings::TakeCustomAssetFolderRequest(){bool r=s_openCustomAssetFolder;s_openCustomAssetFolder=false;return r;}
uint32_t theme::AssetCount(){return sizeof(k_assetNames)/sizeof(k_assetNames[0]);}
const char *theme::AssetName(uint32_t i){return k_assetNames[i<AssetCount()?i:0];}
uint32_t theme::AssetLabel(uint32_t i){return k_assetLabels[i<AssetCount()?i:0];}
void settings::RequestBackgroundFolder(){s_openBackgroundFolder=true;}
bool settings::TakeBackgroundFolderRequest(){bool r=s_openBackgroundFolder;s_openBackgroundFolder=false;return r;}
void settings::RequestAssetTheme(int32_t i){s_assetRequest=i;}
int32_t settings::TakeAssetThemeRequest(){int32_t r=s_assetRequest;s_assetRequest=-1;return r;}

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
		custom ? config.backgroundOpacity/100.0f : 1.0f };
	if (!target.texture.get() || (!custom && config.solidTheme))
		target.texture = g_appPlugin->GetTexture(tex_bg_neutral);
	if (plane->GetName().GetIDHash() == plane_base_bg_page_browser)
	{
		PresentBrowserBackground(plane, target);
		return;
	}
	if(plane->GetName().GetIDHash()==plane_base_bg_page_settings){
		// Keep the Settings backdrop opaque while changing only the image layer.
		Backdrop solid={g_appPlugin->GetTexture(tex_bg_neutral),target.themeInfo,1.0f};
		plane->SetTexture(solid.texture,0,0);Paint(plane,solid,0.90f);
		ui::Widget *wallpaper=plane->FindChild(plane_settings_wallpaper);
		if(wallpaper){wallpaper->SetTexture(target.texture,0,0);wallpaper->SetColor(1,1,1,target.opacity);}
		return;
	}
	plane->SetTexture(target.texture, 0, 0);
	Paint(plane, target, plane->GetName().GetIDHash() == plane_base_bg_page_settings ? 0.90f : target.opacity);
}

void theme::ReloadBackgrounds(){s_customEnabled=-1;}

void theme::UpdateBackground(ui::Widget *plane)
{
	if (!plane) return;
	uint64_t now = sceKernelGetProcessTimeWide();
	UpdateBrowserFade(plane, now);
	if (!settings::Get().customBackground || !settings::Get().backgroundSlideshow || s_backgrounds.size() < 2) return;
	if (now - s_backgroundTick < 8000000ULL)
		return;
	s_backgroundTick = now;
	if (!AdvanceCustomImage(s_backgroundIndex + 1)) return;
	ApplyBackground(plane);
	ui::Widget *settingsRoot = g_appPlugin->PageRoot(page_settings);
	if (settingsRoot) ApplyBackground(settingsRoot->FindChild(plane_base_bg_page_settings));
}

float settings::InterfaceScale()
{
	static const float scales[] = { 1.0f, 0.8f, 0.6f };
	const int mode=s_config.interfaceMode;
	return scales[mode>=0 && mode<Interface_Count ? mode : 0];
}
