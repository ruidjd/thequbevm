// License GPL, see COPYING
#include "usb_msc.h"

#include <string.h>

#define CBW_SIZE 31
#define CSW_SIZE 13

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint64_t be64(const uint8_t *p) { return (uint64_t)be32(p) << 32 | be32(p + 4); }
static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static void put_be16(uint8_t *p, uint16_t v) { p[0] = v >> 8, p[1] = (uint8_t)v; }
static void put_be32(uint8_t *p, uint32_t v) { put_be16(p, v >> 16); put_be16(p + 2, (uint16_t)v); }

static uint32_t sector_size(const HvUsbMsc *s) {
    if (s->cdrom) return 2048;
    return 512;
}
static uint8_t device_type(const HvUsbMsc *s) {
    if (s->cdrom) return 5;
    return 0;
}
static uint64_t sectors(const HvUsbMsc *s) { return s->disk->size / sector_size(s); }

void hv_usb_msc_reset(HvUsbMsc *s) {
    s->state = HV_MSC_CBW;
    s->left = 0;
    s->sense_key = s->asc = s->ascq = 0;
}

static void fail_cmd(HvUsbMsc *s, uint8_t key, uint8_t asc) {
    s->status = 1;
    s->left = 0;
    s->sense_key = key;
    s->asc = asc;
    s->ascq = 0;
}

// Send the reply buffer, cut to the length the host allows
static void reply(HvUsbMsc *s, uint32_t len, uint32_t alloc) {
    if (len < alloc) s->left = len;
    else s->left = alloc;
}

static void pad(uint8_t *dst, size_t n, const char *str) {
    size_t l = strlen(str);
    memset(dst, ' ', n);
    if (l > n) l = n;
    memcpy(dst, str, l);
}

static void inquiry(HvUsbMsc *s, const uint8_t *c) {
    uint8_t *r = s->reply;
    uint32_t alloc = be16(c + 3);
    if (c[1] & 1) { // vital product data
        r[0] = device_type(s);
        r[1] = c[2];
        if (c[2] == 0x00) {
            r[3] = 2;
            r[4] = 0x00, r[5] = 0x80;
            reply(s, 6, alloc);
        } else if (c[2] == 0x80) {
            r[3] = 8;
            if (s->cdrom) memcpy(r + 4, "QUBECD01", 8);
            else memcpy(r + 4, "QUBEHD01", 8);
            reply(s, 12, alloc);
        } else {
            fail_cmd(s, 5, 0x24);
        }
        return;
    }
    r[0] = device_type(s);
    if (s->cdrom) r[1] = 0x80; // removable medium
    r[2] = 5;                   // SPC 3
    r[3] = 2;
    r[4] = 31;
    pad(r + 8, 8, "QubeVM");
    if (s->cdrom) pad(r + 16, 16, "USB CD-ROM");
    else pad(r + 16, 16, "USB DISK");
    pad(r + 32, 4, "1.0");
    reply(s, 36, alloc);
}

static void mode_sense(HvUsbMsc *s, int ten, uint32_t alloc) {
    uint8_t wp = 0;
    if (s->disk->readonly || s->cdrom) wp = 0x80;
    if (ten) {
        put_be16(s->reply, 6);
        s->reply[3] = wp;
        reply(s, 8, alloc);
    } else {
        s->reply[0] = 3;
        s->reply[2] = wp;
        reply(s, 4, alloc);
    }
}

// Table of contents of a single data track
static void read_toc(HvUsbMsc *s, const uint8_t *c) {
    uint8_t *r = s->reply;
    int format = c[2] & 0x0f;
    uint32_t alloc = be16(c + 7), total = (uint32_t)sectors(s);
    if (format == 1) { // session info
        put_be16(r, 10);
        r[2] = r[3] = 1;
        r[5] = 0x14, r[6] = 1;
        if (c[1] & 2) r[10] = 2;
        reply(s, 12, alloc);
        return;
    }
    if (format != 0 || (c[6] > 1 && c[6] != 0xaa)) {
        fail_cmd(s, 5, 0x24);
        return;
    }
    uint32_t n = 4;
    r[2] = r[3] = 1;
    for (int t = 0; t < 2; t++) {
        uint8_t track = 1;
        if (t) track = 0xaa;
        if (c[6] == 0xaa && !t) continue;
        uint32_t lba = 0;
        if (t) lba = total;
        r[n + 1] = 0x14;
        r[n + 2] = track;
        if (c[1] & 2) {
            uint32_t f = lba + 150;
            r[n + 5] = (uint8_t)(f / 75 / 60);
            r[n + 6] = (uint8_t)(f / 75 % 60);
            r[n + 7] = (uint8_t)(f % 75);
        } else {
            put_be32(r + n + 4, lba);
        }
        n += 8;
    }
    put_be16(r, (uint16_t)(n - 2));
    reply(s, n, alloc);
}

static void rw(HvUsbMsc *s, uint64_t lba, uint32_t count, int write) {
    if (write && (s->disk->readonly || s->cdrom)) {
        fail_cmd(s, 7, 0x27); // write protected
        return;
    }
    if (lba > sectors(s) || count > sectors(s) - lba) {
        fail_cmd(s, 5, 0x21); // LBA out of range
        return;
    }
    s->from_disk = 1;
    s->disk_off = lba * sector_size(s);
    s->left = (uint64_t)count * sector_size(s);
}

static void command(HvUsbMsc *s, const uint8_t *c) {
    uint8_t *r = s->reply;
    memset(r, 0, sizeof s->reply);
    s->from_disk = 0;
    s->reply_off = 0;
    s->left = 0;
    s->status = 0;

    if (c[0] != 0x03) s->sense_key = s->asc = s->ascq = 0;

    switch (c[0]) {
    case 0x00: // TEST UNIT READY
    case 0x1b: // START STOP UNIT
    case 0x1e: // PREVENT ALLOW MEDIUM REMOVAL
    case 0x2f: // VERIFY(10)
        break;
    case 0x03: // REQUEST SENSE
        r[0] = 0x70;
        r[2] = s->sense_key;
        r[7] = 10;
        r[12] = s->asc;
        r[13] = s->ascq;
        reply(s, 18, c[4]);
        s->sense_key = s->asc = s->ascq = 0;
        break;
    case 0x12: inquiry(s, c); break;
    case 0x1a: mode_sense(s, 0, c[4]); break;
    case 0x5a: mode_sense(s, 1, be16(c + 7)); break;
    case 0x23: // READ FORMAT CAPACITIES
        r[3] = 8;
        put_be32(r + 4, (uint32_t)sectors(s));
        put_be32(r + 8, 0x02000000u | sector_size(s));
        reply(s, 12, be16(c + 7));
        break;
    case 0x25: { // READ CAPACITY(10)
        uint64_t last = sectors(s) - 1;
        if (last > 0xffffffffu) put_be32(r, 0xffffffffu);
        else put_be32(r, (uint32_t)last);
        put_be32(r + 4, sector_size(s));
        reply(s, 8, 8);
        break;
    }
    case 0x9e: // READ CAPACITY(16)
        if ((c[1] & 0x1f) != 0x10) { fail_cmd(s, 5, 0x20); break; }
        put_be32(r, (uint32_t)((sectors(s) - 1) >> 32));
        put_be32(r + 4, (uint32_t)(sectors(s) - 1));
        put_be32(r + 8, sector_size(s));
        reply(s, 32, be32(c + 10));
        break;
    case 0x28: rw(s, be32(c + 2), be16(c + 7), 0); break;
    case 0x2a: rw(s, be32(c + 2), be16(c + 7), 1); break;
    case 0xa8: rw(s, be32(c + 2), be32(c + 6), 0); break;
    case 0xaa: rw(s, be32(c + 2), be32(c + 6), 1); break;
    case 0x88: rw(s, be64(c + 2), be32(c + 10), 0); break;
    case 0x8a: rw(s, be64(c + 2), be32(c + 10), 1); break;
    case 0x35: // SYNCHRONIZE CACHE
        if (hv_disk_flush(s->disk) != 0) fail_cmd(s, 3, 0x0c);
        break;
    case 0x43:
        if (s->cdrom) read_toc(s, c);
        else fail_cmd(s, 5, 0x20);
        break;
    case 0x46: // GET CONFIGURATION, current profile CDROM
        if (!s->cdrom) { fail_cmd(s, 5, 0x20); break; }
        put_be32(r, 12);
        put_be16(r + 6, 0x0008);
        r[10] = 0x03, r[11] = 4; // profile list feature
        put_be16(r + 12, 0x0008);
        r[14] = 1;
        reply(s, 16, be16(c + 7));
        break;
    case 0x4a: // GET EVENT STATUS NOTIFICATION, polled, media present
        if (!s->cdrom || !(c[1] & 1)) { fail_cmd(s, 5, 0x24); break; }
        put_be16(r, 6);
        r[2] = 4;    // media class
        r[3] = 0x10; // supported classes
        r[5] = 0x02; // media present
        reply(s, 8, be16(c + 7));
        break;
    default:
        fail_cmd(s, 5, 0x20); // invalid command
        break;
    }
}

int hv_usb_msc_out(HvUsbMsc *s, const uint8_t *buf, uint32_t len) {
    if (s->state == HV_MSC_CBW) {
        if (len != CBW_SIZE || memcmp(buf, "USBC", 4)) return (int)len; // ignore junk
        uint8_t cdb[16] = {0};
        memcpy(&s->tag, buf + 4, 4);
        memcpy(&s->host_len, buf + 8, 4);
        s->residue = s->host_len;
        size_t cdb_len = buf[14] & 0x1f;
        if (cdb_len > 16) cdb_len = 16;
        memcpy(cdb, buf + 15, cdb_len);
        command(s, cdb);
        if (!s->host_len) s->state = HV_MSC_CSW;
        else if (buf[12] & 0x80) s->state = HV_MSC_DATA_IN;
        else s->state = HV_MSC_DATA_OUT;
        return (int)len;
    }
    if (s->state != HV_MSC_DATA_OUT) return -1;
    uint32_t n = len;
    if (n > s->host_len) n = s->host_len;
    uint32_t w = n;
    if (w > s->left) w = (uint32_t)s->left;
    if (w && s->from_disk) {
        if (hv_disk_write(s->disk, s->disk_off, buf, w) != 0) {
            fail_cmd(s, 3, 0x0c);
        } else {
            s->disk_off += w;
            s->left -= w;
            s->residue -= w;
        }
    }
    s->host_len -= n; // data of a failed command is taken and dropped
    if (!s->host_len) s->state = HV_MSC_CSW;
    return (int)n;
}

int hv_usb_msc_in(HvUsbMsc *s, uint8_t *buf, uint32_t max) {
    if (s->state == HV_MSC_DATA_IN) {
        uint32_t n = max;
        if (n > s->host_len) n = s->host_len;
        if (n > s->left) n = (uint32_t)s->left;
        if (n && s->from_disk) {
            if (hv_disk_read(s->disk, s->disk_off, buf, n) != 0) {
                fail_cmd(s, 3, 0x11);
                n = 0;
            }
            s->disk_off += n;
        } else if (n) {
            memcpy(buf, s->reply + s->reply_off, n);
            s->reply_off += n;
        }
        if (s->left) s->left -= n;
        s->host_len -= n;
        s->residue -= n;
        // a short or empty packet ends the data stage
        if (!s->host_len || !s->left) s->state = HV_MSC_CSW;
        return (int)n;
    }
    if (s->state != HV_MSC_CSW || max < CSW_SIZE) return -1;
    memcpy(buf, "USBS", 4);
    memcpy(buf + 4, &s->tag, 4);
    memcpy(buf + 8, &s->residue, 4);
    buf[12] = s->status;
    s->state = HV_MSC_CBW;
    return CSW_SIZE;
}
