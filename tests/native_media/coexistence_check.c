#include "core/install_coexistence.h"
#include <assert.h>
int main(void){assert(!fm_install_other_user_app("FILEMGR01","FILEMGR01"));assert(!fm_install_other_user_app("NPXS10015","FILEMGR01"));assert(fm_install_other_user_app("PCSG00001","FILEMGR01"));assert(fm_install_other_user_app("MYGAME001","FILEMGR01"));assert(fm_install_other_user_app("NPXX00001","FILEMGR01"));assert(fm_install_other_user_app("","FILEMGR01"));return 0;}
