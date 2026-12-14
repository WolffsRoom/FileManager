#pragma once
#include "core/install_queue.h"
int fm_extract_native_vpk(uint32_t id, const FmInstallJob *job, const char *stage);
int fm_extract_local_vpk(const FmInstallJob *job,const char *stage);
