// From NetStream (GrapheneCt); OpenProgress/SetProgress added.
#include <sdk_compat.h>
#include <kernel.h>
#include <paf.h>
#include <common_gui_dialog.h>
#include <string.h>
#include <new>

#include "common.h"
#include "event.h"
#include "dialog.h"

#define CURRENT_DIALOG_NONE -1

using namespace paf;
using namespace sce;

static int32_t s_currentDialog = CURRENT_DIALOG_NONE;
static Plugin *s_currentPlugin = NULL;

static uint32_t s_twoButtonContTable[12];
static uint32_t s_threeButtonContTable[16];

struct DeleteConfirmation
{
	Plugin *plugin;
	ui::Widget *parent;
	ui::Widget *underlay;
	ui::Widget *content;
	bool embedded;
	bool closing;
	int32_t code;
	ui::HandlerCB callback;
};

namespace dialog {
	void CommonGuiEventHandler(int32_t instanceSlot, CommonGuiDialog::DIALOG_CB buttonCode, void *pUserArg)
	{
		if (instanceSlot != s_currentDialog || !s_currentPlugin) return;
		struct Answer { int32_t slot; int32_t code; Plugin *plugin; };
		// PAF still owns the listener while its virtual Do() is on the stack.
		DeferCall([](void *userdata)
		{
			Answer *answer = static_cast<Answer *>(userdata);
			if (s_currentDialog == answer->slot && s_currentPlugin == answer->plugin)
			{
				s_currentDialog = CURRENT_DIALOG_NONE;
				s_currentPlugin = NULL;
				CommonGuiDialog::Dialog::Close(answer->slot);
				event::BroadcastGlobalEvent(answer->plugin, DialogEvent, answer->code);
			}
			delete answer;
		}, new Answer{instanceSlot, buttonCode, s_currentPlugin});
	}
}

void dialog::OpenPleaseWait(Plugin *workPlugin, const wchar_t *titleText, const wchar_t *messageText, bool withCancel)
{
	if (s_currentDialog != CURRENT_DIALOG_NONE)
		return;

	bool isMainThread = thread::ThreadIDCache::Check();

	paf::wstring title = titleText ? titleText : L"";
	paf::wstring message = messageText;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Lock();

	if (withCancel)
		s_currentDialog = CommonGuiDialog::Dialog::Show(workPlugin, &title, &message, &CommonGuiDialog::Param::s_dialogCancelBusy, CommonGuiEventHandler, NULL);
	else
		s_currentDialog = CommonGuiDialog::Dialog::Show(workPlugin, &title, &message, &CommonGuiDialog::Param::s_dialogTextSmallBusy, CommonGuiEventHandler, NULL);

	s_currentPlugin = workPlugin;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Unlock();
}

void dialog::OpenYesNo(Plugin *workPlugin, const wchar_t *titleText, const wchar_t *messageText)
{
	if (s_currentDialog != CURRENT_DIALOG_NONE)
		return;

	bool isMainThread = thread::ThreadIDCache::Check();

	paf::wstring title = titleText ? titleText : L"";
	paf::wstring message = messageText;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Lock();

	s_currentDialog = CommonGuiDialog::Dialog::Show(workPlugin, &title, &message, &CommonGuiDialog::Param::s_dialogYesNo, CommonGuiEventHandler, NULL);
	s_currentPlugin = workPlugin;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Unlock();
}

void dialog::OpenOk(Plugin *workPlugin, const wchar_t *titleText, const wchar_t *messageText)
{
	if (s_currentDialog != CURRENT_DIALOG_NONE)
		return;

	bool isMainThread = thread::ThreadIDCache::Check();

	paf::wstring title = titleText ? titleText : L"";
	paf::wstring message = messageText;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Lock();

	s_currentDialog = CommonGuiDialog::Dialog::Show(workPlugin, &title, &message, &CommonGuiDialog::Param::s_dialogOk, CommonGuiEventHandler, NULL);
	s_currentPlugin = workPlugin;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Unlock();
}

void dialog::OpenError(Plugin *workPlugin, int32_t errorCode, const wchar_t *messageText)
{
	if (s_currentDialog != CURRENT_DIALOG_NONE)
		return;

	bool isMainThread = thread::ThreadIDCache::Check();

	// The system keeps using this object after Show() returns: it must not live
	// on this function's stack. One stays alive until the next error replaces it.
	static CommonGuiDialog::ErrorDialog *s_errorDialog = NULL;
	delete s_errorDialog;
	s_errorDialog = new CommonGuiDialog::ErrorDialog();
	CommonGuiDialog::ErrorDialog &dialog = *s_errorDialog;

	auto cb = new CommonGuiDialog::EventCBListener(CommonGuiEventHandler, NULL);

	dialog.work_plugin = workPlugin;
	dialog.error = errorCode;
	dialog.listener = cb;
	if (messageText)
		dialog.message = messageText;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Lock();

	s_currentDialog = dialog.Show();
	s_currentPlugin = workPlugin;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Unlock();
}

void dialog::OpenThreeButton(
	Plugin *workPlugin,
	const wchar_t *titleText,
	const wchar_t *messageText,
	uint32_t button1TextHashref,
	uint32_t button2TextHashref,
	uint32_t button3TextHashref)
{
	if (s_currentDialog != CURRENT_DIALOG_NONE)
		return;

	bool isMainThread = thread::ThreadIDCache::Check();

	CommonGuiDialog::Param dparam;

	dparam = CommonGuiDialog::Param::s_dialogYesNoCancel;
	sce_paf_memcpy(s_threeButtonContTable, CommonGuiDialog::Param::s_dialogYesNoCancel.contents_list, sizeof(s_threeButtonContTable));
	s_threeButtonContTable[1] = button1TextHashref;
	s_threeButtonContTable[5] = button2TextHashref;
	s_threeButtonContTable[9] = button3TextHashref;
	s_threeButtonContTable[7] = 0x20413274;
	s_threeButtonContTable[11] = 0x20413274;
	dparam.contents_list = (CommonGuiDialog::ContentsHashTable *)s_threeButtonContTable;

	paf::wstring title = titleText ? titleText : L"";
	paf::wstring message = messageText;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Lock();

	s_currentDialog = CommonGuiDialog::Dialog::Show(workPlugin, &title, &message, &dparam, CommonGuiEventHandler, NULL);
	s_currentPlugin = workPlugin;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Unlock();
}

void dialog::OpenTwoButton(
	Plugin *workPlugin,
	const wchar_t *titleText,
	const wchar_t *messageText,
	uint32_t button1TextHashref,
	uint32_t button2TextHashref)
{
	if (s_currentDialog != CURRENT_DIALOG_NONE)
		return;

	bool isMainThread = thread::ThreadIDCache::Check();

	CommonGuiDialog::Param dparam;

	dparam = CommonGuiDialog::Param::s_dialogYesNo;
	sce_paf_memcpy(s_twoButtonContTable, CommonGuiDialog::Param::s_dialogYesNo.contents_list, sizeof(s_twoButtonContTable));
	s_twoButtonContTable[1] = button2TextHashref;
	s_twoButtonContTable[5] = button1TextHashref;
	s_twoButtonContTable[3] = 0x20413274;
	dparam.contents_list = (CommonGuiDialog::ContentsHashTable *)s_twoButtonContTable;

	paf::wstring title = titleText ? titleText : L"";
	paf::wstring message = messageText;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Lock();

	s_currentDialog = CommonGuiDialog::Dialog::Show(workPlugin, &title, &message, &dparam, CommonGuiEventHandler, NULL);
	s_currentPlugin = workPlugin;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Unlock();
}

bool dialog::OpenDelete(Plugin *workPlugin, ui::Widget *parent, const paf::vector<paf::string> &paths,
	ui::Widget *overlay, ui::Widget *underlay)
{
	if (IsActive() || workPlugin->PageRoot(page_delete_confirm) || paths.empty()) return false;
	if (overlay && (!underlay || overlay->IsVisible())) return false;
	DeleteConfirmation *state = new (std::nothrow) DeleteConfirmation();
	if (!state) return false;
	Plugin::PageOpenParam param;
	param.graphics_flag = 0x80;
	param.overwrite_draw_priority = 8;
	// The preview's overlay is its last child and shares its render scene.
	// It therefore draws after the photo without cross-page priority rules.
	ui::Widget *content = overlay ? overlay : workPlugin->PageOpen(page_delete_confirm, param);
	if (!content) { delete state; return false; }
	state->plugin = workPlugin;
	state->parent = parent;
	state->underlay = overlay ? underlay : parent;
	state->content = content;
	state->embedded = overlay != NULL;
	state->closing = false;
	state->code = ButtonCode_No;
	state->underlay->SetActivate(false);
	content->Show(common::transition::Type_Reset);
	content->SetActivate(true);
	content->FindChild(text_delete_title)->SetString(workPlugin->GetString(msg_confirm_delete_title));
	content->FindChild(plane_delete_trash)->SetTexture(workPlugin->GetTexture(tex_new_trash));
	paf::string pattern;
	common::Utf16ToUtf8(paf::wstring(workPlugin->GetString(msg_delete_file_count)), &pattern);
	paf::wstring count;
	common::Utf8ToUtf16(common::FormatString(pattern.c_str(), (uint32_t)paths.size()), &count);
	content->FindChild(text_delete_count)->SetString(count);

	paf::wstring names;
	const uint32_t visible = 4;
	for (uint32_t i = 0; i < paths.size() && i < visible; ++i)
	{
		const char *path = paths.at(i).c_str();
		const char *slash = strrchr(path, '/');
		paf::wstring name;
		common::Utf8ToUtf16(slash ? slash + 1 : path, &name);
		if (name.size() > 34) name = name.substr(0, 31) + L"...";
		if (i) names += L"\n";
		names += name;
	}
	if (paths.size() > visible)
	{
		paf::wstring more;
		common::Utf8ToUtf16(common::FormatString("\n+%u", (uint32_t)paths.size() - visible), &more);
		names += more;
	}
	content->FindChild(text_delete_names)->SetString(names);
	content->FindChild(text_delete_warning)->SetString(workPlugin->GetString(msg_delete_warning));
	ui::Widget *confirm = content->FindChild(button_delete_confirm);
	ui::Widget *cancel = content->FindChild(button_delete_cancel);
	confirm->FindChild(text_delete_confirm_label)->SetString(workPlugin->GetString(msg_opt_delete));
	cancel->FindChild(text_delete_cancel_label)->SetString(workPlugin->GetString(msg_cancel));
	cancel->SetKeycode(inputdevice::pad::Data::PAD_ESCAPE);
	auto onPress = [](int32_t, ui::Handler *handler, ui::Event *, void *userdata)
	{
		DeleteConfirmation *state = static_cast<DeleteConfirmation *>(userdata);
		if (!state || state->closing) return;
		state->closing = true;
		state->content->SetActivate(false);
		state->code = static_cast<ui::Widget *>(handler)->GetName().GetIDHash() == button_delete_confirm ?
			ButtonCode_Yes : ButtonCode_No;
		DeferCall([](void *ptr)
		{
			DeleteConfirmation *state = static_cast<DeleteConfirmation *>(ptr);
			if (state->embedded)
			{
				state->content->Hide(common::transition::Type_Reset);
				// The embedded widget survives, so release callbacks before
				// disposing their context and before the next confirmation.
				state->content->FindChild(button_delete_confirm)->DeleteEventCallback(
					ui::Button::CB_BTN_DECIDE, state->callback, state);
				state->content->FindChild(button_delete_cancel)->DeleteEventCallback(
					ui::Button::CB_BTN_DECIDE, state->callback, state);
			}
			else
			{
				Plugin::PageCloseParam close;
				close.fade = false;
				state->plugin->PageClose(page_delete_confirm, close);
			}
			state->underlay->SetActivate(true);
			ui::Widget *parent = state->parent;
			const int32_t code = state->code;
			delete state;
			ui::Event ev(ui::EV_COMMAND, ui::Event::MODE_DISPATCH, ui::Event::ROUTE_FORWARD,
				0, code, 0, 0, 0);
			parent->DoEvent(DialogEvent, &ev);
		}, state);
	};
	state->callback = onPress;
	confirm->AddEventCallback(ui::Button::CB_BTN_DECIDE, onPress, state);
	cancel->AddEventCallback(ui::Button::CB_BTN_DECIDE, onPress, state);
	return true;
}

ui::ListView *dialog::OpenListView(
	Plugin *workPlugin,
	const wchar_t *titleText)
{
	if (s_currentDialog != CURRENT_DIALOG_NONE)
		return NULL;

	bool isMainThread = thread::ThreadIDCache::Check();

	paf::wstring title = titleText ? titleText : L"";

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Lock();

	s_currentDialog = CommonGuiDialog::Dialog::Show(workPlugin, &title, NULL, &CommonGuiDialog::Param::s_dialogXLView, CommonGuiEventHandler, NULL);
	ui::Widget *ret = CommonGuiDialog::Dialog::GetWidget(s_currentDialog, CommonGuiDialog::REGISTER_ID_LIST_VIEW);
	s_currentPlugin = workPlugin;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Unlock();

	return (ui::ListView *)ret;
}

ui::ScrollView *dialog::OpenScrollView(
	Plugin *workPlugin,
	const wchar_t *titleText)
{
	if (s_currentDialog != CURRENT_DIALOG_NONE)
		return NULL;

	bool isMainThread = thread::ThreadIDCache::Check();

	paf::wstring title = titleText ? titleText : L"";

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Lock();

	s_currentDialog = CommonGuiDialog::Dialog::Show(workPlugin, &title, NULL, &CommonGuiDialog::Param::s_dialogXView, CommonGuiEventHandler, NULL);
	ui::Widget *ret = CommonGuiDialog::Dialog::GetWidget(s_currentDialog, CommonGuiDialog::REGISTER_ID_SCROLL_VIEW);
	s_currentPlugin = workPlugin;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Unlock();

	return (ui::ScrollView *)ret;
}

void dialog::Close()
{
	if (s_currentDialog == CURRENT_DIALOG_NONE)
		return;

	CommonGuiDialog::Dialog::Close(s_currentDialog);
	s_currentDialog = CURRENT_DIALOG_NONE;
	s_currentPlugin = NULL;
}

void dialog::WaitEnd()
{
	if (s_currentDialog == CURRENT_DIALOG_NONE)
		return;

	while (s_currentDialog != CURRENT_DIALOG_NONE) {
		thread::Sleep(100);
	}
}

bool dialog::IsActive()
{
	if (s_currentDialog == CURRENT_DIALOG_NONE)
		return false;

	return true;
}

void dialog::OpenProgress(Plugin *workPlugin, const wchar_t *titleText, const wchar_t *messageText)
{
	if (s_currentDialog != CURRENT_DIALOG_NONE)
		return;

	bool isMainThread = thread::ThreadIDCache::Check();

	paf::wstring title = titleText ? titleText : L"";
	paf::wstring message = messageText;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Lock();

	s_currentDialog = CommonGuiDialog::Dialog::Show(workPlugin, &title, &message, &CommonGuiDialog::Param::s_dialogCancelProgress, CommonGuiEventHandler, NULL);
	s_currentPlugin = workPlugin;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Unlock();
}

void dialog::SetProgress(float percent)
{
	if (s_currentDialog == CURRENT_DIALOG_NONE)
		return;

	bool isMainThread = thread::ThreadIDCache::Check();

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Lock();

	ui::ProgressBar *bar = static_cast<ui::ProgressBar *>(CommonGuiDialog::Dialog::GetWidget(s_currentDialog, CommonGuiDialog::REGISTER_ID_PROGRESSBAR));
	if (bar)
		bar->SetValue(percent, false);

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Unlock();
}

void dialog::SetProgressIcon(intrusive_ptr<graph::Surface> texture)
{
	if (s_currentDialog == CURRENT_DIALOG_NONE || !texture.get()) return;
	ui::Widget *icon = CommonGuiDialog::Dialog::GetWidget(s_currentDialog, CommonGuiDialog::REGISTER_ID_PLANE_ICON);
	if (icon)
	{
		icon->SetTexture(texture, 0, 0);
		// A subtle Vita-style "breathing" motion keeps the application bubble
		// alive without moving it away from the progress-dialog layout.
		icon->SetScale(0.96f, 0.96f, 1.0f);
		icon->SetScale(1.04f, 1.04f, 1.0f,
			new Timer(1.15f, Timer::FUNC_SINE_INOUT, Timer::REPEAT_ROUND));
		icon->SetColor(1.0f, 1.0f, 1.0f, 0.86f);
		icon->SetColor(1.0f, 1.0f, 1.0f, 1.0f,
			new Timer(0.9f, Timer::FUNC_SINE_INOUT, Timer::REPEAT_ROUND));
		icon->Show(common::transition::Type_Reset);
	}
}
