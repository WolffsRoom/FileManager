#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/threadmgr.h>
#include <string.h>
#include "native_extract.h"
#include "native_queue.h"
#include "core/background_zip.h"
extern "C" void *sce_paf_malloc(size_t);
extern "C" void sce_paf_free(void *);
struct ZipFiles { SceUID input, output; const char *stage; char path[1024]; uint64_t written; };
static int read_at(void *user, uint64_t offset, void *data, size_t size) {
    ZipFiles *files=(ZipFiles *)user;
    int64_t seek=sceIoLseek(files->input,offset,SCE_SEEK_SET);
    if(seek<0)return (int)seek;
    size_t read=0;
    while(read<size) {
        int n=sceIoRead(files->input,(char *)data+read,size-read);
        if(n<=0)return n<0?n:(int)0x80010016;
        read+=n;
    }
    return 0;
}
static int begin(void *user, const char *name, uint64_t) {
    // These files were validated, normalized and signed before registration.
    if(fm_zip_prepared_metadata(name))return 0;
    ZipFiles *files=(ZipFiles *)user;
    int n=sceClibSnprintf(files->path,sizeof(files->path),"%s/%s",files->stage,name);
    if(n<0 || n>=(int)sizeof(files->path))return (int)0x80010016;
    for(char *p=files->path+strlen(files->stage)+1;*p;++p)if(*p=='/') {
        *p=0;int result=sceIoMkdir(files->path,0777);*p='/';
        if(result<0 && (uint32_t)result!=0x80010011u)return result;
    }
    files->output=sceIoOpen(files->path,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);
    return files->output<0?files->output:1;
}
static int write_data(void *user,const void *buffer,size_t size) {
    ZipFiles *files=(ZipFiles *)user;size_t offset=0;
    while(offset<size) {
        int n=sceIoWrite(files->output,(const char *)buffer+offset,size-offset);
        if(n<=0)return n<0?n:(int)0x80010005;
        offset+=n;
    }
    const uint64_t before=files->written;
    files->written+=size;
    if((before>>20)!=(files->written>>20))sceKernelDelayThread(1000);
    return 0;
}
static int end(void *user,int ok) {
    ZipFiles *files=(ZipFiles *)user;int result=sceIoClose(files->output);files->output=-1;
    if(!ok)sceIoRemove(files->path);
    return result;
}
int fm_extract_native_vpk(uint32_t id,const FmInstallJob *job,const char *stage) {
    char source[128];
    sceClibSnprintf(source,sizeof(source),"ux0:bgdl/t/%08x/fm-%08x.vpk",(unsigned)id,(unsigned)job->token);
    SceIoStat stat={};int result=sceIoGetstat(source,&stat);
    if(result<0)return result;
    if((uint64_t)stat.st_size!=job->source_size)return (int)0x80010016;
    ZipFiles files={sceIoOpen(source,SCE_O_RDONLY,0),-1,stage,{0},0};
    if(files.input<0)return files.input;
    FmZipIo io={&files,job->source_size,read_at,begin,write_data,end,sce_paf_malloc,sce_paf_free};
    result=fm_zip_extract(&io,job->sfo_crc32);
    if(files.output>=0)end(&files,0);
    sceIoClose(files.input);
    return result;
}
