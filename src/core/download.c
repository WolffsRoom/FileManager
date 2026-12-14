#include <curl/curl.h>
#include <psp2/io/fcntl.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "download.h"

#define FM_USER_AGENT "FileManager/1.06 (PS Vita)"
#define FM_WRITE_BUFFER (256 * 1024)

typedef struct HeaderState {
    char disposition[384];
    char contentType[96];
    uint64_t fullLength;
    int probeStopped;
} HeaderState;
typedef struct DownloadState { SceUID fd; unsigned char *buffer; size_t used; int failed; DownloadProgress progress; DownloadCancel cancel; } DownloadState;
static int s_curlReady;

static int ensureCurl(void) { if (!s_curlReady) { if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) return -1; s_curlReady=1; } return 0; }
static const char *findCase(const char *s,const char*n){size_t l=strlen(n);for(;*s;s++)if(!strncasecmp(s,n,l))return s;return NULL;}
static int hexValue(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return-1;}
static void decodeFilename(char*out,size_t cap,const char*src,size_t len){size_t n=0;while(len&&(*src==' '||*src=='\t'||*src=='"')){src++;len--;}while(len&&n+1<cap){char c=*src++;len--;if(c=='"'||c==';'||c=='\r'||c=='\n')break;if(c=='%'&&len>=2){int a=hexValue(src[0]),b=hexValue(src[1]);if(a>=0&&b>=0){c=(char)((a<<4)|b);src+=2;len-=2;}}if((unsigned char)c<0x20||strchr("\\/:*?\"<>|",c))c='_';out[n++]=c;}while(n&&(out[n-1]==' '||out[n-1]=='.'))n--;out[n]=0;}
static void filenameFromDisposition(const char*v,char*out,size_t cap){out[0]=0;const char*k=findCase(v,"filename*=");if(k){k+=10;const char*e=strstr(k,"''");if(e)k=e+2;decodeFilename(out,cap,k,strlen(k));if(out[0])return;}k=findCase(v,"filename=");if(k)decodeFilename(out,cap,k+9,strlen(k+9));}
static void filenameFromUrl(const char *url, char *out, size_t cap)
{
    out[0] = 0;
    const char *authority = strstr(url, "://");
    if (!authority) return;
    authority += 3;
    const char *end = authority + strcspn(authority, "?#");
    const char *name = end;
    while (name > authority && name[-1] != '/') --name;
    if (name > authority) decodeFilename(out, cap, name, end - name);
}
static int urlLooksLikeFile(const char*n){const char*d=strrchr(n,'.');return d&&d[1]&&strcasecmp(d,".html")&&strcasecmp(d,".htm")&&strcasecmp(d,".php")&&strcasecmp(d,".asp")&&strcasecmp(d,".aspx");}

static size_t headerCallback(char *ptr, size_t size, size_t count, void *userdata)
{
    size_t n = size * count;
    HeaderState *header = userdata;
    if (n >= 5 && strncasecmp(ptr, "HTTP/", 5) == 0) {
        // Each redirect, proxy response, or 1xx starts a new header block.
        header->disposition[0] = 0;
        header->contentType[0] = 0;
        header->fullLength = 0;
        return n;
    }
    const char *colon = memchr(ptr, ':', n);
    if (!colon) return n;
    const size_t key = colon - ptr;
    const char *value = colon + 1;
    const char *end = ptr + n;
    while (value < end && (*value == ' ' || *value == '\t')) ++value;
    while (value < end && (end[-1] == '\r' || end[-1] == '\n')) --end;

    char *out = NULL;
    size_t cap = 0;
    if (key == 19 && strncasecmp(ptr, "Content-Disposition", key) == 0) {
        out = header->disposition;
        cap = sizeof(header->disposition);
    } else if (key == 12 && strncasecmp(ptr, "Content-Type", key) == 0) {
        out = header->contentType;
        cap = sizeof(header->contentType);
    } else if (key == 13 && strncasecmp(ptr, "Content-Range", key) == 0) {
        const char *slash = memchr(value, '/', end - value);
        if (slash && slash + 1 < end && slash[1] >= '0' && slash[1] <= '9') {
            char length[24];
            const size_t digits = end - slash - 1;
            if (digits < sizeof(length)) {
                memcpy(length, slash + 1, digits);
                length[digits] = 0;
                char *rest;
                errno = 0;
                const uint64_t total = strtoull(length, &rest, 10);
                if (!*rest && errno != ERANGE) header->fullLength = total;
            }
        }
    }
    if (out) {
        const size_t length = (size_t)(end - value) < cap ? (size_t)(end - value) : cap - 1;
        memcpy(out, value, length);
        out[length] = 0;
    }
    return n;
}

static void commonOptions(CURL *curl, const char *url, HeaderState *header)
{
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, FM_USER_AGENT);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 8L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, !strncasecmp(url, "https://", 8) ? "https" : "http,https");
#else
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS, (long)(CURLPROTO_HTTP | CURLPROTO_HTTPS));
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS, (long)(!strncasecmp(url, "https://", 8) ? CURLPROTO_HTTPS : (CURLPROTO_HTTP | CURLPROTO_HTTPS)));
#endif
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 20L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CAINFO, "app0:resource/cacert.pem");
    curl_easy_setopt(curl, CURLOPT_SSLVERSION, (long)CURL_SSLVERSION_TLSv1_2);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    if (header) {
        curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, headerCallback);
        curl_easy_setopt(curl, CURLOPT_HEADERDATA, header);
    }
}

static size_t stopAfterHeaders(char *ptr, size_t size, size_t count, void *userdata)
{
    (void)ptr;
    HeaderState *header = userdata;
    if (size && count) header->probeStopped = 1;
    return 0;
}

int inspectDownloadUrl(const char *url, DownloadInfo *info)
{
    if (!url || !info || ensureCurl() < 0) return -1;
    memset(info, 0, sizeof(*info));
    HeaderState header = {0};
    CURL *curl = curl_easy_init();
    if (!curl) return -1;
    commonOptions(curl, url, &header);
    curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    CURLcode result = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);

    if (result == CURLE_OK && (status == 403 || status == 405 || status == 501)) {
        // Some signed CDN links allow GET but reject HEAD. Stop after headers
        // even if a server ignores the one-byte range.
        memset(&header, 0, sizeof(header));
        curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
        curl_easy_setopt(curl, CURLOPT_RANGE, "0-0");
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, stopAfterHeaders);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &header);
        result = curl_easy_perform(curl);
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        if (result == CURLE_WRITE_ERROR && header.probeStopped) result = CURLE_OK;
    }

    if (result == CURLE_OK && status >= 200 && status < 300) {
        curl_off_t total = 0;
        curl_easy_getinfo(curl, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &total);
        if (status == 206) info->contentLength = header.fullLength;
        else if (total > 0) info->contentLength = (uint64_t)total;
        memcpy(info->contentType, header.contentType, sizeof(info->contentType));
        filenameFromDisposition(header.disposition, info->filename, sizeof(info->filename));
        const int attachment = info->filename[0] || strncasecmp(header.disposition, "attachment", 10) == 0;
        if (!info->filename[0]) {
            char *effective = NULL;
            curl_easy_getinfo(curl, CURLINFO_EFFECTIVE_URL, &effective);
            filenameFromUrl(effective ? effective : url, info->filename, sizeof(info->filename));
            if (!urlLooksLikeFile(info->filename)) {
                char original[sizeof(info->filename)];
                filenameFromUrl(url, original, sizeof(original));
                if (urlLooksLikeFile(original)) strcpy(info->filename, original);
            }
        }
        const int html = strncasecmp(info->contentType, "text/html", 9) == 0 ||
            strncasecmp(info->contentType, "application/xhtml", 17) == 0;
        info->isFile = attachment || (!html && (info->contentType[0] || urlLooksLikeFile(info->filename)));
        if (!info->filename[0]) strcpy(info->filename, "download.bin");
        curl_easy_cleanup(curl);
        return 0;
    }
    curl_easy_cleanup(curl);
    return status >= 400 ? -(int)status : -(int)result - 1;
}

static int flushDownload(DownloadState*d){if(!d->used)return 0;int n=sceIoWrite(d->fd,d->buffer,d->used);if(n!=(int)d->used){d->failed=1;return-1;}d->used=0;return 0;}
static size_t writeCallback(void*ptr,size_t size,size_t count,void*userdata){DownloadState*d=(DownloadState*)userdata;size_t total=size*count,off=0;while(off<total){size_t n=total-off;if(n>FM_WRITE_BUFFER-d->used)n=FM_WRITE_BUFFER-d->used;memcpy(d->buffer+d->used,(unsigned char*)ptr+off,n);d->used+=n;off+=n;if(d->used==FM_WRITE_BUFFER&&flushDownload(d)<0)return 0;}return total;}
static int progressCallback(void*userdata,curl_off_t total,curl_off_t now,curl_off_t upTotal,curl_off_t upNow){(void)upTotal;(void)upNow;DownloadState*d=(DownloadState*)userdata;if(d->progress)d->progress((uint64_t)now,total>0?(uint64_t)total:0);return d->cancel&&d->cancel()?1:0;}

int downloadUrlEx(const char*url,const char*destination,DownloadProgress progress,DownloadCancel cancel){if(!url||!destination||ensureCurl()<0)return-1;DownloadState d;memset(&d,0,sizeof(d));d.fd=-1;d.progress=progress;d.cancel=cancel;d.buffer=malloc(FM_WRITE_BUFFER);if(!d.buffer)return-1;d.fd=sceIoOpen(destination,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0777);if(d.fd<0){free(d.buffer);return d.fd;}HeaderState h;memset(&h,0,sizeof(h));CURL*c=curl_easy_init();if(!c){sceIoClose(d.fd);free(d.buffer);sceIoRemove(destination);return-1;}commonOptions(c,url,&h);curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,writeCallback);curl_easy_setopt(c,CURLOPT_WRITEDATA,&d);curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,progressCallback);curl_easy_setopt(c,CURLOPT_XFERINFODATA,&d);curl_easy_setopt(c,CURLOPT_BUFFERSIZE,256*1024L);CURLcode r=curl_easy_perform(c);long status=0;curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);if(r==CURLE_OK&&status>=200&&status<300)flushDownload(&d);curl_easy_cleanup(c);sceIoClose(d.fd);free(d.buffer);if(r!=CURLE_OK||status<200||status>=300||d.failed){sceIoRemove(destination);if(r==CURLE_ABORTED_BY_CALLBACK)return 1;return status>=400?-(int)status:-(int)r-1;}return 0;}
int downloadUrl(const char*u,const char*d,DownloadProgress p){return downloadUrlEx(u,d,p,NULL);}
