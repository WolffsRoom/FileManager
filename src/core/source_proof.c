/* ZIP manifest change detection for an asynchronous local snapshot. Payloads
 * still undergo CRC validation during extraction; this is not authentication. */
#include "core/source_proof.h"
#include "../../legacy/sha1.h"
#include <string.h>
#define INVALID ((int)0x80010016)
#define PROOF_MAGIC 0x31504653u
static unsigned u16(const unsigned char*p){return p[0]|(unsigned)p[1]<<8;}
static uint32_t u32(const unsigned char*p){return u16(p)|(uint32_t)u16(p+2)<<16;}
static uint64_t u64(const unsigned char*p){return u32(p)|(uint64_t)u32(p+4)<<32;}
static int read_at(FmProofIo *io,uint64_t pos,void *p,size_t n){return pos>io->size||n>io->size-pos?INVALID:io->read(io->user,pos,p,n);}
static int hash_range(FmProofIo *io,SHA1_CTX *sha,uint64_t pos,uint64_t n,unsigned char *buffer){
 while(n){size_t chunk=n>65536?65536:(size_t)n;int r=read_at(io,pos,buffer,chunk);if(r<0)return r;sha1_update(sha,buffer,chunk);pos+=chunk;n-=chunk;}return 0;
}
int fm_source_proof(FmProofIo *io,FmSourceProof *out){
 if(!io||!out||!io->read||!io->alloc||!io->release||io->size<22)return INVALID;
 unsigned char *buffer=io->alloc(65557);if(!buffer)return (int)0x8001000c;
 uint64_t n=io->size>65557?65557:io->size,base=io->size-n;
 int r=read_at(io,base,buffer,(size_t)n);int64_t end=-1;
 if(r<0)goto done;
 for(int64_t i=(int64_t)n-22;i>=0;--i)if(u32(buffer+i)==0x06054b50u && i+22+u16(buffer+i+20)==(int64_t)n){end=i;break;}
 r=INVALID;if(end<0)goto done;
 {
 unsigned char *e=buffer+end;
 if(u16(e+4)||u16(e+6)||u16(e+8)!=u16(e+10))goto done;
 uint64_t count=u16(e+10),length=u32(e+12),offset=u32(e+16),footer=base+end;
 if(count==65535||length==UINT32_MAX||offset==UINT32_MAX){
  unsigned char loc[20],z[56];
  if(footer<20||read_at(io,footer-20,loc,20)<0||u32(loc)!=0x07064b50u||u32(loc+4)||u32(loc+16)!=1)goto done;
  uint64_t at=u64(loc+8);
  if(read_at(io,at,z,56)<0||u32(z)!=0x06064b50u||u64(z+4)<44||u32(z+16)||u32(z+20)||u64(z+24)!=u64(z+32)||at>footer-20||footer-20-at<56||u64(z+4)>footer-20-at-12)goto done;
  count=u64(z+32);length=u64(z+40);offset=u64(z+48);footer=at;
 }
 if(!count||count>1000000||offset>footer||length>footer-offset||length<46||length>64u*1024*1024||io->size-footer>64u*1024*1024)goto done;
 SHA1_CTX sha;sha1_init(&sha);
 r=hash_range(io,&sha,offset,length,buffer);if(r<0)goto done;
 r=hash_range(io,&sha,footer,io->size-footer,buffer);if(r<0)goto done;
 memset(out,0,sizeof(*out));out->magic=PROOF_MAGIC;out->version=1;out->size=io->size;sha1_final(&sha,out->digest);r=0;
 }
done:io->release(buffer);return r;
}
int fm_source_proof_equal(const FmSourceProof*a,const FmSourceProof*b){return a&&b&&a->magic==PROOF_MAGIC&&b->magic==PROOF_MAGIC&&a->version==1&&b->version==1&&!a->reserved&&!b->reserved&&a->size==b->size&&!memcmp(a->digest,b->digest,20);}
