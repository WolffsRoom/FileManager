// LiveAreaPlus integration, GPL-3.0-or-later.
#include "livearea_plus.h"
#include "common.h"
#include "liveareaplus/audit.h"
#include "liveareaplus/migration.h"
#include "liveareaplus/protocol.h"
#include "liveareaplus/status.h"
#include "liveareaplus_artifact.h"
#include "notice_menu.h"
#include "settings.h"
#include "text_input.h"
#include <curl/curl.h>
#include <openssl/sha.h>
#include <psp2/appmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <sdk_compat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <taihen.h>
namespace livearea_plus {
namespace {
const char *const configPath = "ur0:tai/config.txt";
const char *const binaryPath = "ur0:tai/liveareaplus.suprx";
const char *const stagedPath = "ur0:tai/liveareaplus.suprx.new";
volatile int busy;
int readFile(const char *path, char *out, size_t capacity) {
  SceIoStat st = {};
  int r = sceIoGetstat(path, &st);
  if (r < 0)
    return r;
  if (st.st_size < 0 || (uint64_t)st.st_size >= capacity)
    return -1;
  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0)
    return fd;
  size_t at = 0;
  while (at < (size_t)st.st_size) {
    int n = sceIoRead(fd, out + at, (size_t)st.st_size - at);
    if (n <= 0) {
      sceIoClose(fd);
      return -1;
    }
    at += n;
  }
  int closed = sceIoClose(fd);
  out[at] = 0;
  return closed < 0 ? closed : (int)at;
}
int writeFile(const char *path, const void *data, size_t bytes,
              bool exclusive) {
  SceUID fd = sceIoOpen(
      path, SCE_O_WRONLY | SCE_O_CREAT | (exclusive ? SCE_O_EXCL : SCE_O_TRUNC),
      0666);
  if (fd < 0)
    return fd;
  size_t at = 0;
  while (at < bytes) {
    int n = sceIoWrite(fd, (const char *)data + at, bytes - at);
    if (n <= 0) {
      sceIoClose(fd);
      return -1;
    }
    at += n;
  }
  int result = sceIoClose(fd);
  if (result >= 0)
    result = sceIoSync(!strncmp(path, "ux0:", 4) ? "ux0:" : "ur0:", 0);
  return result;
}
int fileHash(const char *path, char out[65]) {
  unsigned char block[16384], digest[32];
  SHA256_CTX sha;
  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  if (fd < 0)
    return fd;
  SHA256_Init(&sha);
  int n;
  while ((n = sceIoRead(fd, block, sizeof(block))) > 0)
    SHA256_Update(&sha, block, n);
  int closed = sceIoClose(fd);
  if (n < 0 || closed < 0)
    return -1;
  SHA256_Final(digest, &sha);
  for (unsigned i = 0; i < 32; ++i)
    snprintf(out + i * 2, 3, "%02x", digest[i]);
  return 0;
}
int copyFile(const char *from, const char *to, bool *created = NULL) {
  SceUID source = sceIoOpen(from, SCE_O_RDONLY, 0);
  if (source < 0)
    return source;
  SceUID target = sceIoOpen(to, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_EXCL, 0666);
  if (target < 0) {
    sceIoClose(source);
    return target;
  }
  if (created)
    *created = true;
  char buffer[16384];
  int n, result = 0;
  while ((n = sceIoRead(source, buffer, sizeof(buffer))) > 0) {
    int at = 0;
    while (at < n) {
      int written = sceIoWrite(target, buffer + at, n - at);
      if (written <= 0) {
        result = -1;
        break;
      }
      at += written;
    }
    if (result < 0)
      break;
  }
  if (n < 0)
    result = n;
  if (sceIoClose(source) < 0)
    result = -1;
  if (sceIoClose(target) < 0)
    result = -1;
  char a[65], b[65];
  if (result >= 0 &&
      (fileHash(from, a) < 0 || fileHash(to, b) < 0 || strcmp(a, b)))
    result = -1;
  return result;
}
paf::wstring wide(const char *s) {
  paf::wstring out;
  paf::common::Utf8ToUtf16(paf::string(s), &out);
  return out;
}
void notice(paf::ui::Widget *parent, const char *text) {
  paf::wstring message = wide(text);
  new NoticeMenu(parent, msg_liveareaplus, msg_liveareaplus, msg_ok, 0, NULL,
                 NULL, message.c_str());
}
struct Operation {
  paf::ui::Widget *parent;
  LpMigration plan;
  char original[LP_TAI_CONFIG_MAX];
  int bytes;
  char backup[192], oldBinary[192];
  bool hadBinary, staged;
  explicit Operation(paf::ui::Widget *p)
      : parent(p), bytes(0), hadBinary(false), staged(false) {
    unsigned long long tick = sceKernelGetProcessTimeWide();
    snprintf(backup, sizeof(backup),
             "ur0:tai/config.txt.before-liveareaplus-%llu.bak", tick);
    snprintf(oldBinary, sizeof(oldBinary),
             "ur0:tai/liveareaplus.suprx.before-%llu.bak", tick);
  }
};
int stage(void *v) {
  Operation *op = static_cast<Operation *>(v);
  if (!*FM_LP_SHA256)
    return -1;
  char hash[65];
  if (fileHash("app0:module/liveareaplus.suprx", hash) < 0 ||
      strcmp(hash, FM_LP_SHA256))
    return -1;
  // Do not erase a previous interrupted transaction silently.
  if (copyFile("app0:module/liveareaplus.suprx", stagedPath, &op->staged) < 0)
    return -1;
  return fileHash(stagedPath, hash) < 0 || strcmp(hash, FM_LP_SHA256) ? -1 : 0;
}
int backupConfig(void *v, const char *text, size_t size) {
  Operation *op = static_cast<Operation *>(v);
  if (writeFile(op->backup, text, size, true) < 0)
    return -1;
  char *check = new char[LP_TAI_CONFIG_MAX];
  int n = readFile(op->backup, check, LP_TAI_CONFIG_MAX);
  bool same = n == (int)size && !memcmp(text, check, size);
  delete[] check;
  return same ? 0 : -1;
}
int commit(void *v, const char *expected, const char *text, size_t size) {
  Operation *op = static_cast<Operation *>(v);
  char *current = new char[LP_TAI_CONFIG_MAX];
  int n = readFile(configPath, current, LP_TAI_CONFIG_MAX);
  LpSha1 sha;
  char digest[41];
  lp_sha1_init(&sha);
  if (n >= 0)
    lp_sha1_update(&sha, current, n);
  lp_sha1_final(&sha, digest);
  delete[] current;
  if (n < 0 || strcmp(expected, digest))
    return -1;
  SceIoStat st = {};
  int found = sceIoGetstat(binaryPath, &st);
  if (found >= 0) {
    if (copyFile(binaryPath, op->oldBinary) < 0)
      return -1;
    op->hadBinary = true;
  } else if ((uint32_t)found != 0x80010002u)
    return -1;
  const char *next = "ur0:tai/config.txt.liveareaplus.new";
  if (writeFile(next, text, size, true) < 0)
    return -1;
  // Recheck after all potentially lengthy copies, immediately before publish.
  current = new char[LP_TAI_CONFIG_MAX];
  n = readFile(configPath, current, LP_TAI_CONFIG_MAX);
  lp_sha1_init(&sha);
  if (n >= 0)
    lp_sha1_update(&sha, current, n);
  lp_sha1_final(&sha, digest);
  delete[] current;
  if (n < 0 || strcmp(expected, digest)) {
    sceIoRemove(next);
    return -1;
  }
  if (sceIoRename(stagedPath, binaryPath) < 0) {
    sceIoRemove(next);
    return -1;
  }
  op->staged = false;
  int result = sceIoRename(next, configPath);
  if (result < 0) {
    // Restore the prior artifact, while preserving its backup for recovery.
    if (op->hadBinary) {
      const char *rollback = "ur0:tai/liveareaplus.rollback";
      if (copyFile(op->oldBinary, rollback) >= 0)
        sceIoRename(rollback, binaryPath);
    } else
      sceIoRemove(binaryPath);
    sceIoRemove(next);
  }
  if (result >= 0)
    sceIoSync("ur0:", 0);
  return result;
}
void discard(void *v) {
  if (static_cast<Operation *>(v)->staged)
    sceIoRemove(stagedPath);
}
class InstallJob : public paf::job::JobItem {
  Operation *op;

public:
  explicit InstallJob(Operation *p)
      : JobItem("FM::LiveAreaPlusInstall", NULL), op(p) {}
  int32_t Run() override {
    LpMigrationIo io = {op, stage, backupConfig, commit, discard};
    return lp_migration_apply(&op->plan, op->original, op->bytes, &io);
  }
  void Finish(int32_t result) override {
    op->parent->SetActivate(true);
    notice(
        op->parent,
        result == LP_OK
            ? "LiveAreaPlus instalado. Reinicie o Vita para ativar. Os plugins "
              "anteriores e a configuração foram preservados em backup."
            : "Não foi possível concluir a instalação. Confira os arquivos "
              ".before-liveareaplus e a configuração em ur0:tai antes de "
              "tentar novamente.");
    busy = 0;
    delete op;
  }
};
void enqueue(paf::job::JobItem *item) {
  paf::common::SharedPtr<paf::job::JobItem> job(item);
  g_jobQueue->Enqueue(job);
}
void confirmed(int32_t choice, void *v) {
  Operation *op = static_cast<Operation *>(v);
  if (choice) {
    busy = 0;
    delete op;
    return;
  }
  op->parent->SetActivate(false);
  enqueue(new InstallJob(op));
}
class InspectJob : public paf::job::JobItem {
  Operation *op;

public:
  explicit InspectJob(Operation *p)
      : JobItem("FM::LiveAreaPlusInspect", NULL), op(p) {}
  int32_t Run() override {
    // Activation stays unavailable until the Vita replacement/recovery
    // adapter and native features pass the required hardware validation.
    // A successful build alone must never migrate a working configuration.
    return LP_UNSUPPORTED;
#if 0
        SceIoStat st = {};
        int alternate = sceIoGetstat("ux0:tai/config.txt", &st);
        if (alternate >= 0 || (uint32_t)alternate != 0x80010002u) return LP_CONFLICT;
        op->bytes = readFile(configPath, op->original, sizeof(op->original));
        if (op->bytes < 0 || !*FM_LP_SHA256) return LP_IO;
        return lp_migration_plan(op->original, op->bytes, 0, &op->plan);
#endif
  }
  void Finish(int32_t result) override {
    op->parent->SetActivate(true);
    if (result != LP_OK) {
      notice(op->parent,
             result == LP_UNSUPPORTED
                 ? "Instalação indisponível nesta compilação de "
                   "desenvolvimento. A migração e a recuperação ainda precisam "
                   "ser validadas no Vita. Mantenha os plugins atuais ativos."
             : result == LP_CONFLICT
                 ? "Existe uma configuração em ux0:tai ou ela não pode ser "
                   "verificada. A instalação automática requer ur0:tai como "
                   "configuração ativa."
                 : "Não foi possível validar a configuração ou o plugin "
                   "incluído neste pacote.");
      busy = 0;
      delete op;
      return;
    }
    char message[768];
    snprintf(message, sizeof(message),
             "Instalar LiveAreaPlus %s?\nSerão desativados: %s%s%s\nA "
             "configuração e o plugin anterior serão copiados para backup. "
             "Reinício obrigatório.\nNesta compilação de teste, a atualização "
             "nativa e as alterações de aparência ainda não estão disponíveis.",
             FM_LP_VERSION,
             op->plan.configured_conflicts & LP_LEGACY_SEARCH ? "FMLiveArea; "
                                                              : "",
             op->plan.configured_conflicts & LP_LEGACY_DOWNLOAD
                 ? "Download Enabler; "
                 : "",
             op->plan.configured_conflicts & LP_LEGACY_UPDATE
                 ? "VitaHomebrewUpdate; "
                 : "");
    paf::wstring text = wide(message);
    new NoticeMenu(op->parent, msg_liveareaplus, msg_liveareaplus,
                   msg_lp_install, msg_cancel, confirmed, op, text.c_str());
  }
};
struct StatusBody {
  char text[2048];
  size_t used;
};
size_t receive(char *ptr, size_t size, size_t count, void *v) {
  StatusBody *b = static_cast<StatusBody *>(v);
  if (size && count > (sizeof(b->text) - b->used - 1) / size)
    return 0;
  size_t n = size * count;
  memcpy(b->text + b->used, ptr, n);
  b->used += n;
  b->text[b->used] = 0;
  return n;
}
class StatusJob : public paf::job::JobItem {
  paf::ui::Widget *parent;
  StatusBody body;
  LpRuntimeStatus status;
  bool diagnostic;
  int diagnosticLoad;
  void probeLog(const char *stage, int value) {
    SceUID fd = sceIoOpen("ux0:data/LiveAreaPlus/probe-loader.log",
                          SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0600);
    if (fd < 0)
      return;
    char line[128];
    int n = snprintf(line, sizeof(line), "%s: %08x\n", stage, (unsigned)value);
    if (n > 0 && n < (int)sizeof(line))
      sceIoWrite(fd, line, n);
    sceIoClose(fd);
  }
  int runDiagnostic() {
    char request[65], token[17], path[192], hash[65];
    SceIoStat st = {};
    if (!*FM_LP_PROBE_SHA256)
      return LP_ABSENT;
    int n = readFile("ux0:data/LiveAreaPlus/network-probe.request", request,
                     sizeof(request));
    if (n < 0 || lp_audit_token(request, (size_t)n, token) != LP_OK)
      return LP_ABSENT;
    diagnostic = true;
    snprintf(path, sizeof(path), "ux0:data/LiveAreaPlus/network-probe-%s.txt",
             token);
    if (sceIoGetstat(path, &st) >= 0) {
      probeLog("report-exists-await-analysis", 0);
      return LP_STATE;
    }
    if (fileHash("app0:module/liveareaplus-probe.suprx", hash) < 0 ||
        strcmp(hash, FM_LP_PROBE_SHA256) ||
        fileHash("ux0:app/FILEMGR01/module/liveareaplus-probe.suprx", hash) <
            0 ||
        strcmp(hash, FM_LP_PROBE_SHA256)) {
      probeLog("diagnostic-hash-mismatch", LP_INVALID);
      return LP_INVALID;
    }
    /* One attempt per agent-prepared claim. Preserve it on failure or reboot:
     * loading a second instance cannot be justified by a missing report. */
    n = writeFile("ux0:data/LiveAreaPlus/probe-load.claim", request, (size_t)n,
                  true);
    if (n < 0) {
      probeLog("already-claimed-or-write-failed", n);
      return LP_STATE;
    }
    SceUID pid = -1;
    int result = sceAppMgrGetIdByName(&pid, "NPXS19999");
    probeLog("shell-pid", result < 0 ? result : pid);
    if (result < 0)
      return result;
    diagnosticLoad = taiLoadStartModuleForPid(
        pid, "ux0:app/FILEMGR01/module/liveareaplus-probe.suprx", 0, NULL, 0);
    probeLog("diagnostic-load-start", diagnosticLoad);
    return diagnosticLoad < 0 ? diagnosticLoad : LP_OK;
  }

public:
  explicit StatusJob(paf::ui::Widget *p)
      : JobItem("FM::LiveAreaPlusStatus", NULL), parent(p), body{}, status{},
        diagnostic(false), diagnosticLoad(-1) {}
  int32_t Run() override {
    int probe = runDiagnostic();
    if (diagnostic)
      return probe;
    CURL *curl = curl_easy_init();
    if (!curl)
      return -1;
    curl_easy_setopt(curl, CURLOPT_URL,
                     "http://127.0.0.1:47871/liveareaplus/v1/status");
    curl_easy_setopt(curl, CURLOPT_PROXY, "");
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 1000L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 2000L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
    CURLcode result = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(curl);
    return result == CURLE_OK && code == 200
               ? lp_protocol_status(body.text, body.used, &status)
               : LP_IO;
  }
  void Finish(int32_t result) override {
    parent->SetActivate(true);
    if (diagnostic) {
      char message[512];
      if (result == LP_OK)
        snprintf(message, sizeof(message),
                 "Diagnóstico iniciado (módulo %08X). Ele verifica HTTPS e lê "
                 "os dados necessários da LiveArea, sem ativar os hooks do "
                 "atualizador. Ligue o FTP para conferir os registros.",
                 (unsigned)diagnosticLoad);
      else if (result == LP_STATE)
        snprintf(message, sizeof(message),
                 "Este diagnóstico já foi solicitado ou há um registro "
                 "aguardando análise. Ligue o FTP para conferir os arquivos; o "
                 "módulo não será carregado novamente.");
      else
        snprintf(
            message, sizeof(message),
            "Não foi possível iniciar o diagnóstico: %08X. O resultado foi "
            "registrado em probe-loader.log. Ligue o FTP para análise.",
            (unsigned)result);
      notice(parent, message);
      busy = 0;
      return;
    }
    const char *states[] = {"Desativado", "Configurado (aguarda teste)",
                            "Conflito", "Não disponível", "Erro"};
    char message[768];
    snprintf(message, sizeof(message),
             "Versão ativa: %s\nDownloads: %s\nInstalador local: %s\nLupa: "
             "%s\nAtualizações nativas: %s\nOcultar loja: %s",
             status.version, states[status.browser],
             status.local_installer ? "Configurado" : "Indisponível",
             states[status.search], states[status.native_updates],
             states[status.hide_store]);
    notice(parent,
           result < 0
               ? "LiveAreaPlus não respondeu ou informou um protocolo "
                 "incompatível. Se acabou de instalar, reinicie o Vita. A "
                 "presença do arquivo não significa que o plugin esteja ativo."
               : message);
    busy = 0;
  }
};
struct Edit {
  paf::ui::Widget *parent;
  char title[10], url[LP_URL_CAP], original[LP_CONFIG_MAX + 1], recovery[192];
  LpIdentity identity;
  LpProfile base;
  int originalBytes;
};
void urlEntered(const paf::wstring &text, void *v);
class EditLoadJob : public paf::job::JobItem {
  Edit *edit;

public:
  explicit EditLoadJob(Edit *e)
      : JobItem("FM::LiveAreaPlusProfile", NULL), edit(e) {}
  int32_t Run() override {
    char path[192], data[LP_CONFIG_MAX + 1];
    snprintf(path, sizeof(path), "ux0:app/%s/sce_sys/param.sfo", edit->title);
    char *sfo = static_cast<char *>(malloc(65537));
    if (!sfo)
      return LP_IO;
    int n = readFile(path, sfo, 65537);
    LpResult identified = n < 0
                              ? LP_IO
                              : lp_identity_parse((unsigned char *)sfo, n,
                                                  edit->title, &edit->identity);
    free(sfo);
    if (identified != LP_OK)
      return LP_IDENTITY;
    snprintf(path, sizeof(path), "ux0:app/%s/sce_sys/liveareaplus.ini",
             edit->title);
    n = readFile(path, data, sizeof(data));
    if (n < 0 ||
        lp_profile_parse(data, n, &edit->identity, &edit->base) != LP_OK)
      return LP_INVALID;
    snprintf(path, sizeof(path), "ux0:data/LiveAreaPlus/overrides/%s.ini",
             edit->title);
    n = readFile(path, edit->original, sizeof(edit->original));
    LpProfile effective = edit->base;
    if (n >= 0) {
      if (lp_profile_override(edit->original, n, &edit->identity, &edit->base,
                              &effective) != LP_OK)
        return LP_INVALID;
      edit->originalBytes = n;
    } else if ((uint32_t)n == 0x80010002u)
      edit->originalBytes = -1;
    else
      return LP_IO;
    strcpy(edit->url, effective.search_url);
    return LP_OK;
  }
  void Finish(int32_t result) override {
    edit->parent->SetActivate(true);
    if (result != LP_OK) {
      notice(edit->parent, "Não foi possível validar o app e seu perfil "
                           "sce_sys/liveareaplus.ini. Os arquivos existentes "
                           "foram preservados.");
      busy = 0;
      delete edit;
      return;
    }
    new TextInput(edit->parent, L"Link HTTPS da lupa", wide(edit->url),
                  urlEntered, edit, true);
  }
};
class EditSaveJob : public paf::job::JobItem {
  Edit *edit;

public:
  explicit EditSaveJob(Edit *e)
      : JobItem("FM::LiveAreaPlusSave", NULL), edit(e) {}
  int32_t Run() override {
    // Do not move an existing preference away until the recovery journal is
    // implemented. A power failure must never silently restore app defaults.
    if (edit->originalBytes >= 0)
      return LP_UNSUPPORTED;
    char out[LP_CONFIG_MAX + 1], current[LP_CONFIG_MAX + 1], path[192],
        temp[192];
    size_t bytes = 0;
    int r = lp_profile_set_search_override(
        edit->originalBytes < 0 ? NULL : edit->original,
        edit->originalBytes < 0 ? 0 : edit->originalBytes, &edit->identity,
        &edit->base, edit->url, out, sizeof(out), &bytes);
    if (r != LP_OK)
      return r;
    sceIoMkdir("ux0:data/LiveAreaPlus", 0777);
    sceIoMkdir("ux0:data/LiveAreaPlus/overrides", 0777);
    snprintf(path, sizeof(path), "ux0:data/LiveAreaPlus/overrides/%s.ini",
             edit->title);
    unsigned long long tick = sceKernelGetProcessTimeWide();
    snprintf(temp, sizeof(temp), "%s.new-%llu", path, tick);
    snprintf(edit->recovery, sizeof(edit->recovery), "%s.before-%llu", path,
             tick);
    // Creation is exclusive; clean up only a temporary owned by this call.
    SceUID fd = sceIoOpen(temp, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_EXCL, 0666);
    if (fd < 0)
      return LP_IO;
    size_t at = 0;
    while (at < bytes) {
      int n = sceIoWrite(fd, out + at, bytes - at);
      if (n <= 0) {
        sceIoClose(fd);
        sceIoRemove(temp);
        return LP_IO;
      }
      at += n;
    }
    r = sceIoClose(fd);
    if (r >= 0)
      r = sceIoSync("ux0:", 0);
    if (r < 0) {
      sceIoRemove(temp);
      return LP_IO;
    }
    int n = readFile(path, current, sizeof(current));
    if (edit->originalBytes < 0) {
      if ((uint32_t)n != 0x80010002u) {
        sceIoRemove(temp);
        return LP_CONFLICT;
      }
    } else {
      if (n != edit->originalBytes || memcmp(current, edit->original, n)) {
        sceIoRemove(temp);
        return LP_CONFLICT;
      }
      // Vita rename does not replace an existing destination. Preserve the
      // original file under a unique name, including on interruption.
      r = sceIoRename(path, edit->recovery);
      if (r < 0) {
        sceIoRemove(temp);
        return LP_IO;
      }
      n = readFile(edit->recovery, current, sizeof(current));
      if (n != edit->originalBytes || memcmp(current, edit->original, n)) {
        sceIoRename(edit->recovery, path);
        sceIoRemove(temp);
        return LP_CONFLICT;
      }
    }
    r = sceIoRename(temp, path);
    if (r < 0) {
      if (edit->originalBytes >= 0)
        sceIoRename(edit->recovery, path);
      sceIoRemove(temp);
      return LP_IO;
    }
    if (sceIoSync("ux0:", 0) < 0)
      return LP_IO;
    return LP_OK;
  }
  void Finish(int32_t result) override {
    edit->parent->SetActivate(true);
    char message[512];
    if (result == LP_OK)
      snprintf(message, sizeof(message),
               "Preferência salva. Apenas o link da lupa foi alterado. O uso "
               "depende da compatibilidade da versão ativa do plugin.");
    else if (result == LP_UNSUPPORTED)
      snprintf(message, sizeof(message),
               "A substituição de preferências existentes ainda não está "
               "disponível nesta compilação de desenvolvimento. O arquivo "
               "anterior foi preservado.");
    else
      snprintf(message, sizeof(message),
               "Não foi possível salvar ou a configuração mudou durante a "
               "edição. Se a alteração foi interrompida, o arquivo anterior "
               "pode ser recuperado em:\n%s",
               edit->recovery);
    notice(edit->parent, message);
    busy = 0;
    delete edit;
  }
};
void urlEntered(const paf::wstring &text, void *v) {
  Edit *edit = static_cast<Edit *>(v);
  paf::string utf8;
  paf::common::Utf16ToUtf8(text, &utf8);
  if (utf8.empty()) {
    busy = 0;
    delete edit;
    return;
  }
  if (!lp_https_valid(utf8.c_str())) {
    notice(edit->parent, "Use um endereço HTTPS válido.");
    busy = 0;
    delete edit;
    return;
  }
  strcpy(edit->url, utf8.c_str());
  edit->parent->SetActivate(false);
  enqueue(new EditSaveJob(edit));
}
void titleEntered(const paf::wstring &text, void *v) {
  Edit *edit = static_cast<Edit *>(v);
  paf::string id;
  paf::common::Utf16ToUtf8(text, &id);
  if (id.empty()) {
    busy = 0;
    delete edit;
    return;
  }
  if (!lp_title_valid(id.c_str())) {
    notice(edit->parent,
           "Informe o TITLE_ID de nove caracteres, por exemplo FILEMGR01.");
    busy = 0;
    delete edit;
    return;
  }
  strcpy(edit->title, id.c_str());
  edit->parent->SetActivate(false);
  enqueue(new EditLoadJob(edit));
}
} // namespace
void Status(paf::ui::Widget *parent) {
  if (__sync_lock_test_and_set(&busy, 1))
    return;
  parent->SetActivate(false);
  enqueue(new StatusJob(parent));
}
void Install(paf::ui::Widget *parent) {
  if (__sync_lock_test_and_set(&busy, 1))
    return;
  parent->SetActivate(false);
  enqueue(new InspectJob(new Operation(parent)));
}
void Configure(paf::ui::Widget *parent) {
  if (__sync_lock_test_and_set(&busy, 1))
    return;
  Edit *edit = new Edit{};
  edit->parent = parent;
  new TextInput(parent, L"TITLE_ID do app", L"FILEMGR01", titleEntered, edit,
                true);
}
} // namespace livearea_plus
