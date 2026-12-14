// Explicit background-service checks. No installer or plugin migration is run.
#include "install_diagnostic.h"
#include "common.h"
#include "dialog.h"
#include "core/background_install.h"
#include "core/install_queue.h"
#include "liveareaplus/protocol.h"
#include "liveareaplus/status.h"
#include <curl/curl.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <stdio.h>
#include <string.h>
namespace install_diagnostic {
namespace {
volatile int busy;
struct Body { char bytes[2048];size_t used; };
size_t receive(char *p,size_t size,size_t count,void *v) {
 Body *b=static_cast<Body*>(v);if(size&&count>(sizeof(b->bytes)-b->used-1)/size)return 0;
 size_t n=size*count;memcpy(b->bytes+b->used,p,n);b->used+=n;b->bytes[b->used]=0;return n;
}
class Check : public paf::job::JobItem {
 paf::ui::Widget *parent;int action,code;bool file,limited;unsigned states[7],invalid;
 LpRuntimeStatus lp;
 void add(paf::wstring &out,uint32_t id,const char *value) {
  out+=g_appPlugin->GetString(id);out+=L": ";paf::wstring w;common::Utf8ToUtf16(value,&w);out+=w;out+=L"\n";
 }
 void number(paf::wstring &out,uint32_t id,unsigned n){char v[24];snprintf(v,sizeof(v),"%u",n);add(out,id,v);}
 void label(paf::wstring &out,uint32_t id,uint32_t value){paf::string text;common::Utf16ToUtf8(g_appPlugin->GetString(value),&text);add(out,id,text.c_str());}
public:
 Check(paf::ui::Widget *p,int a):JobItem("FM::InstallDiagnostic",NULL),parent(p),action(a),code(0),file(false),limited(false),states{},invalid(0),lp{}{}
 int32_t Run() override {
  if(action==0){SceIoStat st={};file=sceIoGetstat(FM_BG_MODULE,&st)>=0&&st.st_size>0;code=fmCheckBackgroundInstaller();}
  else if(action==1){
   SceUID d=sceIoDopen(FM_QUEUE_ROOT);
   if(d<0){code=(uint32_t)d==0x80010002u?0:d;return 0;}
   SceIoDirent e={};unsigned seen=0;int n;
   while((n=sceIoDread(d,&e))>0){
    if(++seen>256){limited=true;break;}
    char name[64];uint32_t token=0;
    if(snprintf(name,sizeof(name),"fm-%s.vpk",e.d_name)<(int)sizeof(name)&&fm_queue_token(name,&token)){
     FmInstallJob job={};if(fm_queue_read(token,&job)<0||job.state>FM_QUEUE_PROMOTING)++invalid;else ++states[job.state];
    }
    memset(&e,0,sizeof(e));
   }
   code=n<0?n:0;sceIoDclose(d);
  } else {
   Body body={};CURL *c=curl_easy_init();code=LP_IO;
   if(c){curl_easy_setopt(c,CURLOPT_URL,"http://127.0.0.1:47871/liveareaplus/v1/status");curl_easy_setopt(c,CURLOPT_PROXY,"");
    curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT_MS,750L);curl_easy_setopt(c,CURLOPT_TIMEOUT_MS,2000L);curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L);
    curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,receive);curl_easy_setopt(c,CURLOPT_WRITEDATA,&body);
    CURLcode r=curl_easy_perform(c);long status=0;curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);curl_easy_cleanup(c);
    if(r==CURLE_OK&&status==200)code=lp_protocol_status(body.bytes,body.used,&lp);
   }
  }
  return 0;
 }
 void Finish(int32_t) override {
  dialog::Close();parent->SetActivate(true);paf::wstring text;
  if(action==0){label(text,msg_install_diag_file,file?msg_install_diag_available:msg_install_diag_unavailable);
   label(text,msg_install_diag_reply,code>=0?msg_install_diag_ok:msg_install_diag_unavailable);
   char hex[20];snprintf(hex,sizeof(hex),"%08X",(unsigned)code);add(text,msg_install_diag_code,hex);
  } else if(action==1){
   if(code<0)text=g_appPlugin->GetString(msg_install_diag_read_error);
   else{number(text,msg_install_diag_preparing,states[FM_QUEUE_PREPARING]);number(text,msg_install_diag_queued,states[FM_QUEUE_QUEUED]);
    number(text,msg_install_diag_installing,states[FM_QUEUE_INSTALLING]+states[FM_QUEUE_READY]+states[FM_QUEUE_PROMOTING]);
    number(text,msg_install_diag_done,states[FM_QUEUE_DONE]);number(text,msg_install_diag_failed,states[FM_QUEUE_ERROR]);number(text,msg_install_diag_invalid,invalid);
    if(limited)text+=g_appPlugin->GetString(msg_install_diag_limit);
   }
  } else if(code<0)text=g_appPlugin->GetString(msg_install_diag_lp_absent);
  else{add(text,msg_install_diag_version,lp.version);label(text,msg_install_diag_updater,lp.native_updates==LP_CAP_SETUP?msg_install_diag_configured:msg_install_diag_not_ready);label(text,msg_install_diag_reply,lp.local_installer?msg_install_diag_ok:msg_install_diag_unavailable);}
  paf::string utf8;common::Utf16ToUtf8(text,&utf8);
  SceUID fd=sceIoOpen(FM_BG_DIR "/install-diagnostic.log",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0600);
  if(fd>=0){char header[96];int n=snprintf(header,sizeof(header),"\ncheck=%d code=%08X\n",action,(unsigned)code);if(n>0&&(size_t)n<sizeof(header))sceIoWrite(fd,header,n);sceIoWrite(fd,utf8.c_str(),utf8.size());sceIoWrite(fd,"\n",1);sceIoClose(fd);}
  dialog::OpenOk(g_appPlugin,g_appPlugin->GetString(msg_install_diagnostic),text.c_str());__sync_lock_release(&busy);
 }
};
}
void Open(paf::ui::Widget *parent,int action){
 if(!parent||action<0||action>2||dialog::IsActive()||__sync_lock_test_and_set(&busy,1))return;
 dialog::OpenPleaseWait(g_appPlugin,g_appPlugin->GetString(msg_install_diagnostic),g_appPlugin->GetString(msg_wait),false);
 parent->SetActivate(false);paf::common::SharedPtr<paf::job::JobItem> job(new Check(parent,action));g_jobQueue->Enqueue(job);
}
}
