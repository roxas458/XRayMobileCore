// iOS: установка и удаление модов -- то же, что на Android делают ModInstaller.kt и MainActivity.modCommand/modStatus,
// но без Java/SAF: окно выбора -- UIDocumentPickerViewController (Файлы, iCloud, USB-накопители), разбор архивов --
// libarchive (zip, 7z, rar/rar5), запись -- в «Документы» приложения (XR_USER_ROOT), откуда движок читает моды
// (gamedata/, mods/ *.db*, флажок mods_on лежит в папке игры).
//
// Игра (ui_mod_install.script) шлёт сюда слово командой mods_inst_cmd (xr_ios_mod_command) и каждый кадр спрашивает
// состояние (mods_inst_poll -> xr_ios_mod_status). Строка состояния -- как у Android:
//   idle | pick | copy|%|имя | scan|0|имя | conflict|число|имя;имя;... | install|%|имя|сделано|всего
//   done|файлов|архивов|bin|вариантов | error|код|подробности | delete|%|имя | deleted|файлов | finish|... | count|...
//
// Без заголовков движка (как ios_platform.mm): BOOL у Objective-C свой. Файлы -- через Foundation: fopen/open/stat в
// исполняемом файле подменены движком (перекодировка cp1251 -> UTF-8), имена здесь уже UTF-8.

#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <archive.h>
#include <archive_entry.h>
#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <functional>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace
{
struct Cancelled
{
};

struct Failure
{
    std::string code, detail;
};

struct Report
{
    int files = 0, archives = 0;
    bool skippedBin = false;
    int variants = 0;
};

struct Item
{
    std::string rel;  // путь в папке модов
    int64_t size = 0;
    std::string src;  // имя записи в архиве или полный путь файла папки
};

struct Job
{
    std::string label;
    int kind = 0; // 0 -- архив (zip/7z/rar), 2 -- папка, 3 -- архив игры (.db*) целиком
    std::vector<Item> items;
    std::vector<std::string> conflicts;
    std::set<size_t> identical;
    Report report;
    std::string tmp; // временная копия архива
    int64_t bytes() const
    {
        int64_t n = 0;
        for (const Item& i : items)
            n += i.size;
        return n;
    }
};

// ---- Состояние, которое читает игра --------------------------------------------------------------------------------

std::mutex g_lock;
std::string g_phase = "idle", g_text, g_detail;
int g_pct = 0, g_done = 0, g_total = 0;
std::atomic<bool> g_cancel{ false };
std::shared_ptr<Job> g_job;
Report g_report;
NSURL* g_scoped = nil; // папка, к которой открыт доступ на время работы

void end_scope()
{
    if (g_scoped)
    {
        [g_scoped stopAccessingSecurityScopedResource];
        g_scoped = nil;
    }
}

std::string clean(const std::string& s, int max, bool keepSemi = false)
{
    NSString* t = [NSString stringWithUTF8String:s.c_str()];
    if (!t)
        t = @"";
    t = [t stringByReplacingOccurrencesOfString:@"|" withString:@"_"];
    if (!keepSemi)
        t = [t stringByReplacingOccurrencesOfString:@";" withString:@"_"];
    t = [t stringByReplacingOccurrencesOfString:@"\n" withString:@" "];
    if (int(t.length) > max)
        t = [@"…" stringByAppendingString:[t substringFromIndex:t.length - max + 1]];
    return t.UTF8String ?: "";
}

bool is_active_locked()
{
    return g_phase == "pick" || g_phase == "copy" || g_phase == "scan" || g_phase == "install" || g_phase == "finish" ||
        g_phase == "delete" || g_phase == "count";
}

void delete_file(const std::string& path)
{
    if (!path.empty())
        [NSFileManager.defaultManager removeItemAtPath:@(path.c_str()) error:nil];
}

void reset_locked()
{
    g_phase = "idle";
    g_pct = g_done = g_total = 0;
    g_text.clear();
    g_detail.clear();
    g_cancel = false;
    if (g_job)
        delete_file(g_job->tmp);
    g_job.reset();
    g_report = Report();
    end_scope();
}

void ui_begin(const char* phase)
{
    std::scoped_lock lk(g_lock);
    g_pct = g_done = g_total = 0;
    g_text.clear();
    g_detail.clear();
    g_cancel = false;
    if (g_job)
        delete_file(g_job->tmp);
    g_job.reset();
    g_report = Report();
    end_scope();
    g_phase = phase;
}

void set_phase(const char* phase, int pct = 0, const std::string& text = std::string())
{
    std::scoped_lock lk(g_lock);
    g_phase = phase;
    g_pct = pct;
    g_text = text;
}

void set_pct(int pct)
{
    std::scoped_lock lk(g_lock);
    g_pct = pct;
}

void set_text(const std::string& text)
{
    std::scoped_lock lk(g_lock);
    g_text = text;
}

void fail(const std::string& code, const std::string& detail = std::string())
{
    std::scoped_lock lk(g_lock);
    g_text = code;
    g_detail = detail;
    g_phase = "error";
}

void check_cancel()
{
    if (g_cancel.load())
        throw Cancelled{};
}

// ---- Что считать данными мода ----------------------------------------------------------------------------------------

const std::set<std::string> kGamedataDirs = { "ai", "anims", "configs", "levels", "meshes", "scripts", "shaders", "sounds",
    "spawns", "textures", "config", "fonts" };
const char* const kTrash = ".mod_trash";
const std::set<std::string> kJunk = { ".ds_store", "thumbs.db", "desktop.ini" };
const std::set<std::string> kProtected = { "bin", "_appdata_", "savedgames", "logs", "screenshots", "reports", "cdb_cache",
    "dump", "inbox", ".mod_staging" };

bool is_game_archive(const std::string& name)
{
    const size_t dot = name.rfind('.');
    if (dot == std::string::npos)
        return false;
    const std::string ext = name.substr(dot + 1);
    return ext.compare(0, 2, "db") == 0 || ext.compare(0, 3, "xdb") == 0;
}

std::string lower(const std::string& s)
{
    NSString* t = [NSString stringWithUTF8String:s.c_str()];
    return t ? std::string(t.lowercaseString.UTF8String) : s;
}

// Путь источника -> части в нижнем регистре (файловая система различает регистр, а движок -- нет). false -- не нужен.
bool normalize(const std::string& raw, std::vector<std::string>& out)
{
    std::string r = raw;
    std::replace(r.begin(), r.end(), '\\', '/');
    std::vector<std::string> parts;
    size_t i = 0;
    while (i <= r.size())
    {
        size_t j = r.find('/', i);
        if (j == std::string::npos)
            j = r.size();
        std::string p = r.substr(i, j - i);
        if (!p.empty() && p != ".")
            parts.push_back(p);
        i = j + 1;
    }
    if (parts.empty())
        return false;
    for (const std::string& p : parts)
        if (p == "..")
            return false;
    out.clear();
    for (const std::string& p : parts)
        out.push_back(lower(p));
    for (const std::string& p : out)
        if (p == "__macosx")
            return false;
    if (kJunk.count(out.back()) || out.back().compare(0, 2, "._") == 0)
        return false;
    return true;
}

std::string join(const std::vector<std::string>& v, size_t from, size_t to)
{
    std::string s;
    for (size_t i = from; i < to; ++i)
    {
        if (i > from)
            s += '/';
        s += v[i];
    }
    return s;
}

struct Plan
{
    Report& report;
    int root = -1;
    std::vector<std::string> prefix;
    int mode = 0; // 1 -- есть gamedata, 2 -- только архивы, 3 -- известные папки

    Plan(const std::vector<std::vector<std::string>>& paths, Report& r) : report(r)
    {
        int best = -1;
        std::vector<std::string> bestPrefix;
        std::set<std::vector<std::string>> prefixes;
        for (const auto& p : paths)
        {
            int i = -1;
            for (size_t k = 0; k < p.size(); ++k)
                if (p[k] == "gamedata")
                {
                    i = int(k);
                    break;
                }
            if (i >= 0 && i < int(p.size()) - 1)
            {
                std::vector<std::string> pre(p.begin(), p.begin() + i);
                prefixes.insert(pre);
                if (best < 0 || i < best || (i == best && join(pre, 0, pre.size()) < join(bestPrefix, 0, bestPrefix.size())))
                {
                    best = i;
                    bestPrefix = pre;
                }
            }
        }
        if (best >= 0)
        {
            mode = 1;
            root = best;
            prefix = bestPrefix;
            report.variants = int(prefixes.size());
            return;
        }
        for (const auto& p : paths)
        {
            if (is_game_archive(p.back()) && std::find(p.begin(), p.end(), "bin") == p.end())
            {
                mode = 2;
                return;
            }
        }
        int bestJ = -1;
        std::vector<std::string> bestP;
        for (const auto& p : paths)
        {
            int j = -1;
            for (size_t k = 0; k < p.size(); ++k)
                if (kGamedataDirs.count(p[k]))
                {
                    j = int(k);
                    break;
                }
            if (j >= 0 && j < int(p.size()) - 1)
            {
                std::vector<std::string> pre(p.begin(), p.begin() + j);
                if (bestJ < 0 || j < bestJ || (j == bestJ && join(pre, 0, pre.size()) < join(bestP, 0, bestP.size())))
                {
                    bestJ = j;
                    bestP = pre;
                }
            }
        }
        if (bestJ >= 0)
        {
            mode = 3;
            root = bestJ;
            prefix = bestP;
        }
    }

    bool found() const { return mode != 0; }

    bool prefix_matches(const std::vector<std::string>& p) const
    {
        return int(p.size()) >= root && std::equal(prefix.begin(), prefix.end(), p.begin());
    }

    // Куда класть файл с таким путём внутри источника; false -- не нужен.
    bool target(const std::vector<std::string>& p, std::string& out)
    {
        // bin -- программа для Windows. Внутри gamedata папка с таким именем -- уже данные мода.
        const bool underGamedata = mode == 1 && int(p.size()) > root && p[root] == "gamedata";
        if (!underGamedata && std::find(p.begin(), p.end() - 1, "bin") != p.end() - 1)
        {
            report.skippedBin = true;
            return false;
        }
        const std::string& name = p.back();
        switch (mode)
        {
        case 1:
            if (int(p.size()) > root + 1 && prefix_matches(p) && p[root] == "gamedata")
            {
                out = join(p, root, p.size());
                return true;
            }
            // Архив мода лежит не обязательно рядом с gamedata: любой, кроме bin.
            if (is_game_archive(name))
            {
                report.archives++;
                out = "mods/" + name;
                return true;
            }
            break;
        case 2:
            if (is_game_archive(name))
            {
                report.archives++;
                out = "mods/" + name;
                return true;
            }
            break;
        case 3:
            if (int(p.size()) > root + 1 && prefix_matches(p) && kGamedataDirs.count(p[root]))
            {
                out = "gamedata/" + join(p, root, p.size());
                return true;
            }
            break;
        }
        return false;
    }
};

// ---- Файлы ------------------------------------------------------------------------------------------------------------

std::string mods_root()
{
    const char* env = getenv("XR_USER_ROOT");
    std::string r = env && env[0] ? env : "";
    if (r.empty())
    {
        NSString* d = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
        r = d.UTF8String;
    }
    while (r.size() > 1 && r.back() == '/')
        r.pop_back();
    return r;
}

NSString* ns(const std::string& s) { return [NSString stringWithUTF8String:s.c_str()] ?: @""; }

bool file_info(const std::string& path, int64_t* size)
{
    BOOL dir = NO;
    if (![NSFileManager.defaultManager fileExistsAtPath:ns(path) isDirectory:&dir] || dir)
        return false;
    NSDictionary* a = [NSFileManager.defaultManager attributesOfItemAtPath:ns(path) error:nil];
    *size = a ? int64_t([a[NSFileSize] unsignedLongLongValue]) : 0;
    return true;
}

uint32_t crc_of_file(const std::string& path)
{
    uint32_t c = uint32_t(crc32(0L, Z_NULL, 0));
    NSInputStream* in = [NSInputStream inputStreamWithFileAtPath:ns(path)];
    [in open];
    std::vector<uint8_t> buf(1 << 16);
    for (;;)
    {
        const NSInteger n = [in read:buf.data() maxLength:buf.size()];
        if (n <= 0)
            break;
        c = uint32_t(crc32(c, buf.data(), uInt(n)));
    }
    [in close];
    return c;
}

// Записывает файл rel внутри dest; nullptr -- нельзя (родитель -- файл, на месте -- папка).
NSOutputStream* open_out(const std::string& dest, const std::string& rel)
{
    NSFileManager* fm = NSFileManager.defaultManager;
    NSString* full = ns(dest + "/" + rel);
    NSString* parent = full.stringByDeletingLastPathComponent;
    BOOL isDir = NO;
    if ([fm fileExistsAtPath:parent isDirectory:&isDir] && !isDir)
        return nil;
    [fm createDirectoryAtPath:parent withIntermediateDirectories:YES attributes:nil error:nil];
    if ([fm fileExistsAtPath:full isDirectory:&isDir] && isDir)
        return nil;
    NSOutputStream* out = [NSOutputStream outputStreamToFileAtPath:full append:NO];
    [out open];
    return out;
}

void write_all(NSOutputStream* out, const void* data, size_t n)
{
    const uint8_t* p = static_cast<const uint8_t*>(data);
    while (n)
    {
        const NSInteger w = [out write:p maxLength:n];
        if (w <= 0)
            throw Failure{ "fail", "write" };
        p += w;
        n -= size_t(w);
    }
}

// ---- libarchive -----------------------------------------------------------------------------------------------------

struct Archive
{
    struct archive* a = nullptr;
    explicit Archive(const std::string& path)
    {
        a = archive_read_new();
        archive_read_support_format_zip(a);
        archive_read_support_format_7zip(a);
        archive_read_support_format_rar(a);
        archive_read_support_format_rar5(a);
        if (archive_read_open_filename(a, path.c_str(), 1 << 16) != ARCHIVE_OK)
        {
            const std::string why = archive_error_string(a) ? archive_error_string(a) : "open";
            archive_read_free(a);
            a = nullptr;
            throw Failure{ "fail", why };
        }
    }
    ~Archive()
    {
        if (a)
            archive_read_free(a);
    }
    Archive(const Archive&) = delete;
    Archive& operator=(const Archive&) = delete;
};

// Имя записи как UTF-8. Zip, сделанный русской Windows-программой, хранит имена в IBM866 без флага UTF-8.
std::string entry_path(struct archive_entry* e)
{
    if (const char* u = archive_entry_pathname_utf8(e))
        return u;
    const char* raw = archive_entry_pathname(e);
    if (!raw)
        return std::string();
    if ([NSString stringWithUTF8String:raw])
        return raw;
    NSData* d = [NSData dataWithBytes:raw length:strlen(raw)];
    NSString* cp = [[NSString alloc] initWithData:d
                                         encoding:CFStringConvertEncodingToNSStringEncoding(kCFStringEncodingDOSRussian)];
    return cp ? std::string(cp.UTF8String) : std::string(raw);
}

// Следующая файловая запись; false -- архив кончился.
bool next_file(struct archive* a, struct archive_entry** e)
{
    for (;;)
    {
        const int r = archive_read_next_header(a, e);
        if (r == ARCHIVE_EOF)
            return false;
        if (r == ARCHIVE_FATAL || r == ARCHIVE_FAILED)
            throw Failure{ "fail", archive_error_string(a) ? archive_error_string(a) : "header" };
        const auto type = archive_entry_filetype(*e);
        if (type != AE_IFREG && type != 0)
        {
            archive_read_data_skip(a);
            continue;
        }
        if (archive_entry_is_encrypted(*e) || archive_entry_is_data_encrypted(*e))
            throw Failure{ "fail", "password" };
        return true;
    }
}

// ---- Фаза 1: разбор источника -----------------------------------------------------------------------------------------

// Сравнение с тем, что уже лежит в папке модов: другой размер или другое содержимое -- конфликт, то же самое -- файл
// пропускается. CRC записей архива неизвестен до чтения, поэтому одинаковые по размеру файлы сверяются вторым проходом.
void find_conflicts(const std::string& dest, Job& job, std::vector<size_t>& sameSize)
{
    for (size_t i = 0; i < job.items.size(); ++i)
    {
        const Item& it = job.items[i];
        int64_t have = 0;
        if (!file_info(dest + "/" + it.rel, &have))
            continue;
        if (have != it.size)
            job.conflicts.push_back(it.rel);
        else
            sameSize.push_back(i);
        if (i % 50 == 0)
            check_cancel();
    }
}

void settle_same_size_folder(const std::string& dest, Job& job, const std::vector<size_t>& sameSize)
{
    for (size_t i : sameSize)
    {
        check_cancel();
        if (crc_of_file(job.items[i].src) != crc_of_file(dest + "/" + job.items[i].rel))
            job.conflicts.push_back(job.items[i].rel);
        else
            job.identical.insert(i);
    }
}

void settle_same_size_archive(const std::string& dest, Job& job, const std::vector<size_t>& sameSize)
{
    if (sameSize.empty())
        return;
    std::map<std::string, size_t> want;
    for (size_t i : sameSize)
        want[job.items[i].src] = i;
    Archive arc(job.tmp);
    struct archive_entry* e;
    std::vector<uint8_t> buf(1 << 16);
    while (next_file(arc.a, &e))
    {
        check_cancel();
        auto it = want.find(entry_path(e));
        if (it == want.end())
        {
            archive_read_data_skip(arc.a);
            continue;
        }
        uint32_t c = uint32_t(crc32(0L, Z_NULL, 0));
        for (;;)
        {
            const la_ssize_t n = archive_read_data(arc.a, buf.data(), buf.size());
            if (n < 0)
                throw Failure{ "fail", archive_error_string(arc.a) ? archive_error_string(arc.a) : "read" };
            if (n == 0)
                break;
            c = uint32_t(crc32(c, buf.data(), uInt(n)));
        }
        const size_t idx = it->second;
        if (c != crc_of_file(dest + "/" + job.items[idx].rel))
            job.conflicts.push_back(job.items[idx].rel);
        else
            job.identical.insert(idx);
    }
}

std::shared_ptr<Job> analyze_archive(NSURL* url, const std::string& dest)
{
    const std::string name = url.lastPathComponent.UTF8String ?: "mod";
    NSString* tmpPath = [NSTemporaryDirectory()
        stringByAppendingPathComponent:[NSString stringWithFormat:@"mod_install_%llu.bin", (unsigned long long)[[NSDate date] timeIntervalSince1970] * 1000]];
    auto job = std::make_shared<Job>();
    job->label = name;
    job->tmp = tmpPath.UTF8String;
    set_phase("copy", 0, name);
    // Копия во временный файл: архив может лежать в iCloud (координатор дождётся загрузки) и закрыться по ходу.
    {
        NSFileCoordinator* fc = [[NSFileCoordinator alloc] initWithFilePresenter:nil];
        NSError* err = nil;
        __block std::string copyError;
        __block bool cancelled = false;
        const BOOL scoped = [url startAccessingSecurityScopedResource];
        [fc coordinateReadingItemAtURL:url
                               options:NSFileCoordinatorReadingWithoutChanges
                                 error:&err
                            byAccessor:^(NSURL* u) {
                                NSDictionary* attrs = [NSFileManager.defaultManager attributesOfItemAtPath:u.path error:nil];
                                const unsigned long long size = [attrs[NSFileSize] unsignedLongLongValue];
                                NSInputStream* in = [NSInputStream inputStreamWithURL:u];
                                [in open];
                                if (in.streamStatus == NSStreamStatusError)
                                {
                                    copyError = "open";
                                    return;
                                }
                                NSOutputStream* out = [NSOutputStream outputStreamToFileAtPath:tmpPath append:NO];
                                [out open];
                                std::vector<uint8_t> buf(1 << 16);
                                unsigned long long done = 0;
                                int last = -1;
                                for (;;)
                                {
                                    if (g_cancel.load())
                                    {
                                        cancelled = true;
                                        break;
                                    }
                                    const NSInteger n = [in read:buf.data() maxLength:buf.size()];
                                    if (n < 0)
                                    {
                                        copyError = "read";
                                        break;
                                    }
                                    if (n == 0)
                                        break;
                                    try
                                    {
                                        write_all(out, buf.data(), size_t(n));
                                    }
                                    catch (const Failure& f)
                                    {
                                        copyError = f.detail;
                                        break;
                                    }
                                    done += unsigned(n);
                                    if (size)
                                    {
                                        const int p = int(std::min<unsigned long long>(100, done * 100 / size));
                                        if (p != last)
                                        {
                                            last = p;
                                            set_pct(p);
                                        }
                                    }
                                }
                                [in close];
                                [out close];
                            }];
        if (scoped)
            [url stopAccessingSecurityScopedResource];
        if (cancelled)
        {
            delete_file(job->tmp);
            throw Cancelled{};
        }
        if (err || !copyError.empty())
        {
            delete_file(job->tmp);
            throw Failure{ "open", copyError.empty() ? std::string(err.localizedDescription.UTF8String ?: "") : copyError };
        }
    }
    try
    {
        set_phase("scan", 0, name);
        uint8_t head[8] = {};
        {
            NSInputStream* in = [NSInputStream inputStreamWithFileAtPath:tmpPath];
            [in open];
            [in read:head maxLength:sizeof head];
            [in close];
        }
        const bool isZip = head[0] == 'P' && head[1] == 'K';
        const bool is7z = head[0] == '7' && head[1] == 'z' && head[2] == 0xBC;
        const bool isRar = head[0] == 'R' && head[1] == 'a' && head[2] == 'r' && head[3] == '!';
        std::vector<size_t> sameSize;
        if (isZip || is7z || isRar)
        {
            struct P
            {
                std::string raw;
                std::vector<std::string> parts;
                int64_t size;
            };
            std::vector<P> parsed;
            {
                Archive arc(job->tmp);
                struct archive_entry* e;
                while (next_file(arc.a, &e))
                {
                    check_cancel();
                    std::vector<std::string> parts;
                    const std::string raw = entry_path(e);
                    if (!normalize(raw, parts))
                        continue;
                    parsed.push_back({ raw, parts, int64_t(archive_entry_size(e)) });
                    archive_read_data_skip(arc.a);
                    if (parsed.size() % 200 == 0)
                        set_text(name + " (" + std::to_string(parsed.size()) + ")");
                }
            }
            std::vector<std::vector<std::string>> paths;
            for (const P& p : parsed)
                paths.push_back(p.parts);
            Plan plan(paths, job->report);
            if (!plan.found())
                throw Failure{ "nodata", "" };
            bool anyData = false;
            for (const P& p : parsed)
            {
                std::string rel;
                if (!plan.target(p.parts, rel))
                    continue;
                job->items.push_back({ rel, p.size, p.raw });
                anyData = anyData || p.size > 0;
            }
            if (job->items.empty() || !anyData)
                throw Failure{ "nodata", "" }; // пустой мод не ставим
            job->kind = 0;
            find_conflicts(dest, *job, sameSize);
            settle_same_size_archive(dest, *job, sameSize);
        }
        else if (is_game_archive(lower(name)))
        {
            int64_t sz = 0;
            if (!file_info(job->tmp, &sz) || sz <= 0)
                throw Failure{ "nodata", "" };
            job->kind = 3;
            job->items.push_back({ "mods/" + lower(name), sz, name });
            job->report.archives = 1;
            find_conflicts(dest, *job, sameSize);
            for (size_t i : sameSize)
            {
                if (crc_of_file(job->tmp) != crc_of_file(dest + "/" + job->items[i].rel))
                    job->conflicts.push_back(job->items[i].rel);
                else
                    job->identical.insert(i);
            }
        }
        else
            throw Failure{ "notarchive", "" };
    }
    catch (...)
    {
        delete_file(job->tmp);
        throw;
    }
    return job;
}

std::shared_ptr<Job> analyze_folder(NSURL* tree, const std::string& dest)
{
    auto job = std::make_shared<Job>();
    job->kind = 2;
    job->label = tree.lastPathComponent.UTF8String ?: "mod";
    set_phase("scan", 0, job->label);
    struct F
    {
        std::vector<std::string> parts;
        std::string path;
        int64_t size;
    };
    std::vector<F> found;
    NSFileManager* fm = NSFileManager.defaultManager;
    const std::string base = tree.path.UTF8String;
    NSDirectoryEnumerator* en = [fm enumeratorAtURL:tree
                         includingPropertiesForKeys:@[ NSURLIsDirectoryKey, NSURLFileSizeKey ]
                                            options:0
                                       errorHandler:nil];
    for (NSURL* u in en)
    {
        check_cancel();
        NSNumber* isDir = nil;
        [u getResourceValue:&isDir forKey:NSURLIsDirectoryKey error:nil];
        if (isDir.boolValue)
            continue;
        NSNumber* sz = nil;
        [u getResourceValue:&sz forKey:NSURLFileSizeKey error:nil];
        std::string full = u.path.UTF8String;
        std::string rel = full.size() > base.size() ? full.substr(base.size() + 1) : full;
        std::vector<std::string> parts;
        if (!normalize(rel, parts))
            continue;
        found.push_back({ parts, full, sz ? sz.longLongValue : 0 });
        if (found.size() % 200 == 0)
            set_text(job->label + " (" + std::to_string(found.size()) + ")");
    }
    std::vector<std::vector<std::string>> paths;
    for (const F& f : found)
        paths.push_back(f.parts);
    Plan plan(paths, job->report);
    if (!plan.found())
        throw Failure{ "nodata", "" };
    for (const F& f : found)
    {
        std::string rel;
        if (plan.target(f.parts, rel))
            job->items.push_back({ rel, f.size, f.path });
    }
    if (job->items.empty())
        throw Failure{ "nodata", "" };
    std::vector<size_t> sameSize;
    find_conflicts(dest, *job, sameSize);
    settle_same_size_folder(dest, *job, sameSize);
    return job;
}

// ---- Фаза 2: запись ----------------------------------------------------------------------------------------------------

struct Counter
{
    int64_t total, written = 0;
    int last = -1;
    explicit Counter(int64_t t) : total(t) {}
    void add(int64_t n)
    {
        written += n;
        const int p = total > 0 ? int(std::min<int64_t>(100, written * 100 / total)) : 0;
        if (p != last)
        {
            last = p;
            set_pct(p);
        }
    }
};

void bump_done()
{
    std::scoped_lock lk(g_lock);
    ++g_done;
}

void write_all_items(const Job& job, const std::string& stage)
{
    Counter counter(job.bytes());
    {
        std::scoped_lock lk(g_lock);
        g_phase = "install";
        g_pct = 0;
        g_done = 0;
        g_total = int(job.items.size());
    }
    for (size_t i : job.identical)
    {
        counter.add(job.items[i].size);
        bump_done();
    }
    std::vector<uint8_t> buf(1 << 16);
    if (job.kind == 0)
    {
        std::map<std::string, size_t> byPath;
        for (size_t i = 0; i < job.items.size(); ++i)
            if (!job.identical.count(i))
                byPath[job.items[i].src] = i;
        if (byPath.empty())
            return;
        Archive arc(job.tmp);
        struct archive_entry* e;
        size_t remaining = byPath.size();
        while (remaining && next_file(arc.a, &e))
        {
            check_cancel();
            auto it = byPath.find(entry_path(e));
            if (it == byPath.end())
            {
                archive_read_data_skip(arc.a);
                continue;
            }
            const Item& item = job.items[it->second];
            byPath.erase(it);
            --remaining;
            set_text(item.rel.substr(item.rel.rfind('/') == std::string::npos ? 0 : item.rel.rfind('/') + 1));
            NSOutputStream* out = open_out(stage, item.rel);
            for (;;)
            {
                check_cancel();
                const la_ssize_t n = archive_read_data(arc.a, buf.data(), buf.size());
                if (n < 0)
                {
                    [out close];
                    throw Failure{ "fail", archive_error_string(arc.a) ? archive_error_string(arc.a) : "read" };
                }
                if (n == 0)
                    break;
                if (out)
                    write_all(out, buf.data(), size_t(n));
                counter.add(n);
            }
            [out close];
            bump_done();
        }
    }
    else
    {
        // Папка (kind 2) и архив игры целиком (kind 3): обычное копирование файла.
        for (size_t i = 0; i < job.items.size(); ++i)
        {
            if (job.identical.count(i))
                continue;
            check_cancel();
            const Item& item = job.items[i];
            set_text(item.rel.substr(item.rel.rfind('/') == std::string::npos ? 0 : item.rel.rfind('/') + 1));
            NSOutputStream* out = open_out(stage, item.rel);
            NSInputStream* in = [NSInputStream inputStreamWithFileAtPath:ns(job.kind == 3 ? job.tmp : item.src)];
            [in open];
            if (out)
            {
                for (;;)
                {
                    check_cancel();
                    const NSInteger n = [in read:buf.data() maxLength:buf.size()];
                    if (n < 0)
                    {
                        [in close];
                        [out close];
                        throw Failure{ "fail", "read" };
                    }
                    if (n == 0)
                        break;
                    write_all(out, buf.data(), size_t(n));
                    counter.add(n);
                }
            }
            [in close];
            [out close];
            bump_done();
        }
    }
}

// Переносит записанное из служебной папки на место (rename на том же разделе -- мгновенно).
void commit_stage(const std::string& stage, const std::string& dest)
{
    NSFileManager* fm = NSFileManager.defaultManager;
    std::vector<std::string> staged;
    NSDirectoryEnumerator* en = [fm enumeratorAtPath:ns(stage)];
    for (NSString* rel in en)
    {
        BOOL dir = NO;
        [fm fileExistsAtPath:[ns(stage) stringByAppendingPathComponent:rel] isDirectory:&dir];
        if (!dir)
            staged.push_back(rel.UTF8String);
    }
    {
        std::scoped_lock lk(g_lock);
        g_total = int(staged.size());
        g_done = 0;
    }
    for (const std::string& rel : staged)
    {
        NSString* from = [ns(stage) stringByAppendingPathComponent:ns(rel)];
        NSString* to = ns(dest + "/" + rel);
        [fm createDirectoryAtPath:to.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
        [fm removeItemAtPath:to error:nil];
        if (![fm moveItemAtPath:from toPath:to error:nil])
        {
            if (![fm copyItemAtPath:from toPath:to error:nil])
                throw Failure{ "fail", rel };
            [fm removeItemAtPath:from error:nil];
        }
        std::scoped_lock lk(g_lock);
        g_text = rel.substr(rel.rfind('/') == std::string::npos ? 0 : rel.rfind('/') + 1);
        ++g_done;
        if (g_total > 0)
            g_pct = g_done * 100 / g_total;
    }
    set_pct(100);
}

// Журнал файлов, добавленных кнопкой «Установить мод»: «Удалить моды» убирает по нему и их тоже -- где бы они ни лежали.
std::string manifest_path(const std::string& root) { return root + "/mods_installed.txt"; }

void record_installed(const std::string& root, const std::vector<Item>& items)
{
    std::set<std::string> known;
    std::vector<std::string> order;
    NSString* text = [NSString stringWithContentsOfFile:ns(manifest_path(root)) encoding:NSUTF8StringEncoding error:nil];
    for (NSString* line in [text componentsSeparatedByString:@"\n"])
    {
        NSString* t = [line stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
        if (t.length && !known.count(t.UTF8String))
        {
            known.insert(t.UTF8String);
            order.push_back(t.UTF8String);
        }
    }
    for (const Item& it : items)
    {
        std::string r = it.rel;
        std::replace(r.begin(), r.end(), '\\', '/');
        if (!known.count(r))
        {
            known.insert(r);
            order.push_back(r);
        }
    }
    NSMutableString* out = [NSMutableString string];
    for (const std::string& r : order)
        [out appendFormat:@"%@\n", ns(r)];
    [out writeToFile:ns(manifest_path(root)) atomically:YES encoding:NSUTF8StringEncoding error:nil];
}

void install(const std::shared_ptr<Job>& job, const std::string& dest)
{
    const std::string stage = dest + "/.mod_staging";
    delete_file(stage);
    try
    {
        write_all_items(*job, stage);
        check_cancel();
        // Перенос на место и уборка занимают время (десятки тысяч файлов): показываем отдельный этап с полоской.
        // Отменить его уже нельзя.
        {
            std::scoped_lock lk(g_lock);
            g_phase = "finish";
            g_pct = 0;
            g_done = g_total = 0;
            g_text.clear();
        }
        commit_stage(stage, dest);
        job->report.files = int(job->items.size());
        record_installed(dest, job->items);
    }
    catch (...)
    {
        delete_file(stage);
        throw;
    }
    delete_file(stage);
}

// ---- Удалить моды ---------------------------------------------------------------------------------------------------

// Возвращает число стёртых файлов, -1 -- удаление отменено игроком.
int delete_mods(const std::string& root)
{
    NSFileManager* fm = NSFileManager.defaultManager;
    std::vector<std::string> targets; // имена
    for (NSString* name in [fm contentsOfDirectoryAtPath:ns(root) error:nil])
    {
        BOOL dir = NO;
        [fm fileExistsAtPath:[ns(root) stringByAppendingPathComponent:name] isDirectory:&dir];
        const std::string low = lower(name.UTF8String);
        if (dir && !kProtected.count(low) && low.compare(0, 13, "shaders_cache") != 0 && low.compare(0, 3, "vk_") != 0 &&
            low != kTrash)
            targets.push_back(name.UTF8String);
    }
    // Файлы из журнала установки (в том числе вне папок -- в корне) и архивы игры в корне папки модов.
    std::vector<std::string> extra;
    {
        NSString* text = [NSString stringWithContentsOfFile:ns(manifest_path(root)) encoding:NSUTF8StringEncoding error:nil];
        for (NSString* line in [text componentsSeparatedByString:@"\n"])
        {
            NSString* t = [line stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
            if (!t.length || [t containsString:@".."])
                continue;
            int64_t sz;
            if (file_info(root + "/" + t.UTF8String, &sz))
                extra.push_back(t.UTF8String);
        }
        for (NSString* name in [fm contentsOfDirectoryAtPath:ns(root) error:nil])
        {
            int64_t sz;
            if (file_info(root + "/" + name.UTF8String, &sz) && is_game_archive(lower(name.UTF8String)))
                extra.push_back(name.UTF8String);
        }
        std::sort(extra.begin(), extra.end());
        extra.erase(std::unique(extra.begin(), extra.end()), extra.end());
    }
    {
        std::scoped_lock lk(g_lock);
        g_phase = "delete";
        g_pct = g_done = g_total = 0;
        g_text.clear();
    }
    // Этап 1 (мгновенный, его можно отменить): всё, что составляет мод, переносится в корзину одним переименованием.
    // Движок корзину не читает, так что мод либо ещё есть целиком, либо уже убран целиком.
    const std::string trash = root + "/" + kTrash;
    [fm createDirectoryAtPath:ns(trash) withIntermediateDirectories:YES attributes:nil error:nil];
    std::vector<std::pair<std::string, std::string>> moved; // (куда, откуда)
    auto rollback = [&]() {
        for (auto it = moved.rbegin(); it != moved.rend(); ++it)
        {
            [fm createDirectoryAtPath:ns(it->second).stringByDeletingLastPathComponent
                withIntermediateDirectories:YES attributes:nil error:nil];
            [fm moveItemAtPath:ns(it->first) toPath:ns(it->second) error:nil];
        }
        moved.clear();
    };
    int seq = 0;
    std::vector<std::string> all = targets;
    all.insert(all.end(), extra.begin(), extra.end());
    for (const std::string& name : all)
    {
        if (g_cancel.load())
        {
            rollback();
            return -1;
        }
        set_text(name.substr(name.rfind('/') == std::string::npos ? 0 : name.rfind('/') + 1));
        const std::string from = root + "/" + name;
        if (![fm fileExistsAtPath:ns(from)])
            continue; // файл из журнала уже мог пропасть
        const std::string to = trash + "/m" + std::to_string(time(nullptr)) + "_" + std::to_string(seq++) + "_" +
            std::string(ns(name).lastPathComponent.UTF8String);
        NSError* err = nil;
        if (![fm moveItemAtPath:ns(from) toPath:ns(to) error:&err])
        {
            rollback();
            throw Failure{ "fail", name };
        }
        moved.push_back({ to, from });
    }
    // Этап 2: корзина стирается с живым счётчиком. Мод уже убран, отмена только прерывает стирание.
    set_phase("count");
    int total = 0;
    {
        NSDirectoryEnumerator* en = [fm enumeratorAtPath:ns(trash)];
        for (NSString* rel in en)
        {
            BOOL dir = NO;
            [fm fileExistsAtPath:[ns(trash) stringByAppendingPathComponent:rel] isDirectory:&dir];
            if (!dir && (++total % 100 == 0))
            {
                std::scoped_lock lk(g_lock);
                g_done = total;
            }
        }
    }
    {
        std::scoped_lock lk(g_lock);
        g_total = total;
        g_done = 0;
        g_pct = 0;
        g_phase = "delete";
    }
    g_cancel = false;
    NSArray<NSString*>* rels = [[fm enumeratorAtPath:ns(trash)] allObjects];
    // Сначала файлы (с конца списка -- глубокие раньше), затем пустые папки.
    for (NSString* rel in [rels reverseObjectEnumerator])
    {
        if (g_cancel.load())
            break;
        NSString* full = [ns(trash) stringByAppendingPathComponent:rel];
        BOOL dir = NO;
        [fm fileExistsAtPath:full isDirectory:&dir];
        if (!dir)
        {
            [fm removeItemAtPath:full error:nil];
            std::scoped_lock lk(g_lock);
            g_text = rel.lastPathComponent.UTF8String;
            ++g_done;
            if (total > 0)
                g_pct = g_done * 100 / total;
        }
    }
    if (!g_cancel.load())
        [fm removeItemAtPath:ns(trash) error:nil];
    [fm removeItemAtPath:ns(manifest_path(root)) error:nil];
    // Папку для модов движок и приложение ждут на месте всегда.
    [fm createDirectoryAtPath:ns(root + "/gamedata") withIntermediateDirectories:YES attributes:nil error:nil];
    std::scoped_lock lk(g_lock);
    return g_done;
}

// ---- Потоки и окно выбора -----------------------------------------------------------------------------------------------

// Фоновая работа с окном состояния: ошибка или отмена становятся состоянием «error»/«idle», игра их увидит.
void run_thread(std::function<void()> body)
{
    g_cancel = false;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        try
        {
            body();
            std::scoped_lock lk(g_lock);
            if (g_phase == "install" || g_phase == "finish")
            {
                if (g_job)
                {
                    g_report = g_job->report;
                    NSLog(@"OpenXRay: mod install: files %d, archives %d", g_job->report.files, g_job->report.archives);
                    delete_file(g_job->tmp);
                }
                g_phase = "done";
                end_scope();
            }
        }
        catch (const Cancelled&)
        {
            std::scoped_lock lk(g_lock);
            reset_locked(); // временная копия архива удалена -- в папке модов ничего не изменено
        }
        catch (const Failure& f)
        {
            end_scope();
            fail(f.code, f.detail);
        }
        catch (const std::exception& e)
        {
            end_scope();
            fail("fail", e.what());
        }
    });
}

UIViewController* top_view_controller()
{
    UIWindow* window = nil;
    for (UIScene* scene in UIApplication.sharedApplication.connectedScenes)
    {
        if (![scene isKindOfClass:UIWindowScene.class])
            continue;
        for (UIWindow* w in ((UIWindowScene*)scene).windows)
        {
            if (w.isKeyWindow)
            {
                window = w;
                break;
            }
        }
        if (!window)
            window = ((UIWindowScene*)scene).windows.firstObject;
        if (window)
            break;
    }
    UIViewController* vc = window.rootViewController;
    while (vc.presentedViewController)
        vc = vc.presentedViewController;
    return vc;
}
} // namespace

@interface XRModPicker : NSObject <UIDocumentPickerDelegate>
@property(nonatomic) BOOL folder;
@end

@implementation XRModPicker

- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls
{
    NSURL* url = urls.firstObject;
    if (!url)
    {
        std::scoped_lock lk(g_lock);
        reset_locked();
        return;
    }
    const BOOL tree = self.folder;
    set_phase(tree ? "scan" : "copy");
    if (tree)
    {
        // Доступ к папке нужен весь срок работы: сначала разбор, затем копирование файлов.
        if ([url startAccessingSecurityScopedResource])
            g_scoped = url;
    }
    run_thread([url, tree]() {
        const std::string dest = mods_root();
        [NSFileManager.defaultManager createDirectoryAtPath:ns(dest) withIntermediateDirectories:YES attributes:nil error:nil];
        std::shared_ptr<Job> job = tree ? analyze_folder(url, dest) : analyze_archive(url, dest);
        {
            std::scoped_lock lk(g_lock);
            g_job = job;
            g_report = job->report;
        }
        if (!job->conflicts.empty())
        {
            std::scoped_lock lk(g_lock);
            g_total = int(job->conflicts.size());
            std::string d;
            for (size_t i = 0; i < job->conflicts.size() && i < 4; ++i)
            {
                const std::string& c = job->conflicts[i];
                if (i)
                    d += ';';
                d += c.substr(c.rfind('/') == std::string::npos ? 0 : c.rfind('/') + 1);
            }
            g_detail = d;
            g_phase = "conflict";
        }
        else
        {
            set_phase("install");
            install(job, dest);
        }
    });
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller
{
    std::scoped_lock lk(g_lock);
    reset_locked(); // окно выбора закрыли, ничего не выбрав
}
@end

namespace
{
XRModPicker* g_picker = nil;

void present_picker(bool folder)
{
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!g_picker)
            g_picker = [XRModPicker new];
        g_picker.folder = folder;
        UIDocumentPickerViewController* picker = [[UIDocumentPickerViewController alloc]
            initForOpeningContentTypes:@[ folder ? UTTypeFolder : UTTypeItem ]
                                asCopy:NO];
        picker.delegate = g_picker;
        picker.allowsMultipleSelection = NO;
        UIViewController* top = top_view_controller();
        if (!top)
        {
            fail("fail", "no window");
            return;
        }
        [top presentViewController:picker animated:YES completion:nil];
    });
}
} // namespace

// Зовёт игра (mods_inst_cmd): pick_archive, pick_folder, replace, cancel, ack, delete.
extern "C" void xr_ios_mod_command(const char* cmd)
{
    if (!cmd)
        return;
    @autoreleasepool
    {
        const std::string c = cmd;
        if (c == "pick_archive" || c == "pick_folder")
        {
            {
                std::scoped_lock lk(g_lock);
                if (is_active_locked())
                    return;
            }
            ui_begin("pick");
            present_picker(c == "pick_folder");
        }
        else if (c == "replace")
        {
            std::shared_ptr<Job> job;
            {
                std::scoped_lock lk(g_lock);
                if (g_phase != "conflict" || !g_job)
                    return;
                job = g_job;
                g_phase = "install";
            }
            run_thread([job]() { install(job, mods_root()); });
        }
        else if (c == "delete")
        {
            {
                std::scoped_lock lk(g_lock);
                if (is_active_locked())
                    return;
            }
            ui_begin("delete");
            run_thread([]() {
                const int n = delete_mods(mods_root());
                if (n >= 0)
                {
                    NSLog(@"OpenXRay: mods deleted, files %d", n);
                    std::scoped_lock lk(g_lock);
                    g_done = n;
                    g_phase = "deleted";
                }
                else
                {
                    std::scoped_lock lk(g_lock);
                    g_cancel = false;
                    reset_locked();
                }
            });
        }
        else if (c == "cancel")
        {
            g_cancel = true;
            std::scoped_lock lk(g_lock);
            // Фоновые фазы сами заметят флаг; остальные закрываем сразу.
            if (!(g_phase == "copy" || g_phase == "scan" || g_phase == "install" || g_phase == "finish" || g_phase == "delete" ||
                    g_phase == "count"))
                reset_locked();
        }
        else if (c == "ack")
        {
            std::scoped_lock lk(g_lock);
            if (!is_active_locked())
                reset_locked();
        }
    }
}

// Строка состояния для окна установки (mods_inst_poll -> modStatus на Android). UTF-8.
extern "C" bool xr_ios_mod_status(char* out, size_t size)
{
    std::string s;
    {
        std::scoped_lock lk(g_lock);
        const std::string& p = g_phase;
        if (p == "copy" || p == "scan")
            s = p + "|" + std::to_string(g_pct) + "|" + clean(g_text, 40);
        else if (p == "install" || p == "delete" || p == "finish")
            s = p + "|" + std::to_string(g_pct) + "|" + clean(g_text, 40) + "|" + std::to_string(g_done) + "|" +
                std::to_string(g_total);
        else if (p == "count")
            s = "count|0||" + std::to_string(g_done) + "|0";
        else if (p == "conflict")
            s = "conflict|" + std::to_string(g_total) + "|" + clean(g_detail, 120, true);
        else if (p == "done")
            s = "done|" + std::to_string(g_report.files) + "|" + std::to_string(g_report.archives) + "|" +
                (g_report.skippedBin ? "1" : "0") + "|" + std::to_string(g_report.variants);
        else if (p == "deleted")
            s = "deleted|" + std::to_string(g_done);
        else if (p == "error")
            s = "error|" + clean(g_text, 24) + "|" + clean(g_detail, 90);
        else
            s = p;
    }
    strlcpy(out, s.c_str(), size);
    return true;
}
