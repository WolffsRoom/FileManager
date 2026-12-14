// GPL-3.0-or-later. C ABI boundary: TagLib uses the SDK's 32-bit wchar_t;
// ScePaf UI code uses 16-bit wchar_t. Never expose STL types across this boundary.
#include "audio_tags.h"
#include <mpeg/mpegfile.h>
#include <mpeg/id3v2/id3v2header.h>
#include <mpeg/id3v1/id3v1tag.h>
#include <mpeg/id3v2/id3v2tag.h>
#include <mpeg/id3v2/frames/attachedpictureframe.h>
#include "image_dimensions.h"
#include <ogg/vorbis/vorbisfile.h>
#include <ogg/opus/opusfile.h>
#include <riff/wav/wavfile.h>
#include <flac/flacfile.h>
#include <mp4/mp4file.h>
#include <mp4/mp4tag.h>
#include <mp4/mp4coverart.h>
#include <flac/flacpicture.h>
#include <ogg/xiphcomment.h>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <cstdlib>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <memory>
#ifdef FM_TAGS_VITA
#include <psp2/io/fcntl.h>
extern "C" void fm_proto_log(const char*,int);
#endif
namespace {
enum Kind { None,MP3,Vorbis,Opus,Wave,Flac,MP4 };
Kind kind(const char *p){const char*d=p?strrchr(p,'.'):NULL;if(!d)return None;
 if(!strcasecmp(d,".mp3"))return MP3;if(!strcasecmp(d,".ogg"))return Vorbis;
 if(!strcasecmp(d,".opus"))return Opus;if(!strcasecmp(d,".at9")||!strcasecmp(d,".wav"))return Wave;
 if(!strcasecmp(d,".flac"))return Flac;if(!strcasecmp(d,".m4a"))return MP4;return None;}
std::unique_ptr<TagLib::File> openTag(const char *path,Kind k){
 switch(k){case MP3:return std::unique_ptr<TagLib::File>(new TagLib::MPEG::File(path,false));
 case Vorbis:return std::unique_ptr<TagLib::File>(new TagLib::Ogg::Vorbis::File(path,false));
 case Opus:return std::unique_ptr<TagLib::File>(new TagLib::Ogg::Opus::File(path,false));
 case Wave:return std::unique_ptr<TagLib::File>(new TagLib::RIFF::WAV::File(path,false));
 case Flac:return std::unique_ptr<TagLib::File>(new TagLib::FLAC::File(path,false));
 case MP4:return std::unique_ptr<TagLib::File>(new TagLib::MP4::File(path,false));default:return {};}
}
bool text(char *out,size_t cap,const TagLib::String&s){std::string utf8=s.to8Bit(true);if(utf8.size()>=cap)return false;snprintf(out,cap,"%s",utf8.c_str());return true;}
bool validText(const char*s,size_t cap){const char*end=(const char*)memchr(s,0,cap);if(!end)return false;
 for(const unsigned char*p=(const unsigned char*)s;p<(const unsigned char*)end;p++)if(*p<32&&*p!='\n'&&*p!='\t')return false;return true;}
bool valid(const FmAudioTags&t){return validText(t.title,sizeof(t.title))&&validText(t.artist,sizeof(t.artist))&&validText(t.album,sizeof(t.album))&&validText(t.genre,sizeof(t.genre))&&validText(t.comment,sizeof(t.comment))&&t.year<=9999&&t.track<=999999;}
int readTag(const char*path,Kind k,FmAudioTags*t){auto f=openTag(path,k);if(!f||!f->isValid()||!f->tag())return FM_TAG_INVALID;
 memset(t,0,sizeof(*t));const TagLib::Tag*tag=f->tag();
 if(k==Wave){auto*w=static_cast<TagLib::RIFF::WAV::File*>(f.get());if(!w->hasID3v2Tag()&&w->hasInfoTag())tag=w->InfoTag();}
 if(!text(t->title,sizeof(t->title),tag->title())||!text(t->artist,sizeof(t->artist),tag->artist())||!text(t->album,sizeof(t->album),tag->album())||!text(t->genre,sizeof(t->genre),tag->genre())||!text(t->comment,sizeof(t->comment),tag->comment()))return FM_TAG_INVALID;t->year=tag->year();t->track=tag->track();return FM_TAG_OK;}
void setFields(TagLib::Tag*tag,const FmAudioTags&t){tag->setTitle(TagLib::String(t.title,TagLib::String::UTF8));tag->setArtist(TagLib::String(t.artist,TagLib::String::UTF8));tag->setAlbum(TagLib::String(t.album,TagLib::String::UTF8));tag->setGenre(TagLib::String(t.genre,TagLib::String::UTF8));tag->setComment(TagLib::String(t.comment,TagLib::String::UTF8));tag->setYear(t.year);tag->setTrack(t.track);}
int saveTag(const char*path,Kind k,const FmAudioTags&t,const TagLib::ByteVector*cover=NULL,const char*mime=NULL){auto f=openTag(path,k);if(!f||!f->isValid()||!f->tag()||f->readOnly())return FM_TAG_INVALID;
 if(cover){
  if(k!=MP3)return FM_TAG_UNSUPPORTED;
  auto*tag=static_cast<TagLib::MPEG::File*>(f.get())->ID3v2Tag(true);
  auto pictures=tag->frameList("APIC");
  TagLib::List<TagLib::ID3v2::Frame*> otherPictures;
  for(auto frame:pictures){auto*p=dynamic_cast<TagLib::ID3v2::AttachedPictureFrame*>(frame);if(p&&p->type()==TagLib::ID3v2::AttachedPictureFrame::FrontCover)tag->removeFrame(p,true);else {tag->removeFrame(frame,false);otherPictures.append(frame);}}
  auto*picture=new TagLib::ID3v2::AttachedPictureFrame;
  picture->setType(TagLib::ID3v2::AttachedPictureFrame::FrontCover);picture->setMimeType(mime);picture->setPicture(*cover);tag->addFrame(picture);
  for(auto frame:otherPictures)tag->addFrame(frame);
 }
 setFields(f->tag(),t);
 if(k==Wave)setFields(static_cast<TagLib::RIFF::WAV::File*>(f.get())->InfoTag(),t);
 bool ok;
 if(k==MP3){auto*m=static_cast<TagLib::MPEG::File*>(f.get());auto*id3=m->ID3v2Tag(false);const auto version=m->hasID3v2Tag()&&id3&&id3->header()->majorVersion()>=4?TagLib::ID3v2::v4:TagLib::ID3v2::v3;ok=m->save(TagLib::MPEG::File::AllTags,TagLib::File::StripNone,version,TagLib::File::DoNotDuplicate);}
 else ok=f->save();return ok?FM_TAG_OK:FM_TAG_IO;}
bool same(const FmAudioTags&a,const FmAudioTags&b){return !strcmp(a.title,b.title)&&!strcmp(a.artist,b.artist)&&!strcmp(a.album,b.album)&&!strcmp(a.genre,b.genre)&&!strcmp(a.comment,b.comment)&&a.year==b.year&&a.track==b.track;}
int syncPath(const char*path){
#ifdef FM_TAGS_VITA
 const char*colon=strchr(path,':');if(!colon||colon-path>7)return -1;char device[9]={};memcpy(device,path,colon-path+1);return sceIoSync(device,0);
#else
 int fd=open(path,O_RDONLY);if(fd<0)return -1;int r=fsync(fd);close(fd);return r;
#endif
}
void tagLog(const char*stage,int value){
#ifdef FM_TAGS_VITA
 fm_proto_log(stage,value);
#endif
}
/* Render ID3 in memory, then copy the audio once. Never let TagLib shift a
 * growing APIC through the same file on the Vita's stdio implementation. */
int renderMP3(const char*path,const FmAudioTags&t,const TagLib::ByteVector*cover,const char*mime,TagLib::ByteVector&header,TagLib::ByteVector&tail,uint64_t&skip,uint64_t length){
 unsigned char h[10]={};FILE*in=fopen(path,"rb");if(!in)return FM_TAG_IO;
 size_t n=fread(h,1,sizeof(h),in);fclose(in);skip=0;
 if(n>=3&&!memcmp(h,"ID3",3)){
  if(n!=10||h[3]<2||h[3]>4||((h[6]|h[7]|h[8]|h[9])&128))return FM_TAG_INVALID;
  skip=10+((uint64_t)h[6]<<21)+((uint64_t)h[7]<<14)+((uint64_t)h[8]<<7)+h[9];
  if(h[3]==4&&(h[5]&16))skip+=10;
  if(skip>length)return FM_TAG_INVALID;
 }
 TagLib::MPEG::File f(path,false);if(!f.isValid())return FM_TAG_INVALID;
 auto*tag=f.ID3v2Tag(true);setFields(tag,t);
 if(cover){
  auto frames=tag->frameList("APIC");for(auto frame:frames){auto*p=dynamic_cast<TagLib::ID3v2::AttachedPictureFrame*>(frame);if(p&&p->type()==TagLib::ID3v2::AttachedPictureFrame::FrontCover)tag->removeFrame(p,true);}
  auto*p=new TagLib::ID3v2::AttachedPictureFrame;p->setType(TagLib::ID3v2::AttachedPictureFrame::FrontCover);p->setMimeType(mime);p->setPicture(*cover);tag->addFrame(p);
 }
 if(f.hasID3v1Tag()){
  auto*legacy=f.ID3v1Tag(false);setFields(legacy,t);tail=legacy->render();
  if(tail.size()!=128||skip+tail.size()>length)return FM_TAG_INVALID;
 }
 header=tag->render(h[3]==4?TagLib::ID3v2::v4:TagLib::ID3v2::v3);
 return header.size()>=10?FM_TAG_OK:FM_TAG_INVALID;
}
bool changed(const struct stat&a,const struct stat&b){return a.st_size!=b.st_size||a.st_mtime!=b.st_mtime;}
int writeTags(const char*path,const FmAudioTags&t,volatile int*cancel,const TagLib::ByteVector*cover=NULL,const char*mime=NULL,FmAudioProgress progress=NULL,void*userdata=NULL){
 Kind k=kind(path);if(k==None)return FM_TAG_UNSUPPORTED;if(!valid(t)||strlen(path)>990)return FM_TAG_INVALID;
 char tmp[1024],bak[1024];snprintf(tmp,sizeof(tmp),"%s.fm-tags.tmp",path);snprintf(bak,sizeof(bak),"%s.fm-tags.bak",path);
 struct stat before,after,unused;if(stat(path,&before)<0||!S_ISREG(before.st_mode))return FM_TAG_IO;
 if(stat(bak,&unused)==0||stat(tmp,&unused)==0)return FM_TAG_CONFLICT;
 if(cancel&&*cancel)return FM_TAG_CANCELLED;
 tagLog("tags-render-start",(int)before.st_size);
 TagLib::ByteVector rendered,tail;uint64_t skip=0;int result=FM_TAG_OK;
 if(k==MP3){result=renderMP3(path,t,cover,mime,rendered,tail,skip,before.st_size);if(result)return result;}
 if(cancel&&*cancel)return FM_TAG_CANCELLED;
 tagLog("tags-copy-start",(int)skip);
 std::unique_ptr<unsigned char[]>buffer(new unsigned char[64*1024]);
 int out=open(tmp,O_WRONLY|O_CREAT|O_EXCL,0666);if(out<0)return errno==ENOSPC?FM_TAG_NOSPACE:FM_TAG_IO;
 FILE*input=fopen(path,"rb");if(!input){close(out);unlink(tmp);return FM_TAG_IO;}
 auto writeAll=[&](const char*data,size_t n){for(size_t at=0;at<n;){ssize_t w=write(out,data+at,n-at);if(w<=0)return errno==ENOSPC?FM_TAG_NOSPACE:FM_TAG_IO;at+=w;}return FM_TAG_OK;};
 if(k==MP3){result=writeAll(rendered.data(),rendered.size());if(!result&&fseeko(input,(off_t)skip,SEEK_SET))result=FM_TAG_IO;}
 uint64_t copied=0,total=(uint64_t)before.st_size-skip-tail.size();
 while(!result&&copied<total){
  if(cancel&&*cancel){result=FM_TAG_CANCELLED;break;}
  size_t wanted=total-copied>64*1024?64*1024:(size_t)(total-copied);
  size_t n=fread(buffer.get(),1,wanted,input);if(n!=wanted){result=FM_TAG_IO;break;}
  result=writeAll((const char*)buffer.get(),n);if(result)break;copied+=n;
  if(progress)progress(copied,total,userdata);
 }
 if(!result&&!tail.isEmpty())result=writeAll(tail.data(),tail.size());
 fclose(input);if(close(out)<0&&!result)result=FM_TAG_IO;
 tagLog("tags-copy-result",result);
 if(!result){try{if(k!=MP3)result=saveTag(tmp,k,t,cover,mime);tagLog("tags-verify",result);if(!result){FmAudioTags check={};result=readTag(tmp,k,&check);if(!result&&!same(t,check))result=FM_TAG_INVALID;}
  if(!result&&cover){TagLib::MPEG::File f(tmp,false);bool found=false;if(f.isValid()&&f.ID3v2Tag()){for(auto frame:f.ID3v2Tag()->frameList("APIC")){auto*p=dynamic_cast<TagLib::ID3v2::AttachedPictureFrame*>(frame);if(p&&p->type()==TagLib::ID3v2::AttachedPictureFrame::FrontCover&&p->picture()==*cover)found=true;}}if(!found)result=FM_TAG_INVALID;}
 }catch(...){result=FM_TAG_INVALID;}}
 if(!result&&cancel&&*cancel)result=FM_TAG_CANCELLED;
 if(!result&&(stat(path,&after)<0||changed(before,after)))result=FM_TAG_CONFLICT;
 if(!result&&syncPath(tmp)<0)result=FM_TAG_IO;
 if(result){unlink(tmp);return result;}
 tagLog("tags-commit",0);
 if(rename(path,bak)<0){unlink(tmp);return FM_TAG_IO;}
 if(rename(tmp,path)<0){bool restored=rename(bak,path)==0;unlink(tmp);return restored?FM_TAG_IO:FM_TAG_CONFLICT;}
 if(syncPath(path)<0){/* Keep the original backup available for recovery. */return FM_TAG_CONFLICT;}
 return unlink(bak)==0?FM_TAG_OK:FM_TAG_CONFLICT;
}
}
extern "C" int fm_audio_tags_supported(const char*path){return kind(path)!=None;}
extern "C" int fm_audio_tags_read(const char*path,FmAudioTags*t){if(!path||!t)return FM_TAG_INVALID;try{return readTag(path,kind(path),t);}catch(...){return FM_TAG_INVALID;}}
extern "C" int fm_audio_tags_write(const char*path,const FmAudioTags*t,volatile int*cancel){if(!path||!t)return FM_TAG_INVALID;try{return writeTags(path,*t,cancel);}catch(...){return FM_TAG_IO;}}
extern "C" int fm_audio_cover_write(const char*path,const char*image,volatile int*cancel){return fm_audio_cover_write_progress(path,image,cancel,NULL,NULL);}
extern "C" int fm_audio_cover_write_progress(const char*path,const char*image,volatile int*cancel,FmAudioProgress progress,void*userdata){
 if(!path||!image||kind(path)!=MP3)return FM_TAG_UNSUPPORTED;
 if(cancel&&*cancel)return FM_TAG_CANCELLED;
 try{
  struct stat st={};if(stat(image,&st)<0)return FM_TAG_IO;
  if(!S_ISREG(st.st_mode)||st.st_size<=0||st.st_size>4*1024*1024)return FM_TAG_INVALID;
  TagLib::ByteVector data((unsigned int)st.st_size);FILE*in=fopen(image,"rb");if(!in)return FM_TAG_IO;
  bool ok=fread(data.data(),1,data.size(),in)==data.size();fclose(in);if(!ok)return FM_TAG_IO;
  uint32_t w=0,h=0;if(!fm_image_dimensions((const uint8_t*)data.data(),data.size(),&w,&h)||w!=h)return FM_TAG_INVALID;
  const unsigned char*p=(const unsigned char*)data.data();const char*mime=p[0]==137?"image/png":p[0]==255?"image/jpeg":p[0]=='G'?"image/gif":"image/bmp";
  FmAudioTags tags={};int r=readTag(path,MP3,&tags);return r?r:writeTags(path,tags,cancel,&data,mime,progress,userdata);
 }catch(...){return FM_TAG_IO;}
}
extern "C" int fm_audio_cover_read(const char*path,void**data,uint32_t*size){
 if(!path||!data||!size)return FM_TAG_INVALID;*data=NULL;*size=0;
 try{
  Kind k=kind(path);auto f=openTag(path,k);if(!f)return FM_TAG_UNSUPPORTED;if(!f->isValid())return FM_TAG_INVALID;
  TagLib::ByteVector picture;
  if(k==MP3){auto*tag=static_cast<TagLib::MPEG::File*>(f.get())->ID3v2Tag();if(tag){
   TagLib::ID3v2::AttachedPictureFrame*chosen=NULL;
   for(auto frame:tag->frameList("APIC")){auto*p=dynamic_cast<TagLib::ID3v2::AttachedPictureFrame*>(frame);if(!p)continue;if(!chosen)chosen=p;if(p->type()==TagLib::ID3v2::AttachedPictureFrame::FrontCover){chosen=p;break;}}
   if(chosen)picture=chosen->picture();
  }}else if(k==Vorbis||k==Opus||k==Flac){
   TagLib::List<TagLib::FLAC::Picture*> pictures;
   if(k==Vorbis)pictures=static_cast<TagLib::Ogg::Vorbis::File*>(f.get())->tag()->pictureList();
   else if(k==Opus)pictures=static_cast<TagLib::Ogg::Opus::File*>(f.get())->tag()->pictureList();
   else pictures=static_cast<TagLib::FLAC::File*>(f.get())->pictureList();
   TagLib::FLAC::Picture*chosen=NULL;for(auto*p:pictures){if(!chosen)chosen=p;if(p->type()==TagLib::FLAC::Picture::FrontCover){chosen=p;break;}}if(chosen)picture=chosen->data();
  }else if(k==MP4){auto*tag=static_cast<TagLib::MP4::File*>(f.get())->tag();if(tag&&tag->contains("covr")){auto covers=tag->item("covr").toCoverArtList();if(!covers.isEmpty())picture=covers.front().data();}}
  if(picture.isEmpty()||picture.size()>4*1024*1024)return FM_TAG_INVALID;
  uint32_t w=0,h=0;if(!fm_image_dimensions((const uint8_t*)picture.data(),picture.size(),&w,&h))return FM_TAG_INVALID;
  *data=malloc(picture.size());if(!*data)return FM_TAG_IO;memcpy(*data,picture.data(),picture.size());*size=picture.size();return FM_TAG_OK;
 }catch(...){return FM_TAG_IO;}
}
