#ifndef FM_SOURCE_PROOF_H
#define FM_SOURCE_PROOF_H
#include <stdint.h>
#include <stddef.h>
typedef struct {uint32_t magic,version;uint64_t size;uint8_t digest[20];uint32_t reserved;} FmSourceProof;
typedef struct {void *user;uint64_t size;int (*read)(void*,uint64_t,void*,size_t);void *(*alloc)(size_t);void (*release)(void*);} FmProofIo;
#ifdef __cplusplus
extern "C" {
#endif
int fm_source_proof(FmProofIo*,FmSourceProof*);
int fm_source_proof_equal(const FmSourceProof*,const FmSourceProof*);
int fm_source_proof_file(const char*,FmSourceProof*,void *(*)(size_t),void (*)(void*));
int fm_source_path_physical(const char*);
#ifdef __cplusplus
}
#endif
#endif
