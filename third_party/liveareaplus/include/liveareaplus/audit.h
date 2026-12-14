#ifndef LP_AUDIT_H
#define LP_AUDIT_H
#include "profile.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Strict diagnostic allowlist. Never record signed query strings, credentials
 * or unrelated browsing. This function does not authorize routing or updates.
 */
LpResult lp_audit_url(const char *, size_t, char *, size_t);
LpResult lp_audit_token(const char *, size_t, char[17]);
int lp_audit_segment(unsigned permissions, size_t bytes);
#ifdef __cplusplus
}
#endif
#endif
