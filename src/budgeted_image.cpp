#include "budgeted_image.h"
#include "core/image_dimensions.h"
#include "core/memory_budget.h"
#include <stdlib.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
using namespace paf;
namespace {
bool Admit(const void *data,size_t size,uint64_t maximum){
    uint32_t w=0,h=0;uint64_t bytes=0;
    if(!fm_image_dimensions((const uint8_t *)data,size,&w,&h)||!fm_memory_rgba_bytes(w,h,&bytes))return false;
    if(bytes>maximum||!fm_memory_can_load(bytes+64*1024)){
        fm_proto_log("image-budget-rejected",bytes>0x7fffffff?0x7fffffff:(int)bytes);return false;
    }
    return true;
}
}
intrusive_ptr<graph::Surface> fmgraph::LoadImageBuffer(void *data,size_t size,unsigned long long maximum){
    if(!data||!Admit(data,size,maximum))return intrusive_ptr<graph::Surface>();
    int result=-1;auto file=MemFile::Open(data,size,&result);
    return result==0?graph::Surface::Load(gutil::GetDefaultSurfacePool(),(common::SharedPtr<File>&)file):intrusive_ptr<graph::Surface>();
}
intrusive_ptr<graph::Surface> fmgraph::LoadImage(const char *path,unsigned long long maximum){
    intrusive_ptr<graph::Surface> empty;
    SceUID fd=sceIoOpen(path,SCE_O_RDONLY,0);if(fd<0)return empty;
    SceOff size=sceIoLseek(fd,0,SCE_SEEK_END);sceIoLseek(fd,0,SCE_SEEK_SET);
    if(size<=0||size>24*1024*1024){sceIoClose(fd);return empty;}
    size_t prefix=size>65536?65536:(size_t)size;
    void *header=malloc(prefix);if(!header){sceIoClose(fd);return empty;}
    int read=sceIoRead(fd,header,prefix);sceIoClose(fd);
    bool allowed=read==(int)prefix&&Admit(header,prefix,maximum);free(header);
    if(!allowed)return empty;
    int result=-1;auto file=LocalFile::Open(path,SCE_O_RDONLY,0,&result);
    return result==0?graph::Surface::Load(gutil::GetDefaultSurfacePool(),(common::SharedPtr<File>&)file):empty;
}

intrusive_ptr<graph::Surface> fmgraph::LoadThumbnail(const char *path,unsigned width,unsigned height){
    intrusive_ptr<graph::Surface> result;
    if(!path||!width||!height||width>256||height>256)return result;
    SceUID fd=sceIoOpen(path,SCE_O_RDONLY,0);if(fd<0)return result;
    SceOff size=sceIoLseek(fd,0,SCE_SEEK_END);sceIoLseek(fd,0,SCE_SEEK_SET);
    uint8_t *header=(uint8_t*)malloc(65536);if(!header){sceIoClose(fd);return result;}
    int n=size>0&&size<=24*1024*1024?sceIoRead(fd,header,65536):-1;sceIoClose(fd);
    uint32_t w=0,h=0;uint64_t bytes=0;
    bool valid=n>0&&fm_image_dimensions(header,n,&w,&h)&&fm_memory_rgba_bytes(w,h,&bytes);free(header);
    // Bound temporary decode memory too, even if a decoder cannot downsample.
    if(!valid||bytes>8ull*1024*1024||!fm_memory_can_load((uint64_t)width*height*4+256*1024))return result;
    float scale=(float)width/w;if(h*scale>height)scale=(float)height/h;if(scale>1.0f)scale=1.0f;
    image::ImageExtent extent((int)(w*scale)>0?(int)(w*scale):1,(int)(h*scale)>0?(int)(h*scale):1);
    auto source=image::Image::Open(path,NULL,image::ImageFormat_None,0,0);
    if(!source.get())return result;
    if(!source->SetDecExtent(extent,image::ImageResizeType_BoxFilter)){
        source=source->Resize(extent,image::ImageResizeType_BoxFilter);if(!source.get())return result;
    }
    graph::Surface::LoadOption option;
    graph::Surface::DecodeImage(gutil::GetDefaultSurfacePool(),&option,result,source);
    return result;
}

#include "core/audio_tags.h"
intrusive_ptr<graph::Surface> fmgraph::LoadThumbnailBuffer(void *data,size_t size,unsigned width,unsigned height){
    intrusive_ptr<graph::Surface> result;uint32_t w=0,h=0;uint64_t bytes=0;
    if(!data||!width||!height||width>256||height>256||!fm_image_dimensions((uint8_t*)data,size,&w,&h)||!fm_memory_rgba_bytes(w,h,&bytes)||bytes>8ull*1024*1024||!fm_memory_can_load(bytes+256*1024))return result;
    float scale=(float)width/w;if(h*scale>height)scale=(float)height/h;if(scale>1)scale=1;
    auto source=image::Image::Open(data,size,NULL,image::ImageFormat_None);
    if(!source.get()||!source->SetDecExtent(image::ImageExtent((int)(w*scale)>0?(int)(w*scale):1,(int)(h*scale)>0?(int)(h*scale):1),image::ImageResizeType_BoxFilter))return result;
    graph::Surface::LoadOption option;graph::Surface::DecodeImage(gutil::GetDefaultSurfacePool(),&option,result,source);return result;
}
// A single small composite is used by both the miniature and the Genie bands.
// Image conversion provides linear RGBA; never assume the RCO texture layout.
intrusive_ptr<graph::Surface> fmgraph::VinylArtwork(const char *path){
    intrusive_ptr<graph::Surface> result;if(!fm_memory_can_load(2*1024*1024))return result;
    auto disk=image::Image::Open("app0:resource/ui/vinyl.png",NULL,image::ImageFormat_None,0,0);
    if(!disk.get())return result;
    auto rgba=disk->Resize(image::ImageExtent(384,384),image::ImageResizeType_BoxFilter);
    if(!rgba.get()||!rgba->Load(false)||rgba->GetMode()!=ImageMode_RGBA8888||rgba->GetOrder()!=ImageOrder_Linear)return result;
    void *front=NULL;uint32_t size=0;
    auto cover=image::Image::Open("app0:resource/ui/musical.png",NULL,image::ImageFormat_None,0,0);
    if(fm_audio_cover_read(path,&front,&size)==FM_TAG_OK){
        uint32_t w=0,h=0;uint64_t bytes=0;
        if(fm_image_dimensions((uint8_t*)front,size,&w,&h)&&fm_memory_rgba_bytes(w,h,&bytes)&&bytes<=4*1024*1024)
            cover=image::Image::Open(front,size,NULL,image::ImageFormat_None);
    }
    auto center=cover.get()?cover->Resize(image::ImageExtent(174,174),image::ImageResizeType_BoxFilter):common::SharedPtr<image::Image>();
    if(center.get()&&center->Load(false)&&center->GetMode()==ImageMode_RGBA8888&&center->GetOrder()==ImageOrder_Linear){
        auto a=rgba->ToBuffer(false),b=center->ToBuffer(false);size_t ap=rgba->GetMemPitch(),bp=center->GetMemPitch();
        if(a.buff&&b.buff&&ap>=384*4&&bp>=174*4&&a.size>=ap*384&&b.size>=bp*174)
            for(int y=0;y<174;++y)for(int x=0;x<174;++x){
                if((x-87)*(x-87)+(y-87)*(y-87)>87*87)continue;
                auto*d=(uint8_t*)a.buff+(y+105)*ap+(x+105)*4;auto*s=(uint8_t*)b.buff+y*bp+x*4;
                unsigned alpha=d[3],under=(s[3]*(255-alpha)+127)/255,total=alpha+under;
                for(int c=0;c<3;++c)d[c]=total?(d[c]*alpha+s[c]*under+total/2)/total:0;
                d[3]=total;
            }
    }
    // Drop decoders before freeing the borrowed embedded-image buffer.
    center.reset();cover.reset();free(front);
    auto pixels=rgba->ToBuffer(false);if(!pixels.buff)return result;
    result=new graph::Surface(gutil::GetDefaultSurfacePool(),384,384,ImageMode_RGBA8888,ImageOrder_Linear,1,1,false);
    if(result.get()&&result->Copy(0,pixels.buff,ImageOrder_Linear,rgba->GetMemPitch(),0)<0)result.clear();return result;
}

#include <psp2/display.h>
#include "core/ui_effects.h"
intrusive_ptr<graph::Surface> fmgraph::CaptureBlurredBackground(){
    intrusive_ptr<graph::Surface> result;
    SceDisplayFrameBuf frame={};frame.size=sizeof(frame);
    if(sceDisplayGetFrameBuf(&frame,SCE_DISPLAY_SETBUF_IMMEDIATE)<0||!frame.base||frame.pixelformat!=SCE_DISPLAY_PIXELFORMAT_A8B8G8R8||!frame.width||!frame.height||frame.width>1920||frame.height>1088||frame.pitch<frame.width||frame.pitch>4096)return result;
    const unsigned w=120,h=68;
    if(!fm_memory_can_load(128*1024))return result;
    uint8_t*pixels=(uint8_t*)malloc(w*h*4),*scratch=(uint8_t*)malloc(w*h*4);
    if(!pixels||!scratch){free(pixels);free(scratch);return result;}
    fm_blur_frame(pixels,scratch,(const uint8_t*)frame.base,frame.width,frame.height,frame.pitch,w,h);
    result=new graph::Surface(gutil::GetDefaultSurfacePool(),w,h,ImageMode_RGBA8888,ImageOrder_Linear,1,1,false);
    if(result.get()&&result->Copy(0,pixels,ImageOrder_Linear,w*4,0)<0)result.clear();
    free(pixels);free(scratch);return result;
}
