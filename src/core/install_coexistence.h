#ifndef FM_INSTALL_COEXISTENCE_H
#define FM_INSTALL_COEXISTENCE_H
#include <string.h>
/* A suspended user game is still resident and must not be promoted over.
 * Unknown/empty identities fail closed. NPXS titles are Vita system apps. */
static inline int fm_install_other_user_app(const char*name,const char*self){return !name||!*name||(!self||strcmp(name,self))&&strncmp(name,"NPXS",4);}
#endif
