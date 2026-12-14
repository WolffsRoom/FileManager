#include "audio_tags_menu.h"
#include "common.h"
#include "settings.h"
#include "text_input.h"
#include "notice_menu.h"
#include "core/music.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>
using namespace paf;
namespace {
const uint32_t fields[]={msg_tags_title,msg_tags_artist,msg_tags_album,msg_tags_genre,msg_tags_year,msg_tags_track,msg_tags_comment};
const uint32_t buttons[]={button_tags_title,button_tags_artist,button_tags_album,button_tags_genre,button_tags_year,button_tags_track,button_tags_comment};
paf::wstring Wide(const char*s){paf::wstring w;common::Utf8ToUtf16(s,&w);return w;}
const char *value(const FmAudioTags&t,int f,char number[16]){switch(f){case 0:return t.title;case 1:return t.artist;case 2:return t.album;case 3:return t.genre;case 4:if(t.year)snprintf(number,16,"%u",t.year);return number;case 5:if(t.track)snprintf(number,16,"%u",t.track);return number;default:return t.comment;}}
}
class AudioTagsMenu::SaveJob:public job::JobItem {
 AudioTagsMenu *menu;
public:
 SaveJob(AudioTagsMenu*m):job::JobItem("FM::AudioTags",NULL),menu(m){}
 int32_t Run(){menu->m_saveResult=fm_audio_tags_write(menu->m_path.c_str(),&menu->m_tags,&menu->m_cancel);return menu->m_saveResult;}
 void Finish(int32_t){DeferCall([](void*p){auto*m=static_cast<AudioTagsMenu*>(p);m->Saved(m->m_saveResult);},menu);}
};
void AudioTagsMenu::Open(ui::Widget*parent,const paf::string&path){
 if(musicIsOpen()&&!strcasecmp(musicCurrentPath(),path.c_str())){new NoticeMenu(parent,msg_edit_audio_tags,msg_tags_playing,msg_ok,0,NULL,NULL);return;}
 FmAudioTags tags={};if(fm_audio_tags_read(path.c_str(),&tags)!=FM_TAG_OK){new NoticeMenu(parent,msg_edit_audio_tags,msg_tags_read_error,msg_ok,0,NULL,NULL);return;}
 new AudioTagsMenu(parent,path,tags);
}
AudioTagsMenu::AudioTagsMenu(ui::Widget*parent,const paf::string&path,const FmAudioTags&tags):m_parent(parent),m_path(path),m_tags(tags){
 Plugin::PageOpenParam param;param.graphics_flag=0x80;param.overwrite_draw_priority=8;m_root=g_appPlugin->PageOpen(page_audio_tags,param);m_parent->SetActivate(false);
 theme::ApplyBackground(m_root->FindChild(plane_bg_page_audio_tags));m_root->FindChild(text_top)->SetString(g_appPlugin->GetString(msg_edit_audio_tags));
 const char*slash=strrchr(path.c_str(),'/');m_root->FindChild(text_filename_page_audio_tags)->SetString(Wide(slash?slash+1:path.c_str()));
 m_status=m_root->FindChild(text_status_page_audio_tags);m_status->SetString(L"");
 for(int i=0;i<7;i++)m_root->FindChild(buttons[i])->AddEventCallback(ui::Button::CB_BTN_DECIDE,[](int32_t,ui::Handler*h,ui::Event*,void*p){auto*m=static_cast<AudioTagsMenu*>(p);for(int i=0;i<7;i++)if(h==m->m_root->FindChild(buttons[i])){m->Edit(i);break;}},this);
 m_save=m_root->FindChild(button_save_page_audio_tags);m_save->SetString(g_appPlugin->GetString(msg_tags_save));m_save->AddEventCallback(ui::Button::CB_BTN_DECIDE,[](int32_t,ui::Handler*,ui::Event*,void*p){static_cast<AudioTagsMenu*>(p)->Save();},this);
 ui::Widget*cancel=m_root->FindChild(button_cancel_page_audio_tags);cancel->SetString(g_appPlugin->GetString(msg_cancel));cancel->SetKeycode(inputdevice::pad::Data::PAD_ESCAPE);cancel->AddEventCallback(ui::Button::CB_BTN_DECIDE,[](int32_t,ui::Handler*,ui::Event*,void*p){static_cast<AudioTagsMenu*>(p)->Close();},this);Refresh();m_root->FindChild(buttons[0])->SetFocusedState(true);
}
AudioTagsMenu::~AudioTagsMenu(){Plugin::PageCloseParam p;p.fade=true;p.fade_time_ms=180;g_appPlugin->PageClose(page_audio_tags,p);m_parent->SetActivate(true);}
void AudioTagsMenu::Refresh(){for(int i=0;i<7;i++){char number[16]={},preview[sizeof(m_tags.comment)];paf::wstring label=g_appPlugin->GetString(fields[i]);label+=L": ";const char*s=value(m_tags,i,number);snprintf(preview,sizeof(preview),"%s",s);for(char*p=preview;*p;p++)if(*p=='\n'||*p=='\r'||*p=='\t')*p=' ';label+=*s?Wide(preview):paf::wstring(g_appPlugin->GetString(msg_tags_empty));m_root->FindChild(buttons[i])->SetString(label);}}
void AudioTagsMenu::Edit(int f){if(m_saving||m_editing||m_closing)return;m_editing=true;m_field=f;
 DeferCall([](void*p){auto*m=static_cast<AudioTagsMenu*>(p);char number[16]={};new TextInput(m->m_root,g_appPlugin->GetString(fields[m->m_field]),Wide(value(m->m_tags,m->m_field,number)),NULL,m,true,
 [](const paf::wstring&w,bool accepted,void*p){auto*m=static_cast<AudioTagsMenu*>(p);m->m_editing=false;if(!accepted)return;paf::string s;common::Utf16ToUtf8(w,&s);bool valid=true;int f=m->m_field;
  if(f==4||f==5){for(size_t i=0;i<s.size();i++)if(s.c_str()[i]<'0'||s.c_str()[i]>'9')valid=false;unsigned long v=s.empty()?0:strtoul(s.c_str(),NULL,10);if(s.size()>6||v>(f==4?9999u:999999u))valid=false;if(valid){if(f==4)m->m_tags.year=v;else m->m_tags.track=v;}}
  else{char*out=f==0?m->m_tags.title:f==1?m->m_tags.artist:f==2?m->m_tags.album:f==3?m->m_tags.genre:m->m_tags.comment;size_t cap=f==3?sizeof(m->m_tags.genre):f==6?sizeof(m->m_tags.comment):sizeof(m->m_tags.title);valid=s.size()<cap;if(valid)memcpy(out,s.c_str(),s.size()+1);}
  if(!valid)new NoticeMenu(m->m_root,msg_edit_audio_tags,msg_tags_invalid,msg_ok,0,NULL,NULL);else {m->m_status->SetString(L"");m->Refresh();m->m_root->FindChild(buttons[m->m_field])->SetFocusedState(true);}
 });},this);
}
void AudioTagsMenu::Save(){if(m_saving||m_editing||m_closing)return;
 if(musicIsOpen()&&!strcasecmp(musicCurrentPath(),m_path.c_str())){new NoticeMenu(m_root,msg_edit_audio_tags,msg_tags_playing,msg_ok,0,NULL,NULL);return;}
 m_saving=true;m_cancel=0;m_save->SetActivate(false);m_status->SetString(g_appPlugin->GetString(msg_tags_saving));common::SharedPtr<job::JobItem>j(new SaveJob(this));g_jobQueue->Enqueue(j);
}
void AudioTagsMenu::Saved(int r){m_saving=false;m_save->SetActivate(true);m_status->SetString(g_appPlugin->GetString(r==0?msg_tags_saved:r==FM_TAG_CANCELLED?msg_tags_cancelled:msg_tags_save_error));if(r<0)new NoticeMenu(m_root,msg_edit_audio_tags,r==FM_TAG_CONFLICT?msg_tags_recovery:msg_tags_save_error,msg_ok,0,NULL,NULL);}
void AudioTagsMenu::Close(){if(m_editing||m_closing)return;if(m_saving){m_cancel=1;return;}m_closing=true;m_root->SetActivate(false);DeferDelete(this);}
