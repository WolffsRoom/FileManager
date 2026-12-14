#ifndef FM_INSTALL_DIAGNOSTIC_H
#define FM_INSTALL_DIAGNOSTIC_H
#include <sdk_compat.h>
#include <paf.h>
int32_t fmCheckBackgroundInstaller();
namespace install_diagnostic { void Open(paf::ui::Widget *parent,int action); }
#endif
