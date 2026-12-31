// License GPL, see COPYING
// The layout follows the qcow2 spec in QEMU, all numbers on disk are big endian
// Writes go data first, then refcount, then pointer, so a killed process
// only leaks clusters. Freed clusters are not reused
#include "qcow2.h"

#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#define F_COPIED (1ull << 63)     // refcount is 1, may be written in place
#define F_COMPRESSED (1ull << 62)
#define F_ZERO 1ull
#define OFFSET_MASK 0x00fffffffffffe00ull
#define CACHE_SLOTS 32
#define MAX_DEPTH 8
#define MAX_TABLE_BYTES (32u << 20)

struct HvQcow2 {
    int fd, readonly, version;
    pthread_mutex_t mu;
    uint64_t size;
    uint32_t cluster_bits, cs;     // cluster size
    uint32_t l1_size, refcount_order;
    uint64_t l1_off, *l1;          // in host byte order
    uint64_t rt_off, *rt;          // refcount table in host byte order
    uint32_t rt_clusters;
    uint64_t next;                 // first unused host cluster
    struct { uint64_t off, used; uint8_t *data; } cache[CACHE_SLOTS];
    uint64_t clock;
    int backing_fd;
    uint64_t backing_size;
    HvQcow2 *backing;              // NULL for a raw backing file
};

static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint64_t get64(const uint8_t *p) { return (uint64_t)get32(p) << 32 | get32(p + 4); }
static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24, p[1] = v >> 16, p[2] = v >> 8, p[3] = (uint8_t)v; }
static void put64(uint8_t *p, uint64_t v) { put32(p, v >> 32); put32(p + 4, (uint32_t)v); }

#define BAD(...) do { fprintf(stderr, "qcow2: " __VA_ARGS__); fputc('\n', stderr); goto fail; } while (0)

// Bytes past the end of the file read as zero
static int read_at(int fd, void *buf, uint64_t len, uint64_t off) {
    uint8_t *p = buf;
    while (len) {
        ssize_t n = pread(fd, p, len, (off_t)off);
        if (n < 0) return -1;
        if (n == 0) { memset(p, 0, len); return 0; }
        p += n, off += (uint64_t)n, len -= (uint64_t)n;
    }
    return 0;
}

static int write_at(int fd, const void *buf, uint64_t len, uint64_t off) {
    const uint8_t *p = buf;
    while (len) {
        ssize_t n = pwrite(fd, p, len, (off_t)off);
        if (n <= 0) return -1;
        p += n, off += (uint64_t)n, len -= (uint64_t)n;
    }
    return 0;
}

// Metadata cache, one cluster per slot

// The pointer is only good until the next call
static uint8_t *meta(HvQcow2 *q, uint64_t off) {
    int victim = 0;
    for (int i = 0; i < CACHE_SLOTS; i++) {
        if (q->cache[i].data && q->cache[i].off == off) {
            q->cache[i].used = ++q->clock;
            return q->cache[i].data;
        }
        if (q->cache[i].used < q->cache[victim].used) victim = i;
    }
    if (!q->cache[victim].data && !(q->cache[victim].data = malloc(q->cs))) return NULL;
    if (read_at(q->fd, q->cache[victim].data, q->cs, off)) {
        q->cache[victim].off = 0; // offset 0 is the header, never a table
        return NULL;
    }
    q->cache[victim].off = off;
    q->cache[victim].used = ++q->clock;
    return q->cache[victim].data;
}

static int meta_put64(HvQcow2 *q, uint64_t table, uint32_t index, uint64_t v) {
    uint8_t *t = meta(q, table);
    if (!t) return -1;
    put64(t + 8ull * index, v);
    return write_at(q->fd, t + 8ull * index, 8, table + 8ull * index);
}

// A new table, all zero or a copy of another
static int meta_new(HvQcow2 *q, uint64_t off, uint64_t from) {
    uint8_t *tmp = calloc(1, q->cs);
    if (!tmp) return -1;
    int rc = 0;
    if (from) {
        uint8_t *t = meta(q, from);
        if (t) memcpy(tmp, t, q->cs);
        else rc = -1;
    }
    for (int i = 0; i < CACHE_SLOTS; i++)
        if (q->cache[i].off == off) q->cache[i].off = 0;
    if (!rc) rc = write_at(q->fd, tmp, q->cs, off);
    free(tmp);
    return rc;
}


static uint64_t rb_entries(const HvQcow2 *q) { return ((uint64_t)q->cs * 8) >> q->refcount_order; }

static uint64_t rc_get(const uint8_t *block, uint64_t i, uint32_t order) {
    if (order < 3) {
        unsigned bits = 1u << order, per = 8 / bits;
        return block[i / per] >> (i % per * bits) & ((1u << bits) - 1);
    }
    unsigned bytes = 1u << (order - 3);
    uint64_t v = 0;
    for (unsigned k = 0; k < bytes; k++) v = v << 8 | block[i * bytes + k];
    return v;
}

// Change one refcount inside an existing block
static int rc_put(HvQcow2 *q, uint64_t block_off, uint64_t i, uint64_t v) {
    uint8_t *b = meta(q, block_off);
    if (!b) return -1;
    uint32_t order = q->refcount_order;
    uint64_t at;
    unsigned n;
    if (order < 3) {
        unsigned bits = 1u << order, per = 8 / bits, shift = (unsigned)(i % per) * bits;
        at = i / per, n = 1;
        b[at] = (uint8_t)((b[at] & ~(((1u << bits) - 1) << shift)) | v << shift);
    } else {
        n = 1u << (order - 3);
        at = i * n;
        for (unsigned k = 0; k < n; k++) b[at + k] = (uint8_t)(v >> (8 * (n - 1 - k)));
    }
    return write_at(q->fd, b + at, n, block_off + at);
}

static int rc_set(HvQcow2 *q, uint64_t cluster, uint64_t v);

// Move the refcount table to the end of the file with more room
static int rt_grow(HvQcow2 *q, uint64_t index) {
    uint64_t per = q->cs / 8, clusters = (uint64_t)q->rt_clusters * 2;
    while (clusters * per <= index + 1 || clusters * per * rb_entries(q) <= q->next + clusters * 2) clusters *= 2;
    uint64_t bytes = clusters * q->cs;
    if (bytes > MAX_TABLE_BYTES) return -1;

    uint64_t *rt = calloc(1, bytes);
    uint8_t *disk = calloc(1, bytes);
    if (!rt || !disk) goto fail;
    uint64_t old_off = q->rt_off, old_clusters = q->rt_clusters, start = q->next;
    memcpy(rt, q->rt, old_clusters * q->cs);
    for (uint64_t i = 0; i < clusters * per; i++) put64(disk + 8 * i, rt[i]);
    uint8_t hdr[12];
    put64(hdr, start * q->cs);
    put32(hdr + 8, (uint32_t)clusters);
    if (write_at(q->fd, disk, bytes, start * q->cs) || write_at(q->fd, hdr, 12, 48)) goto fail;
    q->next += clusters;
    free(q->rt);
    free(disk);
    q->rt = rt;
    q->rt_off = start * q->cs;
    q->rt_clusters = (uint32_t)clusters;
    for (uint64_t i = 0; i < clusters; i++)
        if (rc_set(q, start + i, 1)) return -1;
    for (uint64_t i = 0; i < old_clusters; i++)
        if (rc_set(q, old_off / q->cs + i, 0)) return -1;
    return 0;
fail:
    free(rt);
    free(disk);
    return -1;
}

static int rc_set(HvQcow2 *q, uint64_t cluster, uint64_t v) {
    uint64_t ti = cluster / rb_entries(q), i = cluster % rb_entries(q);
    if (ti >= (uint64_t)q->rt_clusters * q->cs / 8 && rt_grow(q, ti)) return -1;
    if (!q->rt[ti]) { // new refcount block
        uint64_t b = q->next++;
        if (meta_new(q, b * q->cs, 0)) return -1;
        if (b / rb_entries(q) == ti && rc_put(q, b * q->cs, b % rb_entries(q), 1)) return -1;
        uint8_t e[8];
        put64(e, b * q->cs);
        if (write_at(q->fd, e, 8, q->rt_off + 8 * ti)) return -1;
        q->rt[ti] = b * q->cs;
        if (b / rb_entries(q) != ti && rc_set(q, b, 1)) return -1;
    }
    return rc_put(q, q->rt[ti] & OFFSET_MASK, i, v);
}

static int rc_dec(HvQcow2 *q, uint64_t cluster) {
    uint64_t ti = cluster / rb_entries(q), i = cluster % rb_entries(q);
    if (ti >= (uint64_t)q->rt_clusters * q->cs / 8 || !q->rt[ti]) return -1;
    uint8_t *b = meta(q, q->rt[ti] & OFFSET_MASK);
    if (!b) return -1;
    uint64_t v = rc_get(b, i, q->refcount_order);
    if (!v) return -1;
    return rc_put(q, q->rt[ti] & OFFSET_MASK, i, v - 1);
}

// Returns the host offset of a new cluster, 0 on error
static uint64_t alloc_cluster(HvQcow2 *q) {
    uint64_t c = q->next++;
    if (rc_set(q, c, 1)) return 0;
    return c * q->cs;
}


// Where a compressed cluster lives
static void compressed_extent(const HvQcow2 *q, uint64_t entry, uint64_t *off, uint64_t *len) {
    unsigned x = 62 - (q->cluster_bits - 8);
    *off = entry & ((1ull << x) - 1);
    uint64_t sectors = ((entry & (F_COMPRESSED - 1)) >> x) + 1;
    *len = sectors * 512 - (*off & 511);
}

static int inflate_cluster(HvQcow2 *q, uint64_t entry, uint8_t *out) {
    uint64_t off, len;
    compressed_extent(q, entry, &off, &len);
    uint8_t *in = malloc(len);
    int rc = -1;
    z_stream z = {0};
    if (!in || read_at(q->fd, in, len, off) || inflateInit2(&z, -15) != Z_OK) goto done;
    z.next_in = in, z.avail_in = (uInt)len;
    z.next_out = out, z.avail_out = q->cs;
    inflate(&z, Z_FINISH);
    if (!z.avail_out) rc = 0;
    inflateEnd(&z);
done:
    free(in);
    return rc;
}

static int read_backing(HvQcow2 *q, uint64_t off, uint8_t *buf, uint64_t len) {
    uint64_t n = 0;
    if (off < q->backing_size) n = q->backing_size - off;
    if (n > len) n = len;
    memset(buf + n, 0, len - n);
    if (!n) return 0;
    if (q->backing) return hv_qcow2_read(q->backing, off, buf, n);
    return read_at(q->backing_fd, buf, n, off);
}

// Read bytes inside one guest cluster using its L2 entry
static int read_cluster(HvQcow2 *q, uint64_t e, uint64_t guest, uint8_t *buf, uint64_t len) {
    uint64_t in = guest & (q->cs - 1);
    if (e & F_COMPRESSED) {
        uint8_t *tmp = malloc(q->cs);
        if (!tmp || inflate_cluster(q, e, tmp)) { free(tmp); return -1; }
        memcpy(buf, tmp + in, len);
        free(tmp);
        return 0;
    }
    if (q->version >= 3 && (e & F_ZERO)) { memset(buf, 0, len); return 0; }
    if (e & OFFSET_MASK) return read_at(q->fd, buf, len, (e & OFFSET_MASK) + in);
    return read_backing(q, guest, buf, len);
}

// Drop the reference the old L2 entry held
static int release(HvQcow2 *q, uint64_t e) {
    if (e & F_COMPRESSED) {
        uint64_t off, len;
        compressed_extent(q, e, &off, &len);
        for (uint64_t c = off / q->cs; c <= (off + len - 1) / q->cs; c++)
            if (rc_dec(q, c)) return -1;
        return 0;
    }
    if (!(e & OFFSET_MASK)) return 0;
    return rc_dec(q, (e & OFFSET_MASK) / q->cs);
}

static int lookup(HvQcow2 *q, uint64_t guest, uint64_t *entry) {
    uint64_t per = q->cs / 8, gc = guest >> q->cluster_bits;
    uint64_t l2 = q->l1[gc / per] & OFFSET_MASK;
    *entry = 0;
    if (!l2) return 0;
    uint8_t *t = meta(q, l2);
    if (!t) return -1;
    *entry = get64(t + 8 * (gc % per));
    return 0;
}

// The L2 table of the active image, copied first if shared
static uint64_t writable_l2(HvQcow2 *q, uint64_t guest) {
    uint64_t i = (guest >> q->cluster_bits) / (q->cs / 8), e = q->l1[i];
    if (e & F_COPIED) return e & OFFSET_MASK;
    uint64_t l2 = alloc_cluster(q), old = e & OFFSET_MASK;
    if (!l2 || meta_new(q, l2, old)) return 0;
    uint8_t be[8];
    put64(be, l2 | F_COPIED);
    if (write_at(q->fd, be, 8, q->l1_off + 8 * i)) return 0;
    q->l1[i] = l2 | F_COPIED;
    if (old && rc_dec(q, old / q->cs)) return 0;
    return l2;
}

static int write_cluster(HvQcow2 *q, uint64_t guest, const uint8_t *buf, uint64_t len) {
    uint64_t in = guest & (q->cs - 1), e;
    uint64_t l2 = writable_l2(q, guest);
    if (!l2 || lookup(q, guest, &e)) return -1;
    int owned = (e & F_COPIED) && !(e & F_COMPRESSED) && (e & OFFSET_MASK);
    if (owned && (q->version < 3 || !(e & F_ZERO))) return write_at(q->fd, buf, len, (e & OFFSET_MASK) + in);

    // build the whole cluster, then switch the pointer to it
    uint8_t *full = malloc(q->cs);
    if (!full) return -1;
    int rc = -1;
    if (len < q->cs && read_cluster(q, e, guest - in, full, q->cs)) goto done;
    memcpy(full + in, buf, len);
    uint64_t host;
    if (owned) host = e & OFFSET_MASK;
    else host = alloc_cluster(q);
    if (!host || write_at(q->fd, full, q->cs, host)) goto done;
    uint64_t gc = guest >> q->cluster_bits;
    if (meta_put64(q, l2, (uint32_t)(gc % (q->cs / 8)), host | F_COPIED)) goto done;
    if (owned) rc = 0;
    else rc = release(q, e);
done:
    free(full);
    return rc;
}

static int io(HvQcow2 *q, uint64_t off, uint8_t *buf, uint64_t len, int write) {
    int rc = 0;
    pthread_mutex_lock(&q->mu);
    while (len && !rc) {
        uint64_t n = q->cs - (off & (q->cs - 1)), e;
        if (n > len) n = len;
        if (write) rc = write_cluster(q, off, buf, n);
        else if (lookup(q, off, &e) || read_cluster(q, e, off, buf, n)) rc = -1;
        off += n, buf += n, len -= n;
    }
    pthread_mutex_unlock(&q->mu);
    return rc;
}

int hv_qcow2_read(HvQcow2 *q, uint64_t off, void *buf, uint64_t len) { return io(q, off, buf, len, 0); }

int hv_qcow2_write(HvQcow2 *q, uint64_t off, const void *buf, uint64_t len) {
    if (q->readonly) return -1;
    return io(q, off, (uint8_t *)(uintptr_t)buf, len, 1);
}

uint64_t hv_qcow2_size(const HvQcow2 *q) { return q->size; }


static uint64_t *load_table(int fd, uint64_t off, uint64_t entries) {
    size_t bytes = entries * 8;
    if (!bytes) bytes = 8;
    uint64_t *t = malloc(bytes);
    if (!t || read_at(fd, t, entries * 8, off)) { free(t); return NULL; }
    for (uint64_t i = 0; i < entries; i++) t[i] = get64((uint8_t *)&t[i]);
    return t;
}

static int open_backing(HvQcow2 *q, const char *path, const char *name, int depth) {
    char full[4096];
    const char *slash = strrchr(path, '/');
    if (name[0] == '/' || !slash) snprintf(full, sizeof full, "%s", name);
    else snprintf(full, sizeof full, "%.*s/%s", (int)(slash - path), path, name);
    q->backing_fd = open(full, O_RDONLY);
    if (q->backing_fd < 0) {
        fprintf(stderr, "qcow2: cannot open backing file %s\n", full);
        return -1;
    }
    uint8_t magic[4];
    struct stat st;
    if (read_at(q->backing_fd, magic, 4, 0) || fstat(q->backing_fd, &st)) return -1;
    if (!memcmp(magic, HV_QCOW2_MAGIC, 4)) {
        q->backing = hv_qcow2_open(q->backing_fd, full, 1, depth + 1);
        if (!q->backing) return -1;
        q->backing_size = q->backing->size;
    } else {
        q->backing_size = (uint64_t)st.st_size;
    }
    return 0;
}

HvQcow2 *hv_qcow2_open(int fd, const char *path, int readonly, int depth) {
    HvQcow2 *q = calloc(1, sizeof *q);
    if (!q) return NULL;
    q->fd = fd;
    q->backing_fd = -1;
    q->readonly = readonly;
    pthread_mutex_init(&q->mu, NULL);

    uint8_t h[112] = {0};
    struct stat st;
    if (depth > MAX_DEPTH) BAD("backing chain too long");
    if (read_at(fd, h, sizeof h, 0) || fstat(fd, &st) || memcmp(h, HV_QCOW2_MAGIC, 4)) BAD("cannot read header");
    q->version = (int)get32(h + 4);
    q->cluster_bits = get32(h + 20);
    q->size = get64(h + 24);
    q->l1_size = get32(h + 36);
    q->l1_off = get64(h + 40);
    q->rt_off = get64(h + 48);
    q->rt_clusters = get32(h + 56);
    q->refcount_order = 4;
    if (q->version != 2 && q->version != 3) BAD("unsupported version %d", q->version);
    if (q->cluster_bits < 9 || q->cluster_bits > 21) BAD("bad cluster size");
    q->cs = 1u << q->cluster_bits;
    if (get32(h + 32)) BAD("encrypted images are not supported");

    if (q->version == 3) {
        uint64_t incompatible = get64(h + 72), autoclear = get64(h + 88);
        q->refcount_order = get32(h + 96);
        if (incompatible & ~0xbull) BAD("unsupported feature (extended L2 or data file)");
        if ((incompatible & 8) && get32(h + 100) > 104 && h[104]) BAD("zstd compression is not supported");
        if (!readonly && (incompatible & 3)) BAD("image is dirty or corrupt, run: qemu-img check -r all");
        if (!readonly && autoclear) {
            uint8_t zero[8] = {0};
            if (write_at(fd, zero, 8, 88)) BAD("cannot update header");
        }
    }
    if (q->refcount_order > 6) BAD("bad refcount width");

    uint64_t per_l1 = (uint64_t)q->cs * (q->cs / 8);
    if (q->size > (1ull << 50) || q->l1_size < (q->size + per_l1 - 1) / per_l1) BAD("bad L1 table size");
    if (q->l1_size > MAX_TABLE_BYTES / 8 || !q->rt_clusters || q->rt_clusters > MAX_TABLE_BYTES / q->cs)
        BAD("tables too large");
    q->l1 = load_table(fd, q->l1_off, q->l1_size);
    q->rt = load_table(fd, q->rt_off, (uint64_t)q->rt_clusters * q->cs / 8);
    if (!q->l1 || !q->rt) BAD("cannot read tables");
    q->next = ((uint64_t)st.st_size + q->cs - 1) / q->cs;

    uint64_t name_off = get64(h + 8);
    uint32_t name_len = get32(h + 16);
    if (name_off) {
        char name[1024];
        if (name_len >= sizeof name || read_at(fd, name, name_len, name_off)) BAD("bad backing file name");
        name[name_len] = 0;
        if (open_backing(q, path, name, depth)) goto fail;
    }
    return q;
fail:
    hv_qcow2_close(q);
    return NULL;
}

void hv_qcow2_close(HvQcow2 *q) {
    if (!q) return;
    hv_qcow2_close(q->backing);
    if (q->backing_fd >= 0) close(q->backing_fd);
    for (int i = 0; i < CACHE_SLOTS; i++) free(q->cache[i].data);
    free(q->l1);
    free(q->rt);
    pthread_mutex_destroy(&q->mu);
    free(q);
}
