// Перепаковщик архивов X-Ray (.db): текстуры BC (DXT1/3/5) -> ASTC 4x4 без потерь (те же правила, что у движка при
// загрузке на Mali: bc_astc::level_to_astc), остальное -- байт в байт. Результат -- новый .db без шифра, с
// несжатым оглавлением. Файл остаётся .dds, внутри -- KTX (gli::load разбирает оба формата).
// Сборка: build_astc.sh. Использование: xrdb_astc <вход.db> <выход.db> [потоков] [--stats-only]
#include "stdafx.h"
#include <string>
#include <vector>
#include <atomic>
#include <thread>
#include <mutex>
#include <map>
#include <chrono>

#include "LzHuf.cpp"
#include "trivial_encryptor.h"
extern "C" {
#include "minilzo.h"
}
#include <gli/gli.hpp>
#include "../../../src/Layers/xrRenderVK/vkBcAstc.h"

struct Ent
{
    std::string name; // с обратными косыми, как в оглавлении
    u32 real{}, compr{}, crc{}, ptr{};
    // результат
    bool changed{};
    std::vector<u8> data; // новое содержимое (сырое), если changed
    u32 newReal{}, newCompr{}, newPtr{};
    bool newCompressed{};
};

static std::vector<u8> readAll(FILE* f, long long off, size_t n)
{
    std::vector<u8> v(n);
    fseek(f, (long)off, SEEK_SET);
    if (fread(v.data(), 1, n, f) != n)
        v.clear();
    return v;
}

static std::string lower(std::string s)
{
    for (auto& c : s)
        c = (char)tolower((unsigned char)c);
    return s;
}

// Только то, что движок и так перекладывает в ASTC без потерь. Возвращает true и новое содержимое файла.
static bool convert_dds(const std::string& name, const std::vector<u8>& dds, std::vector<u8>& out, std::string& why)
{
    const std::string ln = lower(name);
    // Частицы: движок для них отдельно трактует BC1 (чёрная точка с альфой) -- остаются как есть.
    if (ln.find("\\pfx\\") != std::string::npos || ln.find("\\fx\\") != std::string::npos)
    {
        why = "pfx";
        return false;
    }
    gli::texture tex = gli::load((const char*)dds.data(), dds.size());
    if (tex.empty())
    {
        why = "не разобран";
        return false;
    }
    if (tex.target() != gli::TARGET_2D || tex.layers() != 1 || tex.faces() != 1)
    {
        why = "не 2D";
        return false;
    }
    int kind = 0;
    switch (tex.format())
    {
    case gli::FORMAT_RGB_DXT1_UNORM_BLOCK8: kind = 6; break;
    case gli::FORMAT_RGBA_DXT1_UNORM_BLOCK8: kind = 1; break;
    case gli::FORMAT_RGBA_DXT3_UNORM_BLOCK16: kind = 2; break;
    case gli::FORMAT_RGBA_DXT5_UNORM_BLOCK16: kind = 3; break;
    default: why = "формат"; return false;
    }
    // Порог BC3 -- как в движке: только карты нормалей/высот.
    bc_astc::bc3_threshold = ln.find("_bump") != std::string::npos ? 24 : 0;
    gli::texture res(gli::TARGET_2D, gli::FORMAT_RGBA_ASTC_4X4_UNORM_BLOCK16, tex.extent(0), 1, 1, tex.levels());
    for (size_t level = 0; level < tex.levels(); ++level)
    {
        const auto le = tex.extent(level);
        const u32 lw = (u32)std::max(le.x, 1), lh = (u32)std::max(le.y, 1);
        std::vector<u8> lv(size_t((lw + 3) / 4) * ((lh + 3) / 4) * 16);
        if (res.size(level) != lv.size())
        {
            why = "размер уровня";
            return false;
        }
        if (!bc_astc::level_to_astc((u8)kind, lw, lh, tex.data(0, 0, level), tex.size(level), lv.data()))
        {
            why = "блок не укладывается";
            return false;
        }
        memcpy(res.data(0, 0, level), lv.data(), lv.size());
    }
    std::vector<char> mem;
    if (!gli::save_ktx(res, mem))
    {
        why = "ktx";
        return false;
    }
    // Проверка: файл читается обратно и совпадает по формату и размерам.
    gli::texture back = gli::load(mem.data(), mem.size());
    if (back.empty() || back.format() != res.format() || back.levels() != res.levels() || back.extent(0) != res.extent(0))
    {
        why = "ktx проверка";
        return false;
    }
    out.assign((u8*)mem.data(), (u8*)mem.data() + mem.size());
    return true;
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        fprintf(stderr, "xrdb_astc <in.db> <out.db> [threads] [--stats-only]\n");
        return 1;
    }
    const int nthreads = argc > 3 && atoi(argv[3]) > 0 ? atoi(argv[3]) : 8;
    bool statsOnly = false;
    for (int i = 3; i < argc; ++i)
        if (!strcmp(argv[i], "--stats-only"))
            statsOnly = true;
    FILE* f = fopen(argv[1], "rb");
    if (!f)
    {
        perror("open");
        return 1;
    }
    fseek(f, 0, SEEK_END);
    long long total = ftell(f);
    // Чанки: всё, кроме 0 (данные) и 1 (оглавление), переносится как есть (заголовок архива).
    long long pos = 0;
    std::vector<u8> toc;
    std::vector<std::vector<u8>> keepChunks;
    bool found = false;
    bool tocWasPlain = false;
    while (pos + 8 <= total)
    {
        u32 t, s;
        fseek(f, (long)pos, SEEK_SET);
        if (fread(&t, 4, 1, f) != 1 || fread(&s, 4, 1, f) != 1)
            break;
        const u32 id = t & 0x7fffffff;
        if (id == 1)
        {
            auto src = readAll(f, pos + 8, s);
            if (!(t & 0x80000000))
            {
                toc = src;
                found = true;
                tocWasPlain = true;
            }
            else
            {
                static const int order[3] = { 1, 2, 0 };
                for (int ai = 0; ai < 3 && !found; ++ai)
                {
                    int attempt = order[ai];
                    std::vector<u8> w = src;
                    if (attempt)
                        g_trivial_encryptor.decode(w.data(), (u32)w.size(), w.data(),
                            attempt == 1 ? trivial_encryptor::key_flag::worldwide : trivial_encryptor::key_flag::russian);
                    u8* d = nullptr;
                    size_t ds = 0;
                    if (_decompressLZ(&d, &ds, w.data(), w.size(), total) && ds)
                    {
                        toc.assign(d, d + ds);
                        found = true;
                        fprintf(stderr, "toc: попытка %d, %zu байт\n", attempt, ds);
                    }
                }
            }
            break;
        }
        if (id != 0)
        {
            std::vector<u8> chunk(8 + s);
            memcpy(chunk.data(), &t, 4);
            memcpy(chunk.data() + 4, &s, 4);
            auto body = readAll(f, pos + 8, s);
            memcpy(chunk.data() + 8, body.data(), s);
            keepChunks.push_back(std::move(chunk));
        }
        pos += 8 + (long long)s;
    }
    if (!found)
    {
        fprintf(stderr, "нет оглавления\n");
        return 2;
    }
    (void)tocWasPlain;
    std::vector<Ent> ents;
    size_t p = 0;
    while (p + 18 <= toc.size())
    {
        u16 sz;
        Ent e;
        memcpy(&sz, &toc[p], 2);
        memcpy(&e.real, &toc[p + 2], 4);
        memcpy(&e.compr, &toc[p + 6], 4);
        memcpy(&e.crc, &toc[p + 10], 4);
        size_t nl = sz - 16;
        e.name.assign((char*)&toc[p + 14], nl);
        memcpy(&e.ptr, &toc[p + 14 + nl], 4);
        p += 2 + sz;
        ents.push_back(std::move(e));
    }
    fprintf(stderr, "записей %zu\n", ents.size());

    // Преобразование -- на потоках.
    std::atomic<size_t> next{ 0 };
    std::atomic<u64> okCount{ 0 }, refused{ 0 }, bytesBefore{ 0 }, bytesAfter{ 0 }, ddsCount{ 0 };
    std::mutex mtx;
    std::map<std::string, u64> reasons;
    std::mutex fileMtx;
    auto worker = [&]()
    {
        for (;;)
        {
            const size_t i = next++;
            if (i >= ents.size())
                return;
            Ent& e = ents[i];
            const std::string ln = lower(e.name);
            if (ln.size() < 4 || ln.compare(ln.size() - 4, 4, ".dds") != 0)
                continue;
            ++ddsCount;
            std::vector<u8> raw;
            {
                std::lock_guard<std::mutex> lk(fileMtx);
                raw = readAll(f, e.ptr, e.compr);
            }
            if (raw.size() != e.compr)
                continue;
            std::vector<u8> dds;
            if (e.real == e.compr)
                dds = std::move(raw);
            else
            {
                dds.resize(e.real);
                lzo_uint o = e.real;
                if (lzo1x_decompress_safe(raw.data(), e.compr, dds.data(), &o, nullptr) != LZO_E_OK || o != e.real)
                    continue;
            }
            std::vector<u8> out;
            std::string why;
            if (convert_dds(e.name, dds, out, why))
            {
                ++okCount;
                bytesBefore += e.real;
                bytesAfter += out.size();
                e.changed = true;
                e.data = std::move(out);
            }
            else
            {
                ++refused;
                std::lock_guard<std::mutex> lk(mtx);
                ++reasons[why];
            }
            if ((okCount + refused) % 2000 == 0)
                fprintf(stderr, "  обработано dds: %llu (готово %llu)\n", (unsigned long long)(okCount + refused),
                    (unsigned long long)okCount);
        }
    };
    std::vector<std::thread> th;
    for (int i = 0; i < nthreads; ++i)
        th.emplace_back(worker);
    for (auto& t : th)
        t.join();
    fprintf(stderr, "dds %llu: ASTC %llu (%.1f МБ -> %.1f МБ несжатых), оставлено BC %llu\n", (unsigned long long)ddsCount.load(),
        (unsigned long long)okCount.load(), bytesBefore.load() / 1048576.0, bytesAfter.load() / 1048576.0,
        (unsigned long long)refused.load());
    for (auto& r : reasons)
        fprintf(stderr, "  отказ %-24s %llu\n", r.first.c_str(), (unsigned long long)r.second);
    if (statsOnly)
        return 0;

    // Запись: заголовочные чанки, данные (id 0), оглавление (id 1, без сжатия и шифра).
    FILE* o = fopen(argv[2], "wb");
    if (!o)
    {
        perror("out");
        return 1;
    }
    for (auto& c : keepChunks)
        fwrite(c.data(), 1, c.size(), o);
    // Чанк данных: размер неизвестен заранее -- пишем заголовок, потом исправляем.
    long long dataStart = ftell(o);
    u32 dtype = 0, dsize = 0;
    fwrite(&dtype, 4, 1, o);
    fwrite(&dsize, 4, 1, o);
    long long cur = ftell(o);
    std::vector<u8> lzwork(LZO1X_1_MEM_COMPRESS);
    for (auto& e : ents)
    {
        std::vector<u8> bytes;
        if (e.changed)
        {
            // Сжатие LZO только если выгодно.
            std::vector<u8> cbuf(e.data.size() + e.data.size() / 16 + 64 + 3);
            lzo_uint cl = cbuf.size();
            if (lzo1x_1_compress(e.data.data(), e.data.size(), cbuf.data(), &cl, lzwork.data()) == LZO_E_OK && cl + 64 < e.data.size())
            {
                cbuf.resize(cl);
                bytes = std::move(cbuf);
                e.newReal = (u32)e.data.size();
                e.newCompr = (u32)cl;
            }
            else
            {
                bytes = e.data;
                e.newReal = e.newCompr = (u32)e.data.size();
            }
            e.crc = 0; // движок не сверяет
        }
        else
        {
            bytes = readAll(f, e.ptr, e.compr);
            e.newReal = e.real;
            e.newCompr = e.compr;
        }
        e.newPtr = (u32)cur;
        fwrite(bytes.data(), 1, bytes.size(), o);
        cur += (long long)bytes.size();
        if (cur >= 0xFFFFFFF0LL)
        {
            fprintf(stderr, "архив больше 4 ГБ\n");
            return 3;
        }
    }
    dsize = (u32)(cur - dataStart - 8);
    fseek(o, (long)dataStart, SEEK_SET);
    fwrite(&dtype, 4, 1, o);
    fwrite(&dsize, 4, 1, o);
    fseek(o, (long)cur, SEEK_SET);
    // Оглавление.
    std::vector<u8> ntoc;
    for (auto& e : ents)
    {
        u16 sz = (u16)(e.name.size() + 16);
        u8 buf[2 + 4 + 4 + 4];
        memcpy(buf, &sz, 2);
        memcpy(buf + 2, &e.newReal, 4);
        memcpy(buf + 6, &e.newCompr, 4);
        memcpy(buf + 10, &e.crc, 4);
        ntoc.insert(ntoc.end(), buf, buf + 14);
        ntoc.insert(ntoc.end(), e.name.begin(), e.name.end());
        const u8* pp = (const u8*)&e.newPtr;
        ntoc.insert(ntoc.end(), pp, pp + 4);
    }
    u32 ttype = 1, tsize = (u32)ntoc.size();
    fwrite(&ttype, 4, 1, o);
    fwrite(&tsize, 4, 1, o);
    fwrite(ntoc.data(), 1, ntoc.size(), o);
    fclose(o);
    fprintf(stderr, "записано: %lld байт\n", (long long)ftell(o ? stdout : stdout) * 0);
    return 0;
}
