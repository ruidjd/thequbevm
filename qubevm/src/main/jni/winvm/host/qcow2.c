#include "qcow2.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#define QCOW_MAGIC 0x514649fbU
#define OFF_MASK 0x00fffffffffffe00ULL
#define OFLAG_COPIED (1ULL << 63)
#define OFLAG_COMPRESSED (1ULL << 62)
#define OFLAG_ZERO (1ULL << 0)

struct HvQcow2 {
    int fd;
    int readonly;
    uint32_t version;
    uint32_t cluster_bits;
    uint64_t cluster_size;
    uint32_t l2_bits;
    uint64_t l2_entries;
    uint64_t size;
    uint64_t l1_size;
    uint64_t l1_offset;
    uint64_t *l1;
    uint64_t rt_offset;
    uint32_t rt_clusters;
    uint64_t rt_entries;
    uint64_t *rt;
    uint32_t refcount_bits;
    uint64_t epb; // refcount entries per block
    uint64_t csize_shift;
    uint64_t csize_mask;
    uint64_t compressed_offset_mask;
    uint64_t file_size;
    uint64_t cursor; // next cluster index to scan for a free slot
    uint8_t *rbuf;
    uint8_t *wbuf;
};

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint64_t be64(const uint8_t *p) { return (uint64_t)be32(p) << 32 | be32(p + 4); }

static void put_be64(uint8_t *p, uint64_t v) {
    for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (56 - i * 8));
}

static int pread_full(int fd, void *buf, size_t len, uint64_t off) {
    uint8_t *p = buf;
    while (len) {
        ssize_t n = pread(fd, p, len, (off_t)off);
        if (n <= 0) return -1;
        p += n;
        off += (uint64_t)n;
        len -= (size_t)n;
    }
    return 0;
}

static int pwrite_full(int fd, const void *buf, size_t len, uint64_t off) {
    const uint8_t *p = buf;
    while (len) {
        ssize_t n = pwrite(fd, p, len, (off_t)off);
        if (n <= 0) return -1;
        p += n;
        off += (uint64_t)n;
        len -= (size_t)n;
    }
    return 0;
}

// Refcount values are big-endian for 8, 16, 32 and 64 bits, and bit fields for smaller sizes.
static uint64_t ref_get(const uint8_t *blk, uint32_t bits, uint64_t idx) {
    if (bits >= 8) {
        uint64_t byte = idx * (bits / 8);
        uint64_t v = 0;
        for (uint32_t i = 0; i < bits / 8; i++) v = (v << 8) | blk[byte + i];
        return v;
    }
    uint64_t bit = idx * bits, v = 0;
    for (uint32_t i = 0; i < bits; i++) v |= (uint64_t)((blk[(bit + i) >> 3] >> ((bit + i) & 7)) & 1) << i;
    return v;
}

static void ref_put(uint8_t *blk, uint32_t bits, uint64_t idx, uint64_t v) {
    if (bits >= 8) {
        uint64_t byte = idx * (bits / 8);
        for (uint32_t i = 0; i < bits / 8; i++) blk[byte + i] = (uint8_t)(v >> (bits - 8 - i * 8));
        return;
    }
    uint64_t bit = idx * bits;
    for (uint32_t i = 0; i < bits; i++) {
        uint64_t at = bit + i;
        uint8_t m = (uint8_t)(1u << (at & 7));
        if (v & (1ULL << i)) blk[at >> 3] |= m;
        else blk[at >> 3] &= (uint8_t)~m;
    }
}

static int ref_block_read(HvQcow2 *q, uint64_t bi, uint8_t *blk) {
    if (bi >= q->rt_entries || !q->rt[bi]) return -1;
    return pread_full(q->fd, blk, (size_t)q->cluster_size, q->rt[bi]);
}

static int ref_block_write(HvQcow2 *q, uint64_t bi, const uint8_t *blk) {
    if (bi >= q->rt_entries || !q->rt[bi]) return -1;
    return pwrite_full(q->fd, blk, (size_t)q->cluster_size, q->rt[bi]);
}

// Make sure a refcount block exists for block index bi, create it at end of file if it does not.
static int ensure_refblock(HvQcow2 *q, uint64_t bi) {
    if (bi >= q->rt_entries) return -1;
    if (q->rt[bi]) return 0;

    uint64_t idx = (q->file_size + q->cluster_size - 1) / q->cluster_size;
    uint64_t bi2 = idx / q->epb;
    if (bi2 != bi) {
        if (ensure_refblock(q, bi2) != 0) return -1;
        idx = (q->file_size + q->cluster_size - 1) / q->cluster_size;
    }

    uint8_t *blk = calloc(1, (size_t)q->cluster_size);
    if (!blk) return -1;
    ref_put(blk, q->refcount_bits, idx % q->epb, 1); // the block counts itself
    if (pwrite_full(q->fd, blk, (size_t)q->cluster_size, idx * q->cluster_size) != 0) {
        free(blk);
        return -1;
    }
    free(blk);
    q->file_size = (idx + 1) * q->cluster_size;

    q->rt[bi] = idx * q->cluster_size;
    uint8_t t[8];
    put_be64(t, q->rt[bi]);
    return pwrite_full(q->fd, t, 8, q->rt_offset + bi * 8);
}

static int ref_set(HvQcow2 *q, uint64_t ci, uint64_t val) {
    uint64_t bi = ci / q->epb;
    if (bi >= q->rt_entries || !q->rt[bi]) return -1;
    uint8_t *blk = malloc((size_t)q->cluster_size);
    if (!blk) return -1;
    if (ref_block_read(q, bi, blk) != 0) {
        free(blk);
        return -1;
    }
    ref_put(blk, q->refcount_bits, ci % q->epb, val);
    int rc = ref_block_write(q, bi, blk);
    free(blk);
    return rc;
}

static int ref_get_cluster(HvQcow2 *q, uint64_t ci, uint64_t *val) {
    *val = 0;
    uint64_t bi = ci / q->epb;
    if (bi >= q->rt_entries || !q->rt[bi]) return 0;
    uint8_t *blk = malloc((size_t)q->cluster_size);
    if (!blk) return -1;
    if (ref_block_read(q, bi, blk) != 0) {
        free(blk);
        return -1;
    }
    *val = ref_get(blk, q->refcount_bits, ci % q->epb);
    free(blk);
    return 0;
}

// Allocate a cluster with refcount 1, returns its byte offset.
static int alloc_cluster(HvQcow2 *q, uint64_t *out_off) {
    for (;;) {
        uint64_t bi = q->cursor / q->epb;
        if (bi >= q->rt_entries) break;
        if (!q->rt[bi]) {
            if (ensure_refblock(q, bi) != 0) return -1;
        }
        uint8_t *blk = malloc((size_t)q->cluster_size);
        if (!blk) return -1;
        if (ref_block_read(q, bi, blk) != 0) {
            free(blk);
            return -1;
        }
        uint64_t start = q->cursor % q->epb;
        for (uint64_t e = start; e < q->epb; e++) {
            if (ref_get(blk, q->refcount_bits, e) == 0) {
                ref_put(blk, q->refcount_bits, e, 1);
                if (ref_block_write(q, bi, blk) != 0) {
                    free(blk);
                    return -1;
                }
                free(blk);
                uint64_t ci = bi * q->epb + e;
                *out_off = ci * q->cluster_size;
                q->cursor = ci + 1;
                if (q->cursor * q->cluster_size > q->file_size) q->file_size = q->cursor * q->cluster_size;
                return 0;
            }
        }
        free(blk);
        q->cursor = (bi + 1) * q->epb;
    }

    // No free slot in the existing blocks, append a cluster at end of file.
    uint64_t idx = (q->file_size + q->cluster_size - 1) / q->cluster_size;
    uint64_t bi = idx / q->epb;
    if (ensure_refblock(q, bi) != 0) return -1;
    idx = (q->file_size + q->cluster_size - 1) / q->cluster_size;
    bi = idx / q->epb;
    if (ensure_refblock(q, bi) != 0) return -1;
    if (ref_set(q, idx, 1) != 0) return -1;
    *out_off = idx * q->cluster_size;
    q->cursor = idx + 1;
    q->file_size = (idx + 1) * q->cluster_size;
    return 0;
}


// Drop the old cluster(s) of a replaced L2 entry (one refcount only, a shared cluster stays).
static void release_old_entry(HvQcow2 *q, uint64_t e) {
    if (!e) return;
    if (e & OFLAG_COMPRESSED) {
        uint64_t coff = e & q->compressed_offset_mask;
        uint64_t nb = ((e >> q->csize_shift) & q->csize_mask) + 1;
        uint64_t base = coff & ~511ULL;
        uint64_t first = base / q->cluster_size;
        uint64_t last = (base + nb * 512 - 1) / q->cluster_size;
        for (uint64_t ci = first; ci <= last; ci++) {
            uint64_t v = 0;
            if (ref_get_cluster(q, ci, &v) == 0 && v > 0) ref_set(q, ci, v - 1);
        }
        return;
    }
    uint64_t off = e & OFF_MASK;
    if (!off) return;
    uint64_t ci = off / q->cluster_size, v = 0;
    if (ref_get_cluster(q, ci, &v) == 0 && v == 1) ref_set(q, ci, 0);
}

// Byte offset of the L2 entry for a cluster, or 0 if the L2 table is not there.
static uint64_t l2_slot(HvQcow2 *q, uint64_t cluster) {
    uint64_t l2i = cluster >> q->l2_bits;
    if (l2i >= q->l1_size) return 0;
    uint64_t off = q->l1[l2i] & OFF_MASK;
    if (!off) return 0;
    return off + (cluster & (q->l2_entries - 1)) * 8;
}

static int l2_entry(HvQcow2 *q, uint64_t cluster, uint64_t *e) {
    *e = 0;
    uint64_t slot = l2_slot(q, cluster);
    if (!slot) return 0;
    uint8_t b[8];
    if (pread_full(q->fd, b, 8, slot) != 0) return -1;
    *e = be64(b);
    return 1;
}

// Find the L2 entry slot, creating the L2 table (zeroed) on first write.
static int l2_slot_for_write(HvQcow2 *q, uint64_t cluster, uint64_t *slot, uint64_t *e) {
    uint64_t l2i = cluster >> q->l2_bits;
    if (l2i >= q->l1_size) return -1;
    uint64_t off = q->l1[l2i] & OFF_MASK;
    if (!off) {
        if (alloc_cluster(q, &off) != 0) return -1;
        memset(q->wbuf, 0, (size_t)q->cluster_size);
        if (pwrite_full(q->fd, q->wbuf, (size_t)q->cluster_size, off) != 0) return -1;
        q->l1[l2i] = off | OFLAG_COPIED;
        uint8_t b[8];
        put_be64(b, q->l1[l2i]);
        if (pwrite_full(q->fd, b, 8, q->l1_offset + l2i * 8) != 0) return -1;
    }
    *slot = off + (cluster & (q->l2_entries - 1)) * 8;
    uint8_t b[8];
    if (pread_full(q->fd, b, 8, *slot) != 0) return -1;
    *e = be64(b);
    return 0;
}

static int set_l2_entry(HvQcow2 *q, uint64_t slot, uint64_t e) {
    uint8_t b[8];
    put_be64(b, e);
    return pwrite_full(q->fd, b, 8, slot);
}

static int read_cluster(HvQcow2 *q, uint64_t cluster, uint8_t *dst) {
    uint64_t e = 0;
    int r = l2_entry(q, cluster, &e);
    if (r < 0) return -1;
    // Bit 0 is the zero flag only in a standard entry, in a compressed one it is part of the offset.
    if (r == 0 || e == 0 || (!(e & OFLAG_COMPRESSED) && (e & OFLAG_ZERO))) {
        memset(dst, 0, (size_t)q->cluster_size);
        return 0;
    }
    if (e & OFLAG_COMPRESSED) {
        uint64_t coff = e & q->compressed_offset_mask;
        uint64_t nb = ((e >> q->csize_shift) & q->csize_mask) + 1;
        // The data starts at coff itself and runs to the end of the last sector,
        // which the file may stop short of.
        size_t csize = (size_t)(nb * 512 - (coff & 511));
        uint8_t *tmp = malloc(csize);
        if (!tmp) return -1;
        size_t got = 0;
        while (got < csize) {
            ssize_t n = pread(q->fd, tmp + got, csize - got, (off_t)(coff + got));
            if (n < 0) {
                free(tmp);
                return -1;
            }
            if (n == 0) break;
            got += (size_t)n;
        }
        // qcow2 compresses with raw deflate (no zlib header), 4 KiB window
        z_stream z;
        memset(&z, 0, sizeof z);
        if (inflateInit2(&z, -12) != Z_OK) {
            free(tmp);
            return -1;
        }
        z.next_in = tmp;
        z.avail_in = (uInt)got;
        z.next_out = dst;
        z.avail_out = (uInt)q->cluster_size;
        int zr = inflate(&z, Z_FINISH);
        int full = z.avail_out == 0;
        inflateEnd(&z);
        free(tmp);
        // Z_BUF_ERROR with a full cluster: only the padding after the stream is left
        if (!full || (zr != Z_STREAM_END && zr != Z_BUF_ERROR)) return -1;
        return 0;
    }
    uint64_t off = e & OFF_MASK;
    if (!off) {
        memset(dst, 0, (size_t)q->cluster_size);
        return 0;
    }
    return pread_full(q->fd, dst, (size_t)q->cluster_size, off);
}

int hv_qcow2_magic(const uint8_t *buf) {
    return be32(buf) == QCOW_MAGIC;
}

HvQcow2 *hv_qcow2_open(int fd, int readonly, const char *path, char *err, size_t errlen) {
#define FAIL(msg) do { if (err && errlen) snprintf(err, errlen, "%s", msg); goto fail; } while (0)
    uint8_t h[112];
    struct stat st;
    HvQcow2 *q = calloc(1, sizeof *q);
    if (!q) return NULL;
    q->fd = fd;
    q->readonly = readonly;
    if (fstat(fd, &st) != 0 || st.st_size < 72) FAIL("qcow2 header is too small");
    q->file_size = (uint64_t)st.st_size;
    if (pread_full(fd, h, sizeof h, 0) != 0) FAIL("cannot read qcow2 header");

    q->version = be32(h + 4);
    uint64_t backing_off = be64(h + 8);
    uint32_t backing_sz = be32(h + 16);
    q->cluster_bits = be32(h + 20);
    q->size = be64(h + 24);
    uint32_t crypt = be32(h + 32);
    q->l1_size = be32(h + 36);
    q->l1_offset = be64(h + 40);
    q->rt_offset = be64(h + 48);
    q->rt_clusters = be32(h + 56);
    uint32_t nb_snapshots = be32(h + 60);
    (void)nb_snapshots;

    if (q->version != 2 && q->version != 3) FAIL("unsupported qcow2 version");
    if (q->cluster_bits < 9 || q->cluster_bits > 21) FAIL("unsupported qcow2 cluster size");
    if (crypt != 0) FAIL("encrypted qcow2 images are not supported");
    if (backing_off != 0 && backing_sz != 0) FAIL("qcow2 images with a backing file are not supported");
    if (q->l1_size == 0 || q->l1_size > (1ULL << 26)) FAIL("bad qcow2 L1 table size");
    if (q->rt_clusters == 0 || q->rt_clusters > 1024) FAIL("bad qcow2 refcount table size");

    if (q->version == 3) {
        if (st.st_size < 104) FAIL("qcow2 v3 header is too small");
        uint64_t incompat = be64(h + 72);
        uint32_t order = be32(h + 96);
        uint32_t hdr_len = be32(h + 100);
        // bit 0 dirty, bit 1 corrupt, bit 2 data file, bit 3 zstd compression, bit 4 extended L2
        if (incompat & ~1ULL) FAIL("qcow2 image uses unsupported features");
        if (order > 6) FAIL("bad qcow2 refcount order");
        if (hdr_len < 104 || hdr_len > q->file_size) FAIL("bad qcow2 header length");
        q->refcount_bits = 1u << order;
    } else {
        q->refcount_bits = 16;
        if (st.st_size >= 76) {
            uint64_t incompat = be64(h + 72);
            if (incompat & ~1ULL) FAIL("qcow2 image uses unsupported features");
        }
    }
    q->cluster_size = 1ULL << q->cluster_bits;
    q->l2_bits = q->cluster_bits - 3;
    q->l2_entries = 1ULL << q->l2_bits;
    q->epb = q->cluster_size * 8 / q->refcount_bits;
    q->csize_shift = 62 - (q->cluster_bits - 8);
    q->csize_mask = (1ULL << (q->cluster_bits - 8)) - 1;
    q->compressed_offset_mask = (1ULL << q->csize_shift) - 1;

    if (q->l1_offset + q->l1_size * 8 > q->file_size) FAIL("qcow2 L1 table is outside the file");
    if (q->rt_offset + (uint64_t)q->rt_clusters * q->cluster_size > q->file_size) FAIL("qcow2 refcount table is outside the file");
    uint64_t needed = (q->size + q->cluster_size - 1) / q->cluster_size;
    uint64_t l1_cover = q->l1_size * q->l2_entries;
    if (needed > l1_cover) FAIL("qcow2 L1 table is too small");

    q->l1 = calloc((size_t)q->l1_size, sizeof *q->l1);
    q->rt_entries = (uint64_t)q->rt_clusters * q->cluster_size / 8;
    q->rt = calloc((size_t)q->rt_entries, sizeof *q->rt);
    q->rbuf = malloc((size_t)q->cluster_size);
    q->wbuf = malloc((size_t)q->cluster_size);
    if (!q->l1 || !q->rt || !q->rbuf || !q->wbuf) FAIL("out of memory for qcow2 tables");

    uint8_t *b = malloc((size_t)(q->l1_size * 8));
    if (!b || pread_full(fd, b, (size_t)(q->l1_size * 8), q->l1_offset) != 0) {
        free(b);
        FAIL("cannot read qcow2 L1 table");
    }
    for (uint64_t i = 0; i < q->l1_size; i++) q->l1[i] = be64(b + i * 8);
    free(b);

    b = malloc((size_t)(q->rt_entries * 8));
    if (!b || pread_full(fd, b, (size_t)(q->rt_entries * 8), q->rt_offset) != 0) {
        free(b);
        FAIL("cannot read qcow2 refcount table");
    }
    for (uint64_t i = 0; i < q->rt_entries; i++) q->rt[i] = be64(b + i * 8);
    free(b);

    (void)path;
    return q;
fail:
    if (q->l1) free(q->l1);
    if (q->rt) free(q->rt);
    if (q->rbuf) free(q->rbuf);
    if (q->wbuf) free(q->wbuf);
    free(q);
    return NULL;
#undef FAIL
}

uint64_t hv_qcow2_size(const HvQcow2 *q) { return q ? q->size : 0; }

int hv_qcow2_read(HvQcow2 *q, uint64_t off, void *buf, uint64_t len) {
    if (off > q->size || len > q->size - off) return -1;
    uint8_t *p = buf;
    while (len) {
        uint64_t cluster = off >> q->cluster_bits;
        uint64_t ci = off & (q->cluster_size - 1);
        uint64_t n = q->cluster_size - ci;
        if (n > len) n = len;

        uint64_t e = 0;
        int r = l2_entry(q, cluster, &e);
        if (r < 0) return -1;
        if (r > 0 && e && !(e & (OFLAG_ZERO | OFLAG_COMPRESSED)) && (e & OFF_MASK)) {
            if (pread_full(q->fd, p, (size_t)n, (e & OFF_MASK) + ci) != 0) return -1;
        } else {
            if (read_cluster(q, cluster, q->rbuf) != 0) return -1;
            memcpy(p, q->rbuf + ci, (size_t)n);
        }
        p += n;
        off += n;
        len -= n;
    }
    return 0;
}

int hv_qcow2_write(HvQcow2 *q, uint64_t off, const void *buf, uint64_t len) {
    if (q->readonly) return -1;
    if (off > q->size || len > q->size - off) return -1;
    const uint8_t *p = buf;
    while (len) {
        uint64_t cluster = off >> q->cluster_bits;
        uint64_t ci = off & (q->cluster_size - 1);
        uint64_t n = q->cluster_size - ci;
        if (n > len) n = len;

        int has_old = 0;
        uint64_t old = 0;
        {
            uint64_t slot = l2_slot(q, cluster);
            if (slot) {
                uint8_t b[8];
                if (pread_full(q->fd, b, 8, slot) != 0) return -1;
                old = be64(b);
                has_old = 1;
            }
        }
        int in_place = has_old && old && !(old & (OFLAG_COMPRESSED | OFLAG_ZERO)) &&
                       (old & OFLAG_COPIED) && (old & OFF_MASK);

        if (in_place) {
            if (pwrite_full(q->fd, p, (size_t)n, (old & OFF_MASK) + ci) != 0) return -1;
        } else {
            uint64_t slot = 0, e = 0;
            if (l2_slot_for_write(q, cluster, &slot, &e) != 0) return -1;
            if (ci != 0 || n != q->cluster_size) {
                if (read_cluster(q, cluster, q->wbuf) != 0) return -1;
                memcpy(q->wbuf + ci, p, (size_t)n);
            } else {
                memcpy(q->wbuf, p, (size_t)n);
            }
            uint64_t no = 0;
            if (alloc_cluster(q, &no) != 0) return -1;
            if (pwrite_full(q->fd, q->wbuf, (size_t)q->cluster_size, no) != 0) return -1;
            if (set_l2_entry(q, slot, no | OFLAG_COPIED) != 0) return -1;
            release_old_entry(q, e);
        }
        p += n;
        off += n;
        len -= n;
    }
    return 0;
}

int hv_qcow2_flush(HvQcow2 *q) {
    if (q->readonly) return 0;
    return fsync(q->fd);
}

void hv_qcow2_close(HvQcow2 *q) {
    if (!q) return;
    free(q->l1);
    free(q->rt);
    free(q->rbuf);
    free(q->wbuf);
    free(q);
}
