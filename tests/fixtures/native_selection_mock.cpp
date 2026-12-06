#include <cassert>
#include <cstdint>
#include <cstdio>
#include <map>
#include <vector>
#include <string>
/* HOLD */
enum {text_list_item_name=1,text_list_item_info,plane_list_item_selection,plane_list_item_check,check_box_file_selection,image_button_list_item};
namespace common {namespace transition {enum {Type_Reset};}}
namespace fs {struct Entry {bool marked=false;std::string name="File.txt";};}
static std::wstring ToWide(const std::string &s){return std::wstring(s.begin(),s.end());}
namespace ui {
struct Name {uint32_t value;uint32_t GetIDHash(){return value;}};
struct Widget {
  uint32_t index=999;Widget *parent=nullptr;bool visible=true,active=true;
  float r=1,g=1,b=1,a=1;std::wstring text;
  std::map<int,Widget*> ids;std::vector<Widget*> children;
  Widget *FindChild(int id){auto it=ids.find(id);return it==ids.end()?nullptr:it->second;}
  Widget *GetParent(){return parent;}Name GetName(){return {index};}
  void SetString(const std::wstring &s){text=s;}
  void SetColor(float R,float G,float B,float A){r=R;g=G;b=B;a=A;}
  void Show(int){visible=true;}void Hide(int){visible=false;}void SetActivate(bool v){active=v;}
  int GetChildrenNum(){return (int)children.size();}Widget *GetChild(int i){return children.at(i);}
};
struct CheckBox:Widget {bool checked=false;void SetCheck(bool v,float,bool){checked=v;}};
struct ListItem:Widget {};
struct ListView:Widget {std::map<int,ListItem*> cells;ListItem *GetListItem(int,int i){auto it=cells.find(i);return it==cells.end()?nullptr:it->second;}};
}
class BrowserMenu {public:
  struct BrowserPage {std::vector<fs::Entry*> entries;std::vector<ui::Widget*> liveRows;ui::ListView *list;};
  void ApplyRowHighlight(BrowserPage *,int32_t,ui::Widget *);
  void RepaintVisibleRows(BrowserPage *,ui::Widget *);
};
/* PAINT */
/* REPAINT */
struct Row {ui::ListItem item;ui::Widget button,name,info,selection,oldCheck;ui::CheckBox check;
  Row(int i){button.index=i;button.parent=&item;button.ids={{text_list_item_name,&name},{text_list_item_info,&info},{check_box_file_selection,&check}};
    item.ids={{image_button_list_item,&button},{plane_list_item_selection,&selection},{plane_list_item_check,&oldCheck}};}
};
int main(){
  SelectionHold hold;
  hold.Begin(7,400,300,100);
  assert(!hold.Update(1,7,400,300,1000099));
  assert(hold.Update(1,7,405,302,1000100));
  assert(!hold.Update(1,7,405,302,3000100)); // Fires once.
  hold.Begin(7,400,300,100);assert(!hold.Update(1,7,400,340,400000));
  assert(!hold.Update(1,7,400,300,2000000)); // Scroll cannot resume a hold.
  hold.Begin(7,400,300,100);assert(!hold.Update(0,0,0,0,2000000));
  hold.Begin(7,400,300,100);assert(!hold.Update(1,8,400,300,2000000));
  hold.Begin(7,400,300,100);assert(!hold.Update(2,7,400,300,2000000));
  hold.Begin(7,400,300,100);hold.Cancel();assert(!hold.Update(1,7,400,300,2000000));
  BrowserMenu menu;ui::ListView list;BrowserMenu::BrowserPage page;page.list=&list;
  fs::Entry entries[8];for(auto &entry:entries)page.entries.push_back(&entry);
  Row first(0),fifth(4),recycled(7);page.liveRows={&first.button,&fifth.button,&recycled.button};
  first.name.text=L"Real.vpk";
  // Simulate ListView's recursive FindChild returning the first row while its
  // own numeric ID happens to match another entry (the phantom 'data' case).
  list.index=1;list.ids={{text_list_item_name,&first.name},{text_list_item_info,&first.info}};
  entries[1].name="data";
  // Initial cells are deliberately absent from GetListItem and widget children.
  menu.RepaintVisibleRows(&page,&list);assert(!first.check.visible&&!fifth.check.visible);
  assert(first.name.text==L"Real.vpk");
  entries[0].marked=true;menu.RepaintVisibleRows(&page,&list);
  assert(first.check.checked&&first.check.visible&&!first.check.active);
  assert(fifth.check.visible&&!fifth.check.checked&&!first.selection.visible);
  assert(first.name.r==1&&first.name.g==1&&first.name.b==1);
  entries[4].marked=true;menu.RepaintVisibleRows(&page,&list);assert(fifth.check.checked);
  // A recycled button gets the model state for its new index, not its old state.
  recycled.button.index=4;menu.ApplyRowHighlight(&page,4,&recycled.button);assert(recycled.check.checked);
  recycled.button.index=7;menu.ApplyRowHighlight(&page,7,&recycled.button);assert(!recycled.check.checked);
  for(auto &entry:entries)entry.marked=true;menu.RepaintVisibleRows(&page,&list);
  assert(first.check.checked&&fifth.check.checked&&recycled.check.checked);
  for(auto &entry:entries)entry.marked=false;menu.RepaintVisibleRows(&page,&list);
  assert(!first.check.visible&&!first.check.checked&&!fifth.check.checked&&!recycled.check.checked);
  puts("PASS: no phantom label changes, first-cell marks, recycled-row state, 1-second hold, scroll/release/multitouch cancellation");
}
