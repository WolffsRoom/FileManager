#include <sdk_compat.h>
#include <kernel.h>
#include <paf.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <psp2/touch.h>
#include <math.h>
#include <stdio.h>

#include "common.h"
#include "dialog.h"
#include "settings.h"
#include "preview_menu.h"
#include "option_menu.h"
#include "text_input.h"
#include "core/fs.h"
#include "core/fileops.h"
#include "core/gif.h"
#include "core/music.h"
#include "core/media_export.h"
#include "video_player.h"
#include "budgeted_image.h"
#include "core/memory_budget.h"

using namespace paf;

namespace {
    float PreviewBackdropOpacity(){const float alpha=settings::PreviewOpacity()*1.15f;return alpha>0.95f?0.95f:alpha;}

	PreviewMenu *s_protoPreview = NULL;
	// Larger files are almost certainly larger images than the surface pool can hold.
	const int64_t k_maxImageFile = 24 * 1024 * 1024;

	void FormatTime(char *out, size_t size, uint64_t ms)
	{
		uint32_t s = (uint32_t)(ms / 1000);
		if (s >= 3600)
		{
			snprintf(out, size, "%u:%02u:%02u", s / 3600, (s / 60) % 60, s % 60);
		}
		else
		{
			snprintf(out, size, "%02u:%02u", s / 60, s % 60);
		}
	}

	void VideoTask(void *userdata)
	{
		static_cast<PreviewMenu *>(userdata)->OnVideoFrame();
	}

	void ImageTouchTask(void *userdata)
	{
		static_cast<PreviewMenu *>(userdata)->OnImageTouch();
	}

	void GifTask(void *userdata)
	{
		static_cast<PreviewMenu *>(userdata)->OnGifFrame();
	}

	bool IsVideo(const char *path)
	{
		const char *dot = strrchr(path, '.');
		return dot && strcasecmp(dot, ".mp4") == 0;
	}

	bool IsGif(const char *path)
	{
		const char *dot = strrchr(path, '.');
		return dot && strcasecmp(dot, ".gif") == 0;
	}

	intrusive_ptr<graph::Surface> LoadImageSurface(const char *path)
    {
        return fmgraph::LoadImage(path);
    }

	class ImageJob : public job::JobItem
	{
	public:

		ImageJob(PreviewMenu *menu) : job::JobItem("FM::ImageJob", NULL), m_menu(menu) {}

		int32_t Run()
		{
			m_menu->LoadImageJob();
			return SCE_PAF_OK;
		}

		void Finish(int32_t result) {}

	private:

		PreviewMenu *m_menu;
	};

	void AddKey(ui::Widget *button, uint32_t key, ui::HandlerCB cb, void *userdata)
	{
		button->SetKeycode(key);
		button->AddEventCallback(ui::Button::CB_BTN_DECIDE, cb, userdata);
	}
}

PreviewMenu::PreviewMenu(ui::Widget *parentRoot, const paf::vector<paf::string> &paths,
	int32_t index, ChangeCallback onChanged, void *userdata, const FmPreviewOrigin *origin,OriginCallback resolveOrigin) :
	m_parentRoot(parentRoot), m_onChanged(onChanged), m_userdata(userdata), m_filesChanged(false),
	m_paths(paths), m_index(index), m_loadId(0), m_imageJobs(0), m_closePending(false), m_jobId(0),
	m_videoActive(false), m_imageActive(false), m_gifActive(false), m_gifIndex(0), m_gifTick(0), m_paused(false), m_frameShown(false),
	m_touchActive(false), m_pinchActive(false), m_touchStartX(0), m_touchStartY(0), m_touchLastX(0), m_touchLastY(0),
	m_pinchStart(0), m_pinchScale(1), m_imageScale(1), m_imageInitialScale(1), m_imageX(0), m_imageY(0), m_flipX(false), m_flipY(false), m_viewMode(0), m_deletePending(false), m_animateNextImage(false), m_musicWasPlaying(false)
{
    if(origin)m_openOrigin=*origin;
    m_resolveOrigin=resolveOrigin;
	auto blurred=fmgraph::CaptureBlurredBackground();
	Plugin::PageOpenParam openParam;
    openParam.fade=false;
	openParam.graphics_flag = 0x80;
	openParam.overwrite_draw_priority = 8;
	m_root = g_appPlugin->PageOpen(page_preview, openParam);
    m_root->SetMetaAlpha(0);
    m_chrome=m_root->FindChild(plane_preview_chrome);m_chrome->SetMetaAlpha(0);m_chrome->SetActivate(false);
    m_blurPlane=m_root->FindChild(plane_preview_blur);m_hasBlur=blurred.get()!=NULL;
    if(m_hasBlur)m_blurPlane->SetTexture(blurred);
    m_blurPlane->SetMetaAlpha(0);m_blurPlane->Hide(common::transition::Type_Reset);
	ui::Widget *deleteOverlay = m_root->FindChild(plane_delete_overlay);
	deleteOverlay->SetActivate(false);
	deleteOverlay->Hide(common::transition::Type_Reset);

	s_protoPreview = this;
	m_protoEpoch = fm_proto_epoch();
	m_parentRoot->SetActivate(false);

	m_background = m_root->FindChild(plane_black_page_preview);
	m_plane = m_root->FindChild(plane_image_page_preview);
	m_busy = static_cast<ui::BusyIndicator *>(m_root->FindChild(busyindicator_page_preview));
	m_title = static_cast<ui::Text *>(m_root->FindChild(text_title_page_preview));
	m_error = static_cast<ui::Text *>(m_root->FindChild(text_error_page_preview));
	m_leftArrow = m_root->FindChild(plane_arrow_left_page_preview);
	m_rightArrow = m_root->FindChild(plane_arrow_right_page_preview);
	m_thumbLeft = m_root->FindChild(plane_thumb_left_page_preview);
	m_thumbCurrent = m_root->FindChild(plane_thumb_current_page_preview);
	m_thumbRight = m_root->FindChild(plane_thumb_right_page_preview);
	m_thumbLeftButton = m_root->FindChild(button_thumb_left_page_preview);
	m_thumbCurrentButton = m_root->FindChild(button_thumb_current_page_preview);
	m_thumbRightButton = m_root->FindChild(button_thumb_right_page_preview);
	m_thumbLeft->Hide(common::transition::Type_Reset);
	m_thumbCurrent->Hide(common::transition::Type_Reset);
	m_thumbRight->Hide(common::transition::Type_Reset);
	m_thumbLeftButton->Hide(common::transition::Type_Reset);
	m_thumbCurrentButton->Hide(common::transition::Type_Reset);
	m_thumbRightButton->Hide(common::transition::Type_Reset);
	AddKey(m_thumbLeftButton, 0,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata) { reinterpret_cast<PreviewMenu *>(userdata)->OnThumbnail(-1); }, this);
	AddKey(m_thumbCurrentButton, 0,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata) { reinterpret_cast<PreviewMenu *>(userdata)->OnThumbnail(0); }, this);
	AddKey(m_thumbRightButton, 0,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata) { reinterpret_cast<PreviewMenu *>(userdata)->OnThumbnail(1); }, this);
	if (m_paths.size() < 2)
	{
		m_leftArrow->Hide(common::transition::Type_Reset);
		m_rightArrow->Hide(common::transition::Type_Reset);
	}

	paf::wstring errorText = g_appPlugin->GetString(msg_preview_error);
	m_error->SetString(errorText);
	m_error->Hide(common::transition::Type_Reset);

	graph::PlaneObj *po = static_cast<graph::PlaneObj *>(m_plane->GetDrawObj(ui::Plane::OBJ_PLANE));
	po->SetScaleMode(graph::PlaneObj::SCALE_ASPECT_SIZE, graph::PlaneObj::SCALE_ASPECT_SIZE);

	AddKey(m_root->FindChild(button_back_page_preview), 0,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		PreviewMenu *menu = reinterpret_cast<PreviewMenu *>(userdata);
		menu->Close();
	}, this);

	ui::Widget *options = m_root->FindChild(button_options_page_preview);
	options->SetKeycode(inputdevice::pad::Data::PAD_MENU);
	options->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		reinterpret_cast<PreviewMenu *>(userdata)->OnOptions();
	}, this);
	m_root->AddEventCallback(OptionMenu::OptionMenuEvent,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		if (e->GetValue(0) == OptionMenu::OptionMenuEvent_Button && e->GetValue(2) == PreviewMenu::OptionTag)
			reinterpret_cast<PreviewMenu *>(userdata)->OnOption(e->GetValue(1));
	}, this);

	AddKey(m_root->FindChild(button_prev_page_preview), inputdevice::pad::Data::PAD_L,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		PreviewMenu *menu = reinterpret_cast<PreviewMenu *>(userdata);
		int32_t n = menu->m_paths.size();
		menu->StepImage(-1);
	}, this);

	AddKey(m_root->FindChild(button_next_page_preview), inputdevice::pad::Data::PAD_R,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		PreviewMenu *menu = reinterpret_cast<PreviewMenu *>(userdata);
		menu->StepImage(1);
	}, this);
	ui::Widget *leftArrowButton = m_root->FindChild(button_arrow_left_page_preview);
	ui::Widget *rightArrowButton = m_root->FindChild(button_arrow_right_page_preview);
	AddKey(leftArrowButton, 0,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata) { PreviewMenu *m = reinterpret_cast<PreviewMenu *>(userdata); m->SetArrowPressed(true, false); m->StepImage(-1); }, this);
	AddKey(rightArrowButton, 0,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata) { PreviewMenu *m = reinterpret_cast<PreviewMenu *>(userdata); m->SetArrowPressed(false, false); m->StepImage(1); }, this);
	leftArrowButton->AddEventCallback(ui::Button::CB_BTN_PRESS,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata) { reinterpret_cast<PreviewMenu *>(userdata)->SetArrowPressed(true, true); }, this);
	leftArrowButton->AddEventCallback(ui::Button::CB_BTN_PRESS_OUT,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata) { reinterpret_cast<PreviewMenu *>(userdata)->SetArrowPressed(true, false); }, this);
	rightArrowButton->AddEventCallback(ui::Button::CB_BTN_PRESS,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata) { reinterpret_cast<PreviewMenu *>(userdata)->SetArrowPressed(false, true); }, this);
	rightArrowButton->AddEventCallback(ui::Button::CB_BTN_PRESS_OUT,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata) { reinterpret_cast<PreviewMenu *>(userdata)->SetArrowPressed(false, false); }, this);
	AddKey(m_root->FindChild(button_down_page_preview), inputdevice::pad::Data::PAD_DOWN,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata)
	{
		PreviewMenu *menu = reinterpret_cast<PreviewMenu *>(userdata);
		if (!menu->m_videoActive) menu->SetViewMode(1);
	}, this);
	AddKey(m_root->FindChild(button_up_page_preview), inputdevice::pad::Data::PAD_UP,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata)
	{
		PreviewMenu *menu = reinterpret_cast<PreviewMenu *>(userdata);
		if (!menu->m_videoActive) menu->SetViewMode(menu->m_viewMode == 1 ? 0 : 2);
	}, this);

	m_controls = m_root->FindChild(plane_controls_page_preview);
	m_time = m_controls->FindChild(text_time_page_preview);
	m_videoSlider = static_cast<ui::ProgressBarTouch *>(m_controls->FindChild(progressbar_video_page_preview));
	m_videoSlider->SetMinValue(0.0f);
	m_videoSlider->SetMaxValue(100.0f);
	m_videoSlider->AddEventCallback(ui::ProgressBarTouch::CB_PROGRESSBAR_CHANGED,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata)
	{
		reinterpret_cast<PreviewMenu *>(userdata)->OnVideoSeek();
	}, this);
	m_controls->Hide(common::transition::Type_Reset);

	AddKey(m_root->FindChild(button_rewind_page_preview), inputdevice::pad::Data::PAD_LEFT,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		PreviewMenu *menu = reinterpret_cast<PreviewMenu *>(userdata);
		if (menu->m_videoActive) menu->SeekVideo(-10000);
		else if (menu->m_paths.size() > 1) menu->StepImage(-1);
	}, this);
	AddKey(m_root->FindChild(button_forward_page_preview), inputdevice::pad::Data::PAD_RIGHT,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		PreviewMenu *menu = reinterpret_cast<PreviewMenu *>(userdata);
		if (menu->m_videoActive) menu->SeekVideo(10000);
		else if (menu->m_paths.size() > 1) menu->StepImage(1);
	}, this);

	AddKey(m_root->FindChild(button_pause_page_preview), inputdevice::pad::Data::PAD_ENTER,
	[](int32_t type, ui::Handler *self, ui::Event *e, void *userdata)
	{
		PreviewMenu *menu = reinterpret_cast<PreviewMenu *>(userdata);
		if (menu->m_videoActive)
		{
			menu->m_videoPlayer.PauseResume();
			menu->m_paused = menu->m_videoPlayer.IsPaused();
		}
	}, this);
	m_root->AddEventCallback(dialog::DialogEvent,
	[](int32_t, ui::Handler *, ui::Event *e, void *userdata)
	{
		reinterpret_cast<PreviewMenu *>(userdata)->OnDeleteAnswer(e->GetValue(0));
	}, this);

	common::MainThreadCallList::Register(ImageTouchTask, this);

    AddKey(m_root->FindChild(button_preview_escape),inputdevice::pad::Data::PAD_ESCAPE,
    [](int32_t,ui::Handler*,ui::Event*,void*data){auto*m=static_cast<PreviewMenu*>(data);if(m->m_viewMode==2)m->SetViewMode(0);else m->Close();},this);
	Open(index);m_root->SetMetaAlpha(1);
}

PreviewMenu::~PreviewMenu()
{
	if (s_protoPreview == this) s_protoPreview = NULL;
	m_loadId++;
	common::MainThreadCallList::Unregister(ImageTouchTask, this);
	StopGif();
	StopVideo();

	Plugin::PageCloseParam closeParam;
	closeParam.fade = true;
	closeParam.fade_time_ms = 200.0f;
	g_appPlugin->PageClose(page_preview, closeParam);
	m_parentRoot->SetActivate(true);
	// Browser must not continue displaying stale filenames after rename/delete.
	if (m_filesChanged && m_onChanged) m_onChanged(m_userdata);
}

void PreviewMenu::SeekVideo(int32_t deltaMs)
{
	if (!m_videoActive)
	{
		return;
	}
	m_videoPlayer.Seek(deltaMs);
}

void PreviewMenu::OnVideoSeek()
{
	if (!m_videoActive || !m_duration) return;
	float percent = m_videoSlider->GetValue();
	if (percent < 0.0f) percent = 0.0f;
	if (percent > 100.0f) percent = 100.0f;
	m_videoPlayer.SeekTo((uint64_t)((double)m_duration * percent / 100.0));
}

void PreviewMenu::StepImage(int32_t delta)
{
    if(m_videoActive||m_paths.size()<2||m_closePending||m_closingAnimation||m_openStarted)return;
    int n=m_paths.size();int base=m_slidePhase?m_slideTarget:m_index;
    m_slideTarget=(base+n+delta)%n;m_slideDirection=delta<0?-1:1;
    if(m_slidePhase)return; // Coalesce input while decoding one image.
    if(!m_imageActive){Open(m_slideTarget);return;}
    m_slideViewMode=m_viewMode;m_slideFromX=m_slideX;m_slidePhase=1;m_slideStarted=sceKernelGetProcessTimeWide();
}
void PreviewMenu::OnThumbnail(int32_t delta)
{
    if(!m_imageActive||m_openStarted||m_closingAnimation)return;
    if(delta==0){SetViewMode(0);return;}StepImage(delta);
}
void PreviewMenu::UpdateSlide(){
    if(!m_slidePhase||m_slidePhase==3||m_closePending||m_closingAnimation)return;
    uint64_t now=sceKernelGetProcessTimeWide();
    float t=(now-m_slideStarted)/(m_slidePhase==1?160000.0f:220000.0f);if(t>1)t=1;
    float ease=t*t*(3-2*t);
    m_slideX=m_slidePhase==1?m_slideFromX+(-m_slideDirection*1000.0f-m_slideFromX)*ease:m_slideDirection*1000.0f*(1-ease);
    m_plane->SetPos(m_slideX,m_viewMode==1?58.0f:0.0f,0);
    if(t<1)return;
    if(m_slidePhase==1){m_slidePhase=3;Open(m_slideTarget);}
    else {m_slidePhase=0;m_slideX=0;if(m_slideTarget!=m_index){m_slidePhase=1;m_slideFromX=0;m_slideStarted=now;}}
}

void PreviewMenu::SetArrowPressed(bool left, bool pressed)
{
    if(m_viewMode==2||m_openStarted||m_closingAnimation)return;
	ui::Widget *arrow = left ? m_leftArrow : m_rightArrow;
	arrow->SetColor(1.0f, 1.0f, 1.0f, pressed ? 0.28f : 1.0f);
}

void PreviewMenu::SetViewMode(int32_t mode)
{
	if (!m_imageActive||m_openStarted||m_slidePhase||m_closingAnimation) return;
	m_viewMode = mode;
	bool strip = mode == 1;
	bool full = mode == 2;
	if (strip)
	{
		m_thumbLeft->SetTexture(m_leftSurf, 0, 0);
		m_thumbCurrent->SetTexture(m_currentSurf, 0, 0);
		m_thumbRight->SetTexture(m_rightSurf, 0, 0);
		m_thumbLeft->Show(common::transition::Type_FadeinFast);
		m_thumbCurrent->Show(common::transition::Type_FadeinFast);
		m_thumbRight->Show(common::transition::Type_FadeinFast);
		m_thumbLeftButton->Show(common::transition::Type_Reset);
		m_thumbCurrentButton->Show(common::transition::Type_Reset);
		m_thumbRightButton->Show(common::transition::Type_Reset);
		m_thumbLeft->SetScale(0.86f, 0.86f, 1.0f);
		m_thumbCurrent->SetScale(0.86f, 0.86f, 1.0f);
		m_thumbRight->SetScale(0.86f, 0.86f, 1.0f);
		m_thumbLeft->SetScale(1.0f, 1.0f, 1.0f, new Timer(0.24f, Timer::FUNC_SINE_OUT, Timer::REPEAT_NONE));
		m_thumbCurrent->SetScale(1.0f, 1.0f, 1.0f, new Timer(0.28f, Timer::FUNC_SINE_OUT, Timer::REPEAT_NONE));
		m_thumbRight->SetScale(1.0f, 1.0f, 1.0f, new Timer(0.24f, Timer::FUNC_SINE_OUT, Timer::REPEAT_NONE));
		m_imageScale = m_imageInitialScale * 0.72f;
	}
	else
	{
		m_thumbLeft->Hide(common::transition::Type_FadeinFast);
		m_thumbCurrent->Hide(common::transition::Type_FadeinFast);
		m_thumbRight->Hide(common::transition::Type_FadeinFast);
		m_thumbLeftButton->Hide(common::transition::Type_Reset);
		m_thumbCurrentButton->Hide(common::transition::Type_Reset);
		m_thumbRightButton->Hide(common::transition::Type_Reset);
		m_imageScale = full ? fminf(960.0f/m_openWidth,544.0f/m_openHeight) : m_imageInitialScale;
	}
    m_modeScale=m_imageScale;m_imageX=0;m_imageY=strip?58.0f:0.0f;SetChromeVisible(!full);
	graph::PlaneObj *obj = static_cast<graph::PlaneObj *>(m_plane->GetDrawObj(ui::Plane::OBJ_PLANE));
	obj->SetTexRegion(math::v4(m_flipX ? 1.0f : 0.0f, m_flipY ? 1.0f : 0.0f,
		m_flipX ? -1.0f : 1.0f, m_flipY ? -1.0f : 1.0f));
	m_plane->SetPos(0.0f, strip ? 58.0f : 0.0f, 0.0f,
		new Timer(0.30f, Timer::FUNC_SINE_INOUT, Timer::REPEAT_NONE));
	m_plane->SetScale(m_imageScale, m_imageScale, 1.0f,
		new Timer(0.30f, Timer::FUNC_SINE_INOUT, Timer::REPEAT_NONE));
	if (full)
	{
		m_title->Hide(common::transition::Type_FadeinFast);
		m_leftArrow->Hide(common::transition::Type_FadeinFast);
		m_rightArrow->Hide(common::transition::Type_FadeinFast);
	}
	else
	{
		m_title->Show(common::transition::Type_FadeinFast);
		if (m_paths.size() > 1) { m_leftArrow->Show(common::transition::Type_FadeinFast); m_rightArrow->Show(common::transition::Type_FadeinFast); }
	}
}

void PreviewMenu::SetChromeVisible(bool visible){
    if(m_chrome){m_chrome->KillAnim(ui::Widget::ANIM_META_ALPHA);m_chrome->SetMetaAlpha(visible?1:0);m_chrome->SetActivate(visible);}
    if(m_blurPlane){
        if(visible&&m_hasBlur){m_blurPlane->Show(common::transition::Type_Reset);m_blurPlane->SetColor(1,1,1,0.35f);m_blurPlane->SetMetaAlpha(0.35f);}
        else if(!m_hasBlur){m_blurPlane->Hide(common::transition::Type_Reset);m_blurPlane->SetMetaAlpha(0);}
    }
    ui::Widget*parts[]={m_title,m_leftArrow,m_rightArrow,m_root->FindChild(button_arrow_left_page_preview),m_root->FindChild(button_arrow_right_page_preview),m_root->FindChild(button_back_page_preview),m_root->FindChild(button_options_page_preview)};
    for(auto*part:parts)if(part){part->KillAnim(ui::Widget::ANIM_SHOW_ALPHA);part->KillAnim(ui::Widget::ANIM_COLOR);
        part->SetActivate(visible);if(visible)part->Show(common::transition::Type_Reset);else part->Hide(common::transition::Type_Reset);}
    if(visible&&m_paths.size()<2){m_leftArrow->Hide(common::transition::Type_Reset);m_rightArrow->Hide(common::transition::Type_Reset);}
}
void PreviewMenu::Close(){
    if(m_closePending||m_closingAnimation)return;
    m_slidePhase=0;
    if(m_imageActive&&m_imageJobs==0&&settings::Get().previewAnimation!=settings::Preview_None){
        if(m_resolveOrigin&&m_index>=0&&m_index<(int)m_paths.size()){
            FmPreviewOrigin target=m_openOrigin;
            if(m_resolveOrigin(m_paths.at(m_index),&target,m_userdata))m_openOrigin=target;
        }
        StopGif();CancelOpenAnimation();m_closingAnimation=true;SetChromeVisible(false);
        m_thumbLeft->Hide(common::transition::Type_Reset);m_thumbCurrent->Hide(common::transition::Type_Reset);m_thumbRight->Hide(common::transition::Type_Reset);
        m_thumbLeftButton->Hide(common::transition::Type_Reset);m_thumbCurrentButton->Hide(common::transition::Type_Reset);m_thumbRightButton->Hide(common::transition::Type_Reset);
        m_viewMode=0;m_imageScale=1;ApplyImageTransform();
        BeginOpenAnimation(m_openWidth,m_openHeight);return;
    }
    FinishClose();
}
void PreviewMenu::FinishClose()
{
	if (m_closePending) return;
	m_closePending = true;
    CancelOpenAnimation();
	m_loadId++;
	StopGif();
	StopVideo();
	m_imageActive = false;
	m_root->SetActivate(false);
	if (m_imageJobs == 0) DeferDelete(this);
}

void PreviewMenu::ShowError()
{
    m_slidePhase=0;SetChromeVisible(true);m_background->SetColor(0,0,0,PreviewBackdropOpacity());
	m_busy->Stop();
	m_error->Show(common::transition::Type_Reset);
}

void PreviewMenu::Open(int32_t index)
{
    if(index<0 || index>=(int32_t)m_paths.size() || m_closePending||m_closingAnimation)return;
    CancelOpenAnimation();
	// Keep one image result pending while the UI may stop rendering. Further
	// requests replace the desired path instead of filling DeferCall's queue.
	if (m_imageJobs > 0) {
		m_index = index;
		++m_loadId;
		m_protoReload = true;
		return;
	}
	StopGif();
	StopVideo();
    m_plane->KillAnim(ui::Widget::ANIM_SHOW_ALPHA);m_plane->SetMetaAlpha(0);
    m_plane->Hide(common::transition::Type_Reset);
    m_plane->SetTexture(intrusive_ptr<graph::Surface>());
    m_thumbLeft->SetTexture(intrusive_ptr<graph::Surface>());
    m_thumbCurrent->SetTexture(intrusive_ptr<graph::Surface>());
    m_thumbRight->SetTexture(intrusive_ptr<graph::Surface>());
    m_currentSurf.clear();m_leftSurf.clear();m_rightSurf.clear();
	m_imageActive = false;
	m_touchActive = false;
	m_pinchActive = false;
	m_imageScale = 1.0f;
	m_imageInitialScale = 1.0f;
	m_imageX = 0.0f;
	m_imageY = 0.0f;
	m_flipX = false;
	m_flipY = false;
	m_viewMode = 0;m_modeScale=1;
	m_title->Show(common::transition::Type_Reset);
	m_thumbLeft->Hide(common::transition::Type_Reset);
	m_thumbCurrent->Hide(common::transition::Type_Reset);
	m_thumbRight->Hide(common::transition::Type_Reset);
	m_thumbLeftButton->Hide(common::transition::Type_Reset);
	m_thumbCurrentButton->Hide(common::transition::Type_Reset);
	m_thumbRightButton->Hide(common::transition::Type_Reset);
	m_plane->SetScale(1.0f, 1.0f, 1.0f);
	m_plane->SetPos(0.0f, 0.0f, 0.0f);
	m_index = index;
	m_loadId++;
	m_error->Hide(common::transition::Type_Reset);

	const paf::string &path = m_paths.at(index);
	const float overlayAlpha = IsVideo(path.c_str()) ? 1.0f : PreviewBackdropOpacity();
	m_background->SetColor(0.0f, 0.0f, 0.0f, m_firstOpen&&!IsVideo(path.c_str())?0:overlayAlpha);
    if(m_firstOpen&&!IsVideo(path.c_str()))SetChromeVisible(false);
    else if(IsVideo(path.c_str()))SetChromeVisible(true);

	const char *slash = strrchr(path.c_str(), '/');
	paf::wstring title;
	common::Utf8ToUtf16(slash ? slash + 1 : path.c_str(), &title);
	m_title->SetString(title);

	m_busy->Start();

	if (IsVideo(path.c_str()))
	{
        m_slidePhase=0;
		if (!StartVideo(path.c_str()))
		{
			ShowError();
		}
		return;
	}

	m_jobId = m_loadId;
    m_jobIndex=index;
	m_jobPath = path;
	__sync_add_and_fetch(&m_imageJobs, 1);
	common::SharedPtr<job::JobItem> param(new ImageJob(this));
	if(g_jobQueue->Enqueue(param)<0){FinishImageJob();ShowError();}
}

void PreviewMenu::FinishImageJob()
{
	const int32_t remaining = __sync_sub_and_fetch(&m_imageJobs, 1);
	if (remaining == 0 && m_closePending) DeferDelete(this);
}

void PreviewMenu::LoadImageJob()
{
	const unsigned epoch = fm_proto_epoch();
	const int32_t id = m_jobId;
    const int32_t target=m_jobIndex;
	paf::string path = m_jobPath;

	intrusive_ptr<graph::Surface> tex;
	paf::vector<intrusive_ptr<graph::Surface> > gifFrames;
	paf::vector<int32_t> gifDelays;
    GifStream stream={};
    if(IsGif(path.c_str())){
        if(fm_proto_foreground()&&gifStreamOpen(path.c_str(),&stream)>=0){
            uint64_t bytes=0;int count=stream.frameCount>1?2:1;
            bool enough=fm_memory_rgba_bytes(stream.width,stream.height,&bytes)&&fm_memory_can_load(bytes*count+64*1024);
            for(int i=0;enough&&i<count;++i){
                if(!fm_proto_foreground()||id!=m_loadId)break;
                intrusive_ptr<graph::Surface> frame;frame=new graph::Surface(gutil::GetDefaultSurfacePool(),stream.width,stream.height,ImageMode_RGBA8888,ImageOrder_Linear,1,1,false);
                if(!frame.get()||frame->Copy(0,stream.rgba,ImageOrder_Linear,stream.width*4,0)<0)break;
                gifFrames.push_back(frame);
            }
            if(gifFrames.size()!=(unsigned)count){gifFrames.clear();gifStreamClose(&stream);}
            else {tex=gifFrames[0];gifDelays.push_back(stream.delayMs);}
        }
    }
	else
	{
		if(fm_proto_foreground())tex=LoadImageSurface(path.c_str());
        // A released surface can still be retained by the previous GPU frame.
        // Retry once after that frame retires, without queuing another job.
        if(!tex.get()&&fm_proto_foreground()&&id==m_loadId){sceKernelDelayThread(50000);tex=LoadImageSurface(path.c_str());}
	}
	int32_t n = m_paths.size();
	intrusive_ptr<graph::Surface> left = n > 1 && fm_proto_foreground() ? fmgraph::LoadThumbnail(m_paths.at((target+n-1)%n).c_str(),192,112) : tex;
	intrusive_ptr<graph::Surface> right = n > 1 && fm_proto_foreground() ? fmgraph::LoadThumbnail(m_paths.at((target+1)%n).c_str(),192,112) : tex;


    struct ImageResult {
        PreviewMenu *menu; int id; unsigned epoch;
        GifStream stream;
        intrusive_ptr<graph::Surface> tex,left,right;
        paf::vector<intrusive_ptr<graph::Surface> > gifFrames;
        paf::vector<int32_t> gifDelays;
    };
    ImageResult *r=new ImageResult;
    r->menu=this;r->id=id;r->epoch=epoch;r->tex=tex;r->left=left;r->right=right;
    r->gifFrames=gifFrames;r->gifDelays=gifDelays;r->stream=stream;
    DeferCall([](void *data) {
        ImageResult *r=static_cast<ImageResult *>(data);
        PreviewMenu *menu=r->menu;
        FM_PROTO_GUARD;
        int id=r->id;
        auto &tex=r->tex;auto &left=r->left;auto &right=r->right;
        auto &gifFrames=r->gifFrames;auto &gifDelays=r->gifDelays;
	// The page may have moved on to another file, or closed, while this one decoded.
	if (id == menu->m_loadId && !menu->m_closePending && fm_proto_foreground() && r->epoch == fm_proto_epoch())
	{
		menu->m_busy->Stop();
		if (tex.get())
		{
			menu->m_gifStream=r->stream;memset(&r->stream,0,sizeof(r->stream));
			menu->m_gifFrames = gifFrames;
			menu->m_gifDelays = gifDelays;
			menu->m_gifIndex = 0;
			menu->m_gifTick = sceKernelGetProcessTimeWide();
			menu->m_gifActive = menu->m_gifFrames.size() > 1;
			if (menu->m_gifActive) common::MainThreadCallList::Register(GifTask, menu);
			menu->m_currentSurf = tex;
			menu->m_leftSurf = left;
			menu->m_rightSurf = right;
			menu->m_plane->SetTexture(tex, 0, 0);
            menu->m_plane->SetMetaAlpha(1);menu->m_plane->Show(common::transition::Type_Reset);
			menu->m_plane->SetColor(1.0f, 1.0f, 1.0f, menu->m_animateNextImage ? 0.12f : 1.0f);
			float displayW = (float)tex->GetWidth();
			float displayH = (float)tex->GetHeight();
			if (displayW >= 960.0f || displayH >= 544.0f)
			{
				float fit = fminf(960.0f / displayW, 544.0f / displayH) * 0.70f;
				displayW *= fit;
				displayH *= fit;
			}
			menu->m_plane->SetSize(displayW, displayH, 0.0f);
			graph::PlaneObj *obj = static_cast<graph::PlaneObj *>(menu->m_plane->GetDrawObj(ui::Plane::OBJ_PLANE));
			obj->SetScaleMode(graph::PlaneObj::SCALE_ASPECT_SIZE, graph::PlaneObj::SCALE_ASPECT_SIZE);
			menu->m_imageInitialScale = 1.0f;
			menu->m_imageScale = menu->m_animateNextImage ? 0.90f : menu->m_imageInitialScale;
			menu->ApplyImageTransform();
			if (menu->m_animateNextImage)
			{
				menu->m_plane->SetScale(1.0f, 1.0f, 1.0f, new Timer(0.30f, Timer::FUNC_SINE_OUT, Timer::REPEAT_NONE));
				menu->m_plane->SetColor(1.0f, 1.0f, 1.0f, 1.0f, new Timer(0.24f, Timer::FUNC_SINE_OUT, Timer::REPEAT_NONE));
				menu->m_imageScale = 1.0f;
				menu->m_animateNextImage = false;
			}
			menu->m_imageActive = true;
            menu->m_openWidth=displayW;menu->m_openHeight=displayH;
            if(menu->m_firstOpen)menu->BeginOpenAnimation(displayW,displayH);
            else if(menu->m_slidePhase==3){
                menu->m_slidePhase=0;menu->SetViewMode(menu->m_slideViewMode);
                menu->m_plane->KillAnim(ui::Widget::ANIM_MOVE);menu->m_plane->KillAnim(ui::Widget::ANIM_SCALE);
                menu->m_plane->SetScale(menu->m_imageScale,menu->m_imageScale,1);
                menu->m_slidePhase=2;menu->m_slideStarted=sceKernelGetProcessTimeWide();
                menu->m_slideX=menu->m_slideDirection*1000.0f;menu->m_plane->SetPos(menu->m_slideX,menu->m_viewMode==1?58.0f:0.0f,0);
            }
		}
		else
		{
			menu->ShowError();
		}
	}

        if(id==menu->m_loadId && !menu->m_closePending &&
            (!fm_proto_foreground() || r->epoch != fm_proto_epoch()))menu->m_protoReload=true;
        menu->FinishImageJob();
        gifStreamClose(&r->stream);delete r;
    },r);

}

void PreviewMenu::CancelOpenAnimation(){
    m_openStarted=0;
    for(auto*band:m_openBands)if(band){band->SetTexture(intrusive_ptr<graph::Surface>());band->Hide(common::transition::Type_Reset);band->SetColor(1,1,1,0);}
}
void PreviewMenu::BeginOpenAnimation(float width,float height){
    m_firstOpen=false;m_openWidth=width;m_openHeight=height;
    if(!m_closingAnimation&&m_blurPlane)m_blurPlane->Hide(common::transition::Type_Reset);
    m_openMode=settings::Get().previewAnimation;
    if(m_openMode==settings::Preview_None){SetChromeVisible(true);m_background->SetColor(0,0,0,PreviewBackdropOpacity());return;}
    SetChromeVisible(false);
    if(m_openMode==settings::Preview_Genius || m_openMode==settings::Preview_Fade){
        bool ready=true;
        for(unsigned i=0;i<(m_openMode==settings::Preview_Fade?1u:OpenBands);++i){
            if(!m_openBands[i]){
                Plugin::TemplateOpenParam param;int before=m_root->GetChildrenNum();
                g_appPlugin->TemplateOpen(m_root,template_music_genius_band,param);
                if(m_root->GetChildrenNum()<=before){ready=false;break;}
                m_openBands[i]=m_root->GetChild(before);m_openBands[i]->SetName(0x71000000u+i);
            }
            auto*band=m_openBands[i];band->SetTexture(m_currentSurf,0,0);
            auto*plane=static_cast<graph::PlaneObj*>(band->GetDrawObj(ui::Plane::OBJ_PLANE));
            if(!plane){ready=false;break;}
            plane->SetScaleMode(graph::PlaneObj::SCALE_SIZE,graph::PlaneObj::SCALE_SIZE);
            if(m_openMode==settings::Preview_Fade)plane->SetTexRegion(math::v4(0,0,1,1));
            else plane->SetTexRegion(math::v4(0,(float)i/OpenBands,1,1.0f/OpenBands));
        }
        if(!ready){CancelOpenAnimation();m_openMode=settings::Preview_Scale;}
    }
    m_openStarted=sceKernelGetProcessTimeWide();
    UpdateOpenAnimation();
}
void PreviewMenu::UpdateOpenAnimation(){
    if(!m_openStarted||!m_imageActive||m_closePending)return;
    uint64_t now=sceKernelGetProcessTimeWide();
    float duration=m_openMode==settings::Preview_Genius?620000.0f:360000.0f;
    float t=now>m_openStarted?(now-m_openStarted)/duration:0;if(t>1)t=1;
    if(t>=1){
        if(m_closingAnimation){FinishClose();return;}
        SetChromeVisible(true);m_background->SetColor(0,0,0,PreviewBackdropOpacity());
        CancelOpenAnimation();m_plane->SetSize(m_openWidth,m_openHeight,0);
        m_plane->SetPos(0,0,0);m_plane->SetScale(1,1,1);m_plane->SetColor(1,1,1,1);m_plane->Show(common::transition::Type_Reset);return;
    }
    if(m_closingAnimation){t=1-t;if(m_blurPlane)m_blurPlane->SetMetaAlpha(m_hasBlur?0.35f*t:0);}
    else if(m_blurPlane)m_blurPlane->SetMetaAlpha(m_hasBlur?0.35f:0);
    m_background->SetColor(0,0,0,m_closingAnimation?PreviewBackdropOpacity()*t:0);
    if(m_openMode==settings::Preview_Genius){
        m_plane->SetColor(1,1,1,0);
        for(unsigned i=0;i<OpenBands;++i){auto*band=m_openBands[i];if(!band)continue;
            FmPreviewFrame f=fm_preview_band(t,m_openOrigin,m_openWidth,m_openHeight,i,OpenBands);
            band->SetPos(f.x,f.y,0);band->SetSize(f.width,f.height,0);band->Show(common::transition::Type_Reset);band->SetColor(1,1,1,1);
        }
    }else{
        FmPreviewFrame f=fm_preview_frame(t,m_openMode,m_openOrigin,m_openWidth,m_openHeight);
        m_plane->SetPos(f.x,f.y,0);m_plane->SetScale(f.width/m_openWidth,f.height/m_openHeight,1);m_plane->SetColor(1,1,1,f.alpha);
        if(m_openMode==settings::Preview_Fade&&m_openBands[0]){auto*source=m_openBands[0];source->SetPos(m_openOrigin.x,m_openOrigin.y,0);source->SetSize(m_openOrigin.width,m_openOrigin.height,0);source->Show(common::transition::Type_Reset);source->SetColor(1,1,1,1-f.alpha);}
    }
}

void PreviewMenu::StopGif()
{
	if (m_gifActive)
		common::MainThreadCallList::Unregister(GifTask, this);
	m_gifActive = false;
    gifStreamClose(&m_gifStream);
	m_gifFrames.clear();
	m_gifDelays.clear();
	m_gifIndex = 0;
	m_gifTick = 0;
}

void PreviewMenu::OnGifFrame()
{
	FM_PROTO_GUARD;
	if (!fm_proto_foreground()) return;
	PrototypeTick();
	if (!m_gifActive || m_gifFrames.size() < 2 || m_gifDelays.empty()) return;
	uint64_t now = sceKernelGetProcessTimeWide();
	uint64_t delay = (uint64_t)(m_gifStream.decoder?m_gifStream.delayMs:m_gifDelays.at(m_gifIndex)) * 1000;
	if (now - m_gifTick < delay) return;
	m_gifTick = now;
	m_gifIndex = (m_gifIndex + 1) % m_gifFrames.size();
    if(m_gifStream.decoder){
        if(gifStreamNext(&m_gifStream)<0){StopGif();return;}
        auto next=m_gifFrames.at(m_gifIndex);
        if(next->Copy(0,m_gifStream.rgba,ImageOrder_Linear,m_gifStream.width*4,0)<0){StopGif();return;}
    }
	m_currentSurf = m_gifFrames.at(m_gifIndex);
	m_plane->SetTexture(m_currentSurf, 0, 0);
}

void PreviewMenu::ApplyImageTransform()
{
	graph::PlaneObj *obj = static_cast<graph::PlaneObj *>(m_plane->GetDrawObj(ui::Plane::OBJ_PLANE));
	obj->SetTexRegion(math::v4(m_flipX ? 1.0f : 0.0f, m_flipY ? 1.0f : 0.0f,
		m_flipX ? -1.0f : 1.0f, m_flipY ? -1.0f : 1.0f));
    float maxX=fmaxf(0,(m_openWidth*m_imageScale-960.0f)*0.5f);
    float centerY=m_viewMode==1?58.0f:0.0f;
    float maxY=fmaxf(0,(m_openHeight*m_imageScale-(m_viewMode==1?400.0f:544.0f))*0.5f);
    m_imageX=fmaxf(-maxX,fminf(maxX,m_imageX));
    m_imageY=centerY+fmaxf(-maxY,fminf(maxY,m_imageY-centerY));
    m_plane->SetPos(m_imageX,m_imageY,0);
	m_plane->SetScale(m_imageScale, m_imageScale, 1.0f);
}

void PreviewMenu::OnOptions()
{
    if(m_closePending||m_closingAnimation||m_openStarted||m_slidePhase)return;
	if (m_videoActive)
	{
		paf::vector<OptionMenu::Button> buttons;
		const uint32_t rates[] = { msg_video_speed_1, msg_video_speed_15, msg_video_speed_2 };
		for (uint32_t rate : rates)
		{
			OptionMenu::Button speed;
			speed.label = g_appPlugin->GetString(rate);
			buttons.push_back(speed);
		}
		OptionMenu::Button exportVideo;
		exportVideo.label = g_appPlugin->GetString(msg_music_export);
		buttons.push_back(exportVideo);
		OptionMenu::Create(g_appPlugin, m_root, &buttons, 0xd098335eu, OptionTag);
		return;
	}
	if (!m_imageActive) return;
	paf::vector<OptionMenu::Button> buttons;
	OptionMenu::Button mirror, invert, rename, remove;
	mirror.label = g_appPlugin->GetString(msg_preview_mirror);
	invert.label = g_appPlugin->GetString(msg_preview_invert);
	rename.label = g_appPlugin->GetString(msg_opt_rename);
	remove.label = g_appPlugin->GetString(msg_opt_delete);
	buttons.push_back(mirror);
	buttons.push_back(invert);
	buttons.push_back(rename);
	buttons.push_back(remove);
	OptionMenu::Create(g_appPlugin, m_root, &buttons, 0xd098335eu, OptionTag);
}

void PreviewMenu::OnOption(int32_t index)
{
	if (m_closePending || m_closingAnimation || m_openStarted || m_slidePhase || m_deletePending || m_index < 0 || m_index >= (int32_t)m_paths.size()) return;
	if (m_videoActive)
	{
		const int32_t values[] = { 100, 150, 200 };
		if (index >= 0 && index < (int32_t)(sizeof(values) / sizeof(values[0])))
		{
			if (values[index] == m_videoPlayer.Speed()) return;
			int32_t result = m_videoPlayer.SetSpeed(values[index]);
			if (result < 0) dialog::OpenOk(g_appPlugin, NULL,
				g_appPlugin->GetString(msg_video_speed_unavailable));
		}
		else if (index == 3)
		{
			uint64_t value = 0;
			SceIoStat stat; memset(&stat, 0, sizeof(stat));
			sceIoGetstat(m_paths.at(m_index).c_str(), &stat);
			FileProcessParam param = { &value, stat.st_size ? (uint64_t)stat.st_size : 1, NULL, NULL };
			int32_t result = exportMediaFile(m_paths.at(m_index).c_str(), 1, &param);
			if (result < 0) dialog::OpenError(g_appPlugin, result);
		}
		return;
	}
	if (index == 0) m_flipX = !m_flipX;
	else if (index == 1) m_flipY = !m_flipY;
	else if (index == 2)
	{
		const paf::string &path = m_paths.at(m_index);
		const char *slash = strrchr(path.c_str(), '/');
		paf::wstring initial;
		common::Utf8ToUtf16(slash ? slash + 1 : path.c_str(), &initial);
		new TextInput(m_root, g_appPlugin->GetString(msg_rename_title), initial,
		[](const paf::wstring &text, void *userdata) { reinterpret_cast<PreviewMenu *>(userdata)->OnRenameEntered(text); }, this);
		return;
	}
	else if (index == 3)
	{
		paf::vector<paf::string> paths;
		m_deletePath = m_paths.at(m_index);
		paths.push_back(m_deletePath);
		m_deletePending = dialog::OpenDelete(g_appPlugin, m_root, paths,
			m_root->FindChild(plane_delete_overlay), m_root->FindChild(plane_content_page_preview));
		return;
	}
	ApplyImageTransform();
}

void PreviewMenu::OnRenameEntered(const paf::wstring &text)
{
	if (text.empty() || m_index < 0 || m_index >= (int32_t)m_paths.size()) return;
	paf::string name;
	common::Utf16ToUtf8(text, &name);
	if (!fs::IsValidName(name.c_str())) { dialog::OpenError(g_appPlugin, SCE_ERROR_ERRNO_EINVAL); return; }
	paf::string oldPath = m_paths.at(m_index);
	const char *slash = strrchr(oldPath.c_str(), '/');
	if (!slash) return;
	char renamed[1024];
	int32_t parentLen = slash - oldPath.c_str() + 1;
	if (parentLen + (int32_t)name.length() >= (int32_t)sizeof(renamed)) { dialog::OpenError(g_appPlugin, (int32_t)0x80010024); return; }
	memcpy(renamed, oldPath.c_str(), parentLen);
	strcpy(renamed + parentLen, name.c_str());
	int32_t ret = sceIoRename(oldPath.c_str(), renamed);
	if (ret < 0) { dialog::OpenError(g_appPlugin, ret); return; }
	shortcuts::RenamePath(oldPath, paf::string(renamed));
	m_filesChanged = true;
	m_paths.at(m_index) = renamed;
	Open(m_index);
}

void PreviewMenu::OnDeleteAnswer(int32_t buttonCode)
{
	if (!m_deletePending) return;
	m_deletePending = false;
	paf::string removed = m_deletePath;
	m_deletePath.clear();
	if (buttonCode != dialog::ButtonCode_Yes || removed.empty()) return;
	int32_t index = -1;
	for (uint32_t i = 0; i < m_paths.size(); ++i)
		if (m_paths.at(i) == removed) { index = i; break; }
	if (index < 0) return;
	int32_t ret = removePath(removed.c_str(),NULL);
	if (ret < 0) { dialog::OpenError(g_appPlugin, ret); return; }
	shortcuts::RemovePath(removed);
	m_filesChanged = true;
	m_index = index;
	RemoveCurrentPath();
}

void PreviewMenu::RemoveCurrentPath()
{
	if (m_index < 0 || m_index >= (int32_t)m_paths.size()) return;
	m_paths.erase(m_paths.begin() + m_index);
	if (m_paths.empty()) { Close(); return; }
	if (m_index >= (int32_t)m_paths.size()) m_index = m_paths.size() - 1;
	Open(m_index);
}

void PreviewMenu::OnImageTouch()
{
	FM_PROTO_GUARD;
	if (!fm_proto_foreground()) return;
	if (m_closePending || m_closingAnimation || m_openStarted || m_slidePhase || m_deletePending || !m_root->IsActivated())
	{
		m_touchActive = false;
		m_pinchActive = false;
		return;
	}
	if (!m_imageActive || m_videoActive || m_openStarted)
		return;

	SceTouchData touch;
	memset(&touch, 0, sizeof(touch));
	sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
	if (touch.reportNum == 0)
	{
		if (m_touchActive && !m_pinchActive && !m_touchWasZoom)
		{
			float dx = m_touchLastX - m_touchStartX;
			float dy = m_touchLastY - m_touchStartY;
            uint64_t now=sceKernelGetProcessTimeWide();
            if(m_viewMode==2&&fabsf(dx)<20&&fabsf(dy)<20){
                if(m_imageTapAt&&now-m_imageTapAt<350000){m_imageTapAt=0;SetViewMode(0);}else m_imageTapAt=now;
            }
			if (fabsf(dx) > 140.0f && fabsf(dy) < 100.0f)
			{
				int32_t n = m_paths.size();
				StepImage(dx<0?1:-1);
			}
		}
		m_touchActive = false;
		m_pinchActive = false;
		return;
	}

	float x = touch.report[0].x * (960.0f / 1920.0f);
	float y = touch.report[0].y * (544.0f / 1088.0f);
	if (m_viewMode!=2&&(y < 48.0f || y > 500.0f))
		return;

	if (!m_touchActive)
	{
        m_plane->KillAnim(ui::Widget::ANIM_MOVE);m_plane->KillAnim(ui::Widget::ANIM_SCALE);
		m_touchActive = true;m_touchWasZoom=m_imageScale>m_modeScale*1.01f;
		m_touchStartX = m_touchLastX = x;
		m_touchStartY = m_touchLastY = y;
	}

	if (touch.reportNum > 1)
	{
		float x2 = touch.report[1].x * (960.0f / 1920.0f);
		float y2 = touch.report[1].y * (544.0f / 1088.0f);
		float dx = x2 - x;
		float dy = y2 - y;
		float distance = sqrtf(dx * dx + dy * dy);float midX=(x+x2)*0.5f,midY=(y+y2)*0.5f;
		if (!m_pinchActive)
		{
			m_pinchActive = true;
			m_pinchStart = distance;
			m_pinchScale = m_imageScale;m_pinchMidX=midX;m_pinchMidY=midY;m_touchWasZoom=true;
		}
		if (m_pinchStart > 1.0f)
		{
			m_imageScale = m_pinchScale * distance / m_pinchStart;
			if (m_imageScale < 0.3f) m_imageScale = 0.3f;
			if (m_imageScale > 5.0f) m_imageScale = 5.0f;
            m_imageX+=midX-m_pinchMidX;m_imageY-=midY-m_pinchMidY;
            m_pinchMidX=midX;m_pinchMidY=midY;
			ApplyImageTransform();
		}
	}else if(m_touchWasZoom){
        if(!m_pinchActive){m_imageX+=x-m_touchLastX;m_imageY-=y-m_touchLastY;ApplyImageTransform();}
        m_pinchActive=false;
    }
	m_touchLastX = x;
	m_touchLastY = y;
}

bool PreviewMenu::StartVideo(const char *path)
{
	m_duration = 0;
	m_musicWasPlaying = musicIsPlaying();
	if (m_musicWasPlaying) musicPause();
	if (!m_videoPlayer.Open(path))
	{
		if (m_musicWasPlaying && musicIsOpen()) musicResume();
		m_musicWasPlaying = false;
		return false;
	}
	m_controls->Show(common::transition::Type_Reset);
	m_videoUiTick = 0;
	m_boundVideoFrame = NULL;
	m_videoSlider->SetValue(0.0f, false);
	m_time->SetString(L"00:00");
	m_videoActive = true;
	m_paused = false;
	m_frameShown = false;
	common::MainThreadCallList::Register(VideoTask, this);
	return true;
}

void PreviewMenu::StopVideo()
{
	if (!m_videoActive)
	{
		return;
	}
	common::MainThreadCallList::Unregister(VideoTask, this);
	m_plane->Hide(common::transition::Type_Reset);
	// Release decoder-backed textures before AvPlayer frees its video pool.
	m_plane->SetTexture(paf::intrusive_ptr<paf::graph::Surface>());
	m_videoPlayer.Close();
	m_videoActive = false;
	m_controls->Hide(common::transition::Type_Reset);
	if (m_musicWasPlaying && musicIsOpen()) musicResume();
	m_musicWasPlaying = false;
}

void PreviewMenu::OnVideoFrame()
{
	FM_PROTO_GUARD;
	if (!fm_proto_foreground()) return;
	if (!m_videoActive)
	{
		return;
	}
	sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
	m_videoPlayer.Update();
	if (m_videoPlayer.Failed())
	{
		ShowError();
		StopVideo();
		return;
	}
	intrusive_ptr<graph::Surface> surface = m_videoPlayer.Frame();
	if (surface.get() && surface.get() != m_boundVideoFrame)
	{
		m_plane->SetTexture(surface, 0, 0);
		m_boundVideoFrame = surface.get();m_plane->SetMetaAlpha(1);
	}
	m_duration = m_videoPlayer.Duration();
	m_paused = m_videoPlayer.IsPaused();

	const uint64_t tick = sceKernelGetProcessTimeWide();
	if (!m_videoUiTick || tick - m_videoUiTick >= 200000 ||
		(!m_frameShown && m_videoPlayer.HasFirstFrame()))
	{
		m_videoUiTick = tick;
		uint64_t now = m_videoPlayer.CurrentTime();
		char a[16], b[16], line[40];
		FormatTime(a, sizeof(a), now);
		FormatTime(b, sizeof(b), m_duration);
		snprintf(line, sizeof(line), m_duration ? "%s / %s" : "%s", a, b);
		paf::wstring text;
		common::Utf8ToUtf16(line, &text);
		m_time->SetString(text);
		if (m_duration)
		{
			float percent = 100.0f * (float)((double)now / (double)m_duration);
			m_videoSlider->SetValue(percent > 100.0f ? 100.0f : percent, false);
		}
	}

	if (!m_frameShown && m_videoPlayer.HasFirstFrame())
	{
		m_frameShown = true;
		m_busy->Stop();
		m_plane->Show(common::transition::Type_Reset);
		m_plane->SetColor(1.0f, 1.0f, 1.0f, 1.0f);
	}
}

void PreviewMenu::PrototypeTick() {
    PreviewMenu *p=s_protoPreview;
    if(!p || p->m_closePending || !fm_proto_foreground())return;
    unsigned current=fm_proto_epoch();
    if(p->m_protoEpoch!=current) {
        p->m_protoEpoch=current;
        p->m_gifTick=sceKernelGetProcessTimeWide();
        p->m_touchActive=false; p->m_pinchActive=false;
        if(p->m_openStarted)p->m_openStarted=sceKernelGetProcessTimeWide();
        if(p->m_slidePhase==1||p->m_slidePhase==2)p->m_slideStarted=sceKernelGetProcessTimeWide();
    }
    p->UpdateOpenAnimation();
    p->UpdateSlide();
    if(p->m_protoReload && p->m_imageJobs==0) {
        p->m_protoReload=false;
        p->Open(p->m_index);
    }
}
