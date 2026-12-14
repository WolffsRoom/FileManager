from pathlib import Path
import subprocess,os
p=Path(os.environ.get('FM_PROJECT','/src'));out=p/'build/native-owner-check.cpp'
s=(p/'modules/bginstaller/native_queue.cpp').read_text();s=s[s.index('int fm_native_process_present(int pid)'):s.index('static int task_job(')]
out.write_text('''#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
typedef int SceUID;
#define FM_BG_APP_TITLEID "FILEMGR01"
#define sceClibStrnlen strnlen
static int nativePid=77,nameError=0,lookupError=0,resolvedPid=88,listed=0,listError=0;
static int sceAppMgrGetRunningAppIdListForShell(int*ids,int){ids[0]=88;return listError?listError:listed;}
static int sceAppMgrGetProcessIdByAppIdForShell(int id){return id;}
static int sceAppMgrGetIdByName(int*pid,const char*name){if(!strcmp(name,FM_BG_APP_TITLEID)){*pid=nativePid;return nativePid>0?0:(int)0x80802012;}*pid=resolvedPid;return lookupError;}
static int sceAppMgrGetNameById(int,char*name){strcpy(name,"WOLFFSTR1");return nameError;}
'''+s+'''
int main(){
 // Native File Manager is alive but omitted from the game/application list.
 assert(fm_native_process_present(77)==1);
 nativePid=-1;listed=1;assert(fm_native_process_present(88)==1);
 listed=0;assert(fm_native_process_present(88)==1);
 nameError=(int)0x80802012;assert(fm_native_process_present(88)==0);
 nameError=-55;assert(fm_native_process_present(88)<0);
 nameError=0;lookupError=-66;assert(fm_native_process_present(88)<0);
 lookupError=0;resolvedPid=99;assert(!fm_native_process_present(88));
 assert(fm_native_process_present(0)<0);
 puts("PASS: native owner alive outside app list, game owner, true absence, errors and replaced PID");
}
''')
subprocess.run(['g++','-std=c++11',str(out),'-o','/src/build/native-owner-check'],check=True)
subprocess.run(['/src/build/native-owner-check'],check=True)
