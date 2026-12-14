from pathlib import Path
import subprocess,os
root=Path(__file__).resolve().parent;p=Path(os.environ.get('FM_PROJECT', str(root.parents[1])));out=root/'coexistence-runtime.cpp'
source=(p/'modules/bginstaller/native_queue.cpp').read_text();start=source.index('static int has_app()');end=source.index('\nint fm_native_install_lock',start)
core=(p/'src/core/install.c').read_text();core=core[core.index('int fm_install_check_coexistence(void)'):core.index('static int promoteApp(')]
out.write_text('''#include <stdint.h>
#include <cstring>
#include <cassert>
#include "core/install_coexistence.h"
#define FM_BG_APP_TITLEID "FILEMGR01"
#define FM_TITLEID "FILEMGR01"
#define FM_NATIVE_PROFILE 1
#define FM_INSTALL_OTHER_APP_OPEN ((int)0xF0030001)
static void fm_proto_log(const char*,int){}
static int count=0,active=0,error=0;static const char*name="FILEMGR01";
static int sceAppMgrGetRunningAppIdListForShell(int*p,int){p[0]=1;return count;}
static int sceAppMgrGetProcessIdByAppIdForShell(int){return 123;}
static int sceAppMgrGetNameById(int,char*p){strcpy(p,name);return error;}
static int sceAppMgrGetStatusByName(const char*,uint32_t*p){p[14]=active;p[15]=1;return error;}
'''+source[start:end]+core+'''
int main(){assert(!has_app()&&!fm_install_check_coexistence());count=1;assert(!has_app()&&!fm_install_check_coexistence());name="NPXS10015";assert(!has_app()&&!fm_install_check_coexistence());name="PCSG00001";assert(has_app()==1&&fm_install_check_coexistence()==FM_INSTALL_OTHER_APP_OPEN);name="MYGAME001";assert(has_app()==1&&fm_install_check_coexistence()<0);name="FILEMGR01";active=1;assert(has_app()==1&&!fm_install_check_coexistence());error=-99;assert(has_app()==-99&&fm_install_check_coexistence()<0);error=0;active=0;name="";assert(has_app()==1&&fm_install_check_coexistence()<0);count=17;assert(has_app()<0);count=32;assert(fm_install_check_coexistence()<0);}
''')
subprocess.run(['g++','-std=c++11','-I/src/src',str(out),'-o',str(root/'coexistence-runtime')],check=True)
for test in ['policy','vinyl','coexistence']:
 subprocess.run(['gcc','-I/src/src',str(root/(test+'_check.c')),'-lm','-o',str(root/(test+'-check'))],check=True)
 subprocess.run([str(root/(test+'-check'))],check=True);print('PASS',test,flush=True)
subprocess.run([str(root/'coexistence-runtime')],check=True);print('PASS actual resident detection: suspended game, active self, system app, failures',flush=True)
