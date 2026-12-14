#include <sdk_compat.h>
#include <paf.h>
#include <stdlib.h>
#include <malloc.h>
#include <string.h>
#include <new>
#include <psp2/camera.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <quirc.h>

#include "common.h"
#include "qr_menu.h"
#include "core/qr_preprocess.h"

using namespace paf;

namespace {
	QrMenu *s_liveQr = NULL;
	const int kWidth = 640;
	const int kHeight = 360;
	const int kPayloadLimit = 2047;
	const uint64_t kFrameInterval = 30000;
	const uint64_t kConfirmationDuration = 250000;

	void QrTask(void *userdata)
	{
		static_cast<QrMenu *>(userdata)->Update();
	}

	uint8_t Luma(uint32_t abgr)
	{
		// BT.601 luminance from ABGR, with an integer scale of 256.
		return (uint8_t)((77 * (abgr & 0xff) + 150 * ((abgr >> 8) & 0xff) +
			29 * ((abgr >> 16) & 0xff)) >> 8);
	}
}

bool QrMenu::Open(ui::Widget *parentRoot, ResultCallback cb, void *userdata)
{
	QrMenu *menu = new (std::nothrow) QrMenu(parentRoot, cb, userdata);
	if (menu && menu->m_root) return true;
	delete menu;
	return false;
}

QrMenu::QrMenu(ui::Widget *parentRoot, ResultCallback cb, void *userdata) :
	m_parentRoot(parentRoot), m_root(NULL), m_pixels(NULL), m_decoder(NULL), m_code(NULL), m_data(NULL),
	m_nextFrame(0), m_finishAt(0), m_frame(0), m_cameraOpen(false), m_streaming(false),
	m_taskRegistered(false), m_closing(false), m_cb(cb), m_userdata(userdata)
{
	FM_PROTO_GUARD;
	s_liveQr=this;
	Plugin::PageOpenParam param;
	param.graphics_flag = 0x80;
	param.overwrite_draw_priority = 8;
	m_root = g_appPlugin->PageOpen(page_qr, param);
	if (!m_root) return;
	m_parentRoot->SetActivate(false);
	m_root->FindChild(text_title_page_qr)->SetString(g_appPlugin->GetString(msg_qr_code));
	m_cameraPlane = m_root->FindChild(plane_camera_page_qr);
	m_status = m_root->FindChild(text_status_page_qr);
	m_status->SetString(g_appPlugin->GetString(msg_qr_scanning));

	static const uint32_t guides[] = {
		plane_qr_top_left_x, plane_qr_top_left_y, plane_qr_top_right_x, plane_qr_top_right_y,
		plane_qr_bottom_left_x, plane_qr_bottom_left_y, plane_qr_bottom_right_x, plane_qr_bottom_right_y
	};
	for (unsigned i = 0; i < sizeof(guides) / sizeof(guides[0]); ++i)
		m_guides[i] = m_root->FindChild(guides[i]);

	// Cancel must also work when the camera is missing or init fails.
	ui::Widget *back = m_root->FindChild(button_back_page_qr);
	back->FindChild(text_cancel_page_qr)->SetString(g_appPlugin->GetString(msg_cancel));
	back->SetKeycode(inputdevice::pad::Data::PAD_ESCAPE);
	back->AddEventCallback(ui::Button::CB_BTN_DECIDE,
	[](int32_t, ui::Handler *, ui::Event *, void *userdata)
	{
		static_cast<QrMenu *>(userdata)->Close();
	}, this);

	if(!fm_memory_can_load(kWidth*kHeight*4u)){
        m_status->SetString(g_appPlugin->GetString(msg_preview_error));return;
    }
    m_gray=(uint8_t *)malloc(kWidth*kHeight);
    m_scratch=(uint8_t *)malloc(kWidth*kHeight);
    m_integral=(uint32_t *)malloc((kWidth+1)*(kHeight+1)*sizeof(uint32_t));
	m_pixels = (uint32_t *)memalign(64, kWidth * kHeight * 4);
	m_decoder = quirc_new();
	m_code = (quirc_code *)calloc(1, sizeof(quirc_code));
	m_data = (quirc_data *)calloc(1, sizeof(quirc_data));
	if (!m_gray || !m_scratch || !m_integral || !m_pixels || !m_decoder || !m_code || !m_data || quirc_resize(m_decoder, kWidth, kHeight) < 0)
	{
		m_status->SetString(g_appPlugin->GetString(msg_qr_camera_error));
		return;
	}
	memset(m_pixels, 0, kWidth * kHeight * 4);
	m_surface = new graph::Surface(gutil::GetDefaultSurfacePool(), kWidth, kHeight,
		ImageMode_RGBA8888, ImageOrder_Linear, 1, 1, 0);
	if (!m_surface.get())
	{
		m_status->SetString(g_appPlugin->GetString(msg_qr_camera_error));
		return;
	}

	memset(&m_info, 0, sizeof(m_info));
	m_info.size = sizeof(m_info);
	m_info.format = SCE_CAMERA_FORMAT_ABGR;
	m_info.resolution = SCE_CAMERA_RESOLUTION_640_360;
	m_info.framerate = 30;
	m_info.pitch = 0;
	m_info.sizeIBase = kWidth * kHeight * 4;
	m_info.pIBase = m_pixels;
	memset(&m_read, 0, sizeof(m_read));
	m_read.size = sizeof(m_read);

	int32_t ret = sceCameraOpen(SCE_CAMERA_DEVICE_BACK, &m_info);
	if (ret >= 0)
	{
		m_cameraOpen = true;
		ret = sceCameraStart(SCE_CAMERA_DEVICE_BACK);
	}
	if (ret < 0)
	{
		StopCamera();
		m_status->SetString(g_appPlugin->GetString(msg_qr_camera_error));
		return;
	}
	m_streaming = true;
    if(!StartWorker()){StopCamera();m_status->SetString(g_appPlugin->GetString(msg_qr_camera_error));return;}
	m_cameraPlane->SetTexture(m_surface, 0, 0);
	common::MainThreadCallList::Register(QrTask, this);
	m_taskRegistered = true;
}

QrMenu::~QrMenu()
{
	FM_PROTO_GUARD;
	if(s_liveQr==this)s_liveQr=NULL;
	StopWorker();
	free(m_gray);free(m_scratch);free(m_integral);
	if (m_taskRegistered) common::MainThreadCallList::Unregister(QrTask, this);
	StopCamera();
	if (m_decoder) quirc_destroy(m_decoder);
	free(m_code);
	free(m_data);
	free(m_pixels);
	if (!m_root) return;
	Plugin::PageCloseParam param;
	param.fade = true;
	param.fade_time_ms = 150.0f;
	g_appPlugin->PageClose(page_qr, param);
	m_parentRoot->SetActivate(true);
}

void QrMenu::StopCamera()
{
	if (m_streaming) sceCameraStop(SCE_CAMERA_DEVICE_BACK);
	if (m_cameraOpen) sceCameraClose(SCE_CAMERA_DEVICE_BACK);
	m_streaming = false;
	m_cameraOpen = false;
}

void QrMenu::Update()
{
    FM_PROTO_GUARD;
    if(m_closing || !fm_proto_foreground())return;
    uint64_t now=sceKernelGetProcessTimeWide();
    if(m_finishAt){if(now>=m_finishAt)Finish();return;}
    if(m_decodeMutex>=0){
        bool found=false,invalid=false;
        sceKernelLockMutex(m_decodeMutex,1,NULL);
        if(m_frameState==Frame_Result){
            if(m_decodeEpoch==fm_proto_epoch()){
                if(m_payloadLength>0){m_result=paf::string(m_payload,m_payloadLength);found=true;}
                else invalid=m_payloadLength<0;
            }
            m_frameState=Frame_Empty;
        }
        sceKernelUnlockMutex(m_decodeMutex,1);
        if(invalid)m_status->SetString(g_appPlugin->GetString(msg_qr_invalid));
        if(found){
            for(ui::Widget *guide:m_guides)guide->SetColor(0.40f,1.0f,0.56f,1.0f);
            m_status->SetString(g_appPlugin->GetString(msg_qr_detected));
            m_finishAt=now+kConfirmationDuration;StopCamera();return;
        }
    }
    if(!m_streaming || now<m_nextFrame)return;
    m_nextFrame=now+kFrameInterval;
    if(sceCameraRead(SCE_CAMERA_DEVICE_BACK,&m_read)<0)return;
    m_surface->Copy(0,m_pixels,ImageOrder_Linear,kWidth*4,0);
    if(++m_frame%6==0)SubmitFrame();
}

bool QrMenu::StartWorker(){
    m_decodeMutex=sceKernelCreateMutex("FM::QrFrame",0,0,NULL);
    m_decodeSignal=sceKernelCreateSema("FM::QrReady",0,0,1,NULL);
    if(m_decodeMutex<0 || m_decodeSignal<0)return false;
    m_workerRun=1;
    m_decodeThread=sceKernelCreateThread("FM::QrDecode",DecodeThread,0x10000120,128*1024,0,0,NULL);
    if(m_decodeThread<0){m_workerRun=0;return false;}
    QrMenu *self=this;
    if(sceKernelStartThread(m_decodeThread,sizeof(self),&self)<0){
        m_workerRun=0;sceKernelDeleteThread(m_decodeThread);m_decodeThread=-1;return false;
    }
    return true;
}
void QrMenu::StopWorker(){
    __atomic_store_n(&m_workerRun,0,__ATOMIC_RELEASE);
    if(m_decodeSignal>=0)sceKernelSignalSema(m_decodeSignal,1);
    if(m_decodeThread>=0){sceKernelWaitThreadEnd(m_decodeThread,NULL,NULL);sceKernelDeleteThread(m_decodeThread);m_decodeThread=-1;}
    if(m_decodeSignal>=0){sceKernelDeleteSema(m_decodeSignal);m_decodeSignal=-1;}
    if(m_decodeMutex>=0){sceKernelDeleteMutex(m_decodeMutex);m_decodeMutex=-1;}
}
void QrMenu::SubmitFrame(){
    if(!m_workerRun || !fm_proto_foreground())return;
    sceKernelLockMutex(m_decodeMutex,1,NULL);
    bool available=m_frameState==Frame_Empty;
    if(available)m_frameState=Frame_Writing;
    sceKernelUnlockMutex(m_decodeMutex,1);
    if(!available)return;
    int low=255,high=0;
    for(int i=0;i<kWidth*kHeight;i++){
        unsigned gray=Luma(m_pixels[i]);m_gray[i]=gray;
        if(gray<(unsigned)low)low=gray;if(gray>(unsigned)high)high=gray;
    }
    sceKernelLockMutex(m_decodeMutex,1,NULL);
    m_decodeEpoch=fm_proto_epoch();
    m_frameState=high-low>=4?Frame_Ready:Frame_Empty;
    bool ready=m_frameState==Frame_Ready;
    sceKernelUnlockMutex(m_decodeMutex,1);
    if(ready)sceKernelSignalSema(m_decodeSignal,1);
}
int QrMenu::TryDecode(const uint8_t *gray){
    uint8_t *dest=quirc_begin(m_decoder,NULL,NULL);
    memcpy(dest,gray,kWidth*kHeight);quirc_end(m_decoder);
    int count=quirc_count(m_decoder);
    for(int i=0;i<count;i++){
        memset(m_code,0,sizeof(*m_code));quirc_extract(m_decoder,i,m_code);
        if(m_code->size<=0 || m_code->size>QUIRC_MAX_GRID_SIZE)continue;
        quirc_decode_error_t error=quirc_decode(m_code,m_data);
        if(error==QUIRC_ERROR_DATA_ECC){quirc_flip(m_code);error=quirc_decode(m_code,m_data);}
        if(error!=QUIRC_SUCCESS || m_data->payload_len<=0)continue;
        int length=m_data->payload_len;
        if(length>kPayloadLimit || memchr(m_data->payload,0,length))return -1;
        memcpy(m_payload,m_data->payload,length);m_payload[length]=0;return length;
    }
    return 0;
}
int QrMenu::DecodeThread(SceSize args,void *userdata){
    if(args!=sizeof(QrMenu *) || !userdata)return 0;
    QrMenu *menu=*(QrMenu **)userdata;
    while(__atomic_load_n(&menu->m_workerRun,__ATOMIC_ACQUIRE)){
        if(sceKernelWaitSema(menu->m_decodeSignal,1,NULL)<0)break;
        if(!__atomic_load_n(&menu->m_workerRun,__ATOMIC_ACQUIRE))break;
        sceKernelLockMutex(menu->m_decodeMutex,1,NULL);
        bool work=menu->m_frameState==Frame_Ready;
        unsigned epoch=menu->m_decodeEpoch;
        if(work)menu->m_frameState=Frame_Busy;
        sceKernelUnlockMutex(menu->m_decodeMutex,1);
        if(!work)continue;
        int result=0;
        if(fm_proto_foreground())result=menu->TryDecode(menu->m_gray);
        if(!result && fm_proto_foreground() && menu->m_failures>=4 &&
            fm_qr_contrast(menu->m_gray,menu->m_scratch,kWidth*kHeight)){
            result=menu->TryDecode(menu->m_scratch);
            if(!result && menu->m_failures>=8 && fm_proto_foreground() &&
                fm_qr_adaptive(menu->m_scratch,menu->m_scratch,kWidth,kHeight,
                    menu->m_integral,(kWidth+1)*(kHeight+1),10,8))
                result=menu->TryDecode(menu->m_scratch);
        }
        menu->m_failures=result?0:menu->m_failures+1;
        sceKernelLockMutex(menu->m_decodeMutex,1,NULL);
        if(result && epoch==fm_proto_epoch() && fm_proto_foreground()){
            menu->m_payloadLength=result;menu->m_frameState=Frame_Result;
        }else menu->m_frameState=Frame_Empty;
        sceKernelUnlockMutex(menu->m_decodeMutex,1);
    }
    return 0;
}
void QrMenu::PrototypeBackground(bool hidden){
    QrMenu *menu=s_liveQr;
    if(!menu || menu->m_closing || !menu->m_cameraOpen)return;
    if(hidden && menu->m_streaming){
        sceCameraStop(SCE_CAMERA_DEVICE_BACK);menu->m_streaming=false;menu->m_backgroundPaused=true;
    }else if(!hidden && menu->m_backgroundPaused){
        int result=sceCameraStart(SCE_CAMERA_DEVICE_BACK);
        menu->m_streaming=result>=0;menu->m_backgroundPaused=false;menu->m_nextFrame=0;
        if(result<0)menu->m_status->SetString(g_appPlugin->GetString(msg_qr_camera_error));
    }
}

void QrMenu::Finish()
{
	FM_PROTO_GUARD;
	if (m_closing) return;
	m_closing = true;
	m_root->SetActivate(false);
	DeferCall([](void *ptr)
	{
		QrMenu *menu = static_cast<QrMenu *>(ptr);
		paf::string result = menu->m_result;
		ResultCallback cb = menu->m_cb;
		void *userdata = menu->m_userdata;
		delete menu;
		if (cb) cb(result, userdata);
	}, this);
}

void QrMenu::Close()
{
	FM_PROTO_GUARD;
	if (m_closing) return;
	m_closing = true;
	m_root->SetActivate(false);
	StopCamera();
	DeferCall([](void *ptr) { delete static_cast<QrMenu *>(ptr); }, this);
}
