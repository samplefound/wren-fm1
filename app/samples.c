/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#include "fm1_engine_control.h"
#include "fm1_device.h"
#include "instrument.h"
#include "sampledrum.h"
#include <string.h>

/* Single bank, no hidden second copy. CRC and a last-written commit word make
 * an interrupted import visibly incomplete. Projects occupy separate sectors.
 * The browser retains/downloads a complete bank before replacing one slot. */
struct sample_entry {
    uint32_t offset, frames, bytes;
    char name[16];
};
static struct sample_header {
    uint32_t magic, version, bytes, crc, commit, rate, reserved[2];
    struct sample_entry entry[16];
    uint8_t padding[32];
} header;
_Static_assert(sizeof header == 512, "sample bank header");
/* Frank x FM-1: a library of kits (Worn PK, 2026-10-24). Kit 1 stays the ordinary bank
 * above, so M-VAVE's tools and older firmware see it alone and leave the bank be: after an update,
 * M-VAVE's flash page writes its own samples over a bank its firmware can't read. This index comes
 * right after kit 1, then kits 2 on, each an ordinary bank of its own and checked by its own CRC,
 * which is also its id, wherever it sits. The index has a CRC of its own and names kit 1's, so a
 * one-kit write over kit 1 retires it even where the old index survives in flash. */
enum { LIBRARY_MAGIC = 0x4c314d46U, LIBRARY_VERSION = 1 };
static struct library {
    uint32_t magic, version, bytes, crc, first, kits, reserved[2];
    struct { uint32_t at; char name[12]; } kit[GROOVE_SAMPLE_KITS];
} library;
_Static_assert(sizeof library == 288, "kit library index");
/* So the sector finish erases after a one-kit bank lies whole below the cap. */
_Static_assert(GROOVE_SAMPLE_OFFSET % 4096U == 0 && GROOVE_SAMPLE_LIMIT % 4096U == 0, "bank on sector edges");
static struct sample_header other;                  /* a later kit's header, read to check it */
static struct sample_entry slot[SAMPLE_DRUM_PADS];  /* the bound kit's eight, names included */
static unsigned state, total, position, kits, chosen, revision;
static unsigned phase, reading;     /* while checking: kit 1, the index, the kits after; which kit */
static uint32_t checksum, changed_at, ids[GROOVE_SAMPLE_KITS], ends[GROOVE_SAMPLE_KITS];
static uint32_t crc32(uint32_t crc, unsigned offset, const uint8_t *p, unsigned bytes)
{
    /* Treat the stored CRC and commit word as zero, including split writes. */
    static const uint8_t zero[8] = {0};
    if (offset < 12) {
        unsigned n = bytes < 12 - offset ? bytes : 12 - offset;
        crc = groove_crc32(crc, p, n);
        p += n; offset += n; bytes -= n;
    }
    if (offset < 20 && bytes) {
        unsigned n = bytes < 20 - offset ? bytes : 20 - offset;
        crc = groove_crc32(crc, zero, n);
        p += n; bytes -= n;
    }
    return groove_crc32(crc, p, bytes);
}
static void unbind(void)
{
    fm1_engine_pause();
    groove_samples_stop();
    for (unsigned i = 0; i < SAMPLE_DRUM_PADS; ++i)
        (void)sampledrum_bind(i, NULL, 0, 0, NULL);
    fm1_engine_resume();
}
static int bank_ok(const struct sample_header *h)
{
    if (h->magic != 0x53314d46U || h->version != 1 || h->commit ||
        h->rate != 32000 || h->bytes < sizeof *h ||
        h->bytes > GROOVE_SAMPLE_BYTES || h->reserved[0] || h->reserved[1])
        return 0;
    for (unsigned i = 0; i < sizeof h->padding; ++i)
        if (h->padding[i])
            return 0;
    unsigned next = sizeof *h;
    for (unsigned i = 0; i < 16; ++i) {
        const struct sample_entry *s = &h->entry[i];
        if (s->offset != next || s->frames > SAMPLE_DRUM_MAX_FRAMES ||
            (i >= SAMPLE_DRUM_PADS && (s->frames || s->name[0])) ||
            s->bytes != ((s->frames + 319U) / 320U) * 228U || s->bytes > h->bytes - next ||
            s->name[15])
            return 0;
        for (unsigned n = 0; n < 15; ++n)
            if ((uint8_t)s->name[n] && (s->name[n] < 32 || s->name[n] > 126))
                return 0;
        next += s->bytes;
    }
    return next == h->bytes;
}
static int valid(void)
{
    return bank_ok(&header);
}
/* Zero when an index after kit 1 could make a library, nonzero when none does, or the flash's
 * own error. Its kits are still to check. */
static int index_read(void)
{
    if (header.bytes + sizeof library > GROOVE_SAMPLE_LIMIT)
        return 1;
    int r = fm1_flash_read(GROOVE_SAMPLE_OFFSET + header.bytes, &library, sizeof library);
    if (r)
        return r;
    uint32_t stored = library.crc;
    library.crc = 0;
    uint32_t crc = ~groove_crc32(~0U, &library, sizeof library);
    library.crc = stored;
    return !(library.magic == LIBRARY_MAGIC && library.version == LIBRARY_VERSION && crc == stored &&
             library.first == header.crc && library.kits >= 1 && library.kits <= GROOVE_SAMPLE_KITS &&
             library.bytes >= header.bytes + sizeof library && library.bytes <= GROOVE_SAMPLE_LIMIT);
}
/* Zero when every kit's name, place and header hold. The CRCs of the kits after kit 1 are still
 * to check against ids, read here from their headers. */
static int library_check(void)
{
    if (library.reserved[0] || library.reserved[1] || library.kit[0].at)
        return 1;
    for (unsigned k = 0; k < GROOVE_SAMPLE_KITS; ++k) {
        /* Ten characters at most, what the SOUND line holds beside "SOUND", each one the
         * screen's face can draw: the printable ASCII up to the underscore, and a to z, drawn
         * as capitals. */
        const char *name = library.kit[k].name;
        if (name[10] || name[11] || (k >= library.kits && (library.kit[k].at || name[0])))
            return 1;
        for (unsigned n = 0; name[n]; ++n)
            if (!((name[n] >= 32 && name[n] <= 95) || (name[n] >= 'a' && name[n] <= 'z')))
                return 1;
    }
    uint32_t at = header.bytes + sizeof library;
    for (unsigned k = 1; k < library.kits; ++k) {
        if (library.kit[k].at != at || library.bytes - at < sizeof other)
            return 1;
        int r = fm1_flash_read(GROOVE_SAMPLE_OFFSET + at, &other, sizeof other);
        if (r)
            return r;
        if (!bank_ok(&other) || other.bytes > library.bytes - at)
            return 1;
        ids[k] = other.crc;
        at += other.bytes;
        ends[k] = at;
    }
    return at != library.bytes;
}
/* The library is gone or never was: kit 1 alone. */
static void one_kit(void)
{
    memset(&library, 0, sizeof library);
    total = header.bytes;
    kits = 1;
    ids[0] = header.crc;
    ends[0] = header.bytes;
}
/* Every kit after kit 1 whole by its own CRC, read at once through the flash's mapping. */
static int kits_whole(const uint8_t *mapped)
{
    for (unsigned k = 1; k < kits; ++k)
        if (~crc32(~0U, 0, mapped + library.kit[k].at, ends[k] - library.kit[k].at) != ids[k])
            return 0;
    return 1;
}
static int chunks_ok(const uint8_t *mapped, uint32_t from, uint32_t to)
{
    for (uint32_t p = from; p < to; p += 228U)
        if (mapped[p] != 1 || mapped[p + 1] != 0x45 || mapped[p + 2] != 20 || mapped[p + 3] != 0x5a)
            return 0;
    return 1;
}
static const uint8_t *mapped_data(void)
{
    const uint8_t *mapped = fm1_flash_map(GROOVE_SAMPLE_OFFSET, total);
    if (!mapped || !chunks_ok(mapped, sizeof header, header.bytes))
        return NULL;
    for (unsigned k = 1; k < kits; ++k)
        if (!chunks_ok(mapped, library.kit[k].at + sizeof header, ends[k]))
            return NULL;
    return mapped;
}
/* Points the eight slots at one kit's samples, which play straight from flash. */
static int bind(unsigned k)
{
    const uint8_t *mapped = fm1_flash_map(GROOVE_SAMPLE_OFFSET, total);
    if (!mapped || k >= kits)
        return GROOVE_PROJECT_INVALID;
    uint32_t at = k ? library.kit[k].at : 0;
    const struct sample_header *h = &header;
    if (k) {
        memcpy(&other, mapped + at, sizeof other);
        h = &other;
    }
    fm1_engine_pause();
    groove_samples_stop();
    for (unsigned i = 0; i < SAMPLE_DRUM_PADS; ++i) {
        slot[i] = h->entry[i];
        (void)sampledrum_bind(i, slot[i].frames ? mapped + at + slot[i].offset : NULL, slot[i].bytes,
                              slot[i].frames, slot[i].name);
    }
    fm1_engine_resume();
    chosen = k;
    state = 2;
    return 0;
}
/* A bank that checked out: its first kit plays, and the screen sees a new bank. */
static int load(void)
{
    if (!mapped_data())
        return GROOVE_PROJECT_INVALID;
    ++revision;
    return bind(0);
}
void groove_samples_init(void)
{
    unbind();
    state = total = position = kits = chosen = phase = reading = 0;
    checksum = ~0U;
    memset(&library, 0, sizeof library);
    state = 1;
}
void groove_samples_poll(void)
{
    if (state == 3 && fm1_millis() - changed_at > 10000U)
        groove_samples_cancel();
    if (state != 1)
        return;
    if (!total) {
        if (fm1_flash_size() != GROOVE_FLASH_BYTES) {
            state = 4;
            return;
        }
        int r = fm1_flash_read(GROOVE_SAMPLE_OFFSET, &header, sizeof header);
        if (r == FM1_FLASH_BUSY)
            return;
        if (r) {
            state = 4;
            return;
        }
        if (!valid()) {
            state = 0;
            return;
        }
        one_kit();
    }
    if (phase == 1) {
        /* Kit 1 is whole. An index right after it makes a library, whose kits are read next. */
        int r = index_read();
        if (!r)
            r = library_check();
        if (r == FM1_FLASH_BUSY)
            return;
        if (r || library.kits == 1) {
            if (r) one_kit();
            else total = library.bytes;     /* an index that only names kit 1 */
            if (load())
                state = 4;
            return;
        }
        total = library.bytes;
        kits = library.kits;
        position = library.kit[1].at;
        reading = 1;
        checksum = ~0U;
        phase = 2;
    }
    /* Kit 1, or one kit after it, by its own CRC: eight reads a pass at most. */
    uint32_t from = reading ? library.kit[reading].at : 0, to = ends[reading];
    uint8_t bytes[512];
    for (unsigned budget = 0; budget < 8 && position < to; ++budget) {
        unsigned n = to - position;
        if (n > sizeof bytes)
            n = sizeof bytes;
        int r = fm1_flash_read(GROOVE_SAMPLE_OFFSET + position, bytes, n);
        if (r == FM1_FLASH_BUSY) return;
        if (r) {
            state = 4;
            return;
        }
        checksum = crc32(checksum, position - from, bytes, n);
        position += n;
    }
    if (position != to)
        return;
    if (~checksum != ids[reading]) {
        if (!reading) {
            state = 4;
            return;
        }
        one_kit();      /* a later kit that doesn't hold: kit 1 plays alone */
    } else if (!reading) {
        phase = 1;
        return;
    } else if (++reading < kits) {
        checksum = ~0U;
        return;
    }
    if (load())
        state = 4;
}
unsigned groove_samples_status(void)
{
    return state;
}
/* Kit 1 alone, which M-VAVE's tools read back as the whole bank. */
unsigned groove_samples_size(void)
{
    return state == 2 ? header.bytes : 0;
}
/* Frank x FM-1: a slot's length in frames, zero when the slot is empty or no bank is ready,
 * so the player knows which of the kit's parts fall back to another. */
unsigned groove_samples_frames(unsigned slot_index)
{
    return state == 2 && slot_index < SAMPLE_DRUM_PADS ? slot[slot_index].frames : 0;
}
unsigned groove_samples_bytes(void)
{
    return state == 2 ? total : 0;
}
unsigned groove_samples_kits(void)
{
    return state == 2 ? kits : 0;
}
unsigned groove_samples_kit(void)
{
    return chosen;
}
uint32_t groove_samples_kit_id(unsigned kit)
{
    return state == 2 && kit < kits ? ids[kit] : 0;
}
const char *groove_samples_kit_name(unsigned kit)
{
    return state == 2 && kit < kits && library.magic == LIBRARY_MAGIC ? library.kit[kit].name : "";
}
unsigned groove_samples_revision(void)
{
    return revision;
}
int groove_samples_select(unsigned kit)
{
    if (state != 2 || kit >= kits)
        return GROOVE_PROJECT_INVALID;
    return kit == chosen ? 0 : bind(kit);
}
int groove_samples_begin(unsigned bytes)
{
    if (bytes < sizeof header || bytes > GROOVE_SAMPLE_LIMIT ||
        fm1_flash_size() != GROOVE_FLASH_BYTES)
        return GROOVE_PROJECT_INVALID;
    unbind();
    /* Erase the commit first, before any old sample bytes can be overwritten. */
    groove_edit_record(0, 0, 0);
    fm1_engine_pause();
    fm1_engine_stop();
    fm1_engine_resume();
    int r = fm1_flash_erase(GROOVE_SAMPLE_OFFSET);
    if (r) {
        state = 4;
        return r;
    }
    state = 3;
    total = bytes;
    position = kits = chosen = 0;
    checksum = ~0U;
    changed_at = fm1_millis();
    memset(&header, 0, sizeof header);
    memset(&library, 0, sizeof library);
    return 0;
}
int groove_samples_write(unsigned offset, const uint8_t *data, unsigned bytes)
{
    if (state != 3 || !data || !bytes || bytes > 128 || offset != position ||
        bytes > total - position)
        return GROOVE_PROJECT_INVALID;
    uint8_t copy[128];
    memcpy(copy, data, bytes);
    if (offset < sizeof header) {
        unsigned n = sizeof header - offset;
        if (n > bytes)
            n = bytes;
        memcpy((uint8_t *)&header + offset, data, n);
        for (unsigned i = 0; i < bytes; ++i)
            if (offset + i >= 16 && offset + i < 20)
                copy[i] = 255;
    }
    /* Requests may straddle a sector. Erase only the as-yet-unwritten sector. */
    unsigned first = offset / 4096U, last = (offset + bytes - 1U) / 4096U;
    int r = 0;
    if (offset && !(offset % 4096U))
        r = fm1_flash_erase(GROOVE_SAMPLE_OFFSET + first * 4096U);
    if (!r && last != first)
        r = fm1_flash_erase(GROOVE_SAMPLE_OFFSET + last * 4096U);
    if (!r)
        r = fm1_flash_write(GROOVE_SAMPLE_OFFSET + offset, copy, bytes);
    if (r) {
        state = 4;
        return r;
    }
    /* Kit 1's CRC, up to its end. Its length is in the header from byte 12 on, and kit 1 is
     * never shorter than its header; the kits after it are checked by their own at finish. */
    unsigned own = bytes;
    if (offset >= 12)
        own = offset >= header.bytes ? 0 : header.bytes - offset < bytes ? header.bytes - offset : bytes;
    checksum = crc32(checksum, offset, data, own);
    position += bytes;
    changed_at = fm1_millis();
    return 0;
}
int groove_samples_finish(void)
{
    if (state != 3 || position != total || header.bytes > total || !valid() ||
        ~checksum != header.crc)
        return GROOVE_PROJECT_INVALID;
    /* Validate codec headers before committing, including data just written
     * through the raw Flash API and not yet visible in the mapped cache. */
    int r = fm1_flash_invalidate(GROOVE_SAMPLE_OFFSET, total);
    unsigned whole = total;
    one_kit();
    if (!r && whole > header.bytes) {
        /* A library: its index, and every kit after kit 1 by its own CRC, before the commit. */
        r = index_read();
        if (!r)
            r = library.bytes != whole ? 1 : library_check();
        if (!r) {
            total = whole;
            kits = library.kits;
            const uint8_t *mapped = fm1_flash_map(GROOVE_SAMPLE_OFFSET, total);
            r = mapped && kits_whole(mapped) ? 0 : 1;
        }
        if (r == 1)
            r = GROOVE_PROJECT_INVALID;
    }
    if (!r && !mapped_data())
        r = GROOVE_PROJECT_INVALID;
    /* One kit leaves nothing after it that reads as an index. The writes erased every sector they
     * reached, so an old index can only survive whole after a kit 1 that ends on a sector's edge,
     * and if this is the kit 1 it named, it would bring its old library back at the next boot. So
     * that sector is erased before the commit, wherever index_read would look, which stays below
     * the bank's cap. */
    if (!r && whole == header.bytes && !(header.bytes % 4096U) &&
        header.bytes + sizeof library <= GROOVE_SAMPLE_LIMIT)
        r = fm1_flash_erase(GROOVE_SAMPLE_OFFSET + header.bytes);
    uint32_t commit = 0;
    if (!r)
        r = fm1_flash_write(GROOVE_SAMPLE_OFFSET + 16, &commit, sizeof commit);
    if (r == FM1_FLASH_BUSY) {
        /* Nothing is committed and nothing is lost: the page sends finish again. */
        total = whole;
        kits = 0;
        memset(&library, 0, sizeof library);
        return r;
    }
    if (!r)
        r = load();
    if (r)
        state = 4;
    return r;
}
void groove_samples_cancel(void)
{
    if (state == 3)
        state = 4;
}
int groove_samples_read(unsigned offset, uint8_t *data, unsigned bytes)
{
    if (state != 2 || !data || !bytes || bytes > 64 || offset > total || bytes > total - offset)
        return GROOVE_PROJECT_INVALID;
    return fm1_flash_read(GROOVE_SAMPLE_OFFSET + offset, data, bytes);
}
