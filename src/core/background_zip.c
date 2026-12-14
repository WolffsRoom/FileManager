#include "background_zip.h"
#include "miniz_tinfl.h"
#include <string.h>
#define INVALID ((int)0x80010016)
typedef struct {
    tinfl_decompressor inflater;
    unsigned char input[65536], output[32768], extra[4096];
    char name[768], local[768];
} Scratch;
static uint16_t u16(const unsigned char *p) { return p[0] | (uint16_t)p[1]<<8; }
static uint32_t u32(const unsigned char *p) { return u16(p) | (uint32_t)u16(p+2)<<16; }
static uint64_t u64(const unsigned char *p) { return u32(p) | (uint64_t)u32(p+4)<<32; }
static const uint32_t crc_table[256] = {
    0x00000000u, 0x77073096u, 0xee0e612cu, 0x990951bau, 0x076dc419u, 0x706af48fu, 0xe963a535u, 0x9e6495a3u,
    0x0edb8832u, 0x79dcb8a4u, 0xe0d5e91eu, 0x97d2d988u, 0x09b64c2bu, 0x7eb17cbdu, 0xe7b82d07u, 0x90bf1d91u,
    0x1db71064u, 0x6ab020f2u, 0xf3b97148u, 0x84be41deu, 0x1adad47du, 0x6ddde4ebu, 0xf4d4b551u, 0x83d385c7u,
    0x136c9856u, 0x646ba8c0u, 0xfd62f97au, 0x8a65c9ecu, 0x14015c4fu, 0x63066cd9u, 0xfa0f3d63u, 0x8d080df5u,
    0x3b6e20c8u, 0x4c69105eu, 0xd56041e4u, 0xa2677172u, 0x3c03e4d1u, 0x4b04d447u, 0xd20d85fdu, 0xa50ab56bu,
    0x35b5a8fau, 0x42b2986cu, 0xdbbbc9d6u, 0xacbcf940u, 0x32d86ce3u, 0x45df5c75u, 0xdcd60dcfu, 0xabd13d59u,
    0x26d930acu, 0x51de003au, 0xc8d75180u, 0xbfd06116u, 0x21b4f4b5u, 0x56b3c423u, 0xcfba9599u, 0xb8bda50fu,
    0x2802b89eu, 0x5f058808u, 0xc60cd9b2u, 0xb10be924u, 0x2f6f7c87u, 0x58684c11u, 0xc1611dabu, 0xb6662d3du,
    0x76dc4190u, 0x01db7106u, 0x98d220bcu, 0xefd5102au, 0x71b18589u, 0x06b6b51fu, 0x9fbfe4a5u, 0xe8b8d433u,
    0x7807c9a2u, 0x0f00f934u, 0x9609a88eu, 0xe10e9818u, 0x7f6a0dbbu, 0x086d3d2du, 0x91646c97u, 0xe6635c01u,
    0x6b6b51f4u, 0x1c6c6162u, 0x856530d8u, 0xf262004eu, 0x6c0695edu, 0x1b01a57bu, 0x8208f4c1u, 0xf50fc457u,
    0x65b0d9c6u, 0x12b7e950u, 0x8bbeb8eau, 0xfcb9887cu, 0x62dd1ddfu, 0x15da2d49u, 0x8cd37cf3u, 0xfbd44c65u,
    0x4db26158u, 0x3ab551ceu, 0xa3bc0074u, 0xd4bb30e2u, 0x4adfa541u, 0x3dd895d7u, 0xa4d1c46du, 0xd3d6f4fbu,
    0x4369e96au, 0x346ed9fcu, 0xad678846u, 0xda60b8d0u, 0x44042d73u, 0x33031de5u, 0xaa0a4c5fu, 0xdd0d7cc9u,
    0x5005713cu, 0x270241aau, 0xbe0b1010u, 0xc90c2086u, 0x5768b525u, 0x206f85b3u, 0xb966d409u, 0xce61e49fu,
    0x5edef90eu, 0x29d9c998u, 0xb0d09822u, 0xc7d7a8b4u, 0x59b33d17u, 0x2eb40d81u, 0xb7bd5c3bu, 0xc0ba6cadu,
    0xedb88320u, 0x9abfb3b6u, 0x03b6e20cu, 0x74b1d29au, 0xead54739u, 0x9dd277afu, 0x04db2615u, 0x73dc1683u,
    0xe3630b12u, 0x94643b84u, 0x0d6d6a3eu, 0x7a6a5aa8u, 0xe40ecf0bu, 0x9309ff9du, 0x0a00ae27u, 0x7d079eb1u,
    0xf00f9344u, 0x8708a3d2u, 0x1e01f268u, 0x6906c2feu, 0xf762575du, 0x806567cbu, 0x196c3671u, 0x6e6b06e7u,
    0xfed41b76u, 0x89d32be0u, 0x10da7a5au, 0x67dd4accu, 0xf9b9df6fu, 0x8ebeeff9u, 0x17b7be43u, 0x60b08ed5u,
    0xd6d6a3e8u, 0xa1d1937eu, 0x38d8c2c4u, 0x4fdff252u, 0xd1bb67f1u, 0xa6bc5767u, 0x3fb506ddu, 0x48b2364bu,
    0xd80d2bdau, 0xaf0a1b4cu, 0x36034af6u, 0x41047a60u, 0xdf60efc3u, 0xa867df55u, 0x316e8eefu, 0x4669be79u,
    0xcb61b38cu, 0xbc66831au, 0x256fd2a0u, 0x5268e236u, 0xcc0c7795u, 0xbb0b4703u, 0x220216b9u, 0x5505262fu,
    0xc5ba3bbeu, 0xb2bd0b28u, 0x2bb45a92u, 0x5cb36a04u, 0xc2d7ffa7u, 0xb5d0cf31u, 0x2cd99e8bu, 0x5bdeae1du,
    0x9b64c2b0u, 0xec63f226u, 0x756aa39cu, 0x026d930au, 0x9c0906a9u, 0xeb0e363fu, 0x72076785u, 0x05005713u,
    0x95bf4a82u, 0xe2b87a14u, 0x7bb12baeu, 0x0cb61b38u, 0x92d28e9bu, 0xe5d5be0du, 0x7cdcefb7u, 0x0bdbdf21u,
    0x86d3d2d4u, 0xf1d4e242u, 0x68ddb3f8u, 0x1fda836eu, 0x81be16cdu, 0xf6b9265bu, 0x6fb077e1u, 0x18b74777u,
    0x88085ae6u, 0xff0f6a70u, 0x66063bcau, 0x11010b5cu, 0x8f659effu, 0xf862ae69u, 0x616bffd3u, 0x166ccf45u,
    0xa00ae278u, 0xd70dd2eeu, 0x4e048354u, 0x3903b3c2u, 0xa7672661u, 0xd06016f7u, 0x4969474du, 0x3e6e77dbu,
    0xaed16a4au, 0xd9d65adcu, 0x40df0b66u, 0x37d83bf0u, 0xa9bcae53u, 0xdebb9ec5u, 0x47b2cf7fu, 0x30b5ffe9u,
    0xbdbdf21cu, 0xcabac28au, 0x53b39330u, 0x24b4a3a6u, 0xbad03605u, 0xcdd70693u, 0x54de5729u, 0x23d967bfu,
    0xb3667a2eu, 0xc4614ab8u, 0x5d681b02u, 0x2a6f2b94u, 0xb40bbe37u, 0xc30c8ea1u, 0x5a05df1bu, 0x2d02ef8du
};
uint32_t fm_zip_crc32(uint32_t crc, const void *data, size_t size) {
    const unsigned char *p=data; crc=~crc;
    while(size--) crc=crc_table[(crc^*p++)&255]^(crc>>8);
    return ~crc;
}
static int read_at(FmZipIo *io, uint64_t pos, void *out, size_t size) {
    if(pos>io->size || size>io->size-pos) return INVALID;
    return io->read(io->user,pos,out,size);
}
static int safe_name(const char *name) {
    if(!*name || *name=='/' || *name=='\\') return 0;
    const char *segment=name;
    for(const char *p=name;;++p) {
        if(*p=='\\' || *p==':' || (unsigned char)*p<32 && *p) return 0;
        if(!*p || *p=='/') {
            size_t n=(size_t)(p-segment);
            if((!n && *p) || (n==1 && segment[0]=='.') || (n==2 && segment[0]=='.' && segment[1]=='.'))return 0;
            if(!*p) return 1;
            segment=p+1;
        }
    }
}
static int payload(FmZipIo *io, Scratch *s, uint64_t offset, uint64_t compressed,
    uint64_t expected, unsigned method, uint32_t expected_crc) {
    uint64_t remaining=compressed, produced=0;
    uint32_t crc=0;
    tinfl_init(&s->inflater);
    size_t available=0, cursor=0, dict=0;
    for(;;) {
        if(!available && remaining) {
            available=remaining>sizeof(s->input)?sizeof(s->input):(size_t)remaining;
            int result=read_at(io,offset,s->input,available);if(result<0)return result;
            offset+=available;remaining-=available;cursor=0;
        }
        size_t consumed=available, output=sizeof(s->output)-dict;
        tinfl_status status=TINFL_STATUS_DONE;
        if(!method) {
            output=available<output?available:output;consumed=output;
            memcpy(s->output+dict,s->input+cursor,output);
            if(remaining || available>consumed)status=TINFL_STATUS_HAS_MORE_OUTPUT;
        } else {
            status=tinfl_decompress(&s->inflater,s->input+cursor,&consumed,
                s->output,s->output+dict,&output,remaining?TINFL_FLAG_HAS_MORE_INPUT:0);
        }
        if(status<0 || output>expected-produced)return INVALID;
        if(output) {
            crc=fm_zip_crc32(crc,s->output+dict,output);
            int result=io->write(io->user,s->output+dict,output);if(result<0)return result;
            produced+=output;
        }
        available-=consumed;cursor+=consumed;dict=(dict+output)&32767;
        if(status==TINFL_STATUS_DONE)
            return remaining || available || produced!=expected || crc!=expected_crc ? INVALID:0;
        if(!consumed && !output && (!remaining || available))return INVALID;
    }
}
static int extract_archive(FmZipIo *io, uint32_t sfo_crc, int data_mode) {
    if(!io || !io->read || !io->begin || !io->write || !io->end || !io->alloc || !io->release || io->size<22)return INVALID;
    Scratch *s=io->alloc(sizeof(*s));if(!s)return (int)0x8001000c;
    int result=INVALID, found_sfo=0, found_eboot=0;
    uint64_t tail_size=io->size>65557?65557:io->size;
    unsigned char *tail=io->alloc((size_t)tail_size);if(!tail){io->release(s);return (int)0x8001000c;}
    if((result=read_at(io,io->size-tail_size,tail,(size_t)tail_size))<0)goto done;
    int64_t eocd=-1;
    for(int64_t i=(int64_t)tail_size-22;i>=0;--i)
        if(u32(tail+i)==0x06054b50 && i+22+u16(tail+i+20)==(int64_t)tail_size){eocd=i;break;}
    result=INVALID;if(eocd<0)goto done;
    unsigned char *end=tail+eocd;
    if(u16(end+4)||u16(end+6)||u16(end+8)!=u16(end+10))goto done;
    uint64_t count=u16(end+10), cdsize=u32(end+12), cd=u32(end+16);
    uint64_t directory_end=io->size-tail_size+eocd;
    if(count==65535 || cdsize==UINT32_MAX || cd==UINT32_MAX) {
        unsigned char locator[20], record[56];
        if(directory_end<20 || read_at(io,directory_end-20,locator,sizeof(locator))<0 ||
            u32(locator)!=0x07064b50 || u32(locator+4) || u32(locator+16)!=1 ||
            read_at(io,u64(locator+8),record,sizeof(record))<0 || u32(record)!=0x06064b50 ||
            u64(record+4)<44 || u32(record+16)||u32(record+20)||u64(record+24)!=u64(record+32))goto done;
        count=u64(record+32);cdsize=u64(record+40);cd=u64(record+48);directory_end=u64(locator+8);
    }
    if(!count || count>1000000 || cd>directory_end || cdsize>directory_end-cd)goto done;
    uint64_t position=cd, limit=cd+cdsize;
    for(uint64_t entry=0;entry<count;++entry) {
        unsigned char header[46], local[30];
        result=INVALID;
        if(position>limit || limit-position<46 || read_at(io,position,header,46)<0 || u32(header)!=0x02014b50)goto done;
        unsigned flags=u16(header+8), method=u16(header+10), name_size=u16(header+28), extra_size=u16(header+30), comment=u16(header+32);
        uint64_t compressed=u32(header+20), expected=u32(header+24), offset=u32(header+42);
        if(!name_size || name_size>=sizeof(s->name) || extra_size>sizeof(s->extra) || flags&1 ||
            (method!=0 && method!=8) || u16(header+34) || ((u32(header+38)>>16)&0170000)==0120000 ||
            (uint64_t)46+name_size+extra_size+comment>limit-position)goto done;
        if(read_at(io,position+46,s->name,name_size)<0 || read_at(io,position+46+name_size,s->extra,extra_size)<0)goto done;
        s->name[name_size]=0;if(strlen(s->name)!=name_size)goto done;
        position+=46+name_size+extra_size+comment;
        if(compressed==UINT32_MAX || expected==UINT32_MAX || offset==UINT32_MAX) {
            int zip64=0;
            for(unsigned i=0;i+4<=extra_size;) {
                unsigned n=u16(s->extra+i+2);if(n>extra_size-i-4)goto done;
                if(u16(s->extra+i)==1) {
                    unsigned p=i+4, last=p+n;
                    if(expected==UINT32_MAX){if(last-p<8)goto done;expected=u64(s->extra+p);p+=8;}
                    if(compressed==UINT32_MAX){if(last-p<8)goto done;compressed=u64(s->extra+p);p+=8;}
                    if(offset==UINT32_MAX){if(last-p<8)goto done;offset=u64(s->extra+p);}
                    zip64=1;break;
                }
                i+=4+n;
            }
            if(!zip64)goto done;
        }
        const char *name=s->name;while(name[0]=='.'&&name[1]=='/')name+=2;
        if(!safe_name(name) || (!data_mode&&fm_zip_reserved_alias(name)) || offset>=cd || read_at(io,offset,local,30)<0 || u32(local)!=0x04034b50 ||
            u16(local+8)!=method || u16(local+6)!=flags || u16(local+26)!=name_size ||
            read_at(io,offset+30,s->local,name_size)<0 || memcmp(s->local,s->name,name_size))goto done;
        uint64_t data=offset+30+name_size+u16(local+28);
        if(data>cd || compressed>cd-data)goto done;
        if(!data_mode&&!strcmp(name,"sce_sys/param.sfo")) {if(found_sfo||!expected||u32(header+16)!=sfo_crc)goto done;found_sfo=1;}
        if(!data_mode&&!strcmp(name,"eboot.bin")) {if(found_eboot||!expected)goto done;found_eboot=1;}
        if(data_mode && header[5]==3){unsigned mode=(u32(header+38)>>16)&0170000;if(mode&&mode!=0100000&&mode!=0040000)goto done;}
        if(name[strlen(name)-1]=='/')continue;
        int action=io->begin(io->user,name,expected);
        if(action<0){result=action;goto done;}
        if(!action)continue;
        result=payload(io,s,data,compressed,expected,method,u32(header+16));
        int closed=io->end(io->user,result>=0);
        if(result<0)goto done;
        if(closed<0){result=closed;goto done;}
    }
    result=(data_mode || (found_sfo && found_eboot)) && position==limit?0:INVALID;
done:
    io->release(tail);io->release(s);return result;
}
int fm_zip_extract(FmZipIo *io,uint32_t sfo_crc){return extract_archive(io,sfo_crc,0);}
int fm_zip_extract_data(FmZipIo *io){return extract_archive(io,0,1);}
