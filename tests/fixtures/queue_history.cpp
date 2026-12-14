#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <vector>
#include "core/install_queue.h"
using SceUID=int;
struct SceIoStat {int st_size;};struct SceIoDirent{char d_name[256];};
static const int missing=(int)0x80010002u,denied=(int)0x8001000du,invalid=(int)0x80010016u;
struct Entry {int read,state,primary,backup;};
static std::vector<Entry> entries;static int position,current,openResult,enumerationError,closes;
static int sceIoDopen(const char*){position=0;return openResult;}
static int sceIoDread(int,SceIoDirent *e){if(position==(int)entries.size())return enumerationError;current=position++;snprintf(e->d_name,sizeof(e->d_name),"%08x",current+1);return 1;}
static int sceIoDclose(int){++closes;return 0;}
int fm_queue_read(uint32_t,FmInstallJob *job){job->state=entries[current].state;return entries[current].read;}
void fm_queue_path(char *s,size_t n,uint32_t,const char *leaf){snprintf(s,n,"%s",leaf);}
int fm_queue_token(const char*s,uint32_t*t){unsigned v;int n=0;if(sscanf(s,"fm-%8x.vpk%n",&v,&n)!=1||!n||s[n])return 0;*t=v;return 1;}
static int sceIoGetstat(const char*p,SceIoStat*){return !strcmp(p,"job")?entries[current].primary:entries[current].backup;}
static void BackgroundInstallLog(const char*,int){}
/* ACTUAL */
static void reset(){entries.clear();openResult=3;enumerationError=0;closes=0;}
int main(){
 reset();assert(BackgroundQueueActive()==0&&closes==1);
 // Snapshot shape observed on the Vita: 50 histories, six with no records.
 reset();for(int i=0;i<50;i++)entries.push_back(i>=26&&i<=31?Entry{missing,0,missing,missing}:Entry{0,i%2?FM_QUEUE_DONE:FM_QUEUE_ERROR,0,missing});assert(BackgroundQueueActive()==0&&closes==1);
 entries.push_back({0,FM_QUEUE_QUEUED,0,missing});assert(BackgroundQueueActive()==1);
 for(unsigned state: {FM_QUEUE_PREPARING,FM_QUEUE_QUEUED,FM_QUEUE_INSTALLING,FM_QUEUE_READY,FM_QUEUE_PROMOTING}){reset();entries={{missing,0,missing,missing},{0,(int)state,0,missing}};assert(BackgroundQueueActive()==1);}
 reset();entries={{missing,0,0,missing}};assert(BackgroundQueueActive()==missing); // Existing record cannot be ignored.
 reset();entries={{missing,0,denied,missing}};assert(BackgroundQueueActive()==denied);
 reset();entries={{invalid,0,0,missing}};assert(BackgroundQueueActive()==invalid);
 reset();entries={{denied,0,0,missing}};assert(BackgroundQueueActive()==denied);
 reset();openResult=missing;assert(BackgroundQueueActive()==0&&!closes);
 reset();openResult=denied;assert(BackgroundQueueActive()==denied&&!closes);
 reset();enumerationError=denied;assert(BackgroundQueueActive()==denied&&closes==1);
 puts("PASS: 50-entry history with six missing records, active task after history, access errors and directory failures");
}
