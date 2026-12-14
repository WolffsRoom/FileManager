#include <vector>
#include <string>
#include <cassert>
#include <cstdio>
enum {Action_Settings,Action_Connections,Action_NewFolder,Action_Sort,Action_ExtractArchiveMembers,Action_Copy,Action_Move,Action_Delete,Action_Rename,Action_Info,Action_RemoveShortcut,Action_AddShortcut,Action_CompressZip,Action_InstallMarked,Action_InstallQueue,Action_InstallFolder,Action_Extract,Action_ExportMedia,Action_RefreshLiveArea,Action_Ftp,Action_Qr,Action_QuickBack,Action_BrowseArchive,Action_Paste};
enum {Options_Main,Options_Files,Options_Tools,Options_Connections};
namespace fs {enum {Kind_Vpk=1};}
struct Entry{int kind=0;bool isShortcut=false;std::string target;};struct Page{std::string path;};
static std::vector<int> m_clipboard; static bool m_operationRunning=false;
static std::vector<int>m_optionActions;static Page current;static Page*page=&current;
static bool IsArchive(Entry*);static bool IsExportableMedia(Entry*);
static void build(int group,bool inArchive,bool atRoot,bool singleTarget,Entry*target,bool special,bool appFolder,bool anyMarked,int markedVpks){m_optionActions.clear();
/* POLICY */
}
static bool IsArchive(Entry*e){return e->kind==fs::Kind_Vpk;}static bool IsExportableMedia(Entry*){return false;}
int main(){Entry e;
build(Options_Main,false,false,true,&e,false,false,false,0);assert(m_optionActions.size()==4&&m_optionActions[0]==Action_NewFolder&&m_optionActions[1]==Action_Connections&&m_optionActions[2]==Action_Sort&&m_optionActions[3]==Action_Settings);
build(Options_Files,false,false,true,&e,false,false,false,0);assert(m_optionActions.size()==7&&m_optionActions[0]==Action_Copy&&m_optionActions[3]==Action_Rename&&m_optionActions[5]==Action_CompressZip&&m_optionActions.back()==Action_Info);
build(Options_Files,false,false,false,&e,false,false,true,2);assert(m_optionActions.size()==5&&m_optionActions.back()==Action_InstallQueue);
build(Options_Main,false,true,false,nullptr,false,false,false,0);assert(m_optionActions.size()==3);
e.kind=fs::Kind_Vpk;build(Options_Files,false,false,true,&e,false,false,false,0);const std::vector<int> expected={Action_InstallMarked,Action_BrowseArchive,Action_Extract,Action_CompressZip,Action_Copy,Action_Move,Action_Delete,Action_Rename,Action_Info};assert(m_optionActions==expected);for(int a:m_optionActions)assert(a!=Action_AddShortcut);
m_clipboard.push_back(1);
build(Options_Main,false,false,true,&e,false,false,false,0);assert(m_optionActions[3]==Action_Paste&&m_optionActions.back()==Action_Settings&&m_optionActions.size()==5);
build(Options_Files,false,false,true,&e,false,false,false,0);assert(m_optionActions.size()==10&&m_optionActions[8]==Action_Paste&&m_optionActions.back()==Action_Info);
build(Options_Files,true,false,true,&e,false,false,false,0);for(int a:m_optionActions)assert(a!=Action_Paste);
m_operationRunning=true;build(Options_Main,false,false,true,&e,false,false,false,0);for(int a:m_optionActions)assert(a!=Action_Paste);
puts("PASS: general/context menus separated; multi-selection and install queue preserved");}
