#ifndef _FM_SETTINGS_H_
#define _FM_SETTINGS_H_

#include <sdk_compat.h>
#include <paf.h>

#define FM_DATA_DIR "ux0:data/FileManager"
#define FM_BACKGROUND_PATH FM_DATA_DIR "/background.png"
#define FM_BACKGROUNDS_DIR FM_DATA_DIR "/backgrounds"
#define FM_CUSTOM_BACKGROUND_DIR FM_DATA_DIR "/background"
#define FM_CUSTOM_ASSET_DIR FM_DATA_DIR "/themes/Custom"

namespace settings {

	enum ViewMode
	{
		View_List = 0,
		View_TwoColumns = 1,
		View_Count
	};

	enum NavigationAnimation { Navigation_Simple, Navigation_Native, Navigation_Slider, Navigation_Count };

	enum InterfaceMode { Interface_Normal, Interface_Reduced, Interface_Compact, Interface_Count };
	enum BackgroundTransition { Background_Fade,Background_Slide,Background_Zoom,Background_Vertical,Background_ZoomOut,Background_Tilt,BackgroundTransition_Count };
	enum PreviewAnimation { Preview_None, Preview_Fade, Preview_Scale, Preview_Genius, PreviewAnimation_Count };
	struct Config
	{
		int32_t theme;
		int32_t view;
		int32_t language;        // system, Português (Brasil), English, Español, Français, Deutsch
		int32_t selectFunction;  // 0 FTP server, 1 QR code, 2 USB
		int32_t usbDevice;       // -1 asks first; 0 memory, 1 game card, 2 SD2Vita, 3 PSVSD
		int32_t fontSize;        // 0 Pequeno (22 px), 1 Maior (old Normal, 28 px)
		int32_t autoDecrypt;     // mount protected application data automatically
		int32_t sortMode;        // 0 name, 1 date, 2 type, 3 size
		int32_t navigation3D;    // NavigationAnimation, saved as navigation_3d
		int32_t previewOpacity; // 25..90 percent; image/music overlay background
		int32_t showDetails;     // file type and modification date below file names
		int32_t showVpkIcons;    // extract and show the package bubble in file lists
		int32_t customBackground; // combine the selected theme with custom PNGs
		int32_t showRecent;
		int32_t manualVolumes;   // show controls for secondary volumes
		int32_t solidTheme;
		int32_t autoMinimizeMusic;
		int32_t musicAnimation;    // MusicAnimation
		int32_t interfaceMode;     // 100%, 80%, 60%
		int32_t backgroundOpacity; // 0..100, independent of menu opacity
		int32_t backgroundSlideshow;
		int32_t backgroundTransition; // crossfade, slide, zoom
		int32_t autoDimScreen;     // 30 s idle: installation shade / music Simple
		int32_t musicOrder;       // FmMusicOrder, default no repetition
		int32_t musicView; // 0 normal, 1 vinyl
		int32_t galleryMode; // auto-grid only in image folders
		int32_t showMusicCovers; // embedded artwork in file lists
        int32_t previewAnimation; // PreviewAnimation
        int32_t showImagePreviews; // optional image thumbnails in file lists
        int32_t vpkLiveArea; // FmInstallRoutePolicy; default >=100 MiB
	};

	enum MusicAnimation { Music_Normal, Music_Genius, Music_Fade, MusicAnimation_Count };

	float FileFontSize();
	float InterfaceScale();
	float PreviewOpacity();

	void Load();

	/** Applies the language setting to the plugin's strings. */
	void ApplyLanguage();
	void Save();
	Config &Get();
	void RequestBackgroundFolder();
	bool TakeBackgroundFolderRequest();
	void RequestCustomAssetFolder();
    bool TakeCustomAssetFolderRequest();
    void RequestAssetTheme(int32_t index);
	int32_t TakeAssetThemeRequest();
}

namespace theme {
	uint32_t AssetCount();
    bool IsCustomAsset(uint32_t index);
    int EnsureCustomAssetFolder();
	const char *AssetName(uint32_t index);
	uint32_t AssetLabel(uint32_t index);

	struct Info
	{
		uint32_t nameHash;
		float bg[3];     // multiplies the neutral background
		float accent[3]; // storage bars and title text
	};

	uint32_t Count();
	const Info &At(uint32_t index);

	/** Index of the theme that uses FM_BACKGROUND_PATH. */
	uint32_t CustomIndex();

	/** Applies the current theme to a full-screen background plane. */
	void ApplyBackground(paf::ui::Widget *plane);
	/** Advances custom backgrounds and fades the next image in. */
	void UpdateBackground(paf::ui::Widget *plane);
	void ReloadBackgrounds();

	const float *Accent();
}

#endif
