#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
template<typename T> struct intrusive_ptr {
  T *value=nullptr;intrusive_ptr(){}intrusive_ptr(T *p):value(p){}
  T *get()const{return value;}void clear(){value=nullptr;}
};
namespace paf {using string=std::string;}
namespace common {template<typename T> using SharedPtr=intrusive_ptr<T>;}
struct File {};
struct MemFile:File {static common::SharedPtr<MemFile> Open(void *,uint32_t,int32_t *r){*r=0;static MemFile file;return &file;}};
namespace gutil {static void *GetDefaultSurfacePool(){return nullptr;}}
static int decodeCalls;
namespace graph {struct Surface {
  static intrusive_ptr<Surface> Load(void *,common::SharedPtr<File>&){++decodeCalls;static Surface texture;return &texture;}
};}
namespace job {struct JobItem {virtual ~JobItem(){}};}
struct VpkIconJob:job::JobItem {uint64_t key;VpkIconJob(const paf::string &,uint64_t k):key(k){}};
struct Queue {std::vector<uint64_t> keys;int Enqueue(common::SharedPtr<job::JobItem> &item){keys.push_back(static_cast<VpkIconJob*>(item.get())->key);delete item.get();return 0;}};
static Queue queue;
static Queue *s_vpkIconQueue=&queue;
static const int SCE_PAF_OK=0;
namespace settings {struct Config {bool showVpkIcons=true;};static Config config;static Config &Get(){return config;}}
namespace fs {
enum {Kind_Vpk,Kind_Other};struct Entry {int kind=Kind_Vpk;uint64_t key=0;std::string name;};
static bool IsRootStyle(const std::string &s){return s.empty();}
static std::string Join(const std::string &a,const std::string &b){return a+"/"+b;}
}
static uint64_t VpkCacheKey(const paf::string &,const fs::Entry &entry){return entry.key;}
namespace ui {struct Widget {
  int index=0;intrusive_ptr<graph::Surface> texture;int updates=0;
  struct Name {int value;uint32_t GetIDHash(){return value;}};
  Name GetName(){return {index};}void SetTexture(intrusive_ptr<graph::Surface> t){texture=t;++updates;}
};}
class BrowserMenu {public:
  struct CachedVpkIcon {uint64_t key=0;bool pending=false;uint64_t lastUsed=0;intrusive_ptr<graph::Surface> tex;};
  struct BrowserPage {bool loaded=true,archiveRoot=false;std::string path="ux0:Downloads";
    std::vector<fs::Entry*> entries;std::vector<ui::Widget*> liveRows;};
  CachedVpkIcon m_vpkIcons[3];uint32_t m_vpkIconCount=0;uint64_t m_vpkIconClock=0;
  std::vector<BrowserPage*> m_pages;BrowserPage *Top(){return m_pages.back();}
  intrusive_ptr<graph::Surface> VpkIcon(const paf::string &,const fs::Entry &);
  void CommitVpkIcon(uint64_t,const void *,uint32_t);void PumpVpkIcons();
};
/* PRODUCTION */
int main(){
  BrowserMenu menu;BrowserMenu::BrowserPage page,parent;
  fs::Entry a,b,c,d,e;a.key=1;b.key=2;c.key=3;d.key=4;e.key=5;
  ui::Widget first,second,third,retired;first.index=0;second.index=1;third.index=2;retired.index=100;
  page.entries={&a,&b,&c};page.liveRows={&first,&second,&third,&retired};
  parent.entries={&a};ui::Widget parentRow;parent.liveRows={&parentRow};parent.loaded=false;
  menu.m_pages={&parent,&page};
  menu.PumpVpkIcons();assert(queue.keys.size()==2&&queue.keys[0]==1&&queue.keys[1]==2);
  menu.PumpVpkIcons();assert(queue.keys.size()==2); // No duplicate requests/backlog.
  const char png[]="fake";menu.CommitVpkIcon(1,png,sizeof(png));
  assert(first.texture.get()&&first.updates==1&&parentRow.updates==1);
  assert(!second.updates&&!third.updates&&!retired.updates); // No placeholder lookup.
  menu.PumpVpkIcons();assert(queue.keys.size()==3&&queue.keys.back()==3); // Retry without scrolling.
  menu.CommitVpkIcon(2,png,sizeof(png));menu.CommitVpkIcon(3,png,sizeof(png));
  assert(second.texture.get()&&third.texture.get());
  auto cached=menu.VpkIcon("a",a);assert(cached.get()&&queue.keys.size()==3&&decodeCalls==3);
  menu.VpkIcon("d",d); // a was touched most recently, b is evicted.
  bool keptA=false,keptB=false;for(auto &slot:menu.m_vpkIcons){keptA|=slot.key==1;keptB|=slot.key==2;}
  assert(keptA&&!keptB);menu.VpkIcon("e",e);
  assert(queue.keys.size()==5);auto count=queue.keys.size();
  b.key=6;menu.VpkIcon("b",b);assert(queue.keys.size()==count); // Two jobs still pending.
  // Completion for an old archive must never update a recycled row's new file.
  first.index=1;second.updates=0;first.updates=0;menu.CommitVpkIcon(1,png,sizeof(png));
  assert(!first.updates&&!second.updates);
  settings::config.showVpkIcons=false;menu.PumpVpkIcons();assert(queue.keys.size()==count);
  puts("PASS: initial live-row update, parent/recycled rows, bounded jobs, retry without scrolling, cache reuse and LRU eviction");
}
