#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/core/music.h"
#include "../../src/core/at9_stream.h"
typedef int SceUID;typedef long long SceOff;
#define SCE_O_RDONLY 0
#define SCE_O_WRONLY 1
#define SCE_O_CREAT 2
#define SCE_O_APPEND 4
#define SCE_SEEK_END 2
#define SCE_SEEK_SET 0
static int locks,seeks,lastSeek;
static void(*audio)(void*,unsigned,void*);
static int sceKernelLockMutex(int a,int b,void*c){locks++;return 0;}static int sceKernelUnlockMutex(int a,int b){return 0;}
static int sceKernelCreateMutex(const char*a,int b,int c,void*d){return 1;}
static int __sync_lock_test_and_set(volatile int*p,int n){int old=*p;*p=n;return old;}static void __sync_synchronize(void){}
static int sceIoOpen(const char*p,int f,int m){return strstr(p,"at9.log")?2:1;}static int sceIoClose(int f){return 0;}
static SceOff sceIoLseek(int f,SceOff p,int whence){return whence==2?4000000:p;}
static int sceIoRead(int f,void*p,unsigned n){memset(p,0,n);return n;}static int sceIoWrite(int f,const void*p,unsigned n){return n;}
static int vitaAudioSetFrequency(int c,unsigned short f){return 0;}static void vitaAudioSetChannelCallback(int c,void(*fn)(void*,unsigned,void*),void*d){audio=fn;}
int fm_at9_open(FmAt9Stream*s,void*u,int(*r)(void*,uint64_t,void*,size_t),uint64_t size){s->samples=10000000;s->info.samplingRate=48000;return 0;}
void fm_at9_close(FmAt9Stream*s){}
int fm_at9_seek(FmAt9Stream*s,uint32_t n){seeks++;lastSeek=n;s->position=n;return 0;}
int fm_at9_read(FmAt9Stream*s,short*out,unsigned n){if(n>s->samples-s->position)n=s->samples-s->position;for(unsigned i=0;i<n*2;++i)out[i]=42;s->position+=n;return n;}
/* PRODUCTION */
int main(void){MusicInfo info;short out[2048];assert(musicAt9Open("BGM.at9",&info)==0&&audio);
int before=locks;musicAt9Seek(30);musicAt9Seconds();musicAt9Ended();musicAt9Pause(0);assert(seeks==0&&locks==before);
musicAt9Seek(40);musicAt9Seek(50);audio(out,1024,NULL);assert(seeks==1&&lastSeek==2400000&&out[0]==42);
musicAt9Pause(1);musicAt9Seek(80);audio(out,1024,NULL);assert(seeks==1&&out[0]==0);musicAt9Pause(0);audio(out,1024,NULL);assert(seeks==2&&lastSeek==3840000);
void(*late)(void*,unsigned,void*)=audio;musicAt9Close();assert(!audio&&!active);late(out,1024,NULL);assert(out[0]==0);
puts("PASS: seek requests and UI getters never take audio lock; latest seek consumed by audio; pause and late callback safe");return 0;}