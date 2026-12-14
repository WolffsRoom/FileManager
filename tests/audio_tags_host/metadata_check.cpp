#include "core/audio_tags.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <fstream>
static std::string bytes(const char*p){std::ifstream f(p,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});}
int main(int argc,char**argv){assert(argc==2);const char*path=argv[1];assert(fm_audio_tags_supported(path));assert(!fm_audio_tags_supported("bad.zip"));FmAudioTags tags={};assert(fm_audio_tags_read(path,&tags)==0);if(strstr(path,"sample.wav"))assert(!strcmp(tags.title,"Original"));
 snprintf(tags.title,sizeof(tags.title),"Canção 日本語");snprintf(tags.artist,sizeof(tags.artist),"Artista ç");snprintf(tags.album,sizeof(tags.album),"Álbum");snprintf(tags.genre,sizeof(tags.genre),"Rock / Ação");snprintf(tags.comment,sizeof(tags.comment),"Comentário\nsegunda linha");tags.year=2026;tags.track=4;
 std::string original=bytes(path);volatile int cancel=1;assert(fm_audio_tags_write(path,&tags,&cancel)==FM_TAG_CANCELLED);assert(bytes(path)==original);cancel=0;
 std::string bak=std::string(path)+".fm-tags.bak",tmp=std::string(path)+".fm-tags.tmp";{std::ofstream f(bak);f<<"existing backup";}assert(fm_audio_tags_write(path,&tags,&cancel)==FM_TAG_CONFLICT);assert(bytes(path)==original);assert(bytes(bak.c_str())=="existing backup");remove(bak.c_str());
 {std::ofstream f(tmp);f<<"existing temp";}assert(fm_audio_tags_write(path,&tags,&cancel)==FM_TAG_CONFLICT);assert(bytes(path)==original);remove(tmp.c_str());
 int r=fm_audio_tags_write(path,&tags,&cancel);if(r)fprintf(stderr,"write returned %d: %s\n",r,path);assert(r==0);FmAudioTags check={};assert(fm_audio_tags_read(path,&check)==0);assert(!strcmp(check.title,tags.title)&&!strcmp(check.artist,tags.artist)&&!strcmp(check.album,tags.album)&&!strcmp(check.genre,tags.genre)&&!strcmp(check.comment,tags.comment)&&check.year==2026&&check.track==4);
 tags.year=10000;original=bytes(path);assert(fm_audio_tags_write(path,&tags,&cancel)==FM_TAG_INVALID);assert(bytes(path)==original);
 tags={};assert(fm_audio_tags_write(path,&tags,&cancel)==0);assert(fm_audio_tags_read(path,&check)==0);assert(!check.title[0]&&!check.artist[0]&&!check.album[0]&&!check.genre[0]&&!check.comment[0]&&!check.year&&!check.track);
 assert(!std::ifstream(tmp)&&!std::ifstream(bak));printf("PASS: %s Unicode, seven fields, clearing, cancellation, recovery conflicts, invalid input and temporary cleanup\n",path);
}
