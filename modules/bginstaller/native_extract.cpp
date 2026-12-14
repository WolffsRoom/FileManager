#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include "liveareaplus/metrics.h"
#include <string.h>
#include "native_extract.h"
#include "native_queue.h"
#include "native_progress.h"
#include "core/background_zip.h"
extern "C" void *sce_paf_malloc(size_t);
extern "C" void sce_paf_free(void *);
struct ZipFiles { SceUID input, output; const char *stage; char path[1024]; uint64_t written,total; bool local,residentCopy; LpReadCursor cursor; LpDirCache directories; };
static int64_t seek_input(void *user, uint64_t offset) {
    ZipFiles *files=(ZipFiles *)user;
    return sceIoLseek(files->input,offset,SCE_SEEK_SET);
}
static int read_input(void *user, void *data, size_t size) {
    return sceIoRead(((ZipFiles *)user)->input,data,size);
}
static int read_at(void *user, uint64_t offset, void *data, size_t size) {
    ZipFiles *files=(ZipFiles *)user;
    LpReadOps ops={files,seek_input,read_input};
    return lp_read_at(&files->cursor,&ops,offset,data,size)==LP_OK?0:(int)0x80010005;
}
static int make_directory(void *,const char *path) {
    int result=sceIoMkdir(path,0777);
    return result>=0 || (uint32_t)result==0x80010011u?0:result;
}
static int begin(void *user, const char *name, uint64_t) {
    if(((ZipFiles*)user)->local && fm_native_progress_cancelled())return (int)0x80010004;
    // These files were validated, normalized and signed before registration.
    if(fm_zip_prepared_metadata(name))return 0;
    unsigned depth=0;
    for(const char *p=name;*p;++p)if(*p=='/' && ++depth>=64)return (int)0x80010016;
    ZipFiles *files=(ZipFiles *)user;
    int n=sceClibSnprintf(files->path,sizeof(files->path),"%s/%s",files->stage,name);
    if(n<0 || n>=(int)sizeof(files->path))return (int)0x80010016;
    for(char *p=files->path+strlen(files->stage)+1;*p;++p)if(*p=='/') {
        *p=0;int result=lp_ensure_directory(&files->directories,files->path,make_directory,nullptr);*p='/';
        if(result<0)return result;
    }
    files->output=sceIoOpen(files->path,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_EXCL,0666);
    return files->output<0?files->output:1;
}
static int write_data(void *user,const void *buffer,size_t size) {
    ZipFiles *files=(ZipFiles *)user;size_t offset=0;
    if(files->local&&fm_native_progress_cancelled())return (int)0x80010004;
    while(offset<size) {
        int n=sceIoWrite(files->output,(const char *)buffer+offset,size-offset);
        if(n<=0)return n<0?n:(int)0x80010005;
        offset+=n;
    }
    const uint64_t before=files->written;
    files->written+=size;
    if((before>>20)!=(files->written>>20)){
        if(files->local){float percent=files->total?(float)((double)files->written*100.0/files->total):0;if(files->residentCopy)percent=40.0f+percent*0.6f;fm_native_progress_update(percent,"Preparando instalação...");}
        sceKernelDelayThread(1000);
    }
    return 0;
}
static int end(void *user,int ok) {
    ZipFiles *files=(ZipFiles *)user;int result=sceIoClose(files->output);files->output=-1;
    if(!ok)sceIoRemove(files->path);
    return result;
}
static int extract_vpk_path(const char *source,const FmInstallJob *job,const char *stage,bool local) {
    SceIoStat stat={};int result=sceIoGetstat(source,&stat);
    if(result<0)return result;
    if((uint64_t)stat.st_size!=job->source_size)return (int)0x80010016;
    ZipFiles files={};files.input=sceIoOpen(source,SCE_O_RDONLY,0);files.output=-1;files.stage=stage;files.local=local;files.residentCopy=job->task_id==-3;
    if(local){char info[192];fm_queue_path(info,sizeof(info),job->token,"unpacked");SceUID meta=sceIoOpen(info,SCE_O_RDONLY,0);if(meta>=0){if(sceIoRead(meta,&files.total,8)!=8)files.total=0;sceIoClose(meta);}}
    if(files.input<0)return files.input;
    FmZipIo io={&files,job->source_size,read_at,begin,write_data,end,sce_paf_malloc,sce_paf_free};
    const uint64_t started=sceKernelGetProcessTimeWide();
    result=fm_zip_extract(&io,job->sfo_crc32);
    fm_install_trace("extract-active-ms",(int)((sceKernelGetProcessTimeWide()-started)/1000));
    fm_install_trace("extract-read-calls",(int)files.cursor.reads);
    fm_install_trace("extract-seek-calls",(int)files.cursor.seeks);
    fm_install_trace("extract-mkdir-calls",(int)files.directories.operations);
    fm_install_trace("extract-mkdir-cache-hits",(int)files.directories.hits);
    if(files.output>=0)end(&files,0);
    sceIoClose(files.input);
    return result;
}
int fm_extract_native_vpk(uint32_t id,const FmInstallJob *job,const char *stage) {
    char source[128];sceClibSnprintf(source,sizeof(source),"ux0:bgdl/t/%08x/fm-%08x.vpk",(unsigned)id,(unsigned)job->token);
    return extract_vpk_path(source,job,stage,false);
}
int fm_extract_local_vpk(const FmInstallJob *job,const char *stage) {
    char source[192];fm_queue_path(source,sizeof(source),job->token,"source.vpk");
    return extract_vpk_path(source,job,stage,true);
}
