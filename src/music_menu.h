#ifndef _FM_MUSIC_MENU_H_
#define _FM_MUSIC_MENU_H_

#include <sdk_compat.h>
#include <paf.h>

/**
 * Music player in the style of the Vita's Music app: album art on the left, song,
 * artist and album on the right, progress and controls below. Plays the folder's
 * MP3/OGG files in order. Cross play/pause, L/R previous/next, Left/Right -10/+10 s.
 */
class MusicMenu
{
public:

	static void Open(paf::ui::Widget *parentRoot, const paf::vector<paf::string> &paths, int32_t index);
	MusicMenu(paf::ui::Widget *parentRoot, const paf::vector<paf::string> &paths, int32_t index);
	~MusicMenu();

	void Update();
	void Play(int32_t index);
	void Step(int32_t delta);
	void Seek(int32_t seconds);
	void TogglePause();
	void ExportToMusic();
	void ListenInBackground();
	void ToggleWaveform();
	void EnableScreenOff();
	void DisableScreenOff();
	void OnScreenTap();
	void OnOptions();
	void OnOption(int32_t index);
	void OnSeekChanged();
	void Close();
	static bool HasMinimized();
	static void RestoreMinimized();
	static paf::intrusive_ptr<paf::graph::Surface> MinimizedCover();
	static bool MinimizedHasCover();

private:
	static const int32_t OptionTag = 0x4d555349;

	void ShowCover(const char *path, int32_t type, int32_t offset, int32_t length);
	void StartGenie(bool expanding);
	void AnimateGenie(float progress, bool expanding);
	bool PrepareGenius();
	void AnimateGeniusBands(float collapse);
	void ApplySimpleLayout(float amount);
	void UpdateSimpleLayout();
	void UpdateAutoSimple();
	void UpdateWaveform();
	void UpdateVinyl();
	void RestartVinyl();
	void SetVinylVisible(bool visible);
    void EnsureVinyl();
    void DestroyVinyl(bool dropArtwork=false);
    void SetGeniusVisible(bool visible);
	paf::ui::Widget *m_vinyl=NULL,*m_vinylLabel=NULL,*m_vinylHolder=NULL;
    float m_vinylTap=1,m_vinylTapFrom=1,m_vinylTapTo=1;
    uint64_t m_vinylTapStart=0;
	bool m_vinylEnabled=false,m_vinylTouch=false,m_genieVinyl=false;
	float m_vinylReveal=0,m_vinylFrom=0;
	uint64_t m_vinylRevealStart=0,m_scrubTick=0;
	int m_trackPass=0;
	double m_pendingSeek=0;uint64_t m_seekDue=0;
	paf::intrusive_ptr<paf::graph::Surface> m_vinylSurface;
	uint64_t m_vinylStarted=0,m_vinylTick=0,m_vinylPressedAt=0;
	int m_vinylTouchId=-1;
	float m_vinylAngle=0,m_vinylLastAngle=0,m_vinylDrag=0,m_vinylTravel=0;
	float m_scrubRate=0;
	double m_vinylSeekStart=0;
	void UpdateSeekPreview(float percent);
	int32_t ExportCurrent(bool notify);

	paf::ui::Widget *m_parentRoot;
	paf::ui::Scene *m_root;
	paf::ui::Widget *m_background;
	paf::ui::Widget *m_cover;
	paf::ui::Widget *m_coverShadow;
	paf::ui::Widget *m_geniusLayer;
	static const unsigned GeniusBands = 24;
	paf::ui::Widget *m_geniusBands[GeniusBands] = {};
	int32_t m_musicAnimation = 0;
	paf::intrusive_ptr<paf::graph::Surface> m_coverSurface;
	paf::ui::Widget *m_title;
	paf::ui::Widget *m_artist;
	paf::ui::Widget *m_album;
	paf::ui::Widget *m_elapsed;
	paf::ui::Widget *m_total;
	paf::ui::ProgressBarTouch *m_seekSlider;
	static const int32_t WaveBars = 80;
	paf::ui::Widget *m_waveform;
	paf::ui::Widget *m_waveBars[WaveBars];
	float m_waveLevels[WaveBars];
	paf::ui::Widget *m_screenOffButton;
	paf::ui::Widget *m_controls;
	paf::ui::Widget *m_transport;
	paf::ui::Widget *m_playButton;
	paf::ui::Widget *m_playGlyph;
	paf::ui::Widget *m_pauseGlyph;
	paf::vector<paf::string> m_paths;
	int32_t m_index;
	long m_seconds;
	uint32_t m_frame;
	unsigned m_lifecycleEpoch = ~0u;
	bool m_playing;
	bool m_closing;
	bool m_seekChanging;
	bool m_minimized;
	bool m_minimizePending;
	bool m_restorePending;
	uint64_t m_genieStarted = 0;
	bool m_waveformVisible;
	bool m_hasCover;
	bool m_screenOff;
	bool m_autoSimple = false;
	bool m_simpleWakeArmed = false;
	bool m_optionsOpen = false;
	uint64_t m_simpleIdle = 0;
	uint64_t m_simpleStarted = 0;
	float m_simpleAmount = 0.0f;
	float m_simpleFrom = 0.0f;
	uint64_t m_screenTapTick;
	int32_t m_screenTapCount;
};

#endif
