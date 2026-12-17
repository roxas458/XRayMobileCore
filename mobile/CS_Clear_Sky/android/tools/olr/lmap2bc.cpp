// lmap2bc: converts uncompressed A8R8G8B8 DDS lightmaps (Oblivion Lost Remake ships 4096x4096 RGBA8 pages,
// 64 MB each) to DXT1 (opaque pages) or DXT5 (pages that use alpha). Same formats the original game's
// lightmaps use. Single mip level, same size.
//
//   lmap2bc <in.dds> <out.dds>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

struct Rgb
{
    float r, g, b;
};

static uint16_t to565(float r, float g, float b)
{
    auto q = [](float v, int bits) {
        const int m = (1 << bits) - 1;
        int x = int(std::lround(v / 255.f * m));
        return std::min(m, std::max(0, x));
    };
    return uint16_t((q(r, 5) << 11) | (q(g, 6) << 5) | q(b, 5));
}

static Rgb from565(uint16_t c)
{
    const int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    return {r * 255.f / 31.f, g * 255.f / 63.f, b * 255.f / 31.f};
}

static void encode_color(const uint8_t px[16][4], uint8_t out[8])
{
    // principal axis of the block colours
    Rgb mean{0, 0, 0};
    for (int i = 0; i < 16; i++)
    {
        mean.r += px[i][2];
        mean.g += px[i][1];
        mean.b += px[i][0];
    }
    mean.r /= 16;
    mean.g /= 16;
    mean.b /= 16;
    float cxx = 0, cxy = 0, cxz = 0, cyy = 0, cyz = 0, czz = 0;
    for (int i = 0; i < 16; i++)
    {
        const float r = px[i][2] - mean.r, g = px[i][1] - mean.g, b = px[i][0] - mean.b;
        cxx += r * r;
        cxy += r * g;
        cxz += r * b;
        cyy += g * g;
        cyz += g * b;
        czz += b * b;
    }
    float ax = 0.577f, ay = 0.577f, az = 0.577f;
    for (int it = 0; it < 6; it++)
    {
        const float nx = cxx * ax + cxy * ay + cxz * az;
        const float ny = cxy * ax + cyy * ay + cyz * az;
        const float nz = cxz * ax + cyz * ay + czz * az;
        const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (len < 1e-6f)
            break;
        ax = nx / len;
        ay = ny / len;
        az = nz / len;
    }
    float tmin = 1e30f, tmax = -1e30f;
    for (int i = 0; i < 16; i++)
    {
        const float t = (px[i][2] - mean.r) * ax + (px[i][1] - mean.g) * ay + (px[i][0] - mean.b) * az;
        tmin = std::min(tmin, t);
        tmax = std::max(tmax, t);
    }
    auto clampc = [](float v) { return std::min(255.f, std::max(0.f, v)); };
    Rgb p0{clampc(mean.r + ax * tmax), clampc(mean.g + ay * tmax), clampc(mean.b + az * tmax)};
    Rgb p1{clampc(mean.r + ax * tmin), clampc(mean.g + ay * tmin), clampc(mean.b + az * tmin)};
    uint16_t c0 = to565(p0.r, p0.g, p0.b), c1 = to565(p1.r, p1.g, p1.b);

    auto assign = [&](uint16_t e0, uint16_t e1, uint32_t& idx) {
        const Rgb a = from565(e0), b = from565(e1);
        const Rgb pal[4] = {a, b, {(2 * a.r + b.r) / 3, (2 * a.g + b.g) / 3, (2 * a.b + b.b) / 3},
            {(a.r + 2 * b.r) / 3, (a.g + 2 * b.g) / 3, (a.b + 2 * b.b) / 3}};
        float err = 0;
        idx = 0;
        for (int i = 0; i < 16; i++)
        {
            int best = 0;
            float bd = 1e30f;
            for (int k = 0; k < 4; k++)
            {
                const float dr = px[i][2] - pal[k].r, dg = px[i][1] - pal[k].g, db = px[i][0] - pal[k].b;
                const float d = dr * dr * 0.3f + dg * dg * 0.59f + db * db * 0.11f;
                if (d < bd)
                {
                    bd = d;
                    best = k;
                }
            }
            err += bd;
            idx |= uint32_t(best) << (2 * i);
        }
        return err;
    };

    uint32_t idx = 0;
    if (c0 == c1)
    {
        // flat block: widen by one step so the 4-colour mode (c0 > c1) is kept
        if (c1 > 0)
            c1--;
        else
            c0++;
    }
    if (c0 < c1)
        std::swap(c0, c1);
    assign(c0, c1, idx);

    // least-squares refinement of the endpoints for the chosen indices (two passes)
    for (int pass = 0; pass < 2; pass++)
    {
        float aa = 0, bb = 0, ab = 0;
        Rgb ra{0, 0, 0}, rb{0, 0, 0};
        const float w[4] = {1.f, 0.f, 2.f / 3.f, 1.f / 3.f};
        for (int i = 0; i < 16; i++)
        {
            const float a = w[(idx >> (2 * i)) & 3], b = 1.f - a;
            aa += a * a;
            bb += b * b;
            ab += a * b;
            ra.r += a * px[i][2];
            ra.g += a * px[i][1];
            ra.b += a * px[i][0];
            rb.r += b * px[i][2];
            rb.g += b * px[i][1];
            rb.b += b * px[i][0];
        }
        const float det = aa * bb - ab * ab;
        if (std::fabs(det) < 1e-4f)
            break;
        const float f = 1.f / det;
        Rgb n0{clampc((ra.r * bb - rb.r * ab) * f), clampc((ra.g * bb - rb.g * ab) * f),
            clampc((ra.b * bb - rb.b * ab) * f)};
        Rgb n1{clampc((rb.r * aa - ra.r * ab) * f), clampc((rb.g * aa - ra.g * ab) * f),
            clampc((rb.b * aa - ra.b * ab) * f)};
        uint16_t e0 = to565(n0.r, n0.g, n0.b), e1 = to565(n1.r, n1.g, n1.b);
        if (e0 == e1)
            break;
        if (e0 < e1)
            std::swap(e0, e1);
        uint32_t nidx;
        const float errNew = assign(e0, e1, nidx);
        uint32_t oidx;
        const float errOld = assign(c0, c1, oidx);
        if (errNew < errOld)
        {
            c0 = e0;
            c1 = e1;
            idx = nidx;
        }
        else
            break;
    }
    memcpy(out, &c0, 2);
    memcpy(out + 2, &c1, 2);
    memcpy(out + 4, &idx, 4);
}

static void encode_alpha(const uint8_t px[16][4], uint8_t out[8])
{
    int amin = 255, amax = 0;
    for (int i = 0; i < 16; i++)
    {
        amin = std::min<int>(amin, px[i][3]);
        amax = std::max<int>(amax, px[i][3]);
    }
    int a0 = amax, a1 = amin; // a0 > a1: 8 interpolated values
    if (a0 == a1)
    {
        if (a1 > 0)
            a1--;
        else
            a0++;
    }
    float pal[8];
    pal[0] = float(a0);
    pal[1] = float(a1);
    for (int k = 1; k <= 6; k++)
        pal[1 + k] = ((7 - k) * a0 + k * a1) / 7.f;
    uint64_t bits = 0;
    for (int i = 0; i < 16; i++)
    {
        int best = 0;
        float bd = 1e30f;
        for (int k = 0; k < 8; k++)
        {
            const float d = std::fabs(px[i][3] - pal[k]);
            if (d < bd)
            {
                bd = d;
                best = k;
            }
        }
        bits |= uint64_t(best) << (3 * i);
    }
    out[0] = uint8_t(a0);
    out[1] = uint8_t(a1);
    for (int i = 0; i < 6; i++)
        out[2 + i] = uint8_t((bits >> (8 * i)) & 0xff);
}

int main(int argc, char** argv)
{
    if (argc < 3)
        return 2;
    FILE* f = fopen(argv[1], "rb");
    if (!f)
        return 3;
    uint8_t hdr[128];
    if (fread(hdr, 1, 128, f) != 128 || memcmp(hdr, "DDS ", 4) != 0)
        return 4;
    uint32_t h, w, flags_pf, bpp, rm, gm, bm, am;
    memcpy(&h, hdr + 12, 4);
    memcpy(&w, hdr + 16, 4);
    memcpy(&flags_pf, hdr + 80, 4);
    memcpy(&bpp, hdr + 88, 4);
    memcpy(&rm, hdr + 92, 4);
    memcpy(&gm, hdr + 96, 4);
    memcpy(&bm, hdr + 100, 4);
    memcpy(&am, hdr + 104, 4);
    if (bpp != 32 || rm != 0x00ff0000 || gm != 0x0000ff00 || bm != 0x000000ff || (w & 3) || (h & 3))
    {
        fprintf(stderr, "unsupported format %s\n", argv[1]);
        return 5;
    }
    std::vector<uint8_t> src(size_t(w) * h * 4);
    if (fread(src.data(), 1, src.size(), f) != src.size())
        return 6;
    fclose(f);

    bool alpha_used = false;
    for (size_t i = 3; i < src.size(); i += 4)
        if (src[i] != 255)
        {
            alpha_used = true;
            break;
        }

    const size_t bw = w / 4, bh = h / 4, bsz = alpha_used ? 16 : 8;
    std::vector<uint8_t> dst(bw * bh * bsz);
    for (size_t by = 0; by < bh; by++)
        for (size_t bx = 0; bx < bw; bx++)
        {
            uint8_t px[16][4];
            for (int y = 0; y < 4; y++)
                for (int x = 0; x < 4; x++)
                    memcpy(px[y * 4 + x], &src[((by * 4 + y) * w + bx * 4 + x) * 4], 4);
            uint8_t* o = &dst[(by * bw + bx) * bsz];
            if (alpha_used)
            {
                encode_alpha(px, o);
                encode_color(px, o + 8);
            }
            else
                encode_color(px, o);
        }

    uint8_t out[128];
    memcpy(out, hdr, 128);
    const uint32_t flags = 0x1 | 0x2 | 0x4 | 0x1000 | 0x80000; // caps height width pixelformat linearsize
    memcpy(out + 8, &flags, 4);
    const uint32_t linear = uint32_t(dst.size());
    memcpy(out + 20, &linear, 4);
    const uint32_t mips = 1;
    memcpy(out + 28, &mips, 4);
    const uint32_t pff = 4; // FOURCC
    memcpy(out + 80, &pff, 4);
    memcpy(out + 84, alpha_used ? "DXT5" : "DXT1", 4);
    memset(out + 88, 0, 20);
    const uint32_t caps = 0x1000;
    memcpy(out + 108, &caps, 4);
    memset(out + 112, 0, 16);
    FILE* g = fopen(argv[2], "wb");
    if (!g)
        return 7;
    fwrite(out, 1, 128, g);
    fwrite(dst.data(), 1, dst.size(), g);
    fclose(g);
    printf("%s %s %zu -> %zu\n", argv[1], alpha_used ? "DXT5" : "DXT1", src.size(), dst.size());
    return 0;
}
