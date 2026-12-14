#ifndef FM_THEME_ASSET_MAP_H
#define FM_THEME_ASSET_MAP_H
#include <string.h>
#include <stdint.h>
static inline const char *fm_theme_asset_key(const char *zip){
 if(!strcmp(zip,"sce_sys/icon0.png"))return "icon0.png";
 if(!strcmp(zip,"sce_sys/pic0.png"))return "pic0.png";
 if(!strcmp(zip,"sce_sys/livearea/contents/labg.png"))return "bg0.png";
 if(!strcmp(zip,"sce_sys/livearea/contents/gate.png")||!strcmp(zip,"sce_sys/livearea/contents/startup.png"))return "startup.png";
 return NULL;
}
static inline int fm_custom_asset_size(const char*name,uint32_t w,uint32_t h){
 if(!strcmp(name,"icon0.png"))return w==128&&h==128;
 if(!strcmp(name,"bg0.png"))return w==840&&h==500;
 if(!strcmp(name,"pic0.png"))return w==960&&h==544;
 if(!strcmp(name,"startup.png"))return w==280&&h==158;
 return 0;
}
#endif
