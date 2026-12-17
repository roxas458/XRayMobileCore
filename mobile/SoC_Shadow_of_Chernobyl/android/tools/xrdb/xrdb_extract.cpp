// Распаковщик архивов X-Ray (.db/.xdb ТЧ/ЧН/ЗП) для ПК: оглавление (LzHuf + ключи ТЧ), файлы (LZO).
// Сборка: build.sh. Использование: xrdb_extract <архив> <каталог> [подстрока пути]; без каталога -- список файлов.
#include "stdafx.h"
#include <string>
#include <vector>
#include <sys/stat.h>

#include "LzHuf.cpp"
#include "trivial_encryptor.h"
extern "C" {
#include "minilzo.h"
}
static std::vector<u8> readAll(FILE* f, long off, size_t n) { std::vector<u8> v(n); fseek(f, off, SEEK_SET); if (fread(v.data(), 1, n, f) != n) v.clear(); return v; }
static void mkdirs(const std::string& p) { for (size_t i = 1; i < p.size(); ++i) if (p[i] == '/') { std::string d = p.substr(0, i); mkdir(d.c_str(), 0755); } }
int main(int argc, char** argv)
{
    if (argc < 2) { fprintf(stderr, "xrdb_extract <db> [outdir] [filter]\n"); return 1; }
    FILE* f = fopen(argv[1], "rb"); if (!f) { perror("open"); return 1; }
    fseek(f, 0, SEEK_END); long total = ftell(f);
    const char* out = argc > 2 ? argv[2] : nullptr; const char* flt = argc > 3 ? argv[3] : nullptr;
    // найти chunk 1
    long pos = 0; std::vector<u8> toc; bool found = false;
    while (pos + 8 <= total) {
        u32 t, s; fseek(f, pos, SEEK_SET); if (fread(&t, 4, 1, f) != 1 || fread(&s, 4, 1, f) != 1) break;
        if ((t & 0x7fffffff) == 1) {
            auto src = readAll(f, pos + 8, s);
            bool comp = t & 0x80000000;
            if (!comp) { toc = src; found = true; break; }
            static const int order[3] = { 1, 2, 0 };
            for (int ai = 0; ai < 3 && !found; ++ai) {
                int attempt = order[ai];
                std::vector<u8> w = src;
                if (attempt == 0) { /* без шифра: заголовочный архив */ }
                else g_trivial_encryptor.decode(w.data(), (u32)w.size(), w.data(), attempt == 1 ? trivial_encryptor::key_flag::worldwide : trivial_encryptor::key_flag::russian);
                u8* d = nullptr; size_t ds = 0;
                if (_decompressLZ(&d, &ds, w.data(), w.size(), total) && ds) { toc.assign(d, d + ds); found = true; fprintf(stderr, "toc: попытка %d, %zu байт\n", attempt, ds); }
            }
            break;
        }
        pos += 8 + s;
    }
    if (!found) { fprintf(stderr, "нет оглавления\n"); return 2; }
    size_t p = 0; int n = 0, wrote = 0;
    while (p + 18 <= toc.size()) {
        u16 sz; u32 real, compr, crc, ptr; memcpy(&sz, &toc[p], 2); memcpy(&real, &toc[p + 2], 4); memcpy(&compr, &toc[p + 6], 4); memcpy(&crc, &toc[p + 10], 4);
        size_t nl = sz - 16; std::string name((char*)&toc[p + 14], nl); memcpy(&ptr, &toc[p + 14 + nl], 4); p += 2 + sz; ++n;
        for (auto& c : name) if (c == '\\') c = '/';
        if (flt && name.find(flt) == std::string::npos) continue;
        if (!out) { printf("%10u %10u %s\n", real, compr, name.c_str()); continue; }
        auto raw = readAll(f, ptr, compr); if (raw.size() != compr) { fprintf(stderr, "обрезан: %s\n", name.c_str()); continue; }
        std::vector<u8> data;
        if (real == compr) data = raw; else { data.resize(real); lzo_uint o = real; if (lzo1x_decompress_safe(raw.data(), compr, data.data(), &o, nullptr) != LZO_E_OK) { fprintf(stderr, "lzo: %s\n", name.c_str()); continue; } }
        std::string path = std::string(out) + "/" + name; mkdirs(path);
        FILE* o2 = fopen(path.c_str(), "wb"); if (o2) { fwrite(data.data(), 1, data.size(), o2); fclose(o2); ++wrote; }
    }
    fprintf(stderr, "записей %d, записано %d\n", n, wrote);
    return 0;
}
