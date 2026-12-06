#ifndef FM_SEARCH_ROUTE_H
#define FM_SEARCH_ROUTE_H
#include <stddef.h>
#include <string.h>

/* Only SceShell's known search endpoints for our exact default title route.
 * Unrelated URLs and searches for other applications pass through. */
static int fm_search_hex(unsigned c) {
    if(c>='0' && c<='9')return c-'0';
    if(c>='a' && c<='f')return c-'a'+10;
    if(c>='A' && c<='F')return c-'A'+10;
    return -1;
}
static int fm_search_decode(const char *text,size_t size,char out[96]) {
    size_t n=0;
    for(size_t i=0;i<size;++i) {
        unsigned c=(unsigned char)text[i];
        if(c=='%') {
            if(i+2>=size)return 0;
            int a=fm_search_hex(text[i+1]),b=fm_search_hex(text[i+2]);
            if(a<0 || b<0)return 0;
            c=(unsigned)(a*16+b);i+=2;
        } else if(c=='+')c=' ';
        if(!c || c<32 || n>=94)return 0;
        if(c>='A' && c<='Z')c+='a'-'A';
        out[n++]=(char)c;
    }
    /* The localized SFO title uses UTF-8 nonbreaking spaces. */
    size_t write=0;
    for(size_t read=0;read<n;++read) {
        unsigned c=(unsigned char)out[read];
        if(c==0xc2 && read+1<n && (unsigned char)out[read+1]==0xa0){c=' ';++read;}
        if(c==' ' && (!write || out[write-1]==' '))continue;
        out[write++]=(char)c;
    }
    if(write && out[write-1]==' ')--write;
    out[write]=0;return 1;
}
static int fm_search_title(const char *value,size_t size) {
    char title[96];
    return fm_search_decode(value,size,title) &&
        (!strcmp(title,"file manager") || !strcmp(title,"filemanager") ||
         !strcmp(title,"gerenciador de arquivos") || !strcmp(title,"filemgr01"));
}
static int fm_search_matches_uri(const char *uri) {
    if(!uri)return 0;
    size_t size=0;while(uri[size] && size<1024)++size;
    if(size==1024)return 0;
    const char *part=NULL,*end=uri+size;
    if(!strncmp(uri,"search:",7))part=uri+7;
    else {
        const char *google[]={"http://www.google.com/search?","https://www.google.com/search?",
            "http://www.google.com/m?","https://www.google.com/m?",
            "http://www.google.com/m/search?","https://www.google.com/m/search?",
            "http://www.google.com.br/search?","https://www.google.com.br/search?"};
        for(size_t i=0;i<sizeof(google)/sizeof(google[0]);++i) {
            size_t length=strlen(google[i]);
            if(size>=length && !strncmp(uri,google[i],length)){part=uri+length;break;}
        }
        if(!part)return 0;
    }
    if(part<end && *part=='?')++part;
    int match=0;
    while(part<end) {
        const char *stop=part,*equal=NULL;
        while(stop<end && *stop!='&' && *stop!='#'){if(*stop=='=' && !equal)equal=stop;++stop;}
        if(!equal)match|=fm_search_title(part,(size_t)(stop-part));
        else {
            char key[96];
            if(!fm_search_decode(part,(size_t)(equal-part),key))return 0;
            if(!strcmp(key,"titleid") || !strcmp(key,"title_id")) {
                char id[96];
                if(!fm_search_decode(equal+1,(size_t)(stop-equal-1),id) || strcmp(id,"filemgr01"))return 0;
                match=1;
            } else if(!strcmp(key,"keyword") || !strcmp(key,"q") || !strcmp(key,"query"))
                match|=fm_search_title(equal+1,(size_t)(stop-equal-1));
        }
        if(stop==end || *stop=='#')break;
        part=stop+1;
    }
    return match;
}
#endif
