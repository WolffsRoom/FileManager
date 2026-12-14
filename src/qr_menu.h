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
	static void PrototypeBackground(bool hidden);

private:
	QrMenu(paf::ui::Widget *parentRoot, ResultCallback cb, void *userdata);
	~QrMenu();
	void StopCamera();
	void Finish();
	bool StartWorker();
	void StopWorker();
	static int DecodeThread(SceSize args, void *userdata);
	int TryDecode(const uint8_t *gray);
	void SubmitFrame();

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
	enum FrameState { Frame_Empty, Frame_Writing, Frame_Ready, Frame_Busy, Frame_Result };
	SceUID m_decodeMutex = -1;
	SceUID m_decodeSignal = -1;
	SceUID m_decodeThread = -1;
	volatile int m_workerRun = 0;
	FrameState m_frameState = Frame_Empty;
	uint8_t *m_gray = NULL;
	uint8_t *m_scratch = NULL;
	uint32_t *m_integral = NULL;
	unsigned m_decodeEpoch = 0;
	unsigned m_failures = 0;
	int m_payloadLength = 0;
	char m_payload[2048] = {};
	bool m_backgroundPaused = false;
	paf::string m_result;
	ResultCallback m_cb;
	void *m_userdata;
};

#endif
