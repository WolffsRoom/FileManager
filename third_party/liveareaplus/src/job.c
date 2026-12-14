#include "liveareaplus/job.h"
#include <string.h>
static int bounded(const char *s, size_t cap) {
  size_t k;
  for (k = 0; k < cap; k++)
    if (!s[k])
      return 1;
  return 0;
}
static int valid_release(const LpRelease *r) {
  size_t k;
  if (!r || !bounded(r->title_id, 10) || !bounded(r->version, 6) ||
      !bounded(r->content_id, 64) || !bounded(r->sha1, 41) ||
      !bounded(r->url, LP_URL_CAP) || !bounded(r->changeinfo, LP_URL_CAP))
    return 0;
  if (!lp_title_valid(r->title_id) || !lp_version_valid(r->version) ||
      !lp_https_valid(r->url) || !r->size || r->size > UINT32_MAX ||
      strlen(r->sha1) != 40 || strlen(r->content_id) != 36)
    return 0;
  if (memcmp(r->content_id + 7, r->title_id, 9) || r->content_id[6] != '-' ||
      r->content_id[16] != '_' || r->content_id[19] != '-')
    return 0;
  for (k = 0; k < 40; k++)
    if (!((r->sha1[k] >= '0' && r->sha1[k] <= '9') ||
          (r->sha1[k] >= 'a' && r->sha1[k] <= 'f')))
      return 0;
  return !*r->changeinfo || lp_https_valid(r->changeinfo);
}
int lp_release_equal(const LpRelease *a, const LpRelease *b) {
  return valid_release(a) && valid_release(b) && a->size == b->size &&
         !strcmp(a->title_id, b->title_id) && !strcmp(a->version, b->version) &&
         !strcmp(a->content_id, b->content_id) && !strcmp(a->sha1, b->sha1) &&
         !strcmp(a->url, b->url);
}
int lp_job_valid(const LpJob *j) {
  if (!j || !valid_release(&j->release) || !j->token || !j->generation ||
      (unsigned)j->state > LP_JOB_CANCELLED || j->downloaded > j->release.size)
    return 0;
  if ((j->download_consent != 0 && j->download_consent != 1) ||
      (j->install_consent != 0 && j->install_consent != 1) ||
      (j->close_consent != 0 && j->close_consent != 1))
    return 0;
  if ((j->install_consent && !j->download_consent) ||
      (j->close_consent && !j->install_consent))
    return 0;
  if (j->state >= LP_JOB_DOWNLOADING && j->state <= LP_JOB_INSTALLED &&
      !j->download_consent)
    return 0;
  if (j->state >= LP_JOB_VERIFYING && j->state <= LP_JOB_INSTALLED &&
      j->downloaded != j->release.size)
    return 0;
  if (j->state >= LP_JOB_INSTALLING && j->state <= LP_JOB_INSTALLED &&
      !j->install_consent)
    return 0;
  return 1;
}
LpResult lp_job_create(LpJob *j, const LpRelease *r, uint64_t token,
                       uint32_t task) {
  LpJob next;
  if (!j || !valid_release(r) || !token)
    return LP_INVALID;
  memset(&next, 0, sizeof(next));
  next.release = *r;
  next.token = token;
  next.native_task = task;
  next.generation = 1;
  *j = next;
  return LP_OK;
}
LpResult lp_job_step(LpJob *j, LpJobEvent event, const LpJobEvidence *e) {
  LpJob next;
  int same;
  if (!lp_job_valid(j) || j->generation == UINT64_MAX)
    return LP_INVALID;
  next = *j;
  same = e && lp_release_equal(&j->release, &e->observed);
  if (j->state == LP_JOB_INSTALLED || j->state == LP_JOB_CANCELLED ||
      j->state == LP_JOB_FAILED)
    return LP_STATE;
  switch (event) {
  case LP_DOWNLOAD_APPROVED:
    if (j->state != LP_JOB_READY)
      return LP_STATE;
    if (!same || e->job_token != j->token || e->job_generation != j->generation)
      return LP_IDENTITY;
    next.download_consent = 1;
    next.state = LP_JOB_DOWNLOADING;
    break;
  case LP_TRANSFER_DONE:
    if (j->state != LP_JOB_DOWNLOADING)
      return LP_STATE;
    if (!same)
      return LP_IDENTITY;
    if (e->bytes != j->release.size)
      return LP_INVALID;
    next.downloaded = e->bytes;
    next.state = LP_JOB_VERIFYING;
    break;
  case LP_PAYLOAD_VERIFIED:
    if (j->state != LP_JOB_VERIFYING)
      return LP_STATE;
    if (!same)
      return LP_IDENTITY;
    if (!e->digest_ok || e->bytes != j->release.size)
      return LP_INVALID;
    next.state = LP_JOB_EXTRACTING;
    break;
  case LP_STAGE_READY:
    if (j->state != LP_JOB_EXTRACTING)
      return LP_STATE;
    if (!same)
      return LP_IDENTITY;
    if (!e->archive_ok || !e->metadata_ok || !e->space_ok)
      return LP_INVALID;
    next.state = LP_JOB_WAITING;
    break;
  case LP_INSTALL_APPROVED:
    if (j->state != LP_JOB_WAITING)
      return LP_STATE;
    if (!same || e->job_token != j->token || e->job_generation != j->generation)
      return LP_IDENTITY;
    next.install_consent = 1;
    break;
  case LP_CLOSE_APPROVED:
    if (j->state != LP_JOB_WAITING || !j->install_consent)
      return LP_STATE;
    if (!same || e->job_token != j->token || e->job_generation != j->generation)
      return LP_IDENTITY;
    next.close_consent = 1;
    break;
  case LP_CONTEXT_READY:
    if (j->state != LP_JOB_WAITING || !j->install_consent)
      return LP_STATE;
    if (!same)
      return LP_IDENTITY;
    if (e->target_running || !e->foreground_clear)
      return LP_STATE;
    next.state = LP_JOB_INSTALLING;
    break;
  case LP_PROMOTED:
    if (j->state != LP_JOB_INSTALLING)
      return LP_STATE;
    next.state = LP_JOB_CONFIRMING;
    break;
  case LP_INSTALL_VERIFIED:
    if (j->state != LP_JOB_CONFIRMING)
      return LP_STATE;
    if (!same)
      return LP_IDENTITY;
    if (!e->metadata_ok || !e->executable_ok)
      return LP_INVALID;
    next.state = LP_JOB_INSTALLED;
    break;
  case LP_FAIL:
    next.state = LP_JOB_FAILED;
    break;
  case LP_CANCEL:
    if (j->state == LP_JOB_INSTALLING || j->state == LP_JOB_CONFIRMING)
      return LP_STATE;
    next.state = LP_JOB_CANCELLED;
    break;
  case LP_RECOVER:
    next.close_consent = 0;
    /* On-disk staging cannot be trusted across reboot: reverify and rebuild. */
    if (j->state == LP_JOB_INSTALLING)
      next.state = LP_JOB_CONFIRMING;
    else if (j->state >= LP_JOB_VERIFYING && j->state <= LP_JOB_WAITING)
      next.state = LP_JOB_VERIFYING;
    break;
  default:
    return LP_INVALID;
  }
  next.generation++;
  if (!lp_job_valid(&next))
    return LP_INVALID;
  *j = next;
  return LP_OK;
}
int lp_job_owns(const LpJob *j, uint32_t task, const char *filename) {
  size_t k;
  uint64_t token = 0;
  if (!lp_job_valid(j) || !filename || task != j->native_task ||
      strlen(filename) != 23 || strncmp(filename, "lp-", 3) ||
      strcmp(filename + 19, ".vpk"))
    return 0;
  for (k = 3; k < 19; k++) {
    unsigned char c = (unsigned char)filename[k];
    unsigned v;
    if (c >= '0' && c <= '9')
      v = c - '0';
    else if (c >= 'a' && c <= 'f')
      v = c - 'a' + 10;
    else
      return 0;
    token = (token << 4) | v;
  }
  return token == j->token;
}
