// System installer resource and LSDB notification integration, following
// BetterHomebrewBrowser (Ibrahim778 / GrapheneCt), GPL-3.0-or-later.
#include <sdk_compat.h>
#include <paf.h>
#include <common_gui_dialog.h>
#include <psp2/shellutil.h>
#include "native_ui.h"
#include "native_queue.h"
#include "native_progress.h"

using namespace paf;
static Plugin *installer;
static ui::Scene *installerPage;
static ui::Widget *dialogBase;
static ui::ProgressBar *progress;
static bool shellLocked;
static sce::CommonGuiDialog::ErrorDialog *lastError;
static const char *pluginName = "fm_system_installer";
static char installedTitle[128];
static int32_t finalizingDialog = -1;

static void BusyCallback(int32_t, sce::CommonGuiDialog::DIALOG_CB, void *) {}

extern "C" void fm_native_installer_finalizing(const char *title)
{
    thread::RMutexLock lock(thread::RMutex::MainThreadMutex());
    paf::wstring name;
    common::Utf8ToUtf16(title, &name);
    paf::wstring heading = L"Finalizando instalação do ";
    heading += name;
    heading += L".";
    paf::wstring message = L"Aguarde...";
    if (dialogBase) {
        ui::Widget *label = dialogBase->FindChild(0x34b37956u);
        ui::Widget *text = dialogBase->FindChild(0xd0791765u);
        if (label) label->SetString(heading);
        if (text) text->SetString(message);
        return;
    }
    // Supported common busy dialog, without depending on a firmware-specific
    // gamecard page. Keep its slot until promotion has actually returned.
    Plugin *owner = Plugin::Find("indicator_plugin");
    if (owner && finalizingDialog < 0)
        finalizingDialog = sce::CommonGuiDialog::Dialog::Show(owner, &heading, &message,
            &sce::CommonGuiDialog::Param::s_dialogTextSmallBusy, BusyCallback, nullptr);
    fm_install_trace("finalizing-dialog", finalizingDialog);
}

// A Shell PRX has no application CRT. Run header-owned C++ initializers and
// retain their destructors without linking an application startup/heap into Shell.
extern "C" {
void *__dso_handle = nullptr;
typedef void (*Initializer)(void);
extern Initializer __init_array_start[], __init_array_end[];
struct Destructor { void (*call)(void *); void *object; };
static Destructor destructors[8];
static unsigned destructorCount;
int __aeabi_atexit(void *object, void (*call)(void *), void *)
{
    if (destructorCount >= 8) return -1;
    destructors[destructorCount++] = { call, object };
    return 0;
}
void fm_native_runtime_init(void)
{
    for (Initializer *p = __init_array_start; p < __init_array_end; ++p) (*p)();
}
void fm_native_runtime_fini(void)
{
    while (destructorCount) {
        const Destructor &entry = destructors[--destructorCount];
        entry.call(entry.object);
    }
}
}

// This module lives in SceShell, whose PAF heap is already initialized.
void *operator new(std::size_t size) { return sce_paf_malloc(size); }
void *operator new[](std::size_t size) { return sce_paf_malloc(size); }
void operator delete(void *p) noexcept { sce_paf_free(p); }
void operator delete[](void *p) noexcept { sce_paf_free(p); }
void operator delete(void *p, std::size_t) noexcept { sce_paf_free(p); }
void operator delete[](void *p, std::size_t) noexcept { sce_paf_free(p); }
extern "C" void *memset(void *p, int c, size_t n) { return sce_paf_memset(p, c, n); }
extern "C" void *memcpy(void *p, const void *q, size_t n) { return sce_paf_memcpy(p, q, n); }
extern "C" void *memmove(void *p, const void *q, size_t n) { return sce_paf_memmove(p, q, n); }
extern "C" size_t strlen(const char *s) { return sce_paf_strlen(s); }
extern "C" int strcmp(const char *a, const char *b) { return sce_paf_strcmp(a, b); }
extern "C" int strncmp(const char *a, const char *b, size_t n) { return sce_paf_strncmp(a, b, n); }
extern "C" int memcmp(const void *a, const void *b, size_t n) { return sce_paf_memcmp(a, b, n); }

extern "C" void fm_native_local_notice(const char *title,const char *titleid,const char *icon,const char *message)
{
    (void)icon;
    fm_native_status_notice(titleid,title,message);
}

extern "C" int fm_native_installer_open(const char *title,const char *icon_path)
{
    (void)icon_path;
    sceClibSnprintf(installedTitle,sizeof(installedTitle),"%s",title);
    fm_install_trace("ui-native-progress-only",0);
    return 0;
}

extern "C" void fm_native_installer_close(int result, const char *titleid)
{
    {
        thread::RMutexLock lock(thread::RMutex::MainThreadMutex());
        if (finalizingDialog >= 0) {
            sce::CommonGuiDialog::Dialog::Close(finalizingDialog);
            finalizingDialog = -1;
        }
        if (progress) {
            progress->SetSignalAnim(false);
            if (result >= 0) progress->SetValue(100, true);
        }
    }
    if (dialogBase) sceKernelDelayThread(350000);
    {
        thread::RMutexLock lock(thread::RMutex::MainThreadMutex());
        if (dialogBase) dialogBase->Hide(common::transition::Type_Popup1);
    }
    if (dialogBase) sceKernelDelayThread(250000);
    {
        thread::RMutexLock lock(thread::RMutex::MainThreadMutex());
        if (installer && installerPage) installer->PageClose(0x9573096eu, Plugin::PageCloseParam());
        installerPage = nullptr;
        progress = nullptr;
        dialogBase = nullptr;
    }
    if (installer) Plugin::UnloadAsync(pluginName);
    installer = nullptr;
    if (shellLocked) {
        sceShellUtilUnlock(SCE_SHELL_UTIL_LOCK_TYPE_POWEROFF_MENU);
        sceShellUtilUnlock(SCE_SHELL_UTIL_LOCK_TYPE_QUICK_MENU);
        sceShellUtilUnlock((SceShellUtilLockType)0x801);
        shellLocked = false;
    }
    if (result >= 0) {
        fm_native_status_notice(titleid,installedTitle,"Instalação concluída");
    } else {
        thread::RMutexLock lock(thread::RMutex::MainThreadMutex());
        // ErrorDialog remains referenced by SceCommonGuiDialog after Show.
        delete lastError;
        lastError = new sce::CommonGuiDialog::ErrorDialog();
        if (lastError) {
            lastError->work_plugin = Plugin::Find("indicator_plugin");
            lastError->error = result;
            lastError->Show();
        }
    }
}
