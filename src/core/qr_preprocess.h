#ifndef FM_QR_PREPROCESS_H
#define FM_QR_PREPROCESS_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
int fm_qr_contrast(const uint8_t *src,uint8_t *dst,size_t pixels);
int fm_qr_adaptive(const uint8_t *src,uint8_t *dst,unsigned w,unsigned h,
                  uint32_t *integral,size_t capacity,unsigned radius,unsigned bias);
#ifdef __cplusplus
}
#endif
#endif
