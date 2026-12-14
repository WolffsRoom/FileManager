#ifndef FM_AUDIO_TAGS_MENU_H
#define FM_AUDIO_TAGS_MENU_H
#include <sdk_compat.h>
#include <paf.h>
#include "core/audio_tags.h"
class AudioTagsMenu {
public:
 static void Open(paf::ui::Widget *parent,const paf::string &path);
 AudioTagsMenu(paf::ui::Widget *parent,const paf::string &path,const FmAudioTags &tags);
 ~AudioTagsMenu();
private:
 class SaveJob;
 void Edit(int field);void Refresh();void Save();void Close();void Saved(int result);
 paf::ui::Widget *m_parent,*m_status,*m_save;
 paf::ui::Scene *m_root;
 paf::string m_path;
 FmAudioTags m_tags;
 bool m_saving=false,m_editing=false,m_closing=false;
 int m_field=0,m_saveResult=0;
 volatile int m_cancel=0;
};
#endif
