#ifndef FM_FOLDER_INSTALL_POLICY_H
#define FM_FOLDER_INSTALL_POLICY_H
#include <string.h>
#include <strings.h>
/* Installed content must never be treated as an extracted installer. */
static inline int fm_folder_install_allowed(const char *path) {
    if (!path || !*path) return 0;
    const char *root = strchr(path, ':');
    if (!root || root == path) return 0;
    ++root;
    while (*root == '/') ++root;
    static const char *reserved[] = {"app", "patch", "appmeta", "addcont"};
    for (unsigned i=0;i<sizeof(reserved)/sizeof(reserved[0]);++i) {
        size_t n=strlen(reserved[i]);
        if (!strncasecmp(root,reserved[i],n) && (!root[n] || root[n]=='/')) return 0;
    }
    for (const char *p=root;*p;) {
        const char *end=strchr(p,'/');size_t n=end?(size_t)(end-p):strlen(p);
        if ((n==1&&p[0]=='.')||(n==2&&p[0]=='.'&&p[1]=='.')) return 0;
        p=end?end+1:p+n;
    }
    return *root != 0;
}
#endif
