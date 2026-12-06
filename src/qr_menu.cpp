#include <sdk_compat.h>
#include <paf.h>
#include <stdlib.h>
#include <malloc.h>
#include <string.h>
#include <new>
#include <psp2/camera.h>
#include <psp2/kernel/processmgr.h>
#include <quirc.h>

#include "common.h"
#include "qr_menu.h"

using namespace paf;

namespace {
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

	m_pixels = (uint32_t *)memalign(64, kWidth * kHeight * 4);
	m_decoder = quirc_new();
	m_code = (quirc_code *)calloc(1, sizeof(quirc_code));
	m_data = (quirc_data *)calloc(1, sizeof(quirc_data));
	if (!m_pixels || !m_decoder || !m_code || !m_data || quirc_resize(m_decoder, kWidth, kHeight) < 0)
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
	m_cameraPlane->SetTexture(m_surface, 0, 0);
	common::MainThreadCallList::Register(QrTask, this);
	m_taskRegistered = true;
}

QrMenu::~QrMenu()
{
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
	if (m_closing) return;
	const uint64_t now = sceKernelGetProcessTimeWide();
	if (m_finishAt)
	{
		if (now >= m_finishAt) Finish();
		return;
	}
	if (!m_streaming || now < m_nextFrame) return;
	m_nextFrame = now + kFrameInterval;
	if (sceCameraRead(SCE_CAMERA_DEVICE_BACK, &m_read) < 0) return;
	m_surface->Copy(0, m_pixels, ImageOrder_Linear, kWidth * 4, 0);
	if (++m_frame % 6) return;

	// Skip expensive decoding of flat frames, such as when the lens is covered.
	int low = 255, high = 0;
	for (int i = 0; i < kWidth * kHeight; i += 16)
	{
		const int luma = Luma(m_pixels[i]);
		if (luma < low) low = luma;
		if (luma > high) high = luma;
	}
	if (high - low < 16) return;

	uint8_t *gray = quirc_begin(m_decoder, NULL, NULL);
	for (int i = 0; i < kWidth * kHeight; ++i)
		gray[i] = Luma(m_pixels[i]);
	quirc_end(m_decoder);
	const int count = quirc_count(m_decoder);
	for (int i = 0; i < count; ++i)
	{
		memset(m_code, 0, sizeof(*m_code));
		quirc_extract(m_decoder, i, m_code);
		if (m_code->size <= 0 || m_code->size > QUIRC_MAX_GRID_SIZE) continue;
		quirc_decode_error_t result = quirc_decode(m_code, m_data);
		if (result == QUIRC_ERROR_DATA_ECC)
		{
			quirc_flip(m_code);
			result = quirc_decode(m_code, m_data);
		}
		const int length = m_data->payload_len;
		if (result != QUIRC_SUCCESS || length <= 0 || length > QUIRC_MAX_PAYLOAD) continue;
		if (length > kPayloadLimit || memchr(m_data->payload, 0, length))
		{
			m_status->SetString(g_appPlugin->GetString(msg_qr_invalid));
			continue;
		}
		m_result = paf::string(reinterpret_cast<const char *>(m_data->payload), length);
		for (ui::Widget *guide : m_guides)
			guide->SetColor(0.40f, 1.0f, 0.56f, 1.0f);
		m_status->SetString(g_appPlugin->GetString(msg_qr_detected));
		m_finishAt = sceKernelGetProcessTimeWide() + kConfirmationDuration;
		StopCamera();
		return;
	}
}

void QrMenu::Finish()
{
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
	if (m_closing) return;
	m_closing = true;
	m_root->SetActivate(false);
	StopCamera();
	DeferCall([](void *ptr) { delete static_cast<QrMenu *>(ptr); }, this);
}
