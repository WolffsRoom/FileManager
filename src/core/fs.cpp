#include <sdk_compat.h>
#include <paf.h>
#include <string.h>
#include <strings.h>
#include <psp2/io/devctl.h>

#include "common.h"
#include "core/fs.h"
#include "core/psarc.h"
#include "settings.h"
extern "C" {
#include "legacy/strnatcmp.h"
}

using namespace paf;

namespace {

	struct DeviceInfo
	{
		const char *name;
		uint32_t label;
		uint32_t icon;
		bool system;
	};

	const DeviceInfo k_devices[] = {
		{ "ux0:", msg_dev_ux0, tex_ui_root, false },
		{ "uma0:", msg_dev_uma0, tex_ui_root, false },
		{ "imc0:", msg_dev_imc0, tex_ui_root, false },
		{ "xmc0:", msg_dev_xmc0, tex_ui_root, false },
		{ "ur0:", msg_dev_ur0, tex_ui_root, false },
		{ "gro0:", msg_dev_gro0, tex_ui_root, false },
		{ "grw0:", msg_dev_grw0, tex_ui_root, false },
		{ "vs0:", msg_dev_system, tex_ui_encrypted, true },
		{ "os0:", msg_dev_system, tex_ui_encrypted, true },
		{ "sa0:", msg_dev_system, tex_ui_encrypted, true },
		{ "tm0:", msg_dev_system, tex_ui_encrypted, true },
		{ "ud0:", msg_dev_system, tex_ui_encrypted, true },
		{ "pd0:", msg_dev_system, tex_ui_encrypted, true },
		{ "sd0:", msg_dev_system, tex_ui_encrypted, true },
		{ "vd0:", msg_dev_system, tex_ui_encrypted, true },
		{ "host0:", msg_dev_system, tex_ui_encrypted, true },
	};

	struct Shortcut
	{
		const char *path;
		uint32_t label;
	};

	const Shortcut k_shortcuts[] = {
		{ "ux0:Downloads", msg_shortcut_downloads },
		{ "ux0:picture", msg_shortcut_pictures },
		{ "ux0:music", msg_shortcut_music },
		{ "ux0:pspemu", msg_shortcut_psp },
		{ "ux0:temp", msg_shortcut_trash },
		{ "ux0:user/00/savedata", msg_shortcut_saves },
		{ "ux0:app", msg_shortcut_apps },
		{ "ux0:data", msg_shortcut_data },
		{ "ur0:tai", msg_shortcut_plugins },
	};
	const uint32_t k_shortcutIcons[] = {
		tex_ui_download, tex_ui_image, tex_ui_musical, tex_ui_psp, tex_new_trash, tex_new_saves,
		tex_new_open_folder, tex_new_open_folder, tex_ui_sfo,
	};

	struct ExtKind
	{
		const char *ext;
		fs::Kind kind;
	};

	// Icons for game images/ROMs and game distribution formats. Media and
	// specialized Vita file kinds retain their opening behavior.
	const char *const k_gameExtensions[] = {
		".iso", ".bin", ".cue", ".img", ".chd", ".cso", ".zso", ".gcz", ".rvz",
		".ciso", ".mdf", ".mds", ".ccd", ".sub", ".nrg", ".isz", ".ecm", ".gdi",
		".cdi", ".m3u", ".m3u8", ".nes", ".unf", ".unif", ".nez", ".fds", ".sfc",
		".smc", ".fig", ".snes", ".n64", ".z64", ".v64", ".ndd", ".gb", ".gbc",
		".gba", ".agb", ".srl", ".dmg", ".sgb", ".nds", ".ids", ".dsi", ".3ds",
		".3dz", ".cci", ".cia", ".cxi", ".cfa", ".3dsx", ".gcm", ".tgc", ".wbfs",
		".wad", ".wud", ".wux", ".wua", ".rpx", ".wup", ".app", ".tmd", ".nsp",
		".xci", ".nsz", ".xcz", ".nca", ".nro", ".nso", ".vb", ".vboy", ".min",
		".vpk", ".vci", ".pkg", ".pbp", ".self", ".elf", ".prx", ".suprx", ".skprx",
		".psdp", ".sg", ".sms", ".gen", ".smd", ".68k", ".32x", ".gg",
		".dat", ".lst", ".xiso", ".xbe", ".xex", ".god", ".xcp", ".xvc", ".msixvc",
		".appx", ".appxbundle", ".msix", ".msixbundle", ".a26", ".a52", ".a78", ".jag", ".j64",
		".rom", ".lnx", ".lyx", ".atr", ".atx", ".xfd", ".car", ".cas", ".st",
		".msa", ".stx", ".col", ".cv", ".int", ".itv", ".vec", ".neo", ".ngp",
		".ngc", ".ngpc", ".npc", ".pce", ".sgx", ".ws", ".wsc", ".sv", ".d64",
		".g64", ".t64", ".tap", ".crt", ".prg", ".p00", ".adf", ".adz", ".dms",
		".ipf", ".hdf", ".lha", ".z80", ".sna", ".szx", ".tzx", ".pzx", ".dsk",
		".trd", ".scl", ".mx1", ".mx2", ".msx", ".tsx", ".cdt", ".cpr", ".do",
		".po", ".nib", ".woz", ".2mg", ".2img", ".d88", ".d98", ".fdi", ".hdi",
		".hdm", ".nhd", ".fdd", ".xdf", ".exe", ".com", ".bat", ".ima", ".ssd",
		".dsd", ".uef", ".csw", ".cmd", ".msi", ".sh", ".run", ".appimage", ".deb",
		".rpm", ".apk", ".aab", ".xapk", ".apks", ".obb", ".ipa", ".jar", ".jad",
		".swf", ".html", ".htm", ".wasm", ".js", ".p8", ".png", ".tic", ".ch8",
		".c8", ".sc8", ".xo8", ".love", ".pck", ".rgssad", ".rgss2a", ".rgss3a", ".rvdata",
		".rpgmvp", ".pk3", ".pk4", ".ipk3", ".zip", ".7z", ".rar", ".tar", ".gz",
		".gzip", ".bz2", ".xz", ".zst", ".001",
	};

	const ExtKind k_exts[] = {
		{ ".png", fs::Kind_Image }, { ".jpg", fs::Kind_Image }, { ".jpeg", fs::Kind_Image },
		{ ".bmp", fs::Kind_Image }, { ".gif", fs::Kind_Image },
		{ ".mp3", fs::Kind_Music }, { ".ogg", fs::Kind_Music }, { ".wav", fs::Kind_Music },
		{ ".at9", fs::Kind_Music }, { ".flac", fs::Kind_Music },
		{ ".mp4", fs::Kind_Video }, { ".m4v", fs::Kind_Video }, { ".mov", fs::Kind_Video },
		{ ".mkv", fs::Kind_Video }, { ".avi", fs::Kind_Video },
		{ ".txt", fs::Kind_Text }, { ".ini", fs::Kind_Text }, { ".xml", fs::Kind_Text },
		{ ".cfg", fs::Kind_Text }, { ".yml", fs::Kind_Text }, { ".csv", fs::Kind_Text }, { ".lua", fs::Kind_Text }, { ".log", fs::Kind_Text }, { ".json", fs::Kind_Text },
		{ ".vpk", fs::Kind_Vpk }, { ".sfo", fs::Kind_Sfo }, { ".md", fs::Kind_Text }, { ".zip", fs::Kind_Package }, { ".rar", fs::Kind_Package },
		{ ".7z", fs::Kind_Package }, { ".tar", fs::Kind_Package }, { ".gz", fs::Kind_Package },
		{ ".psarc", fs::Kind_Package },
		{ ".suprx", fs::Kind_Plugin }, { ".skprx", fs::Kind_Plugin }, { ".self", fs::Kind_Plugin },
	};

	fs::Kind KindForName(const char *name)
	{
		const char *dot = strrchr(name, '.');
		if (dot)
		{
			for (uint32_t i = 0; i < sizeof(k_exts) / sizeof(k_exts[0]); i++)
			{
				if (strcasecmp(dot, k_exts[i].ext) == 0)
				{
					return k_exts[i].kind;
				}
			}
		}
		return fs::IsGameFormat(name) ? fs::Kind_Game : fs::Kind_Other;
	}

	bool EntryBefore(const fs::Entry *a, const fs::Entry *b)
	{
		if (a->isDir != b->isDir)
		{
			return a->isDir;
		}
		int mode = settings::Get().sortMode;
		if (mode == 1 && a->modified != b->modified)
			return a->modified > b->modified;
		if (mode == 2 && a->kind != b->kind)
			return a->kind < b->kind;
		if (mode == 3 && !a->isDir && a->size != b->size)
			return a->size > b->size;
		return strnatcasecmp(a->name.c_str(), b->name.c_str()) < 0;
	}

	// Shell sort: directories can hold thousands of entries and this runs on a
	// bounded worker stack, so no recursion and no extra allocation.
	void Sort(fs::EntryList *list)
	{
		int32_t n = list->size();
		for (int32_t gap = n / 2; gap > 0; gap /= 2)
		{
			for (int32_t i = gap; i < n; i++)
			{
				fs::Entry *tmp = list->at(i);
				int32_t j = i;
				while (j >= gap && EntryBefore(tmp, list->at(j - gap)))
				{
					list->at(j) = list->at(j - gap);
					j -= gap;
				}
				list->at(j) = tmp;
			}
		}
	}

	int AddArchiveEntry(const char *name, int isDir, uint64_t size, void *userdata)
	{
		fs::EntryList *out = static_cast<fs::EntryList *>(userdata);
		fs::Entry *e = new fs::Entry();
		e->name = name;
		e->isDir = isDir != 0;
		e->kind = e->isDir ? fs::Kind_Folder : KindForName(name);
		e->marked = false;
		e->size = size;
		e->capacity = 0;
		e->modified = 0;
		e->labelHash = 0;
		e->iconHash = 0;
		e->target.clear();
		e->isShortcut = false;
		out->push_back(e);
		return 0;
	}
}

bool fs::IsGameFormat(const char *name)
{
	const char *ext = strrchr(name, '.');
	if (!ext) return false;
	for (uint32_t i = 0; i < sizeof(k_gameExtensions) / sizeof(k_gameExtensions[0]); ++i)
		if (strcasecmp(ext, k_gameExtensions[i]) == 0) return true;
	return false;
}

const char *const fs::k_systemPath = "::system";
const char *const fs::k_ftpPath = "::ftp";
const char *const fs::k_recentPath = "::recent";

namespace {
	paf::vector<paf::string> s_shortcuts;
	bool s_shortcutsLoaded = false;
	const char *const k_shortcutsFile = "ux0:data/FileManager/shortcuts.txt";
	const char *const k_recentFile = FM_DATA_DIR "/recent.txt";
	const uint32_t k_recentLimit = 15;
	char s_recent[k_recentLimit][1025];
	uint32_t s_recentCount = 0;
	bool s_recentLoaded = false;
	thread::Mutex s_recentLock("FM::Recent");

	void LoadRecent()
	{
		if (s_recentLoaded) return;
		s_recentLoaded = true;
		SceUID fd = sceIoOpen(k_recentFile, SCE_O_RDONLY, 0);
		if (fd < 0) return;
		char *buffer = (char *)malloc(k_recentLimit * 1025 + 1);
		if (!buffer) { sceIoClose(fd); return; }
		const int length = sceIoRead(fd, buffer, k_recentLimit * 1025);
		sceIoClose(fd);
		if (length > 0)
		{
			buffer[length] = 0;
			for (char *line = buffer, *end; s_recentCount < k_recentLimit &&
				(end = strchr(line, '\n')); line = end + 1)
			{
				*end = 0;
				const size_t size = end - line;
				if (*line && *line != ':' && strchr(line, ':') && size < sizeof(s_recent[0]))
					memcpy(s_recent[s_recentCount++], line, size + 1);
			}
		}
		free(buffer);
	}

	void SaveShortcuts()
	{
		SceUID fd = sceIoOpen(k_shortcutsFile, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
		if (fd < 0)
		{
			return;
		}
		for (uint32_t i = 0; i < s_shortcuts.size(); i++)
		{
			sceIoWrite(fd, s_shortcuts.at(i).c_str(), s_shortcuts.at(i).length());
			sceIoWrite(fd, "\n", 1);
		}
		sceIoClose(fd);
	}
}

const paf::vector<paf::string> &shortcuts::List()
{
	if (!s_shortcutsLoaded)
	{
		s_shortcutsLoaded = true;
		SceUID fd = sceIoOpen(k_shortcutsFile, SCE_O_RDONLY, 0);
		if (fd >= 0)
		{
			static char buf[4096];
			int32_t n = sceIoRead(fd, buf, sizeof(buf) - 1);
			sceIoClose(fd);
			if (n > 0)
			{
				buf[n] = 0;
				char *line = buf;
				while (*line)
				{
					char *end = strchr(line, '\n');
					if (end)
					{
						*end = 0;
					}
					if (line[0])
					{
						s_shortcuts.push_back(paf::string(line));
					}
					if (!end)
					{
						break;
					}
					line = end + 1;
				}
			}
		}
	}
	return s_shortcuts;
}

bool shortcuts::Contains(const paf::string &path)
{
	const paf::vector<paf::string> &items = List();
	for (uint32_t i = 0; i < items.size(); ++i)
		if (strcasecmp(items.at(i).c_str(), path.c_str()) == 0) return true;
	return false;
}

void shortcuts::Add(const paf::string &path)
{
	List();
	for (uint32_t i = 0; i < s_shortcuts.size(); i++)
	{
		if (strcmp(s_shortcuts.at(i).c_str(), path.c_str()) == 0)
		{
			return;
		}
	}
	s_shortcuts.push_back(path);
	SaveShortcuts();
}

void shortcuts::Remove(const paf::string &path)
{
	List();
	for (uint32_t i = 0; i < s_shortcuts.size(); i++)
	{
		if (!strcasecmp(s_shortcuts.at(i).c_str(), path.c_str()))
		{
			s_shortcuts.erase(s_shortcuts.begin() + i);
			SaveShortcuts();
			return;
		}
	}
}

namespace {
	bool SameOrDescendant(const paf::string &candidate, const paf::string &parent)
	{
		const size_t n = parent.length();
		return !strncasecmp(candidate.c_str(), parent.c_str(), n) &&
			(candidate.length() == n || candidate.c_str()[n] == '/');
	}
}

void shortcuts::RemovePath(const paf::string &path)
{
	List();
	bool changed = false;
	for (uint32_t i = 0; i < s_shortcuts.size();)
	{
		if (SameOrDescendant(s_shortcuts.at(i), path))
		{
			s_shortcuts.erase(s_shortcuts.begin() + i);
			changed = true;
		}
		else ++i;
	}
	if (changed) SaveShortcuts();
}

void shortcuts::RenamePath(const paf::string &oldPath, const paf::string &newPath)
{
	if (!strcasecmp(oldPath.c_str(), newPath.c_str())) return;
	List();
	bool changed = false;
	for (uint32_t i = 0; i < s_shortcuts.size(); i++)
	{
		if (!SameOrDescendant(s_shortcuts.at(i), oldPath)) continue;
		paf::string updated = newPath;
		updated += s_shortcuts.at(i).c_str() + oldPath.length();
		s_shortcuts.at(i) = updated;
		changed = true;
	}
	if (changed) SaveShortcuts();
}

bool fs::IsRootStyle(const paf::string &path)
{
	return path.empty() || path == k_systemPath || path == k_recentPath;
}

static void AddDevices(fs::EntryList *out, bool system)
{
	for (uint32_t i = 0; i < sizeof(k_devices) / sizeof(k_devices[0]); i++)
	{
		if (k_devices[i].system != system)
		{
			continue;
		}

		SceIoStat stat;
		sce_paf_memset(&stat, 0, sizeof(stat));
		if (sceIoGetstat(k_devices[i].name, &stat) < 0)
		{
			continue;
		}

		fs::Entry *e = new fs::Entry();
		e->name = k_devices[i].name;
		e->target = k_devices[i].name;
		e->kind = fs::Kind_Device;
		e->isDir = true;
		e->marked = false;
		e->labelHash = k_devices[i].label;
		e->iconHash = k_devices[i].icon;
		e->isShortcut = false;
		e->size = 0;
		e->capacity = 0;
		e->modified = 0;

		SceIoDevInfo info;
		sce_paf_memset(&info, 0, sizeof(info));
		if (sceIoDevctl(k_devices[i].name, 0x3001, NULL, 0, &info, sizeof(info)) >= 0)
		{
			e->size = info.free_size;
			e->capacity = info.max_size;
		}
		else if (strcmp(k_devices[i].name, "ux0:") == 0)
		{
			sceAppMgrGetDevInfo("ux0:", &e->capacity, &e->size);
		}

		out->push_back(e);
	}
}

static fs::Entry *NewRootEntry(const char *name, const char *target, uint32_t label, uint32_t icon, bool isDir)
{
	fs::Entry *e = new fs::Entry();
	e->name = name;
	e->target = target;
	e->kind = fs::Kind_Folder;
	e->isDir = isDir;
	e->marked = false;
	e->labelHash = label;
	e->iconHash = icon;
	e->size = 0;
	e->capacity = 0;
	e->modified = 0;
	e->isShortcut = false;
	return e;
}

void fs::ListRoot(EntryList *out)
{
	AddDevices(out, false);

	const paf::vector<paf::string> &user = shortcuts::List();
	for (uint32_t i = 0; i < user.size(); i++)
	{
		SceIoStat stat;
		// An older favorites file may reference an already deleted item.
		// Ignore it so the root never exposes an invalid path or crashes on open.
		if (sceIoGetstat(user.at(i).c_str(), &stat) < 0) continue;
		const bool isDir = SCE_S_ISDIR(stat.st_mode);
		Entry *e = NewRootEntry(user.at(i).c_str(), user.at(i).c_str(), 0,
			isDir ? tex_ui_favorite_folder : tex_ui_favorite_file, isDir);
		e->kind = isDir ? Kind_Folder : KindForName(user.at(i).c_str());
		e->isShortcut = true;
		out->push_back(e);
	}

	for (uint32_t i = 0; i < sizeof(k_shortcuts) / sizeof(k_shortcuts[0]); i++)
	{
		SceIoStat stat;
		if (sceIoGetstat(k_shortcuts[i].path, &stat) < 0)
		{
			continue;
		}
		Entry *e = new Entry();
		e->name = k_shortcuts[i].path;
		e->target = k_shortcuts[i].path;
		e->kind = Kind_Folder;
		e->isDir = true;
		e->marked = false;
		e->labelHash = k_shortcuts[i].label;
		e->iconHash = k_shortcutIcons[i];
		e->isShortcut = false;
		e->size = 0;
		e->capacity = 0;
		e->modified = 0;
		out->push_back(e);
	}


	Entry *e = new Entry();
	e->isShortcut = false;
	e->name = "vs0: os0: sa0: tm0: ud0: pd0:";
	e->target = k_systemPath;
	e->kind = Kind_Folder;
	e->isDir = true;
	e->marked = false;
	e->labelHash = msg_system_partitions;
	e->iconHash = tex_ui_encrypted;
	e->size = 0;
	e->capacity = 0;
	e->modified = 0;
	out->push_back(e);
	if (settings::Get().showRecent)
		out->push_back(NewRootEntry(k_recentPath, k_recentPath, msg_recent, tex_ui_history, true));
}

void fs::ListSystem(EntryList *out)
{
	AddDevices(out, true);
}

void fs::ListRecent(EntryList *out)
{
	thread::MutexLock guard(&s_recentLock);
	LoadRecent();
	for (uint32_t i = 0; i < s_recentCount; ++i)
	{
		const char *path = s_recent[i];
		SceIoStat stat;
		if (sceIoGetstat(path, &stat) < 0) continue;
		const bool folder = SCE_S_ISDIR(stat.st_mode);
		const char *name = strrchr(path, '/');
		Entry *entry = NewRootEntry(name ? name + 1 : path, path, 0,
			folder ? tex_ui_favorite_folder : tex_ui_favorite_file, folder);
		entry->kind = folder ? Kind_Folder : KindForName(path);
		entry->size = stat.st_size;
		out->push_back(entry);
	}
}

void fs::RecordRecent(const paf::string &path)
{
	if (!settings::Get().showRecent || path.empty() || path.c_str()[0] == ':' ||
		path.size() > 1024 || strchr(path.c_str(), '\n')) return;
	SceIoStat stat;
	if (sceIoGetstat(path.c_str(), &stat) < 0) return;
	thread::MutexLock guard(&s_recentLock);
	LoadRecent();
	uint32_t position = 0;
	while (position < s_recentCount && strcasecmp(path.c_str(), s_recent[position]) != 0)
		++position;
	if (s_recentCount && position == 0) return;
	if (position == s_recentCount && s_recentCount < k_recentLimit) ++s_recentCount;
	if (position == k_recentLimit) --position;
	::memmove(s_recent + 1, s_recent, position * sizeof(s_recent[0]));
	memcpy(s_recent[0], path.c_str(), path.size() + 1);
	SceUID fd = sceIoOpen(k_recentFile, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
	if (fd < 0) return;
	for (uint32_t i = 0; i < s_recentCount; ++i)
	{
		const size_t length = strlen(s_recent[i]);
		if (sceIoWrite(fd, s_recent[i], length) != (int)length ||
			sceIoWrite(fd, "\n", 1) != 1) break;
	}
	sceIoClose(fd);
}

int32_t fs::ListArchive(const ArchiveIndex *index, const char *path, EntryList *out)
{
	int32_t res = archiveIndexList(index, path, AddArchiveEntry, out);
	if (res >= 0) Sort(out);
	return res;
}

int32_t fs::ListDirectory(const char *path, EntryList *out)
{
	if (psarcContainsPath(path))
	{
		int32_t res = psarcList(path, AddArchiveEntry, out);
		if (res >= 0) Sort(out);
		return res;
	}
	SceUID dfd = sceIoDopen(path);
	if (dfd < 0)
	{
		return dfd;
	}

	while (true)
	{
		SceIoDirent dir;
		sce_paf_memset(&dir, 0, sizeof(dir));
		int32_t res = sceIoDread(dfd, &dir);
		if (res <= 0)
		{
			break;
		}

		Entry *e = new Entry();
		e->name = dir.d_name;
		e->isDir = SCE_S_ISDIR(dir.d_stat.st_mode);
		e->kind = e->isDir ? Kind_Folder : KindForName(dir.d_name);
		e->marked = false;
		e->size = dir.d_stat.st_size;
		e->capacity = 0;
		e->modified = ((uint64_t)dir.d_stat.st_mtime.year << 48) |
			((uint64_t)dir.d_stat.st_mtime.month << 40) | ((uint64_t)dir.d_stat.st_mtime.day << 32) |
			((uint64_t)dir.d_stat.st_mtime.hour << 24) | ((uint64_t)dir.d_stat.st_mtime.minute << 16) |
			((uint64_t)dir.d_stat.st_mtime.second << 8);
		e->labelHash = 0;
		e->iconHash = 0;
		e->isShortcut = false;
		out->push_back(e);
	}

	sceIoDclose(dfd);
	Sort(out);
	if (!strcasecmp(path, "ur0:tai") || !strcasecmp(path, "ux0:tai"))
	{
		for (uint32_t i = 0; i < out->size(); i++)
		{
			if (!strcasecmp(out->at(i)->name.c_str(), "config.txt"))
			{
				fs::Entry *config = out->at(i);
				for (uint32_t j = i; j > 0; j--) out->at(j) = out->at(j - 1);
				out->at(0) = config;
				break;
			}
		}
	}
	return 0;
}

void fs::FreeList(EntryList *list)
{
	for (uint32_t i = 0; i < list->size(); i++)
	{
		delete list->at(i);
	}
	list->clear();
}

paf::string fs::Join(const paf::string &path, const paf::string &name)
{
	paf::string out = path;
	if (!out.empty() && out.c_str()[out.length() - 1] != ':' && out.c_str()[out.length() - 1] != '/')
	{
		out += "/";
	}
	out += name;
	return out;
}

bool fs::IsValidName(const char *name)
{
	if (!name[0] || !strcmp(name, ".") || !strcmp(name, ".."))
	{
		return false;
	}
	return strpbrk(name, "/\\:*?\"<>|") == NULL;
}

paf::string fs::UniqueName(const paf::string &dir, const paf::string &name)
{
	paf::string candidate = name;
	SceIoStat stat;
	for (int32_t i = 1; i < 1000; i++)
	{
		if (sceIoGetstat(Join(dir, candidate).c_str(), &stat) < 0)
		{
			break;
		}

		const char *base = name.c_str();
		const char *dot = strrchr(base, '.');
		if (dot && dot != base)
		{
			paf::string stem(base, dot - base);
			candidate = common::FormatString("%s (%d)%s", stem.c_str(), i, dot);
		}
		else
		{
			candidate = common::FormatString("%s (%d)", base, i);
		}
	}
	return candidate;
}
