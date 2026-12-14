#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "core/install_queue.h"
static FmInstallJob jobs[3];static int mode,writes,removes,archives;
static int sceKernelGetProcessId(){return 123;}
static int IsCancelled(){return mode==1;}
int fm_queue_read(uint32_t t,FmInstallJob *j){if(t<1||t>2)return -3;*j=jobs[t];return 0;}
int fm_queue_write(const FmInstallJob *j){++writes;if(mode==3&&j->token==2)return -7;jobs[j->token]=*j;return 0;}
void fm_queue_path(char *s,size_t n,uint32_t t,const char *){snprintf(s,n,"owned-%u",t);}
static int removePath(const char*,void*){++removes;return 1;}
static void fmArchiveUpdateReceipt(){++archives;}
static void BackgroundInstallLog(const char*,int){}
namespace common {static std::string FormatString(const char*f,unsigned t,unsigned r){char b[80];snprintf(b,sizeof(b),f,t,r);return b;}}
struct Batch {
unsigned m_queueSent=0;bool m_queueSelfUpdate=false;unsigned failed=0;
void release(){std::vector<uint32_t> pending={1,2};std::string failures;
/* ACTUAL */
}
};
static void reset(){writes=removes=archives=0;for(unsigned i=1;i<=2;++i){jobs[i]={};jobs[i].token=i;jobs[i].state=FM_QUEUE_PREPARING;jobs[i].result=123;strcpy(jobs[i].titleid,i==1?"OTHER0001":"FILEMGR01");}}
int main(){
mode=0;reset();Batch a;a.release();assert(writes==2&&a.m_queueSent==2&&!a.failed&&a.m_queueSelfUpdate);assert(jobs[1].state==FM_QUEUE_QUEUED&&jobs[2].state==FM_QUEUE_QUEUED);
mode=1;reset();Batch b;b.release();assert(!writes&&!b.m_queueSent&&!b.m_queueSelfUpdate&&removes==4&&archives==1);
mode=2;reset();jobs[1].result=456;Batch c;c.release();assert(writes==1&&c.m_queueSent==1&&c.failed==1&&!removes);assert(jobs[1].state==FM_QUEUE_PREPARING);
mode=3;reset();Batch d;d.release();assert(writes==2&&d.m_queueSent==1&&d.failed==1&&!d.m_queueSelfUpdate&&!removes);
puts("PASS: deferred publication, cancellation, producer identity and uncertain writes");
}
