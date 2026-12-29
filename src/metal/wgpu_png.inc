// Portable PNG encoder and decoder using standard zlib (-lz).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static void pngPutBE32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)(v);
}

static uint32_t pngGetBE32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int pngWriteChunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len) {
    uint8_t hdr[8];
    pngPutBE32(hdr, len);
    memcpy(hdr + 4, type, 4);
    uint32_t crc = (uint32_t)crc32(0L, Z_NULL, 0);
    crc = (uint32_t)crc32(crc, (const Bytef *)type, 4);
    if (len) crc = (uint32_t)crc32(crc, (const Bytef *)data, len);
    uint8_t tail[4];
    pngPutBE32(tail, crc);
    if (fwrite(hdr, 1, 8, f) != 8) return 1;
    if (len && fwrite(data, 1, len, f) != len) return 1;
    if (fwrite(tail, 1, 4, f) != 4) return 1;
    return 0;
}

// Write an RGBA8 image (width * height * 4) to path.
static int g2_write_png_rgba(const char *path, uint32_t w, uint32_t h, const uint8_t *rgba) {
    size_t rowBytes = (size_t)w * 4 + 1;
    size_t rawLen = rowBytes * h;
    uint8_t *raw = (uint8_t *)malloc(rawLen);
    if (!raw) return 1;
    for (uint32_t y = 0; y < h; ++y) {
        raw[y * rowBytes] = 0; // filter None
        memcpy(raw + y * rowBytes + 1, rgba + (size_t)y * w * 4, (size_t)w * 4);
    }
    uLongf compCap = compressBound((uLong)rawLen);
    uint8_t *comp = (uint8_t *)malloc((size_t)compCap);
    if (!comp) { free(raw); return 1; }
    int zrc = compress2(comp, &compCap, raw, (uLong)rawLen, 6);
    free(raw);
    if (zrc != Z_OK) { free(comp); return 1; }
    FILE *f = fopen(path, "wb");
    if (!f) { free(comp); return 1; }
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    int err = (fwrite(sig, 1, 8, f) != 8);
    uint8_t ihdr[13];
    pngPutBE32(ihdr + 0, w);
    pngPutBE32(ihdr + 4, h);
    ihdr[8] = 8; // bit depth
    ihdr[9] = 6; // RGBA
    ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    if (!err) err = pngWriteChunk(f, "IHDR", ihdr, 13);
    if (!err) err = pngWriteChunk(f, "IDAT", comp, (uint32_t)compCap);
    if (!err) err = pngWriteChunk(f, "IEND", NULL, 0);
    fclose(f);
    free(comp);
    return err;
}

static uint8_t pngPaeth(uint8_t a, uint8_t b, uint8_t c) {
    int p = (int)a + (int)b - (int)c;
    int pa = abs(p - (int)a), pb = abs(p - (int)b), pc = abs(p - (int)c);
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

// Decode a standard 8-bit non-interlaced PNG to premultiplied RGBA8.
static uint8_t *g2_load_png_premul_rgba(const char *path, uint32_t *outW, uint32_t *outH) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsz < 33 || fsz > 64 * 1024 * 1024) { fclose(f); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)fsz);
    if (!buf || fread(buf, 1, (size_t)fsz, f) != (size_t)fsz) { free(buf); fclose(f); return NULL; }
    fclose(f);
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (memcmp(buf, sig, 8) != 0) { free(buf); return NULL; }
    uint32_t w = 0, h = 0;
    uint8_t depth = 0, ctype = 0, interlace = 0;
    uint8_t pal[768] = {0};
    uint8_t trns[256];
    memset(trns, 255, sizeof(trns));
    size_t palCount = 0;
    uint8_t *idat = NULL;
    size_t idatLen = 0, idatCap = 0;
    size_t pos = 8;
    while (pos + 12 <= (size_t)fsz) {
        uint32_t len = pngGetBE32(buf + pos);
        const char *type = (const char *)(buf + pos + 4);
        pos += 8;
        if (pos + len + 4 > (size_t)fsz) break;
        if (memcmp(type, "IHDR", 4) == 0 && len >= 13) {
            w = pngGetBE32(buf + pos);
            h = pngGetBE32(buf + pos + 4);
            depth = buf[pos + 8];
            ctype = buf[pos + 9];
            interlace = buf[pos + 12];
        } else if (memcmp(type, "PLTE", 4) == 0 && len <= 768) {
            memcpy(pal, buf + pos, len);
            palCount = len / 3;
        } else if (memcmp(type, "tRNS", 4) == 0 && len <= 256) {
            memcpy(trns, buf + pos, len);
        } else if (memcmp(type, "IDAT", 4) == 0) {
            if (idatLen + len > idatCap) {
                size_t nc = (idatCap ? idatCap * 2 : 65536);
                while (nc < idatLen + len) nc *= 2;
                uint8_t *p = (uint8_t *)realloc(idat, nc);
                if (!p) { free(idat); free(buf); return NULL; }
                idat = p; idatCap = nc;
            }
            memcpy(idat + idatLen, buf + pos, len);
            idatLen += len;
        } else if (memcmp(type, "IEND", 4) == 0) {
            break;
        }
        pos += len + 4;
    }
    free(buf);
    if (!w || !h || w > 8192 || h > 8192 || depth != 8 || interlace != 0 || !idat) {
        free(idat); return NULL;
    }
    uint32_t bpp = 0;
    if (ctype == 0) bpp = 1;
    else if (ctype == 2) bpp = 3;
    else if (ctype == 3) bpp = 1;
    else if (ctype == 4) bpp = 2;
    else if (ctype == 6) bpp = 4;
    else { free(idat); return NULL; }
    size_t stride = (size_t)w * bpp;
    size_t rawLen = (stride + 1) * h;
    uint8_t *raw = (uint8_t *)malloc(rawLen);
    if (!raw) { free(idat); return NULL; }
    uLongf destLen = (uLongf)rawLen;
    int zrc = uncompress(raw, &destLen, idat, (uLong)idatLen);
    free(idat);
    if (zrc != Z_OK || destLen != rawLen) { free(raw); return NULL; }
    uint8_t *prev = (uint8_t *)calloc(stride, 1);
    uint8_t *cur = (uint8_t *)malloc(stride);
    uint8_t *rgba = (uint8_t *)malloc((size_t)w * h * 4);
    if (!prev || !cur || !rgba) { free(prev); free(cur); free(rgba); free(raw); return NULL; }
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t *row = raw + y * (stride + 1);
        uint8_t flt = row[0];
        const uint8_t *in = row + 1;
        for (size_t i = 0; i < stride; ++i) {
            uint8_t a = i >= bpp ? cur[i - bpp] : 0;
            uint8_t b = prev[i];
            uint8_t c = i >= bpp ? prev[i - bpp] : 0;
            uint8_t v = in[i];
            if (flt == 1) v = (uint8_t)(v + a);
            else if (flt == 2) v = (uint8_t)(v + b);
            else if (flt == 3) v = (uint8_t)(v + (((int)a + (int)b) >> 1));
            else if (flt == 4) v = (uint8_t)(v + pngPaeth(a, b, c));
            cur[i] = v;
        }
        uint8_t *dst = rgba + (size_t)y * w * 4;
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t r = 0, g = 0, b = 0, a = 255;
            if (ctype == 0) { r = g = b = cur[x]; }
            else if (ctype == 2) { r = cur[3*x]; g = cur[3*x+1]; b = cur[3*x+2]; }
            else if (ctype == 3) {
                uint8_t idx = cur[x];
                if (idx < palCount) { r = pal[3*idx]; g = pal[3*idx+1]; b = pal[3*idx+2]; a = trns[idx]; }
            } else if (ctype == 4) { r = g = b = cur[2*x]; a = cur[2*x+1]; }
            else if (ctype == 6) { r = cur[4*x]; g = cur[4*x+1]; b = cur[4*x+2]; a = cur[4*x+3]; }
            // Premultiply alpha to match g2_texture contract.
            dst[4*x+0] = (uint8_t)(((uint32_t)r * a + 127) / 255);
            dst[4*x+1] = (uint8_t)(((uint32_t)g * a + 127) / 255);
            dst[4*x+2] = (uint8_t)(((uint32_t)b * a + 127) / 255);
            dst[4*x+3] = a;
        }
        memcpy(prev, cur, stride);
    }
    free(prev); free(cur); free(raw);
    *outW = w; *outH = h;
    return rgba;
}
