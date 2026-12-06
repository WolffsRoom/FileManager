#ifndef _FM_QR_MENU_H_
#define _FM_QR_MENU_H_

#include <sdk_compat.h>
#include <paf.h>
#include <psp2/camera.h>

struct quirc;
typedef struct quirc_code quirc_code;
typedef struct quirc_data quirc_data;

/** Native ScePaf QR scanner using the rear camera and quirc decoder. */
class QrMenu
{
public:
	typedef void (*ResultCallback)(const paf::string &payload, void *userdata);
	static bool Open(paf::ui::Widget *parentRoot, ResultCallback cb, void *userdata);
	void Update();
	void Close();

private:
	QrMenu(paf::ui::Widget *parentRoot, ResultCallback cb, void *userdata);
	~QrMenu();
	void StopCamera();
	void Finish();

	paf::ui::Widget *m_parentRoot;
	paf::ui::Scene *m_root;
	paf::ui::Widget *m_cameraPlane;
	paf::ui::Widget *m_status;
	paf::ui::Widget *m_guides[8];
	paf::intrusive_ptr<paf::graph::Surface> m_surface;
	uint32_t *m_pixels;
	quirc *m_decoder;
	quirc_code *m_code;
	quirc_data *m_data;
	SceCameraInfo m_info;
	SceCameraRead m_read;
	uint64_t m_nextFrame;
	uint64_t m_finishAt;
	uint32_t m_frame;
	bool m_cameraOpen;
	bool m_streaming;
	bool m_taskRegistered;
	bool m_closing;
	paf::string m_result;
	ResultCallback m_cb;
	void *m_userdata;
};

#endif
