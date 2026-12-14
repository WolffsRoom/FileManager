#include "core/audio_tags.h"
#include <mpeg/mpegfile.h>
#include <mpeg/id3v2/id3v2tag.h>
#include <mpeg/id3v2/frames/attachedpictureframe.h>
#include <cassert>
#include <fstream>
#include <string>
#include <cstdio>
#include <cstring>
#include <cstdlib>
static std::string bytes(const char*p){std::ifstream f(p,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});}
static std::string frames(const char*p){TagLib::MPEG::File f(p,false);return bytes(p).substr(f.firstFrameOffset());}
int main(int argc,char**argv){assert(argc==3);const char*song=argv[1],*cover=argv[2];
 FmAudioTags before={},after={};assert(!fm_audio_tags_read(song,&before));
 auto audio=frames(song),original=bytes(song);volatile int cancel=1;
 assert(fm_audio_cover_write(song,cover,&cancel)==FM_TAG_CANCELLED);assert(bytes(song)==original);
 cancel=0;assert(fm_audio_cover_write(song,"missing.png",&cancel)<0);assert(bytes(song)==original);
 assert(fm_audio_cover_write(song,"/src/assets/pic0.png",&cancel)==FM_TAG_INVALID);assert(bytes(song)==original);
 std::string bak=std::string(song)+".fm-tags.bak";{std::ofstream f(bak);f<<"keep";}assert(fm_audio_cover_write(song,cover,&cancel)==FM_TAG_CONFLICT);assert(bytes(song)==original);remove(bak.c_str());
 assert(!fm_audio_cover_write(song,cover,&cancel));assert(!fm_audio_tags_read(song,&after));assert(!memcmp(&before,&after,sizeof(before)));assert(frames(song)==audio);
 {void *picture=NULL;uint32_t n=0;assert(!fm_audio_cover_read(song,&picture,&n));assert(std::string((const char*)picture,n)==bytes(cover));free(picture);}
 {TagLib::MPEG::File f(song,false);unsigned fronts=0;for(auto frame:f.ID3v2Tag()->frameList("APIC")){auto*p=dynamic_cast<TagLib::ID3v2::AttachedPictureFrame*>(frame);if(p&&p->type()==TagLib::ID3v2::AttachedPictureFrame::FrontCover){++fronts;assert(std::string(p->picture().data(),p->picture().size())==bytes(cover));}}assert(fronts==1);}
 assert(!fm_audio_cover_write(song,cover,&cancel));
 {TagLib::MPEG::File f(song,false);unsigned fronts=0;for(auto frame:f.ID3v2Tag()->frameList("APIC")){auto*p=dynamic_cast<TagLib::ID3v2::AttachedPictureFrame*>(frame);if(p&&p->type()==TagLib::ID3v2::AttachedPictureFrame::FrontCover)++fronts;}assert(fronts==1);}
 puts("PASS album cover: cancellation, preservation of tags/audio, bytes verified, no duplicate cover");
}
