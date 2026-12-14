#include "../src/core/folder_install_policy.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
 const char *blocked[]={"ux0:app","ux0:app/FILEMGR01","ux0:app/FILEMGR01/resource","ur0:/APP/ABCD12345","vs0:app/NPXS10015","uma0:patch/ABCD12345","ux0:appmeta/FILEMGR01","ux0:addcont/ABCD12345","ux0:Downloads/../app/FILEMGR01","ux0:./app/ABCD12345","ux0:","not-a-vita-path"};
 for(unsigned i=0;i<sizeof(blocked)/sizeof(blocked[0]);++i)assert(!fm_folder_install_allowed(blocked[i]));
 assert(!fm_folder_install_allowed(NULL));
 const char *allowed[]={"ux0:Downloads/ABCD12345","ux0:/Downloads/Extracted app","uma0:data/MyApp","ux0:app-backups/FILEMGR01","ux0:Downloads/app/FILEMGR01"};
 for(unsigned i=0;i<sizeof(allowed)/sizeof(allowed[0]);++i)assert(fm_folder_install_allowed(allowed[i]));
 puts("PASS: installed app/patch/appmeta/addcont blocked on every volume; extracted installers allowed; traversal and mount roots rejected");
}
