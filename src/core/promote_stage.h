#ifndef FM_PROMOTE_STAGE_H
#define FM_PROMOTE_STAGE_H
#include <string.h>
#define FM_PROMOTE_DIR "ux0:data/pkg"
/* Extract in a shallow owned directory, then hand off at VitaShell's canonical
 * path. Never remove a pre-existing package owned by another installer. */
typedef struct FmPromoteIo {
 int (*stat)(const char*); int (*rename)(const char*,const char*);
 int (*start)(const char*); int (*state)(int*); int (*result)(int*);
 void (*pause)(void); void (*trace)(const char*,int);
} FmPromoteIo;
static inline int fm_promote_stage(const char *source,const FmPromoteIo *io) {
 int moved=strcmp(source,FM_PROMOTE_DIR)!=0,r=0;
 if(moved){
  r=io->stat(FM_PROMOTE_DIR);
  if(r>=0)return (int)0x80010010;
  if((unsigned)r!=0x80010002u)return r;
  r=io->rename(source,FM_PROMOTE_DIR);io->trace("promote-handoff",r);
  if(r<0)return r;
 }
 r=io->start(FM_PROMOTE_DIR);io->trace("promote-async-start",r);
 if(r>=0){
  unsigned polls=0;int state=1;
  /* No timeout may delete a package still consumed by PromoterUtil. Query
   * failures are logged and retried while the UI continues processing. */
  for(;;){
   int queried=io->state(&state);
   if((polls++%20)==0)io->trace("promote-async-state",queried<0?queried:state);
   if(queried>=0 && state==0)break;
   io->pause();
  }
  int completed=0;int queried=io->result(&completed);
  r=queried<0?queried:completed;
 }
 if(moved){
  int restored=io->rename(FM_PROMOTE_DIR,source);
  if(restored<0 && (unsigned)restored!=0x80010002u)io->trace("promote-return-stage",restored);
 }
 return r;
}
#endif
