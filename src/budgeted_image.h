#ifndef FM_BUDGETED_IMAGE_H
#define FM_BUDGETED_IMAGE_H
#include <sdk_compat.h>
#include <paf.h>
namespace fmgraph {
paf::intrusive_ptr<paf::graph::Surface> CaptureBlurredBackground();
paf::intrusive_ptr<paf::graph::Surface> LoadThumbnail(const char *path,unsigned width,unsigned height);
paf::intrusive_ptr<paf::graph::Surface> LoadThumbnailBuffer(void *data,size_t size,unsigned width,unsigned height);
paf::intrusive_ptr<paf::graph::Surface> VinylArtwork(const char *musicPath);
paf::intrusive_ptr<paf::graph::Surface> LoadImage(const char *path,unsigned long long maximum=8ull*1024*1024);
paf::intrusive_ptr<paf::graph::Surface> LoadImageBuffer(void *data,size_t size,unsigned long long maximum=8ull*1024*1024);
}
#endif
