/* File Manager paths are UTF-8. Vita's newlib only advertises the C locale,
 * which otherwise makes libarchive reject names when encoding 7z headers. */
#include <langinfo.h>
extern char *__real_nl_langinfo(nl_item item);
char *__wrap_nl_langinfo(nl_item item){
  static char filesystemCharset[]="UTF-8";
  return item==CODESET?filesystemCharset:__real_nl_langinfo(item);
}
