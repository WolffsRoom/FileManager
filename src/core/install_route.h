#ifndef FM_INSTALL_ROUTE_H
#define FM_INSTALL_ROUTE_H
#include <stdint.h>
enum FmInstallRoutePolicy { FM_ROUTE_LARGE=0, FM_ROUTE_ALL=1, FM_ROUTE_DISABLED=2 };
static inline int fm_install_in_livearea(int policy,uint64_t bytes,int self_update) {
  return self_update || policy==FM_ROUTE_ALL || (policy==FM_ROUTE_LARGE && bytes>=100ull*1024*1024);
}
#endif
