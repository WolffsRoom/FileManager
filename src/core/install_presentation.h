#ifndef FM_INSTALL_PRESENTATION_H
#define FM_INSTALL_PRESENTATION_H
#include <stdio.h>
#include <stddef.h>
static inline const char *fm_install_app_name(const char *title,const char *custom,const char *fallback) {
	return custom && *custom ? custom : title && *title ? title : fallback;
}
static inline void fm_install_app_details(char *out,size_t size,const char *titleid,const char *version) {
	if(!out || !size)return;
	if(!titleid)titleid="";if(!version)version="";
	if(*version=='v'||*version=='V')++version;
	while(version[0]=='0' && version[1]>='0' && version[1]<='9')++version;
	snprintf(out,size,"%s%s%s%s",titleid,*titleid&&*version?" - ":"",*version?"v":"",version);
}
#endif
