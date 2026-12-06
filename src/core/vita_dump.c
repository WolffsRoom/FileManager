#include "vita_dump.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

/*
 * SCE ELF note layouts follow VitaShell's coredump viewer (TheFloW, GPLv3).
 * Use the on-disk entry lengths and read only notes needed for the summary.
 */
enum
{
    ElfHeaderSize = 52,
    ProgramHeaderSize = 32,
    NoteHeaderSize = 36,
    NoteNameSize = 16,
    NoteDescriptorHeaderSize = 8
};

typedef struct Note
{
    uint32_t offset;
    uint32_t size;
    uint32_t count;
} Note;

static uint16_t read16(const uint8_t *p)
{
    return (uint16_t)p[0] | (uint16_t)p[1] << 8;
}

static uint32_t read32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int readAt(gzFile file, uint32_t offset, void *buffer, unsigned size)
{
    return offset <= INT32_MAX && size <= (uint32_t)INT32_MAX - offset &&
        gzseek(file, (z_off_t)offset, SEEK_SET) == (z_off_t)offset &&
        gzread(file, buffer, size) == (int)size;
}

static int byOffset(const void *left, const void *right)
{
    const Note *a = (const Note *)left;
    const Note *b = (const Note *)right;
    return (a->offset > b->offset) - (a->offset < b->offset);
}

static int collectNotes(gzFile file, Note found[3])
{
    uint8_t header[ElfHeaderSize];
    if (!readAt(file, 0, header, sizeof(header)) ||
        memcmp(header, "\177ELF\1\1\1", 7) != 0 ||
        read16(header + 16) != 4 || read16(header + 18) != 40)
        return -1;

    uint32_t table = read32(header + 28);
    uint32_t entrySize = read16(header + 42);
    uint32_t entries = read16(header + 44);
    /* Native Vita dumps keep program headers at the start of the file. */
    if (table < sizeof(header) || table > 65536 || entrySize != ProgramHeaderSize ||
        !entries || entries > 2048)
        return -1;

    Note *notes = (Note *)calloc(entries, sizeof(*notes));
    if (!notes)
        return -1;

    uint32_t noteCount = 0;
    for (uint32_t i = 0; i < entries; ++i)
    {
        uint8_t program[ProgramHeaderSize];
        if (!readAt(file, table + i * entrySize, program, sizeof(program)))
        {
            free(notes);
            return -1;
        }
        if (read32(program) == 4)
        {
            notes[noteCount].offset = read32(program + 4);
            notes[noteCount++].size = read32(program + 16);
        }
    }

    qsort(notes, noteCount, sizeof(*notes), byOffset);
    static const char names[3][NoteNameSize] = {"THREAD_INFO", "THREAD_REG_INFO", "MODULE_INFO"};
    for (uint32_t i = 0; i < noteCount; ++i)
    {
        uint8_t note[NoteHeaderSize];
        /* Bound decompression for an invalid file with forged note offsets. */
        const uint32_t metadataLimit = 16 * 1024 * 1024;
        if (notes[i].offset > metadataLimit)
            break;
        if (notes[i].size < sizeof(note) || !readAt(file, notes[i].offset, note, sizeof(note)) ||
            read32(note) != NoteNameSize)
            continue;
        for (uint32_t j = 0; j < 3; ++j)
        {
            if (memcmp(note + 12, names[j], sizeof(names[j])) != 0)
                continue;
            const uint32_t length = read32(note + 4);
            const uint32_t count = read32(note + 32);
            if (length >= NoteDescriptorHeaderSize &&
                length - NoteDescriptorHeaderSize <= notes[i].size - sizeof(note) &&
                length <= metadataLimit - notes[i].offset && count <= 4096)
            {
                found[j].offset = notes[i].offset + sizeof(note);
                found[j].size = length - NoteDescriptorHeaderSize;
                found[j].count = count;
            }
            break;
        }
        if (found[0].offset && found[1].offset && found[2].offset)
            break;
    }
    free(notes);
    return found[0].offset ? 0 : -1;
}

static int readThread(gzFile file, Note note, VitaDump *result)
{
    for (uint32_t i = 0; i < note.count; ++i)
    {
        uint8_t entry[160];
        if (note.size < sizeof(entry) || !readAt(file, note.offset, entry, sizeof(entry)))
            return -1;
        uint32_t size = read32(entry);
        if (size < sizeof(entry) || size > note.size)
            return -1;
        if (read32(entry + 116))
        {
            result->cause = read32(entry + 116);
            result->pc = read32(entry + 156);
            result->threadId = read32(entry + 4);
            memcpy(result->thread, entry + 8, 32);
            return 0;
        }
        note.offset += size;
        note.size -= size;
    }
    return -1;
}

static void readRegisters(gzFile file, Note note, VitaDump *result)
{
    for (uint32_t i = 0; i < note.count; ++i)
    {
        uint8_t entry[376];
        if (note.size < sizeof(entry) || !readAt(file, note.offset, entry, sizeof(entry)))
            return;
        uint32_t size = read32(entry);
        if (size < sizeof(entry) || size > note.size)
            return;
        if (read32(entry + 4) == result->threadId)
        {
            for (uint32_t reg = 0; reg < 16; ++reg)
                result->registers[reg] = read32(entry + 8 + 4 * reg);
            result->faultAddress = read32(entry + 372);
            result->hasRegisters = 1;
            return;
        }
        note.offset += size;
        note.size -= size;
    }
}

static void readModule(gzFile file, Note note, VitaDump *result)
{
    for (uint32_t i = 0; i < note.count; ++i)
    {
        uint8_t entry[80];
        if (note.size < sizeof(entry) || !readAt(file, note.offset, entry, sizeof(entry)))
            return;
        const uint32_t segments = read32(entry + 76);
        if (note.size < 96 || segments > (note.size - 96) / 20)
            return;
        const uint32_t size = 96 + 20 * segments;
        const uint32_t pc = result->pc & ~1u;
        for (uint32_t s = 0; s < segments; ++s)
        {
            uint8_t segment[20];
            if (!readAt(file, note.offset + sizeof(entry) + s * sizeof(segment), segment, sizeof(segment)))
                return;
            const uint32_t base = read32(segment + 8);
            if (pc >= base && pc - base < read32(segment + 12))
            {
                memcpy(result->module, entry + 36, 28);
                result->moduleOffset = pc - base;
                return;
            }
        }
        note.offset += size;
        note.size -= size;
    }
}

int vitaDumpRead(const char *path, VitaDump *result)
{
    memset(result, 0, sizeof(*result));
    gzFile file = gzopen(path, "rb");
    if (!file)
        return -1;
    Note notes[3] = {{0}};
    int status = collectNotes(file, notes);
    if (status == 0)
        status = readThread(file, notes[0], result);
    if (status == 0)
    {
        readRegisters(file, notes[1], result);
        readModule(file, notes[2], result);
    }
    gzclose(file);
    return status;
}
