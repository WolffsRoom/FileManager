#include <sdk_compat.h>
#include <paf.h>
#include <psp2/audioout.h>
#include <psp2/avplayer.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/sysmodule.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arm_neon.h>
#include "video_player.h"
#include "core/memory_budget.h"
extern "C" int sceAvPlayerStreamCount(SceAvPlayerHandle handle);
using namespace paf;
VideoPlayer *VideoPlayer::s_active = NULL;
bool AvPlayerHandleValid(SceAvPlayerHandle handle) { const uint32_t bits=(uint32_t)handle; return bits!=0 && (bits&0xFF000000u)!=0x80000000u; }
VideoPlayer::VideoPlayer():m_player(0),m_startedUs(0),m_duration(0),m_haveFrame(false),m_paused(false),m_failed(false),m_speed(100),m_started(false),m_rgba(NULL),m_rgbaWidth(0),m_rgbaHeight(0),m_audioThread(-1),m_audioRun(false){}
VideoPlayer::~VideoPlayer(){Close();}
void VideoPlayer::Log(const char *fmt,...){sceIoMkdir("ux0:data/FileManager",0777);SceUID fd=sceIoOpen("ux0:data/FileManager/video_diagnostic.txt",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0777);if(fd<0)return;char line[384];va_list ap;va_start(ap,fmt);int n=vsnprintf(line,sizeof(line),fmt,ap);va_end(ap);if(n>0)sceIoWrite(fd,line,n<(int)sizeof(line)?n:(int)sizeof(line)-1);sceIoWrite(fd,"\r\n",2);sceIoClose(fd);}
void *VideoPlayer::Alloc(void*,uint32_t a,uint32_t s){if(a<16)a=16;return memalign(a,s);} void VideoPlayer::Free(void*,void*p){free(p);}
void *VideoPlayer::GpuAlloc(void *, uint32_t alignment, uint32_t size)
{
	if (alignment < 1024 * 1024) alignment = 1024 * 1024;
	size = (size + alignment - 1) & ~(alignment - 1);
	fm_proto_log("video-phy-request-bytes", size);
	const SceUID block = sceKernelAllocMemBlock("FM::VideoDecode",
		SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, size, NULL);
	if (block < 0) { fm_proto_log("video-phy-alloc-error", block); return NULL; }
	void *base = NULL;
	if (sceKernelGetMemBlockBase(block, &base) < 0 || !base)
	{
		sceKernelFreeMemBlock(block);
		return NULL;
	}
	return base;
}
void VideoPlayer::GpuFree(void *, void *base)
{
	if (!base) return;
	const SceUID block = sceKernelFindMemBlockByAddr(base, 0);
	if (block >= 0) sceKernelFreeMemBlock(block);
}
int VideoPlayer::AudioThread(SceSize,void*){VideoPlayer*s=s_active;int port=-1,rate0=0,ch0=0,grain0=0;while(s&&s->m_audioRun){SceAvPlayerFrameInfo f;memset(&f,0,sizeof(f));if(s->m_started&&AvPlayerHandleValid(s->m_player)&&sceAvPlayerGetAudioData(s->m_player,&f)&&f.pData){int rate=f.details.audio.sampleRate,ch=f.details.audio.channelCount,grain=ch>0?f.details.audio.size/(ch*2):0;if(rate!=rate0||ch!=ch0||grain!=grain0){if(port>=0)sceAudioOutReleasePort(port);port=-1;rate0=rate;ch0=ch;grain0=grain;if((ch==1||ch==2)&&rate>=8000&&rate<=48000&&grain>=64&&grain<=2048)port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN,grain,rate,ch==1?SCE_AUDIO_OUT_MODE_MONO:SCE_AUDIO_OUT_MODE_STEREO);s->Log("Audio rate=%d channels=%d grain=%d port=0x%08X",rate,ch,grain,port);}if(port>=0)sceAudioOutOutput(port,f.pData);}else sceKernelDelayThread(4000);}if(port>=0)sceAudioOutReleasePort(port);return sceKernelExitDeleteThread(0);}
void VideoPlayer::StartAudio(){if(m_audioRun)return;m_audioRun=true;m_audioThread=sceKernelCreateThread("FM::VideoAudio",AudioThread,0x10000100,0x4000,0,0,NULL);if(m_audioThread>=0)sceKernelStartThread(m_audioThread,0,NULL);else m_audioRun=false;}
void VideoPlayer::StopAudio(){m_audioRun=false;if(m_audioThread>=0){sceKernelWaitThreadEnd(m_audioThread,NULL,NULL);m_audioThread=-1;}}
void VideoPlayer::RefreshStreams(){m_duration=0;int c=sceAvPlayerStreamCount(m_player);for(int i=0;i<c&&i<32;i++){SceAvPlayerStreamInfo x;memset(&x,0,sizeof(x));if(sceAvPlayerGetStreamInfo(m_player,i,&x)>=0&&x.duration>m_duration)m_duration=x.duration;}Log("Ready streams=%d duration=%llu",c,(unsigned long long)m_duration);}
bool VideoPlayer::OpenDecoder()
{
	SceAvPlayerInitData init = {};
	init.memoryReplacement.allocate = Alloc;
	init.memoryReplacement.deallocate = Free;
	init.memoryReplacement.allocateTexture = GpuAlloc;
	init.memoryReplacement.deallocateTexture = GpuFree;
	init.basePriority = FM_NATIVE_PROFILE ? 0x10000100 : 0xA0;
	init.numOutputVideoFrameBuffers = 5;
	init.autoStart = SCE_TRUE;
	m_player = sceAvPlayerInit(&init);
	if (!AvPlayerHandleValid(m_player))
	{
		Log("Init error 0x%08X", m_player);
		m_player = 0;
		return false;
	}
	const int result = sceAvPlayerAddSource(m_player, m_path.c_str());
	Log("AddSource=0x%08X", result);
	if (result < 0)
	{
		CloseDecoder();
		return false;
	}
	m_startedUs = sceKernelGetSystemTimeWide();
	s_active = this;
	return true;
}
bool VideoPlayer::Open(const char*p){ FM_PROTO_GUARD;Close();if(!p||!*p)return false;m_path=p;m_failed=false;m_started=false;sceIoMkdir("ux0:data/FileManager",0777);sceIoRemove("ux0:data/FileManager/video_diagnostic.txt");int moduleResult=sceSysmoduleIsLoaded(SCE_SYSMODULE_AVPLAYER);if(moduleResult!=SCE_SYSMODULE_LOADED)moduleResult=sceSysmoduleLoadModule(SCE_SYSMODULE_AVPLAYER);Log("System AvPlayer=0x%08X",moduleResult);if(moduleResult<0){m_failed=true;return false;}Log("Opening standard AvPlayer %s",p);if(!OpenDecoder()){m_failed=true;return false;}return true;}
void VideoPlayer::CloseDecoder()
{
	StopAudio();
	m_frame.clear();
	free(m_rgba);
	m_rgba = NULL;
	m_rgbaWidth = m_rgbaHeight = 0;
	m_haveFrame = false;
	m_frameTime = 0;
	if (AvPlayerHandleValid(m_player))
	{
		if (m_started) sceAvPlayerStop(m_player);
		sceAvPlayerClose(m_player);
	}
	m_player = 0;
	m_started = false;
}
void VideoPlayer::Close(){ FM_PROTO_GUARD;m_protoHiddenAt=0;m_protoPaused=false;CloseDecoder();m_path.clear();m_duration=0;m_paused=false;m_failed=false;if(s_active==this)s_active=NULL;}
namespace {
	uint32_t ReadBE32(const uint8_t *p)
	{
		return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
	}

	uint64_t ReadBE64(const uint8_t *p)
	{
		return (uint64_t)ReadBE32(p) << 32 | ReadBE32(p + 4);
	}

	// Scan box headers only, skipping the media payload even on large files.
	bool FindBox(SceUID fd, uint64_t &offset, uint64_t &end, const char *type)
	{
		for (unsigned i = 0; i < 4096 && end - offset >= 8; ++i)
		{
			uint8_t header[16];
			if (sceIoPread(fd, header, 8, offset) != 8) return false;
			uint64_t size = ReadBE32(header);
			uint32_t headerSize = 8;
			if (size == 1)
			{
				if (end - offset < 16 || sceIoPread(fd, header + 8, 8, offset + 8) != 8) return false;
				size = ReadBE64(header + 8);
				headerSize = 16;
			}
			else if (!size) size = end - offset;
			if (size < headerSize || size > end - offset) return false;
			if (memcmp(header + 4, type, 4) == 0)
			{
				end = offset + size;
				offset += headerSize;
				return true;
			}
			offset += size;
		}
		return false;
	}

	uint64_t MovieDuration(const char *path)
	{
		const SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
		if (fd < 0) return 0;
		const SceOff length = sceIoLseek(fd, 0, SCE_SEEK_END);
		uint64_t offset = 0, end = length > 0 ? length : 0;
		uint8_t data[32] = {};
		uint64_t duration = 0;
		if (FindBox(fd, offset, end, "moov") && FindBox(fd, offset, end, "mvhd") && end - offset >= 20)
		{
			const uint32_t size = end - offset >= sizeof(data) ? sizeof(data) : 20;
			if (sceIoPread(fd, data, size, offset) == (int)size)
			{
				const bool v1 = data[0] == 1 && size == sizeof(data);
				if (data[0] == 0 || v1)
				{
					const uint32_t scale = ReadBE32(data + (v1 ? 20 : 12));
					const uint64_t ticks = v1 ? ReadBE64(data + 24) : ReadBE32(data + 16);
					const uint64_t unknown = v1 ? UINT64_MAX : UINT32_MAX;
					if (scale && ticks < unknown && ticks <= UINT64_MAX / 1000)
						duration = ticks * 1000 / scale;
				}
			}
		}
		sceIoClose(fd);
		return duration;
	}

	uint32_t ColorByte(int value)
	{
		return value < 0 ? 0 : (value > 255 ? 255 : value);
	}

	uint8x8_t ColorBytes(int32x4_t lo, int32x4_t hi)
	{
		return vqmovun_s16(vcombine_s16(vrshrn_n_s32(lo, 8), vrshrn_n_s32(hi, 8)));
	}

	void ConvertEightPixels(uint32_t *dest, uint8x8_t y, uint8x8_t uBytes, uint8x8_t vBytes)
	{
		const int16x8_t l = vreinterpretq_s16_u16(vsubl_u8(y, vdup_n_u8(16)));
		const int16x8_t u = vreinterpretq_s16_u16(vsubl_u8(uBytes, vdup_n_u8(128)));
		const int16x8_t v = vreinterpretq_s16_u16(vsubl_u8(vBytes, vdup_n_u8(128)));
		const int32x4_t lo = vmull_n_s16(vget_low_s16(l), 298);
		const int32x4_t hi = vmull_n_s16(vget_high_s16(l), 298);
		uint8x8x4_t rgba;
		rgba.val[0] = ColorBytes(vmlal_n_s16(lo, vget_low_s16(v), 459),
			vmlal_n_s16(hi, vget_high_s16(v), 459));
		rgba.val[1] = ColorBytes(vmlsl_n_s16(vmlsl_n_s16(lo, vget_low_s16(u), 55), vget_low_s16(v), 136),
			vmlsl_n_s16(vmlsl_n_s16(hi, vget_high_s16(u), 55), vget_high_s16(v), 136));
		rgba.val[2] = ColorBytes(vmlal_n_s16(lo, vget_low_s16(u), 541),
			vmlal_n_s16(hi, vget_high_s16(u), 541));
		rgba.val[3] = vdup_n_u8(255);
		vst4_u8(reinterpret_cast<uint8_t *>(dest), rgba);
	}
}

void VideoPlayer::Update()
{ FM_PROTO_GUARD;
	if (!fm_proto_foreground() || !AvPlayerHandleValid(m_player)) return;
	if (!m_started && sceAvPlayerIsActive(m_player))
	{
		m_started = true;
		StartAudio();
	}
	if (!m_haveFrame && sceKernelGetSystemTimeWide() - m_startedUs >= 15000000ULL)
	{
		Log("No frame started=%d time=%llu", m_started, (unsigned long long)CurrentTime());
		m_failed = true;
		return;
	}
	if (!m_started) return;
	SceAvPlayerFrameInfo frame = {};
	if (!sceAvPlayerGetVideoData(m_player, &frame) || !frame.pData) return;
	const uint32_t width = frame.details.video.width;
	const uint32_t height = frame.details.video.height;
	if (!width || !height || width > 1920 || height > 1088 || (width & 1) || (height & 1))
	{
		Log("Invalid frame %ux%u", width, height);
		m_failed = true;
		return;
	}
	if (!m_rgba || width != m_rgbaWidth || height != m_rgbaHeight)
	{
		uint64_t bytes=0;
		if(!fm_memory_rgba_bytes(width,height,&bytes) || bytes>4ull*1024*1024 || !fm_memory_can_load(bytes+64*1024)){
			Log("Video frame exceeds current memory budget: %ux%u",width,height);
			m_failed=true;return;
		}
		m_frame.clear();
		free(m_rgba);
		m_rgba = static_cast<uint32_t *>(malloc(width * height * sizeof(uint32_t)));
		if (!m_rgba)
		{
			m_failed = true;
			return;
		}
		m_frame = new graph::Surface(gutil::GetDefaultSurfacePool(), width, height,
			ImageMode_RGBA8888, ImageOrder_Linear, 1, 1, false);
		m_rgbaWidth = width;
		m_rgbaHeight = height;
	}

	// AvPlayer outputs a luma plane followed by interleaved UV (NV12).
	const uint32_t pitch = (width + 7) & ~7u;
	const uint8_t *luma = static_cast<const uint8_t *>(frame.pData);
	const uint8_t *chroma = luma + pitch * height;
	for (uint32_t y = 0; y < height; ++y)
	{
		const uint8_t *uv = chroma + (y / 2) * pitch;
		const uint8_t *row = luma + y * pitch;
		uint32_t *dest = m_rgba + y * width;
		uint32_t x = 0;
		for (; x + 16 <= width; x += 16)
		{
			const uint8x8x2_t channels = vld2_u8(uv + x);
			const uint8x8x2_t u = vzip_u8(channels.val[0], channels.val[0]);
			const uint8x8x2_t v = vzip_u8(channels.val[1], channels.val[1]);
			ConvertEightPixels(dest + x, vld1_u8(row + x), u.val[0], v.val[0]);
			ConvertEightPixels(dest + x + 8, vld1_u8(row + x + 8), u.val[1], v.val[1]);
		}
		for (; x < width; ++x)
		{
			const int l = 298 * (row[x] - 16);
			const int u = uv[x & ~1u] - 128;
			const int v = uv[(x & ~1u) + 1] - 128;
			const uint32_t r = ColorByte((l + 459 * v + 128) >> 8);
			const uint32_t g = ColorByte((l - 55 * u - 136 * v + 128) >> 8);
			const uint32_t b = ColorByte((l + 541 * u + 128) >> 8);
			dest[x] = 0xFF000000u | (b << 16) | (g << 8) | r;
		}
	}
	if (!m_frame.get() || m_frame->Copy(0, m_rgba, ImageOrder_Linear, width * 4, 0) < 0)
	{
		Log("Frame upload failed %ux%u", width, height);
		m_failed = true;
		return;
	}
	m_frameTime = frame.timeStamp;
	if (!m_haveFrame)
	{
		RefreshStreams();
		if (!m_duration) m_duration = MovieDuration(m_path.c_str());
		Log("First NV12 frame %ux%u timestamp=%llu duration=%llu", width, height,
			(unsigned long long)m_frameTime, (unsigned long long)m_duration);
	}
	m_haveFrame = true;
}
void VideoPlayer::PauseResume(){ FM_PROTO_GUARD;if(!fm_proto_foreground()||!AvPlayerHandleValid(m_player))return;int r=m_paused?sceAvPlayerResume(m_player):sceAvPlayerPause(m_player);if(r>=0){m_paused=!m_paused;if(!m_paused&&m_started)StartAudio();}}
int VideoPlayer::SetSpeed(int32_t percent)
{ FM_PROTO_GUARD;
	if (!m_haveFrame || m_paused || !AvPlayerHandleValid(m_player) ||
		!sceAvPlayerIsActive(m_player)) return -1;
	if (percent != SCE_AVPLAYER_TRICK_SPEED_NORMAL && percent != 150 &&
		percent != SCE_AVPLAYER_TRICK_SPEED_FAST_FORWARD_2X) return -1;
	const int result = sceAvPlayerSetTrickSpeed(m_player, percent);
	Log("Speed %d=0x%08X", percent, result);
	if (result >= 0) m_speed = percent;
	return result;
}
void VideoPlayer::Seek(int32_t d){ FM_PROTO_GUARD;int64_t t=(int64_t)CurrentTime()+d;if(t<0)t=0;if(m_duration&&(uint64_t)t>m_duration)t=m_duration>1000?m_duration-1000:0;SeekTo(t);}
void VideoPlayer::SeekTo(uint64_t t)
{ FM_PROTO_GUARD;
	if (m_duration && t >= m_duration) t = m_duration - 1;
	if (AvPlayerHandleValid(m_player) && sceAvPlayerJumpToTime(m_player, t) >= 0)
		m_frameTime = t;
}

uint64_t VideoPlayer::CurrentTime() const
{ FM_PROTO_GUARD;
	if (!AvPlayerHandleValid(m_player)) return 0;
	const uint64_t clock = sceAvPlayerCurrentTime(m_player);
	const uint64_t position = clock > m_frameTime ? clock : m_frameTime;
	return m_duration && position > m_duration ? m_duration : position;
}

void VideoPlayer::PrototypeBackground(bool hidden) {
    FM_PROTO_GUARD;
    VideoPlayer *p=s_active;
    if(!p || !AvPlayerHandleValid(p->m_player))return;
    uint64_t now=sceKernelGetSystemTimeWide();
    if(hidden) {
        if(!p->m_protoHiddenAt)p->m_protoHiddenAt=now;
        if(!p->m_paused && !p->m_protoPaused && sceAvPlayerIsActive(p->m_player)) {
            int r=sceAvPlayerPause(p->m_player);
            fm_proto_log("video-pause",r);
            if(r>=0)p->m_protoPaused=true;
        }
        p->StopAudio();
    } else if(p->m_protoHiddenAt) {
        p->m_startedUs+=now-p->m_protoHiddenAt;
        p->m_protoHiddenAt=0;
        if(p->m_protoPaused) {
            int r=sceAvPlayerResume(p->m_player);
            fm_proto_log("video-resume",r);
            if(r<0)p->m_failed=true;
            p->m_protoPaused=false;
        }
        if(p->m_started && !p->m_failed && !p->m_paused)p->StartAudio();
    }
}
