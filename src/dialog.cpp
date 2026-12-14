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
static bool s_progressDialog = false;
static ui::Widget *s_installIcon = NULL, *s_installOldIcon = NULL;
static ui::Widget *s_installShade = NULL, *s_progressName = NULL, *s_progressPercent = NULL;
static ui::ProgressBar *s_progressBar = NULL;
static ui::Widget *s_nativeProgressLabel = NULL;
static ui::Widget *s_installDetails = NULL;
static bool s_progressDimmed = false;
static bool s_installProgress = false;
static bool s_finalizingProgress=false;
static void SetInstallTextSize(ui::Widget *widget, const paf::wstring &text, float points) {
	if (!widget) return;
	widget->SetString(text);
	graph::TextObj *obj=static_cast<graph::TextObj *>(widget->GetDrawObj(ui::Text::OBJ_TEXT));
	if (obj && !text.empty())obj->SetStyleAttribute(graph::TextStyleAttribute_Point,0,text.size(),points);
}
static void ResetProgressDisplay() {
	s_installIcon=s_installOldIcon=s_installShade=s_progressName=s_progressPercent=NULL;
	s_progressBar=NULL;s_nativeProgressLabel=NULL;s_progressDimmed=false;s_installProgress=false;s_finalizingProgress=false;
	s_installDetails=NULL;
}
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
				s_progressDialog = false;
				ResetProgressDisplay();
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
    if(overlay&&!overlay->FindChild(text_delete_title)){
        Plugin::TemplateOpenParam lazy;int before=overlay->GetChildrenNum();
        workPlugin->TemplateOpen(overlay,template_delete_confirm,lazy);
        if(overlay->GetChildrenNum()<=before){delete state;return false;}
        overlay->GetChild(before)->SetName(0x7164656c);
    }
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
	s_progressDialog = false;
	ResetProgressDisplay();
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

void dialog::OpenProgress(Plugin *workPlugin, const wchar_t *titleText, const wchar_t *messageText, bool installation)
{
	if (s_currentDialog != CURRENT_DIALOG_NONE)
		return;

	bool isMainThread = thread::ThreadIDCache::Check();

	paf::wstring title = titleText ? titleText : L"";
	paf::wstring message = messageText;

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Lock();

	s_currentDialog = CommonGuiDialog::Dialog::Show(workPlugin, &title, &message, &CommonGuiDialog::Param::s_dialogCancelProgress, CommonGuiEventHandler, NULL);
	s_progressDialog = s_currentDialog >= 0;
	s_currentPlugin = workPlugin;
	ResetProgressDisplay();
	if(s_progressDialog){
		s_installProgress=installation;
		// Cache native controls before any template insertion or reparenting.
		s_progressBar=static_cast<ui::ProgressBar*>(CommonGuiDialog::Dialog::GetWidget(s_currentDialog,CommonGuiDialog::REGISTER_ID_PROGRESSBAR));
		s_progressName=CommonGuiDialog::Dialog::GetWidget(s_currentDialog,CommonGuiDialog::REGISTER_ID_TEXT_MESSAGE_1);
		s_nativeProgressLabel=CommonGuiDialog::Dialog::GetWidget(s_currentDialog,CommonGuiDialog::REGISTER_ID_TEXT_PROGRESSBAR);
		CommonGuiDialog::Dialog::SetDimmerColor(s_currentDialog,math::v4(0,0,0,0.35f));
		if(installation){
			ui::Widget *body=CommonGuiDialog::Dialog::GetWidget(s_currentDialog,CommonGuiDialog::REGISTER_ID_PLANE_BODY);
			if(body){
				ui::Widget *heading=CommonGuiDialog::Dialog::GetWidget(s_currentDialog,CommonGuiDialog::REGISTER_ID_TEXT_TITLE);
				ui::Widget *cancel=CommonGuiDialog::Dialog::GetWidget(s_currentDialog,CommonGuiDialog::REGISTER_ID_BUTTON_1);
				ui::Widget *old=CommonGuiDialog::Dialog::GetWidget(s_currentDialog,CommonGuiDialog::REGISTER_ID_PLANE_ICON);
				body->SetAdjust(ui::Widget::ADJUST_NONE,ui::Widget::ADJUST_NONE,ui::Widget::ADJUST_NONE);
				body->SetSize(700,420,0);
				Plugin::TemplateOpenParam params;
				workPlugin->TemplateOpen(body,template_install_progress_art,params);
				s_installIcon=body->FindChild(plane_install_progress_icon);
				s_installOldIcon=body->FindChild(plane_install_progress_old_icon);
				s_installShade=body->FindChild(plane_install_progress_shade);
				s_progressPercent=body->FindChild(text_install_progress_percent);
				s_installDetails=body->FindChild(text_install_progress_details);
				if(s_installShade){s_installShade->SetActivate(false);s_installShade->SetColor(0,0,0,0);}
				if(s_progressPercent)s_progressPercent->SetString(L"0%");
				if(s_installOldIcon)s_installOldIcon->Hide(common::transition::Type_Reset);
				struct Part{ui::Widget *widget;float y,width,height;};
				const Part parts[]={
					{s_progressName,-6,600,32},
					{s_progressBar,-85,540,20},
					{cancel,-164,280,54}};
				for(const Part &part:parts){
					ui::Widget *widget=part.widget;
					if(!widget)continue;
					widget->SetParent(body,NULL,0);
					widget->SetAdjust(ui::Widget::ADJUST_NONE,ui::Widget::ADJUST_NONE,ui::Widget::ADJUST_NONE);
					widget->SetSize(part.width,part.height,0);widget->SetPos(0,part.y,0);
					widget->Show(common::transition::Type_Reset);
				}
				SetInstallTextSize(heading,title,26.0f);
				// Keep the title in the native title plane, above its separator.
				// Only body controls belong to our custom progress arrangement.
				SetInstallTextSize(s_progressName,message,22.0f);
				if(old && old!=s_installIcon)old->Hide(common::transition::Type_Reset);
			}
		}
		if(s_progressBar){
			s_progressBar->SetMinValue(0);s_progressBar->SetMaxValue(100);
			s_progressBar->SetBarMode(ui::ProgressBar::BAR_MODE_SINGLE);
			s_progressBar->SetSignalAnim(false);s_progressBar->SetValue(0,false);s_progressBar->Sync();
			if(s_progressPercent){
				s_progressBar->SetLabelMode(ui::ProgressBar::LABEL_MODE_MANUAL);
				ui::Widget *label=s_progressBar->GetLabelWidget();
				if(label && label!=s_progressPercent)label->Hide(common::transition::Type_Reset);
				if(s_nativeProgressLabel && s_nativeProgressLabel!=s_progressPercent)s_nativeProgressLabel->Hide(common::transition::Type_Reset);
			}
		}
	}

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

	ui::ProgressBar *bar = s_progressBar;
	if (!(percent>=0))percent=0;if(percent>100)percent=100;
	if (bar){bar->SetValue(percent, false);bar->Sync();}
	if(s_progressPercent){
		if(bar){
			ui::Widget *nativeLabel=bar->GetLabelWidget();
			if(nativeLabel && nativeLabel!=s_progressPercent)nativeLabel->Hide(common::transition::Type_Reset);
		}
		if(s_nativeProgressLabel && s_nativeProgressLabel!=s_progressPercent)s_nativeProgressLabel->Hide(common::transition::Type_Reset);
		paf::wstring label;common::Utf8ToUtf16(common::FormatString("%u%%",(unsigned)percent).c_str(),&label);
		SetInstallTextSize(s_progressPercent,label,18.0f);
	}

	if (!isMainThread)
		thread::RMutex::MainThreadMutex()->Unlock();
}

void dialog::SetInstallFinalizing(bool finalizing)
{
    if(!s_progressDialog || !s_installProgress || s_currentDialog==CURRENT_DIALOG_NONE || s_finalizingProgress==finalizing)return;
    s_finalizingProgress=finalizing;
    if(s_progressBar)s_progressBar->SetSignalAnim(finalizing);
    if(s_progressPercent){if(finalizing)s_progressPercent->Hide(common::transition::Type_Reset);else s_progressPercent->Show(common::transition::Type_Reset);}
    ui::Widget *title=CommonGuiDialog::Dialog::GetWidget(s_currentDialog,CommonGuiDialog::REGISTER_ID_TEXT_TITLE);
    if(title)title->SetString(g_appPlugin->GetString(finalizing?msg_install_finalizing:msg_installing));
}

void dialog::DimProgress(bool dimmed)
{
	if(!s_progressDialog || s_currentDialog==CURRENT_DIALOG_NONE || dimmed==s_progressDimmed)return;
	// The shade is inserted after the artwork but before the native text/bar.
	// It covers the screen and modal, rather than tinting selected drawing objects.
	if(s_installShade)s_installShade->SetColor(0,0,0,dimmed?0.88f:0.0f,new Timer(0.25f,Timer::FUNC_SINE_OUT));
	s_progressDimmed=dimmed;
}

void dialog::SetInstallItem(const wchar_t *name,intrusive_ptr<graph::Surface> texture,const wchar_t *details)
{
	thread::RMutexLock lock(thread::RMutex::MainThreadMutex());
	if(!s_progressDialog || s_currentDialog==CURRENT_DIALOG_NONE)return;
	ui::Widget *label=s_progressName;
	if(label){
		if(s_installProgress)SetInstallTextSize(label,paf::wstring(name),22.0f);
		else label->SetString(paf::wstring(name));
	}
	if(s_installDetails)SetInstallTextSize(s_installDetails,details?details:L"",18.0f);
	if(!texture.get() && s_currentPlugin)texture=s_currentPlugin->GetTexture(tex_ui_vpk_package);
	SetProgressIcon(texture);
}

void dialog::SetProgressIcon(intrusive_ptr<graph::Surface> texture)
{
	if (s_currentDialog == CURRENT_DIALOG_NONE || !texture.get()) return;
	ui::Widget *icon = s_installIcon?s_installIcon:CommonGuiDialog::Dialog::GetWidget(s_currentDialog, CommonGuiDialog::REGISTER_ID_PLANE_ICON);
	if (icon)
	{
		if(s_installOldIcon){
			intrusive_ptr<graph::Surface> previous;
			graph::DrawObj *obj=icon->GetDrawObj(0);if(obj)obj->GetTexture(previous,0);
			if(previous.get()){
				s_installOldIcon->SetTexture(previous,0,0);s_installOldIcon->SetColor(1,1,1,1);
				s_installOldIcon->Show(common::transition::Type_Reset);
				s_installOldIcon->SetColor(1,1,1,0,new Timer(0.24f,Timer::FUNC_SINE_OUT));
			}
		}
		icon->SetTexture(texture, 0, 0);
		// A subtle Vita-style "breathing" motion keeps the application bubble
		// alive without moving it away from the progress-dialog layout.
		icon->SetScale(0.82f, 0.82f, 1.0f);
		icon->SetScale(1.0f, 1.0f, 1.0f,new Timer(0.3f, Timer::FUNC_CUBIC_OUT));
		icon->SetColor(1.0f, 1.0f, 1.0f, 0.0f);
		icon->SetColor(1.0f, 1.0f, 1.0f, 1.0f,
			new Timer(0.24f, Timer::FUNC_SINE_OUT));
		icon->Show(common::transition::Type_Reset);
	}
}
