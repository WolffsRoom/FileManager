// System installer resource and LSDB notification integration, following
// BetterHomebrewBrowser (Ibrahim778 / GrapheneCt), GPL-3.0-or-later.
#include <sdk_compat.h>
#include <paf.h>
#include <common_gui_dialog.h>
#include <psp2/shellutil.h>
#include "native_ui.h"
#include "native_queue.h"
#include "notice.h"

using namespace paf;
static Plugin *installer;
static ui::Scene *installerPage;
static ui::Widget *dialogBase;
static ui::ProgressBar *progress;
static bool shellLocked;
static sce::CommonGuiDialog::ErrorDialog *lastError;
static const char *pluginName = "fm_system_installer";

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

extern "C" int fm_native_installer_open(const char *title, const char *icon_path)
{
    // Decode before promotion moves the package, and before holding Shell's
    // UI mutex. The image widget retains the decoded surface until page close.
    intrusive_ptr<graph::Surface> packageIcon;
    if (icon_path && *icon_path) {
        int32_t opened = 0;
        auto file = LocalFile::Open(icon_path, SCE_O_RDONLY, 0, &opened);
        if (opened >= 0 && file.get())
            packageIcon = graph::Surface::Load(gutil::GetDefaultSurfacePool(), (common::SharedPtr<File> &)file);
        fm_install_trace("ui-package-icon", packageIcon.get() ? 0 : opened < 0 ? opened : (int)0x80010016);
    }
    // All widget changes are serialized with Shell's UI thread. Never hold
    // this mutex across promotion, delays, or synchronous plug-in loading.
    Plugin::InitParam init;
    init.caller_name = "__main__";
    init.name = pluginName;
    init.resource_file = "vs0:/vsh/game/gamecard_installer_plugin.rco";
    Plugin::LoadSync(init);
    installer = Plugin::Find(pluginName);
    fm_install_trace("ui-plugin", installer ? 0 : (int)0x80010002);
    if (!installer) return (int)0x80010002;

    ui::Scene *page = nullptr;
    {
        thread::RMutexLock lock(thread::RMutex::MainThreadMutex());
        Plugin::PageOpenParam pageParam;
        pageParam.overwrite_draw_priority = 1;
        page = installer->PageOpen("page_bg", pageParam);
    }
    fm_install_trace("ui-page", page ? 0 : (int)0x80010016);
    installerPage = page;
    if (!page) return (int)0x80010016;
    // Match BHBB's page readiness delay. Shell must render the newly opened
    // page before its dialog templates are populated. Do not sleep under its UI mutex.
    sceKernelDelayThread(200000);
    thread::RMutexLock lock(thread::RMutex::MainThreadMutex());
    Plugin::TemplateOpenParam tmpl;
    int templateResult = installer->TemplateOpen(page, 0x9ac337e5, tmpl);
    fm_install_trace("ui-dialog-template", templateResult);
    dialogBase = page->FindChild("dialog_base");
    fm_install_trace("ui-dialog-base", dialogBase ? 0 : (int)0x80010016);
    if (!dialogBase) return (int)0x80010016;
    templateResult = installer->TemplateOpen(dialogBase, 0x388d5cd6, tmpl);
    fm_install_trace("ui-progress-template", templateResult);
    ui::Widget *label = dialogBase->FindChild("dialog_title");
    ui::Widget *message = dialogBase->FindChild("dialog_text1");
    progress = static_cast<ui::ProgressBar *>(dialogBase->FindChild("dialog_progressbar1"));
    ui::Plane *icon = static_cast<ui::Plane *>(dialogBase->FindChild("dialog_image"));
    fm_install_trace("ui-controls-mask", (label ? 1 : 0) | (message ? 2 : 0) | (progress ? 4 : 0) | (icon ? 8 : 0));
    if (!label || !message || !progress || !icon) return (int)0x80010016;
    paf::wstring name;
    common::Utf8ToUtf16(title, &name);
    label->SetString(name);
    message->SetString(installer->GetString("msg_installing"));
    if (packageIcon.get()) icon->SetTexture(packageIcon, 0, 0);
    else icon->SetTexture(installer->GetTexture(0x264c5084));
    progress->SetMaxValue(100);
    // Preparation finished in the app; promotion itself has no byte-progress
    // API. Do not synthesize a percentage or a download task.
    progress->SetValue(0);
    progress->SetSignalAnim(true);
    sceShellUtilLock((SceShellUtilLockType)0x801);
    sceShellUtilLock(SCE_SHELL_UTIL_LOCK_TYPE_QUICK_MENU);
    sceShellUtilLock(SCE_SHELL_UTIL_LOCK_TYPE_POWEROFF_MENU);
    shellLocked = true;
    dialogBase->Show(common::transition::Type_Popup1);
    return 0;
}

extern "C" void fm_native_installer_close(int result, const char *titleid)
{
    {
        thread::RMutexLock lock(thread::RMutex::MainThreadMutex());
        if (progress) {
            progress->SetSignalAnim(false);
            if (result >= 0) progress->SetValue(100, true);
        }
    }
    sceKernelDelayThread(350000);
    {
        thread::RMutexLock lock(thread::RMutex::MainThreadMutex());
        if (dialogBase) dialogBase->Hide(common::transition::Type_Popup1);
    }
    sceKernelDelayThread(250000);
    {
        thread::RMutexLock lock(thread::RMutex::MainThreadMutex());
        if (installer && installerPage) installer->PageClose("page_bg", Plugin::PageCloseParam());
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
        SceLsdbNotificationParam notification;
        char installedIcon[128];
        sceClibSnprintf(installedIcon, sizeof(installedIcon), "ux0:app/%s/sce_sys/icon0.png", titleid);
        notification.msg_type = SceLsdbNotificationParam::AppInstalledSuccessfully;
        notification.icon_path = installedIcon;
        notification.exec_titleid = titleid;
        notification.action_type = SceLsdbNotificationParam::AppHighlight;
        notification.new_flag = 1;
        notification.display_type = 1;
        sceLsdbSendNotification(&notification, 1);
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
