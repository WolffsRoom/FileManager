#ifndef _FM_PREVIEW_MENU_H_
#define _FM_PREVIEW_MENU_H_

#include <sdk_compat.h>
#include <paf.h>
#include "video_player.h"
#include "core/gif.h"
#include "core/preview_animation.h"

/**
 * Full-screen preview of images and MP4 videos. L/R go to the previous and next
 * previewable file of the folder, Cross pauses a video, Circle closes. Images
 * support swipe navigation, pinch zoom, mirroring and vertical inversion.
 */
class PreviewMenu
{
public:

	typedef void (*ChangeCallback)(void *user);
    typedef bool (*OriginCallback)(const paf::string &path,FmPreviewOrigin *origin,void *user);
	PreviewMenu(paf::ui::Widget *parentRoot, const paf::vector<paf::string> &paths,
		int32_t index, ChangeCallback onChanged = NULL, void *userdata = NULL, const FmPreviewOrigin *origin = NULL,OriginCallback resolveOrigin = NULL);
	~PreviewMenu();

	/** Worker-thread side of loading an image. */
	void LoadImageJob();
	void FinishImageJob();

	/** Runs on the main thread, once per frame, while a video is open. */
	void OnVideoFrame();
	void OnGifFrame();
	static void PrototypeTick();
	void OnVideoSeek();
	void OnThumbnail(int32_t delta);
	void OnImageTouch();
	void OnOptions();
	void OnOption(int32_t index);
	void OnRenameEntered(const paf::wstring &text);
	void OnDeleteAnswer(int32_t buttonCode);
	void SetArrowPressed(bool left, bool pressed);

	/** Closes the page on the next frame. */
	void Close();

	void SeekVideo(int32_t deltaMs);
	void SetViewMode(int32_t mode);
	void StepImage(int32_t delta);

private:
	void Open(int32_t index);
    void BeginOpenAnimation(float width,float height);
    void UpdateOpenAnimation();
    void CancelOpenAnimation();
    void FinishClose();
    void SetChromeVisible(bool visible);
    void UpdateSlide();
    bool m_closingAnimation=false;
    bool m_hasBlur=false;
    int m_slidePhase=0,m_slideDirection=1,m_slideTarget=0,m_slideViewMode=0;
    uint64_t m_slideStarted=0;
    float m_slideFromX=0,m_slideX=0;
	void StopVideo();
	void StopGif();
	bool StartVideo(const char *path);
	void ShowError();
	void ApplyImageTransform();
	void RemoveCurrentPath();
	enum { OptionTag = 0x50525657 };

	paf::ui::Widget *m_parentRoot;
	ChangeCallback m_onChanged;
	void *m_userdata;
	bool m_filesChanged;
	paf::ui::Scene *m_root;
	paf::ui::Widget *m_background;
    paf::ui::Widget *m_chrome=NULL,*m_blurPlane=NULL;
    float m_modeScale=1,m_pinchMidX=0,m_pinchMidY=0;
    bool m_touchWasZoom=false;
    uint64_t m_imageTapAt=0;
	paf::ui::Widget *m_plane;
    FmPreviewOrigin m_openOrigin={0,-150,102,70};
    OriginCallback m_resolveOrigin=NULL;
    bool m_firstOpen=true;
    uint64_t m_openStarted=0;
    int m_openMode=0;
    float m_openWidth=0,m_openHeight=0;
    static const unsigned OpenBands=24;
    paf::ui::Widget *m_openBands[OpenBands]={};
	paf::ui::BusyIndicator *m_busy;
	paf::ui::Text *m_title;
	paf::ui::Text *m_error;
	paf::ui::Widget *m_leftArrow;
	paf::ui::Widget *m_rightArrow;
	paf::ui::Widget *m_thumbLeft;
	paf::ui::Widget *m_thumbCurrent;
	paf::ui::Widget *m_thumbRight;
	paf::ui::Widget *m_thumbLeftButton;
	paf::ui::Widget *m_thumbCurrentButton;
	paf::ui::Widget *m_thumbRightButton;

	paf::vector<paf::string> m_paths;
	int32_t m_index;
	volatile int32_t m_loadId;
	volatile int32_t m_imageJobs;
	volatile bool m_closePending;
	int32_t m_jobId;
    int32_t m_jobIndex=0;
	paf::string m_jobPath;

	VideoPlayer m_videoPlayer;
	bool m_videoActive;
	bool m_imageActive;
	bool m_gifActive;
    GifStream m_gifStream={};
	int32_t m_gifIndex;
	uint64_t m_gifTick;
	paf::vector<paf::intrusive_ptr<paf::graph::Surface> > m_gifFrames;
	paf::vector<int32_t> m_gifDelays;
	bool m_paused;
	bool m_frameShown;
	paf::intrusive_ptr<paf::graph::Surface> m_currentSurf;
	paf::intrusive_ptr<paf::graph::Surface> m_leftSurf;
	paf::intrusive_ptr<paf::graph::Surface> m_rightSurf;
	paf::ui::Widget *m_controls;
	paf::ui::Widget *m_time;
	paf::ui::ProgressBarTouch *m_videoSlider;
	uint64_t m_duration;
	uint64_t m_videoUiTick;
	paf::graph::Surface *m_boundVideoFrame;
	bool m_touchActive;
	bool m_pinchActive;
	float m_touchStartX;
	float m_touchStartY;
	float m_touchLastX;
	float m_touchLastY;
	float m_pinchStart;
	float m_pinchScale;
	float m_imageScale;
	float m_imageInitialScale;
	float m_imageX;
	float m_imageY;
	bool m_flipX;
	bool m_flipY;
	int32_t m_viewMode;
	bool m_deletePending;
	paf::string m_deletePath;
	bool m_animateNextImage;
	bool m_musicWasPlaying;
	unsigned m_protoEpoch = 0;
	bool m_protoReload = false;
};

#endif
