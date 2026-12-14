#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "core/local_install.h"
static int saves,copies,extracts,promotes,foreground,fail_save,fail_copy,fail_extract,fail_promote;
static FmInstallJob durable;
static int save(void*c,const FmInstallJob*j){(void)c;saves++;if(fail_save==saves)return -7;assert(j->task_id==FM_LOCAL_TASK_ID||j->task_id==FM_LOCAL_SOURCE_TASK_ID);durable=*j;return 0;}
static int copy(void*c,const FmInstallJob*j){(void)c;assert(j->state==FM_QUEUE_INSTALLING);copies++;return fail_copy?-8:0;}
static int extract(void*c,const FmInstallJob*j){(void)c;assert(j->state==FM_QUEUE_INSTALLING);extracts++;return fail_extract?-9:0;}
static int present(void*c){(void)c;return foreground;}
static int promote(void*c,const FmInstallJob*j){(void)c;assert(j->state==FM_QUEUE_PROMOTING);promotes++;return fail_promote?-10:0;}
static void reset(FmInstallJob*j){memset(j,0,sizeof(*j));j->state=FM_QUEUE_QUEUED;j->task_id=FM_LOCAL_TASK_ID;saves=copies=extracts=promotes=foreground=fail_save=fail_copy=fail_extract=fail_promote=0;}
int main(void){
  FmLocalInstallIo io={0,save,copy,extract,present,promote};FmInstallJob j;
  reset(&j);foreground=1;assert(!fm_local_install_step(&j,&io));assert(j.state==FM_QUEUE_READY&&copies==1&&extracts==1&&!promotes);
  assert(!fm_local_install_step(&j,&io)&&copies==1&&extracts==1&&!promotes);
  foreground=0;assert(!fm_local_install_step(&j,&io)&&j.state==FM_QUEUE_DONE&&promotes==1);
  assert(!fm_local_install_step(&j,&io)&&promotes==1);
  reset(&j);fail_save=1;assert(fm_local_install_step(&j,&io)<0&&!copies&&!extracts&&!promotes);
  reset(&j);fail_copy=1;assert(fm_local_install_step(&j,&io)==-8&&j.state==FM_QUEUE_ERROR&&!extracts&&!promotes);
  reset(&j);fail_extract=1;assert(fm_local_install_step(&j,&io)==-9&&j.state==FM_QUEUE_ERROR&&!promotes);
  reset(&j);fail_save=2;assert(fm_local_install_step(&j,&io)<0&&!promotes);
  reset(&j);fail_save=3;assert(fm_local_install_step(&j,&io)<0&&!promotes);
  reset(&j);fail_save=4;assert(fm_local_install_step(&j,&io)<0&&promotes==1&&durable.state==FM_QUEUE_PROMOTING);
  assert(fm_local_install_step(&durable,&io)<0&&durable.state==FM_QUEUE_ERROR&&promotes==1);
  reset(&j);j.state=FM_QUEUE_INSTALLING;assert(fm_local_install_step(&j,&io)<0&&j.state==FM_QUEUE_ERROR&&!copies&&!extracts&&!promotes);
  reset(&j);foreground=-11;assert(fm_local_install_step(&j,&io)==FM_LOCAL_FOREGROUND_UNKNOWN&&!promotes&&j.state==FM_QUEUE_READY);
  foreground=0;assert(!fm_local_install_step(&j,&io)&&promotes==1&&copies==1&&extracts==1&&j.state==FM_QUEUE_DONE);
  reset(&j);fail_promote=1;assert(fm_local_install_step(&j,&io)==-10&&j.state==FM_QUEUE_ERROR);
  reset(&j);j.task_id=42;assert(fm_local_install_step(&j,&io)<0&&!saves&&!copies&&!extracts&&!promotes);
  reset(&j);j.task_id=FM_LOCAL_SOURCE_TASK_ID;foreground=1;assert(!fm_local_install_step(&j,&io)&&j.state==FM_QUEUE_READY&&copies==1&&extracts==1&&!promotes);
  foreground=0;assert(!fm_local_install_step(&j,&io)&&j.state==FM_QUEUE_DONE&&promotes==1);
  reset(&j);j.task_id=FM_LOCAL_SOURCE_TASK_ID;fail_copy=1;assert(fm_local_install_step(&j,&io)==-8&&j.state==FM_QUEUE_ERROR&&!extracts&&!promotes);
  puts("PASS: local VPK copy/extract without network API, foreground deferral, one promotion, interrupted-job and I/O failure handling");return 0;
}
