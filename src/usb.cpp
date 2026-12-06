/* USB mass-storage flow adapted from VitaShell/FMVita by TheFloW. */
#include <sdk_compat.h>
#include <psp2/io/stat.h>
#include <psp2/io/dirent.h>
#include <psp2/usbstorvstor.h>
#include <psp2/appmgr.h>
#include <stdio.h>
#include "settings.h"
#include <taihen.h>

#include "usb.h"

extern "C" int sceMtpIfStopDriver(int mode);
extern "C" int sceMtpIfStartDriver(int mode);
extern "C" int vshIoUmount(int id, int mode, int zero1, int zero2);
extern "C" int _vshIoMount(int id, const char *path, int permission, void *options);

namespace {
	SceUID s_module = -1;
	bool s_storageStarted = false;
	bool s_mtpStopped = false;

	void UsbLog(const char *step, int32_t result)
	{
		SceUID fd = sceIoOpen(FM_DATA_DIR "/usb.log", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0777);
		if (fd < 0) return;
		char text[112];
		const int len = snprintf(text, sizeof(text), "%s: 0x%08X\n", step, (uint32_t)result);
		if (len > 0) sceIoWrite(fd, text, len);
		sceIoClose(fd);
	}

	bool Exists(const char *path)
	{
		const SceUID fd = sceIoDopen(path);
		if (fd < 0) return false;
		sceIoDclose(fd);
		return true;
	}

	bool CanOpenDevice(const char *path)
	{
		const SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
		UsbLog(path, fd < 0 ? fd : 0);
		if (fd < 0) return false;
		sceIoClose(fd);
		return true;
	}

	void Remount(int id)
	{
		vshIoUmount(id, 0, 0, 0);
		vshIoUmount(id, 1, 0, 0);
		uint32_t options[3] = {};
		UsbLog("Mount", _vshIoMount(id, NULL, 0, options));
	}
}

const char *usb::DevicePath(Device device)
{
	switch (device)
	{
	case Device_MemoryCard:
		if (CanOpenDevice("sdstor0:xmc-lp-ign-userext")) return "sdstor0:xmc-lp-ign-userext";
		if (CanOpenDevice("sdstor0:int-lp-ign-userext")) return "sdstor0:int-lp-ign-userext";
		break;
	case Device_GameCard:
		if (CanOpenDevice("sdstor0:gcd-lp-ign-gamero")) return "sdstor0:gcd-lp-ign-gamero";
		break;
	case Device_SD2Vita:
		if (CanOpenDevice("sdstor0:gcd-lp-ign-entire")) return "sdstor0:gcd-lp-ign-entire";
		break;
	case Device_PSVSD:
		if (CanOpenDevice("sdstor0:uma-pp-act-a")) return "sdstor0:uma-pp-act-a";
		if (CanOpenDevice("sdstor0:uma-lp-act-entire")) return "sdstor0:uma-lp-act-entire";
		break;
	default: break;
	}
	return NULL;
}

bool usb::IsActive() { return s_module >= 0; }

int32_t usb::Stop()
{
	if (s_module < 0) return 0;
	int32_t result = 0;
	const bool remount = s_storageStarted;
	if (s_storageStarted)
	{
		int32_t rc = sceUsbstorVStorStop();
		UsbLog("VStorStop", rc);
		if (rc < 0) return rc;
		s_storageStarted = false;
	}
	if (s_mtpStopped)
	{
		int32_t rc = sceMtpIfStartDriver(1);
		UsbLog("MtpStart", rc);
		if (rc < 0 && result >= 0) result = rc;
		s_mtpStopped = false;
	}
	int32_t rc = taiStopUnloadKernelModule(s_module, 0, NULL, 0, NULL, NULL);
	UsbLog("UnloadKernelModule", rc);
	if (rc < 0 && result >= 0) result = rc;
	s_module = -1;
	if (!remount) return result;
	Remount(0x800);
	if (Exists("imc0:")) Remount(0xD00);
	if (Exists("xmc0:")) Remount(0xE00);
	if (Exists("uma0:")) Remount(0xF00);
	return result;
}

int32_t usb::Toggle(Device device)
{
	if (IsActive()) return Stop();
	const char *path = DevicePath(device);
	if (!path)
	{
		UsbLog("DevicePathUnavailable", (int32_t)0x80010013);
		return (int32_t)0x80010013;
	}
	// Mirror VitaShell's preparation before exposing a filesystem to the PC.
	int32_t otherApps = sceAppMgrDestroyOtherApp();
	UsbLog("DestroyOtherApps", otherApps);
	const char *installedModule = "ux0:app/FILEMGR01/module/usbdevice.skprx";
	SceIoStat moduleStat;
	if (sceIoGetstat(installedModule, &moduleStat) < 0)
		installedModule = "app0:module/usbdevice.skprx";
	int32_t res = taiLoadStartKernelModule(installedModule, 0, NULL, 0);
	UsbLog("LoadKernelModule", res);
	if (res < 0) return res;
	s_module = res;
	res = sceMtpIfStopDriver(1);
	UsbLog("MtpStop", res);
	if (res < 0 && (uint32_t)res != 0x8054360C)
	{
		const int32_t error = res;
		Stop();
		return error;
	}
	s_mtpStopped = true;
	res = sceUsbstorVStorSetDeviceInfo("\"PS Vita\" MC", "1.00");
	UsbLog("DeviceInfo", res);
	if (res >= 0)
	{
		res = sceUsbstorVStorSetImgFilePath(path);
		UsbLog("ImagePath", res);
	}
	if (res >= 0)
	{
		res = sceUsbstorVStorStart(SCE_USBSTOR_VSTOR_TYPE_FAT);
		UsbLog("VStorStart", res);
	}
	if (res < 0)
	{
		const int32_t error = res;
		Stop();
		return error;
	}
	s_storageStarted = true;
	UsbLog("USB_ACTIVE", 0);
	return 0;
}
