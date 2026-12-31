// iOS application shell: what MainActivity.kt and ImeOverlay.kt do on Android.
//
// The engine runs on the main thread here (SDL's UIKit backend calls SDL_main
// from applicationDidFinishLaunching), so UIKit can be used directly from the
// engine's calls; delegate callbacks arrive while SDL pumps the run loop.
//
// Deliberately free of engine headers: Platform*.inl typedefs BOOL as int32_t,
// Objective-C has its own BOOL. The engine sees only the extern "C" functions.
//
//   xr_ios_prepare      -- before the engine starts: storage layout, environment
//                          (XRAY_APP_PATH, XR_USER_ROOT, XR_DEVICE_*), audio session,
//                          launch arguments from the bundle;
//   xr_ios_call_bool    -- isAudioFocusLost, hasModsAccess;
//   xr_ios_call         -- exitAnimated, requestModsAccess, imeShow/imeHide,
//                          touchLayoutExport/touchLayoutImport;
//   xr_ios_ime_take     -- text of the input field above the keyboard, if it changed.

#import <UIKit/UIKit.h>
#import <AVFoundation/AVFoundation.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <Security/Security.h>

#include <SDL.h>

#include <atomic>
#include <mutex>
#include <string>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
std::atomic<bool> g_audio_interrupted{ false };

std::mutex g_ime_lock;
std::string g_ime_pending;
bool g_ime_has_pending = false;

void set_env(const char* name, NSString* value)
{
    setenv(name, value ? value.UTF8String : "", 1);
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

[[noreturn]] void fatal_error_and_exit(NSString* title, NSString* message)
{
    UIWindow* errorWindow = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    UIViewController* errorController = [UIViewController new];
    errorController.view.backgroundColor = UIColor.blackColor;
    errorWindow.rootViewController = errorController;
    errorWindow.windowLevel = UIWindowLevelAlert;
    [errorWindow makeKeyAndVisible];

    UIAlertController* errorAlert = [UIAlertController alertControllerWithTitle:title
        message:message preferredStyle:UIAlertControllerStyleAlert];
    [errorAlert addAction:[UIAlertAction actionWithTitle:@"Закрыть / Close" style:UIAlertActionStyleDestructive
        handler:^(UIAlertAction*) { _exit(EXIT_FAILURE); }]];
    [errorController presentViewController:errorAlert animated:NO completion:nil];
    while (true)
        [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode
            beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.1]];
}

// zip без сжатия (журналы небольшие): локальные заголовки, центральный каталог, CRC-32 своей таблицей.
uint32_t crc32_update(uint32_t crc, const uint8_t* p, size_t n)
{
    static uint32_t table[256];
    static bool ready = false;
    if (!ready)
    {
        for (uint32_t i = 0; i < 256; ++i)
        {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = true;
    }
    crc = ~crc;
    while (n--)
        crc = table[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

bool write_stored_zip(NSString* zipPath, NSArray<NSString*>* files)
{
    NSMutableData* out = [NSMutableData data];
    NSMutableData* dir = [NSMutableData data];
    auto put16 = [](NSMutableData* d, uint16_t v) { [d appendBytes:&v length:2]; };
    auto put32 = [](NSMutableData* d, uint32_t v) { [d appendBytes:&v length:4]; };
    uint16_t count = 0;
    for (NSString* path in files)
    {
        NSData* data = [NSData dataWithContentsOfFile:path];
        if (!data || data.length > 0x7FFFFFFF)
            continue;
        NSData* name = [path.lastPathComponent dataUsingEncoding:NSUTF8StringEncoding];
        const uint32_t crc = crc32_update(0, (const uint8_t*)data.bytes, data.length);
        // Время файла в формате MS-DOS (без этого проводник показывает 1 января 1980).
        NSDate* mtime = [NSFileManager.defaultManager attributesOfItemAtPath:path error:nil].fileModificationDate ?: NSDate.date;
        NSDateComponents* c = [NSCalendar.currentCalendar components:(NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay |
            NSCalendarUnitHour | NSCalendarUnitMinute | NSCalendarUnitSecond) fromDate:mtime];
        const uint16_t dtime = uint16_t((c.hour << 11) | (c.minute << 5) | (c.second / 2));
        const uint16_t ddate = uint16_t(((c.year - 1980) << 9) | (c.month << 5) | c.day);
        const uint32_t offset = (uint32_t)out.length;
        put32(out, 0x04034B50); put16(out, 20); put16(out, 0x0800); put16(out, 0); put16(out, dtime); put16(out, ddate);
        put32(out, crc); put32(out, (uint32_t)data.length); put32(out, (uint32_t)data.length);
        put16(out, (uint16_t)name.length); put16(out, 0);
        [out appendData:name];
        [out appendData:data];
        put32(dir, 0x02014B50); put16(dir, 20); put16(dir, 20); put16(dir, 0x0800); put16(dir, 0); put16(dir, dtime); put16(dir, ddate);
        put32(dir, crc); put32(dir, (uint32_t)data.length); put32(dir, (uint32_t)data.length);
        put16(dir, (uint16_t)name.length); put16(dir, 0); put16(dir, 0); put16(dir, 0); put16(dir, 0); put32(dir, 0);
        put32(dir, offset);
        [dir appendData:name];
        ++count;
    }
    if (!count)
        return false;
    const uint32_t dirOffset = (uint32_t)out.length;
    [out appendData:dir];
    put32(out, 0x06054B50); put16(out, 0); put16(out, 0); put16(out, count); put16(out, count);
    put32(out, (uint32_t)dir.length); put32(out, dirOffset); put16(out, 0);
    return [out writeToFile:zipPath atomically:YES];
}

// Имя устройства для имён сохранений, как sanitizeName() у Android: буквы, цифры, пробел и немногие знаки.
// С iOS 16 UIDevice.name без особого разрешения -- просто «iPhone»/«iPad»; этого достаточно.
NSString* device_name()
{
    NSString* raw = UIDevice.currentDevice.name ?: @"iPhone";
    NSMutableString* out = [NSMutableString string];
    for (NSUInteger i = 0; i < raw.length; ++i)
    {
        const unichar c = [raw characterAtIndex:i];
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            (c >= 0x410 && c <= 0x44F) || c == 0x401 || c == 0x451 || c == 0x404 || c == 0x454 || c == 0x406 ||
            c == 0x456 || c == 0x407 || c == 0x457 || c == 0x490 || c == 0x491 || c == ' ' || c == '-' || c == '_' ||
            c == '(' || c == ')' || c == '+' || c == '!';
        if (ok)
            [out appendFormat:@"%C", c];
    }
    NSString* name = [out stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];
    if (name.length > 40)
        name = [name substringToIndex:40];
    return name.length ? name : @"iPhone";
}

// Папка ресурсов, в которую можно писать. Данные игры лежат в бандле (Data/), а бандл только для чтения; движок же
// пишет рядом с fsgame.ltx журналы (xr_events.log и т. п.). Здесь -- ссылки на всё содержимое Data/: читать как
// из бандла, писать -- в эту папку. Путь к бандлу меняется с каждой установкой, поэтому ссылки пересоздаются при
// каждом запуске (это мгновенно; данные не копируются).
NSString* prepare_resource_root(NSString* data)
{
    NSFileManager* fm = NSFileManager.defaultManager;
    NSString* support = [NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).firstObject
        stringByAppendingPathComponent:@"Game"];
    [fm createDirectoryAtPath:support withIntermediateDirectories:YES attributes:nil error:nil];

    // Старые ссылки (прежняя установка) -- прочь; свои файлы движка (журналы) остаются.
    for (NSString* name in [fm contentsOfDirectoryAtPath:support error:nil])
    {
        NSString* path = [support stringByAppendingPathComponent:name];
        struct stat itemStat{};
        // lstat detects the link itself; stat/attributes may follow it.
        if (lstat(path.fileSystemRepresentation, &itemStat) == 0 && S_ISLNK(itemStat.st_mode))
            unlink(path.fileSystemRepresentation);
    }
    NSMutableArray<NSString*>* resourceLinkFailures = [NSMutableArray array];
    for (NSString* name in [fm contentsOfDirectoryAtPath:data error:nil])
    {
        if ([name isEqualToString:@"ios_args.txt"])
            continue;
        NSString* link = [support stringByAppendingPathComponent:name];
        NSString* target = [data stringByAppendingPathComponent:name];
        if ([fm fileExistsAtPath:link])
        {
            NSLog(@"OpenXRay: %@ already exists as a real file, bundle copy not linked", link);
            continue;
        }
        if (symlink(target.fileSystemRepresentation, link.fileSystemRepresentation) != 0)
        {
            const int linkError = errno;
            [resourceLinkFailures addObject:[NSString stringWithFormat:@"%@ (errno %d)", name, linkError]];
        }
    }
    if (resourceLinkFailures.count)
        fatal_error_and_exit(@"Game resources / Ресурсы игры",
            [NSString stringWithFormat:@"Не удалось подключить игровые файлы: %@. Освободите место и переустановите IPA.\n\nCould not mount game files: %@. Free storage and reinstall the IPA.",
                [resourceLinkFailures componentsJoinedByString:@", "],
                [resourceLinkFailures componentsJoinedByString:@", "]]);
    NSString* descriptor = [support stringByAppendingPathComponent:@"fsgame.ltx"];
    NSString* defaultDescriptor = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"PortData/fsgame.ltx"];
    if (![fm isReadableFileAtPath:descriptor] && [fm isReadableFileAtPath:defaultDescriptor])
    {
        if (symlink(defaultDescriptor.fileSystemRepresentation, descriptor.fileSystemRepresentation) != 0)
            fatal_error_and_exit(@"Game resources / Ресурсы игры",
                @"Не удалось подключить PortData/fsgame.ltx. Переустановите IPA.\n\nCould not mount PortData/fsgame.ltx. Reinstall the IPA.");
    }
    // Mount bundled engine resources without modifying the player's original files.
    NSString* port = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"PortData/gamedata"];
    BOOL portIsDirectory = NO;
    if (![fm fileExistsAtPath:port isDirectory:&portIsDirectory] || !portIsDirectory)
        fatal_error_and_exit(@"Mobile resources / Мобильные ресурсы",
            @"В IPA отсутствует PortData/gamedata. Переустановите IPA.\n\nPortData/gamedata is missing from this IPA. Reinstall it.");
    if ([fm fileExistsAtPath:port])
    {
        NSString* merged = [support stringByAppendingPathComponent:@"gamedata"];
        NSString* generated = [support stringByAppendingPathComponent:@".port-gamedata"];
        NSMutableArray<NSString*>* sources = [NSMutableArray array];
        [sources addObject:[data stringByAppendingPathComponent:@"gamedata"]];

        // Preserve a real gamedata directory left by an older build or created by
        // the player. Move it out of the mount point; never delete its contents.
        struct stat mergedStat{};
        if (lstat(merged.fileSystemRepresentation, &mergedStat) == 0 && !S_ISLNK(mergedStat.st_mode))
        {
            NSString* backup = [support stringByAppendingPathComponent:
                [NSString stringWithFormat:@".port-user-gamedata-%@", [[NSUUID UUID] UUIDString]]];
            if (rename(merged.fileSystemRepresentation, backup.fileSystemRepresentation) == 0)
                [sources addObject:backup];
            else
            {
                const int preserveError = errno;
                fatal_error_and_exit(@"Game resources / Ресурсы игры",
                    [NSString stringWithFormat:@"Не удалось сохранить существующую папку %@ (errno %d). Данные не удалены.\n\nCould not preserve existing folder %@ (errno %d). No user data was deleted.",
                        merged, preserveError, merged, preserveError]);
            }
        }

        // Include previously preserved user directories on every launch.
        for (NSString* name in [fm contentsOfDirectoryAtPath:support error:nil])
        {
            if (![name hasPrefix:@".port-user-gamedata-"])
                continue;
            NSString* path = [support stringByAppendingPathComponent:name];
            BOOL isDirectory = NO;
            if ([fm fileExistsAtPath:path isDirectory:&isDirectory] && isDirectory && ![sources containsObject:path])
                [sources addObject:path];
        }

        // PortData carries the mobile renderer shaders, scripts and UI resources.
        // Add it last so the packaged mobile layer overrides stale extracted copies.
        [sources addObject:port];

        [fm removeItemAtPath:generated error:nil];
        NSError* directoryError = nil;
        if (![fm createDirectoryAtPath:generated withIntermediateDirectories:YES attributes:nil error:&directoryError])
            fatal_error_and_exit(@"Mobile resources / Мобильные ресурсы",
                [NSString stringWithFormat:@"Не удалось создать временную папку ресурсов: %@.\n\nCould not create PortData staging directory: %@.",
                    directoryError, directoryError]);

        for (NSString* source in sources)
        {
            NSDirectoryEnumerator* enumerator = [fm enumeratorAtPath:source];
            if (!enumerator)
                continue;
            for (NSString* rel in enumerator)
            {
                NSString* target = [source stringByAppendingPathComponent:rel];
                NSString* dest = [generated stringByAppendingPathComponent:rel];
                BOOL sourceIsDirectory = NO;
                if (![fm fileExistsAtPath:target isDirectory:&sourceIsDirectory])
                    continue;

                BOOL destIsDirectory = NO;
                BOOL destExists = [fm fileExistsAtPath:dest isDirectory:&destIsDirectory];
                if (sourceIsDirectory)
                {
                    if (destExists && !destIsDirectory)
                        [fm removeItemAtPath:dest error:nil];
                    NSError* createError = nil;
                    if (![fm createDirectoryAtPath:dest withIntermediateDirectories:YES attributes:nil error:&createError])
                        fatal_error_and_exit(@"Mobile resources / Мобильные ресурсы",
                            [NSString stringWithFormat:@"Не удалось создать папку %@: %@.\n\nCould not create PortData directory %@: %@.",
                                dest, createError, dest, createError]);
                    continue;
                }

                if (destExists)
                    [fm removeItemAtPath:dest error:nil];
                NSError* parentError = nil;
                if (![fm createDirectoryAtPath:dest.stringByDeletingLastPathComponent
                    withIntermediateDirectories:YES attributes:nil error:&parentError])
                    fatal_error_and_exit(@"Mobile resources / Мобильные ресурсы",
                        [NSString stringWithFormat:@"Не удалось создать папку для ресурса %@: %@.\n\nCould not create PortData parent for %@: %@.",
                            rel, parentError, rel, parentError]);

                if (symlink(target.fileSystemRepresentation, dest.fileSystemRepresentation) != 0)
                {
                    const int linkError = errno;
                    NSError* copyError = nil;
                    if (![fm copyItemAtPath:target toPath:dest error:&copyError])
                        fatal_error_and_exit(@"Mobile resources / Мобильные ресурсы",
                            [NSString stringWithFormat:@"Не удалось подключить ресурс %@ (symlink errno=%d, copy error=%@).\n\nCould not mount PortData file %@ (symlink errno=%d, copy error=%@).",
                                rel, linkError, copyError, rel, linkError, copyError]);
                }
            }
        }

        // The general game-data linker above also links Data/gamedata here.
        // Remove only that mount symlink before replacing it with the merged overlay.
        struct stat existingMountStat{};
        if (lstat(merged.fileSystemRepresentation, &existingMountStat) == 0 &&
            S_ISLNK(existingMountStat.st_mode) && unlink(merged.fileSystemRepresentation) != 0)
        {
            const int unlinkError = errno;
            fatal_error_and_exit(@"Mobile resources / Мобильные ресурсы",
                [NSString stringWithFormat:@"Не удалось обновить ссылку gamedata (errno %d).\n\nCould not replace the gamedata mount symlink (errno %d).",
                    unlinkError, unlinkError]);
        }

        // Prefer a cheap directory symlink. If unavailable, move the staged
        // directory itself into place so the overlay is still mounted.
        if (symlink(generated.fileSystemRepresentation, merged.fileSystemRepresentation) != 0)
        {
            const int linkError = errno;
            NSError* moveError = nil;
            if (![fm moveItemAtPath:generated toPath:merged error:&moveError])
                fatal_error_and_exit(@"Mobile resources / Мобильные ресурсы",
                    [NSString stringWithFormat:@"Не удалось смонтировать gamedata %@ (symlink errno=%d, move error=%@).\n\nCould not mount merged gamedata %@ (symlink errno=%d, move error=%@).",
                        merged, linkError, moveError, merged, linkError, moveError]);
            else
                NSLog(@"OpenXRay: bundled port resources mounted as a real directory");
        }
        else
            NSLog(@"OpenXRay: bundled port resources mounted");

        BOOL mergedIsDirectory = NO;
        if (![fm fileExistsAtPath:merged isDirectory:&mergedIsDirectory] || !mergedIsDirectory)
            fatal_error_and_exit(@"Mobile resources / Мобильные ресурсы",
                @"Не удалось смонтировать папку gamedata. Переустановите IPA.\n\nThe merged gamedata directory could not be mounted. Reinstall the IPA.");

        // Fail here with a useful message instead of crashing later in SelectRenderer.
        // Vulkan uses GLSL from shaders/gl and shaders/gl_r1 on iOS.
        for (NSString* shaderFolder in @[@"gl", @"gl_r1"])
        {
            NSString* shaderPath = [[merged stringByAppendingPathComponent:@"shaders"]
                stringByAppendingPathComponent:shaderFolder];
            BOOL shaderIsDirectory = NO;
            BOOL hasShaderSource = NO;
            for (NSString* name in [fm contentsOfDirectoryAtPath:shaderPath error:nil])
            {
                if ([name hasSuffix:@".vs"] || [name hasSuffix:@".ps"])
                {
                    hasShaderSource = YES;
                    break;
                }
            }
            if (![fm fileExistsAtPath:shaderPath isDirectory:&shaderIsDirectory] ||
                !shaderIsDirectory || !hasShaderSource)
                fatal_error_and_exit(@"Mobile shaders / Мобильные шейдеры",
                    [NSString stringWithFormat:@"Не найдены исходники шейдеров %@. Переустановите IPA.\n\nRequired shader sources are missing from PortData: %@. Reinstall the IPA.",
                        shaderFolder, shaderFolder]);
        }
    }
    // Резервное копирование iCloud здесь ни к чему: всё восстановимо из бандла.
    NSURL* url = [NSURL fileURLWithPath:support isDirectory:YES];
    [url setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:nil];
    return support;
}

void setup_audio_session()
{
    AVAudioSession* session = AVAudioSession.sharedInstance;
    // Как на Android: звук игры слышен и в беззвучном режиме (там у медиа его нет); музыка игрока уже играет --
    // звучим вместе с ней, а не обрываем её.
    const AVAudioSessionCategoryOptions options = session.isOtherAudioPlaying ? AVAudioSessionCategoryOptionMixWithOthers : 0;
    [session setCategory:AVAudioSessionCategoryPlayback withOptions:options error:nil];
    [session setActive:YES error:nil];
    [NSNotificationCenter.defaultCenter addObserverForName:AVAudioSessionInterruptionNotification
                                                    object:session
                                                     queue:nil
                                                usingBlock:^(NSNotification* note) {
        const auto type = AVAudioSessionInterruptionType([note.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue]);
        if (type == AVAudioSessionInterruptionTypeBegan)
            g_audio_interrupted = true;
        else
        {
            [AVAudioSession.sharedInstance setActive:YES error:nil];
            g_audio_interrupted = false;
        }
    }];
    // Уход в фон iOS оформляет как начало прерывания звука, а конца прерывания при возвращении не присылает: флаг
    // оставался поднятым, и движок держал звук на паузе («после сворачивания звук пропадает»). Вернулись на экран --
    // сессию снова включаем и прерывание снимаем (звонок, если он идёт, пришлёт начало прерывания заново).
    [NSNotificationCenter.defaultCenter addObserverForName:UIApplicationDidBecomeActiveNotification
                                                    object:nil
                                                     queue:nil
                                                usingBlock:^(NSNotification*) {
        [AVAudioSession.sharedInstance setActive:YES error:nil];
        g_audio_interrupted = false;
    }];
}

void push_enter_key()
{
    SDL_Event e{};
    e.type = SDL_KEYDOWN;
    e.key.state = SDL_PRESSED;
    e.key.keysym.scancode = SDL_SCANCODE_RETURN;
    e.key.keysym.sym = SDLK_RETURN;
    SDL_PushEvent(&e);
    e.type = SDL_KEYUP;
    e.key.state = SDL_RELEASED;
    SDL_PushEvent(&e);
}
} // namespace

// --- Поле ввода над клавиатурой ---------------------------------------------------------------------------------
// Как ImeOverlay.kt: клавиатура работает с настоящим полем UIKit (подсказки, исправления, вставка), движок раз в
// кадр забирает весь текст; Return -- клавиша Enter для игры. Клавиатуру убрали -- убираем и поле.

@interface XRImeOverlay : NSObject <UITextFieldDelegate>
@property(nonatomic, strong) UIView* bar;
@property(nonatomic, strong) UITextField* field;
@property(nonatomic) BOOL suppress;
@end

@implementation XRImeOverlay

- (void)createIn:(UIView*)host
{
    self.bar = [[UIView alloc] initWithFrame:CGRectZero];
    self.bar.backgroundColor = [UIColor colorWithWhite:0 alpha:0.63];
    self.bar.hidden = YES;
    self.field = [[UITextField alloc] initWithFrame:CGRectZero];
    self.field.backgroundColor = [UIColor colorWithRed:24 / 255.0 green:22 / 255.0 blue:20 / 255.0 alpha:0.92];
    self.field.textColor = [UIColor colorWithRed:240 / 255.0 green:217 / 255.0 blue:182 / 255.0 alpha:1];
    self.field.font = [UIFont systemFontOfSize:20];
    self.field.returnKeyType = UIReturnKeyDone;
    self.field.autocorrectionType = UITextAutocorrectionTypeDefault;
    self.field.keyboardAppearance = UIKeyboardAppearanceDark;
    self.field.delegate = self;
    UIView* pad = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 10, 10)];
    self.field.leftView = pad;
    self.field.leftViewMode = UITextFieldViewModeAlways;
    [self.field addTarget:self action:@selector(changed) forControlEvents:UIControlEventEditingChanged];
    [self.bar addSubview:self.field];
    [host addSubview:self.bar];

    NSNotificationCenter* nc = NSNotificationCenter.defaultCenter;
    [nc addObserver:self selector:@selector(keyboardFrame:) name:UIKeyboardWillChangeFrameNotification object:nil];
    [nc addObserver:self selector:@selector(keyboardHide:) name:UIKeyboardWillHideNotification object:nil];
}

- (void)layoutAboveKeyboard:(CGRect)keyboard
{
    UIView* host = self.bar.superview;
    if (!host)
        return;
    const CGRect kb = [host convertRect:keyboard fromView:nil];
    const CGFloat h = 48;
    const CGFloat top = (kb.size.height > 0 ? kb.origin.y : host.bounds.size.height) - h;
    const UIEdgeInsets safe = host.safeAreaInsets;
    self.bar.frame = CGRectMake(0, top, host.bounds.size.width, h);
    self.field.frame = CGRectMake(safe.left + 6, 4, host.bounds.size.width - safe.left - safe.right - 12, h - 8);
}

- (void)keyboardFrame:(NSNotification*)note
{
    if (!self.bar.hidden)
        [self layoutAboveKeyboard:[note.userInfo[UIKeyboardFrameEndUserInfoKey] CGRectValue]];
}

- (void)keyboardHide:(NSNotification*)note
{
    if (!self.bar.hidden && self.field.isFirstResponder)
        [self hide];
}

- (void)changed
{
    if (self.suppress)
        return;
    std::scoped_lock guard(g_ime_lock);
    g_ime_pending = self.field.text.UTF8String ?: "";
    g_ime_has_pending = true;
}

- (BOOL)textFieldShouldReturn:(UITextField*)textField
{
    // Сначала текст (движок заберёт его в этом же кадре), потом Enter.
    {
        std::scoped_lock guard(g_ime_lock);
        g_ime_pending = textField.text.UTF8String ?: "";
        g_ime_has_pending = true;
    }
    push_enter_key();
    return NO;
}

- (void)show:(NSString*)text
{
    UIViewController* vc = top_view_controller();
    if (!vc)
        return;
    if (!self.bar)
        [self createIn:vc.view];
    else if (self.bar.superview != vc.view)
        [vc.view addSubview:self.bar];
    self.suppress = YES;
    if (![self.field.text isEqualToString:text])
        self.field.text = text;
    self.suppress = NO;
    [self layoutAboveKeyboard:CGRectZero];
    self.bar.hidden = NO;
    [self.bar.superview bringSubviewToFront:self.bar];
    [self.field becomeFirstResponder];
}

- (void)hide
{
    if (!self.bar)
        return;
    [self.field resignFirstResponder];
    self.bar.hidden = YES;
    std::scoped_lock guard(g_ime_lock);
    g_ime_has_pending = false;
}
@end

// --- Файл раскладки: «Сохранить/Загрузить файл раскладки» -----------------------------------------------------
// Как ACTION_CREATE_DOCUMENT / ACTION_OPEN_DOCUMENT у MainActivity: системное окно выбора места (Файлы, iCloud).

@interface XRLayoutPicker : NSObject <UIDocumentPickerDelegate>
@property(nonatomic, copy) NSString* importTo;
@end

@implementation XRLayoutPicker

- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls
{
    NSString* to = self.importTo;
    self.importTo = nil;
    if (!to || !urls.count)
        return; // сохранение: файл уже записан самим окном выбора
    NSURL* from = urls.firstObject;
    const BOOL scoped = [from startAccessingSecurityScopedResource];
    NSData* data = [NSData dataWithContentsOfURL:from];
    if (scoped)
        [from stopAccessingSecurityScopedResource];
    if (!data)
    {
        NSLog(@"OpenXRay: layout file could not be read: %@", from);
        return;
    }
    // Как у Android: во временный .part, затем переименование -- движок подхватит только целый файл.
    NSString* part = [to stringByAppendingString:@".part"];
    if ([data writeToFile:part atomically:NO])
    {
        unlink(to.fileSystemRepresentation);
        rename(part.fileSystemRepresentation, to.fileSystemRepresentation);
    }
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller
{
    self.importTo = nil;
}
@end

namespace
{
XRImeOverlay* g_ime = nil;
XRLayoutPicker* g_picker = nil;

void layout_export(NSString* path)
{
    // Окно выбора берёт копию файла под тем именем, которое увидит игрок.
    NSString* tmp = [NSTemporaryDirectory() stringByAppendingPathComponent:@"stalker_touch_layout.ltx"];
    unlink(tmp.fileSystemRepresentation);
    if (![NSFileManager.defaultManager copyItemAtPath:path toPath:tmp error:nil])
        return;
    if (!g_picker)
        g_picker = [XRLayoutPicker new];
    g_picker.importTo = nil;
    UIDocumentPickerViewController* picker =
        [[UIDocumentPickerViewController alloc] initForExportingURLs:@[ [NSURL fileURLWithPath:tmp] ] asCopy:YES];
    picker.delegate = g_picker;
    [top_view_controller() presentViewController:picker animated:YES completion:nil];
}

void layout_import(NSString* path)
{
    if (!g_picker)
        g_picker = [XRLayoutPicker new];
    g_picker.importTo = path;
    UIDocumentPickerViewController* picker =
        [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ UTTypeItem ] asCopy:YES];
    picker.delegate = g_picker;
    [top_view_controller() presentViewController:picker animated:YES completion:nil];
}
} // namespace

// --- Сигнал «играет сейчас» ----------------------------------------------------------------------------------------
// Как SiteLink.sendPing на Android: раз в 150 с, пока игра на экране, GET /api/ping.php. На сайт уходит только случайный
// номер установки, общий номер устройства для частей (identifierForVendor), ключ игры и версия с меткой «iOS».
// Сначала https, при неудаче -- http (у части игроков https к хостингу не открывается). Отключение: ключ sitelink_ping = NO
// в NSUserDefaults.
namespace
{
NSTimer* g_ping_timer = nil;

NSString* ping_game()
{
    // The embedded per-game argument survives third-party IPA re-signing.
    NSString* args = [NSString stringWithContentsOfFile:[[NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"Data"]
                                                            stringByAppendingPathComponent:@"ios_args.txt"]
                                               encoding:NSUTF8StringEncoding error:nil];
    for (NSString* tok in [args componentsSeparatedByCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet])
    {
        if ([tok isEqualToString:@"-cs"])
            return @"cs";
        if ([tok isEqualToString:@"-soc"])
            return @"soc";
        if ([tok isEqualToString:@"-cop"])
            return @"cop";
    }

    // Display name is also packaged with the game and is not tied to signing.
    NSString* name = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleDisplayName"] ?: @"";
    NSString* lowerName = name.lowercaseString;
    if ([lowerName containsString:@"clear sky"])
        return @"cs";
    if ([lowerName containsString:@"call of pripyat"])
        return @"cop";
    if ([lowerName containsString:@"shadow of chernobyl"])
        return @"soc";

    // Last-resort compatibility fallback for old packages.
    NSString* b = NSBundle.mainBundle.bundleIdentifier ?: @"";
    if ([b containsString:@"clearsky"])
        return @"cs";
    if ([b containsString:@"callofpripyat"])
        return @"cop";
    if ([b containsString:@"shadowofchernobyl"])
        return @"soc";
    return nil;
}

NSString* ping_install_id()
{
    NSUserDefaults* d = NSUserDefaults.standardUserDefaults;
    NSString* sid = [d stringForKey:@"sitelink_id"];
    if (sid.length >= 16)
        return sid;
    NSMutableString* s = [NSMutableString string];
    for (int i = 0; i < 16; ++i)
        [s appendFormat:@"%02x", arc4random_uniform(256)];
    [d setObject:s forKey:@"sitelink_id"];
    return s;
}

void ping_send(NSArray<NSString*>* hosts, NSString* query)
{
    if (!hosts.count)
        return;
    NSURL* url = [NSURL URLWithString:[NSString stringWithFormat:@"%@/api/ping.php?%@", hosts.firstObject, query]];
    NSMutableURLRequest* req = [NSMutableURLRequest requestWithURL:url];
    req.timeoutInterval = 4;
    req.cachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
    NSArray<NSString*>* rest = [hosts subarrayWithRange:NSMakeRange(1, hosts.count - 1)];
    [[NSURLSession.sharedSession dataTaskWithRequest:req
                                   completionHandler:^(NSData*, NSURLResponse* resp, NSError* err) {
                                       const NSInteger code = [resp isKindOfClass:NSHTTPURLResponse.class] ? ((NSHTTPURLResponse*)resp).statusCode : 0;
                                       if ((err || code >= 400) && rest.count)
                                           ping_send(rest, query);
                                   }] resume];
}

void ping_now()
{
    NSString* game = ping_game();
    NSUserDefaults* d = NSUserDefaults.standardUserDefaults;
    if (!game || ([d objectForKey:@"sitelink_ping"] && ![d boolForKey:@"sitelink_ping"]))
        return;
    NSString* vendor = [[UIDevice.currentDevice.identifierForVendor.UUIDString stringByReplacingOccurrencesOfString:@"-" withString:@""] lowercaseString];
    NSString* ver = [NSBundle.mainBundle objectForInfoDictionaryKey:@"XRVersionName"]
        ?: [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"] ?: @"";
    NSString* v = [[ver stringByAppendingString:@" iOS"] stringByAddingPercentEncodingWithAllowedCharacters:NSCharacterSet.URLQueryAllowedCharacterSet];
    NSMutableString* q = [NSMutableString stringWithFormat:@"id=%@&g=%@", ping_install_id(), game];
    if (vendor.length)
        [q appendFormat:@"&u=%@", vendor];
    [q appendFormat:@"&v=%@&p=ios", v];
    ping_send(@[ @"https://mobilestalker.ru", @"http://mobilestalker.ru" ], q);
}

void setup_site_ping()
{
    NSNotificationCenter* nc = NSNotificationCenter.defaultCenter;
    void (^start)(NSNotification*) = ^(NSNotification*) {
        [g_ping_timer invalidate];
        ping_now();
        g_ping_timer = [NSTimer scheduledTimerWithTimeInterval:150 repeats:YES block:^(NSTimer*) { ping_now(); }];
    };
    [nc addObserverForName:UIApplicationDidBecomeActiveNotification object:nil queue:NSOperationQueue.mainQueue usingBlock:start];
    [nc addObserverForName:UIApplicationWillResignActiveNotification object:nil queue:NSOperationQueue.mainQueue
                usingBlock:^(NSNotification*) {
                    [g_ping_timer invalidate];
                    g_ping_timer = nil;
                }];
    if (UIApplication.sharedApplication.applicationState == UIApplicationStateActive)
        start(nil);
}
} // namespace

// --- Окно «Вышло обновление» при запуске -------------------------------------------------------------------------
// Как LauncherActivity.preLaunchUpdate на Android: до загрузки движка спрашиваем сайт о последней версии этой части
// для iOS (GET /api/version.php?g=ios-<игра>&s=1, ответ подписан тем же ключом, что и у Android) и, если на сайте
// версия новее установленной, показываем окно с кнопками «Скачать на сайте» и «Позже». Скачать IPA прямо из
// приложения iOS не даёт: окно открывает страницу сайта в Safari. «Позже» молчит сутки. Нет сети или подпись не сошлась --
// окна нет, игра запускается как обычно. Проверка окна без новой версии на сайте: пустой файл update_test в «Документах».
namespace
{
NSString* const kUpdatePubKey = @"MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEu9rD8RQ2ZDt/rX08/k/zsVtNCjC1Tg3Wc144ygyJP9lnLQ0WXTGxBrVDHkkPQ5rZBzfYr/IQhLyPDBZkdN58EQ==";

bool update_signature_ok(NSString* data, NSString* sigB64)
{
    NSData* spki = [[NSData alloc] initWithBase64EncodedString:kUpdatePubKey options:0];
    NSData* sig = [[NSData alloc] initWithBase64EncodedString:sigB64 ?: @"" options:0];
    if (spki.length < 65 || !sig.length)
        return false;
    // Открытый ключ в формате X.509: точка кривой P-256 (65 байт) -- последние байты.
    NSData* point = [spki subdataWithRange:NSMakeRange(spki.length - 65, 65)];
    NSDictionary* attrs = @{
        (__bridge id)kSecAttrKeyType : (__bridge id)kSecAttrKeyTypeECSECPrimeRandom,
        (__bridge id)kSecAttrKeyClass : (__bridge id)kSecAttrKeyClassPublic,
    };
    SecKeyRef key = SecKeyCreateWithData((__bridge CFDataRef)point, (__bridge CFDictionaryRef)attrs, nullptr);
    if (!key)
        return false;
    const bool ok = SecKeyVerifySignature(key, kSecKeyAlgorithmECDSASignatureMessageX962SHA256,
        (__bridge CFDataRef)[data dataUsingEncoding:NSUTF8StringEncoding], (__bridge CFDataRef)sig, nullptr);
    CFRelease(key);
    return ok;
}

// Блокирующая: до ~3,5 с на адрес. Возвращает разобранный json с подписью, проверенной ключом, или nil.
NSDictionary* update_fetch(NSString* game)
{
    NSString* path = [NSString stringWithFormat:@"/api/version.php?g=ios-%@&s=1", game];
    for (NSString* host in @[ @"https://mobilestalker.ru", @"http://mobilestalker.ru" ])
    {
        NSMutableURLRequest* req = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:[host stringByAppendingString:path]]];
        req.timeoutInterval = 3;
        req.cachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
        [req setValue:[@"StalkerMobile/" stringByAppendingString:game] forHTTPHeaderField:@"User-Agent"];
        __block NSData* body = nil;
        dispatch_semaphore_t done = dispatch_semaphore_create(0);
        [[NSURLSession.sharedSession dataTaskWithRequest:req
                                       completionHandler:^(NSData* d, NSURLResponse* resp, NSError* err) {
                                           const NSInteger code = [resp isKindOfClass:NSHTTPURLResponse.class] ? ((NSHTTPURLResponse*)resp).statusCode : 0;
                                           if (!err && code == 200)
                                               body = d;
                                           dispatch_semaphore_signal(done);
                                       }] resume];
        dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(3.5 * NSEC_PER_SEC)));
        NSData* got = body;
        if (!got)
            continue;
        NSDictionary* outer = [NSJSONSerialization JSONObjectWithData:got options:0 error:nil];
        if (![outer isKindOfClass:NSDictionary.class])
            continue;
        NSString* data = outer[@"data"];
        if (![data isKindOfClass:NSString.class] || !update_signature_ok(data, outer[@"sig"]))
            continue;
        NSDictionary* info = [NSJSONSerialization JSONObjectWithData:[data dataUsingEncoding:NSUTF8StringEncoding] options:0 error:nil];
        return [info isKindOfClass:NSDictionary.class] ? info : nil;
    }
    return nil;
}

bool update_ru()
{
    NSString* lang = NSLocale.preferredLanguages.firstObject ?: @"en";
    for (NSString* p in @[ @"ru", @"uk", @"be", @"kk", @"ky", @"uz", @"tg", @"az", @"tk" ])
        if ([lang hasPrefix:p])
            return true;
    return false;
}

// Журнал проверки (Документы/update_check.log, виден в «Файлах»): что спросили, что ответил сайт, почему окна нет.
NSString* g_update_log_path = nil;
void update_log(NSString* line)
{
    NSLog(@"OpenXRay update: %@", line);
    if (!g_update_log_path)
        return;
    NSFileHandle* h = [NSFileHandle fileHandleForWritingAtPath:g_update_log_path];
    if (!h)
    {
        [@"" writeToFile:g_update_log_path atomically:NO encoding:NSUTF8StringEncoding error:nil];
        h = [NSFileHandle fileHandleForWritingAtPath:g_update_log_path];
    }
    [h seekToEndOfFile];
    [h writeData:[[line stringByAppendingString:@"\n"] dataUsingEncoding:NSUTF8StringEncoding]];
    [h closeFile];
}

void update_check_at_launch(NSString* documents)
{
    g_update_log_path = [documents stringByAppendingPathComponent:@"update_check.log"];
    [[NSFileManager defaultManager] removeItemAtPath:g_update_log_path error:nil];
    NSString* game = ping_game();
    update_log([NSString stringWithFormat:@"bundle id %@, часть %@", NSBundle.mainBundle.bundleIdentifier, game ?: @"не определена"]);
    if (!game)
        return;
    // Проверка окна у разработчика (файл update_test в «Документах»): сервер не нужен, на сайте ничего не публикуется,
    // поэтому остальные игроки окна не увидят. Данные подставляются тестовые, кнопка ведёт на /install-ios/.
    const bool forced = [NSFileManager.defaultManager fileExistsAtPath:[documents stringByAppendingPathComponent:@"update_test"]];
    NSDictionary* info = forced ? @{ @"code" : @99999999, @"name" : @"TEST", @"notes" : @"Проверка окна обновления (файл update_test).", @"url" : @"/install-ios/" }
                                : update_fetch(game);
    update_log(forced ? @"режим update_test: тестовые данные" : [NSString stringWithFormat:@"ответ сайта: %@", info ? @"получен, подпись верна" : @"нет (сети нет, версия для iOS не задана или подпись не сошлась)"]);
    if (!info)
        return;
    NSUserDefaults* d = NSUserDefaults.standardUserDefaults;
    NSBundle* b = NSBundle.mainBundle;
    const long code = [info[@"code"] respondsToSelector:@selector(longValue)] ? [info[@"code"] longValue] : 0;
    NSString* name = [[info[@"name"] isKindOfClass:NSString.class] ? info[@"name"] : @"" stringByReplacingOccurrencesOfString:@"|" withString:@" "];
    name = [name stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    const long installed = [[b objectForInfoDictionaryKey:@"XRVersionCode"] longValue];
    NSString* installedName = [([b objectForInfoDictionaryKey:@"XRVersionName"] ?: @"") stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    // Код на сайте мог разойтись с кодом сборки; та же версия по имени -- не обновление.
    const bool sameName = name.length && [name caseInsensitiveCompare:installedName] == NSOrderedSame;
    const bool newer = code > 0 && (forced || (code > installed && !sameName));
    NSString* laterKey = [NSString stringWithFormat:@"update_later_%ld", code];
    const bool postponed = !forced && [d doubleForKey:laterKey] > NSDate.date.timeIntervalSince1970;
    update_log([NSString stringWithFormat:@"на сайте код %ld «%@», установлен код %ld «%@», новее %d, отложено %d", code, name, installed, installedName, (int)newer, (int)postponed]);
    if (!newer || postponed)
        return;
    update_log(@"показываю окно");

    const bool ru = update_ru();
    NSString* notes = [([info[@"notes"] isKindOfClass:NSString.class] ? info[@"notes"] : @"") stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if (notes.length > 900)
        notes = [[notes substringToIndex:900] stringByAppendingString:@"..."];
    NSMutableString* text = [NSMutableString string];
    [text appendFormat:ru ? @"Вышла новая версия: %@.\nРекомендуем скачать её на сайте mobilestalker.com и установить поверх текущей, как в прошлый раз.\n"
                          : @"A new version is available: %@.\nWe recommend downloading it from mobilestalker.com and installing it over the current one.\n",
        name.length ? name : @"?"];
    if (notes.length)
        [text appendFormat:@"\n%@\n", notes];
    NSString* url = [info[@"url"] isKindOfClass:NSString.class] ? info[@"url"] : @"";
    if (![url hasPrefix:@"http"])
        url = [@"https://mobilestalker.com" stringByAppendingString:url.length ? url : @"/install-ios/"];

    UIWindow* win = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    UIViewController* vc = [UIViewController new];
    vc.view.backgroundColor = UIColor.blackColor;
    win.rootViewController = vc;
    win.windowLevel = UIWindowLevelAlert;
    [win makeKeyAndVisible];
    __block bool finished = false;
    UIAlertController* alert = [UIAlertController alertControllerWithTitle:ru ? @"Доступно обновление" : @"Update available"
                                                                   message:text
                                                            preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:ru ? @"Скачать на сайте" : @"Download from the site"
                                              style:UIAlertActionStyleDefault
                                            handler:^(UIAlertAction*) {
                                                NSURL* u = [NSURL URLWithString:url];
                                                if (u)
                                                    [UIApplication.sharedApplication openURL:u options:@{} completionHandler:nil];
                                                finished = true;
                                            }]];
    [alert addAction:[UIAlertAction actionWithTitle:ru ? @"Позже" : @"Later"
                                              style:UIAlertActionStyleCancel
                                            handler:^(UIAlertAction*) {
                                                [d setDouble:NSDate.date.timeIntervalSince1970 + 24 * 3600 forKey:laterKey];
                                                finished = true;
                                            }]];
    [vc presentViewController:alert animated:YES completion:nil];
    // Движок ещё не запущен: ждём ответа игрока, пока крутится цикл событий.
    while (!finished)
        [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
    win.hidden = YES;
}
} // namespace

// Для формы отчёта (ios_report.mm). Архив как у LogShare.kt: последний openxray*.log (из «Документы/logs»),
// xr_events.log и отчёты о непринятых шейдерах (failed_*.errors.txt) из папки игры.
NSString* xr_ios_build_logs_zip()
{
    NSFileManager* fm = NSFileManager.defaultManager;
    NSString* documents = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
    NSString* logs = [documents stringByAppendingPathComponent:@"logs"];
    NSString* root = [NSString stringWithUTF8String:getenv("XRAY_APP_PATH") ?: ""];
    NSMutableArray<NSString*>* files = [NSMutableArray array];
    NSDate* newest = nil;
    NSString* newestPath = nil;
    for (NSString* name in [fm contentsOfDirectoryAtPath:logs error:nil])
    {
        if (![name.lowercaseString hasPrefix:@"openxray"] || ![name.lowercaseString hasSuffix:@".log"])
            continue;
        NSString* full = [logs stringByAppendingPathComponent:name];
        NSDate* m = [fm attributesOfItemAtPath:full error:nil].fileModificationDate;
        if (!newest || [m compare:newest] == NSOrderedDescending)
        {
            newest = m;
            newestPath = full;
        }
    }
    if (newestPath)
        [files addObject:newestPath];
    NSString* events = [root stringByAppendingPathComponent:@"xr_events.log"];
    if ([fm fileExistsAtPath:events])
        [files addObject:events];
    int errors = 0;
    for (NSString* name in [fm contentsOfDirectoryAtPath:root error:nil])
        if ([name hasPrefix:@"failed_"] && [name hasSuffix:@".errors.txt"] && errors++ < 30)
            [files addObject:[root stringByAppendingPathComponent:name]];
    if (!files.count)
        return nil;
    NSDateFormatter* df = [NSDateFormatter new];
    df.dateFormat = @"yyyy-MM-dd_HH-mm";
    NSString* zipPath = [NSTemporaryDirectory() stringByAppendingPathComponent:
        [NSString stringWithFormat:@"logs_%@_%@.zip", NSBundle.mainBundle.bundleIdentifier.pathExtension,
            [df stringFromDate:NSDate.date]]];
    return write_stored_zip(zipPath, files) ? zipPath : nil;
}

bool xr_ios_write_zip(NSString* zipPath, NSArray<NSString*>* files) { return write_stored_zip(zipPath, files); }
UIViewController* xr_ios_top_vc() { return top_view_controller(); }
void xr_ios_show_report(); // ios_report.mm

extern "C" void xr_ios_prepare(char* args, size_t args_size)
{
    @autoreleasepool
    {
        NSFileManager* fm = NSFileManager.defaultManager;
        NSString* documents = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
        NSString* external = [documents stringByAppendingPathComponent:@"GameData"];
        NSString* data = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"Data"];
        NSString* legacy = [NSSearchPathForDirectoriesInDomains(NSLibraryDirectory, NSUserDomainMask, YES).firstObject
            stringByAppendingPathComponent:@"GameData"];
        [fm createDirectoryAtPath:external withIntermediateDirectories:YES attributes:nil error:nil];

        NSString* bundleID = NSBundle.mainBundle.bundleIdentifier ?: @"";
        NSString* appName = NSBundle.mainBundle.infoDictionary[@"CFBundleDisplayName"];
        if (!appName.length)
            appName = NSBundle.mainBundle.infoDictionary[@"CFBundleName"] ?: @"S.T.A.L.K.E.R.";
        // Game identity must survive IPA re-signing: signing services can replace bundleID.
        // ping_game() reads the bundled Data/ios_args.txt (-cs/-soc/-cop) when the bundle ID no longer matches.
        NSString* gameCode = ping_game();
        if (!gameCode.length)
        {
            NSString* lowerName = appName.lowercaseString;
            if ([lowerName containsString:@"clear sky"]) gameCode = @"cs";
            else if ([lowerName containsString:@"call of pripyat"]) gameCode = @"cop";
            else if ([lowerName containsString:@"shadow of chernobyl"]) gameCode = @"soc";
        }
        if (![gameCode isEqualToString:@"cs"] &&
            ![gameCode isEqualToString:@"soc"] &&
            ![gameCode isEqualToString:@"cop"])
        {
            NSLog(@"OpenXRay fatal: cannot identify game build (bundleID=%@, appName=%@)", bundleID, appName);
            fatal_error_and_exit(@"Game identity / Версия игры",
                @"Не удалось определить игру. В IPA отсутствует корректный Data/ios_args.txt, а Bundle ID не распознан. Переустановите IPA этой игры.\n\nCould not identify this game build. The IPA has no valid Data/ios_args.txt and its Bundle ID is unknown. Reinstall the correct game IPA.");
        }
        NSLog(@"OpenXRay GameData preflight: game=%@ bundleID=%@ appName=%@", gameCode, bundleID, appName);

        NSArray<NSString*>* requiredFiles = nil;
        BOOL requireClearSkyPatch10 = NO;
        BOOL requireLocalization = ![gameCode isEqualToString:@"soc"];
        BOOL requireSocArchiveSet = NO;
        if ([gameCode isEqualToString:@"cop"])
        {
            // Call of Pripyat 1.6.02.
            requiredFiles = @[@"fsgame.ltx", @"resources/configs.db", @"resources/resources.db0",
                @"resources/resources.db1", @"resources/resources.db2", @"resources/resources.db3",
                @"resources/resources.db4", @"levels/levels.db0", @"levels/levels.db1", @"patches/xpatch_02.db"];
        }
        else if ([gameCode isEqualToString:@"cs"])
        {
            // Clear Sky 1.5.10: accept GOG's compact final archive or the
            // complete Steam/retail incremental chain. Any archives present
            // are mounted by the normal filesystem search paths.
            requiredFiles = @[@"fsgame.ltx", @"resources/configs.db",
                @"resources/resources.db0", @"resources/resources.db1", @"resources/resources.db2",
                @"levels/levels.db0", @"levels/levels.db1", @"levels/levels.db2"];
            requireClearSkyPatch10 = YES;
        }
        else if ([gameCode isEqualToString:@"soc"])
        {
            // Shadow of Chernobyl 1.0006.
            NSMutableArray<NSString*>* socFiles = [NSMutableArray arrayWithObject:@"fsgame.ltx"];
            for (NSString* suffix in @[@"a", @"b", @"c", @"d"])
                [socFiles addObject:[@"gamedata.db" stringByAppendingString:suffix]];
            requiredFiles = socFiles;
            requireSocArchiveSet = YES;
        }
        NSString* bundledDescriptor = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"PortData/fsgame.ltx"];
        auto missing = ^NSArray<NSString*>*(NSString* folder) {
            NSMutableArray<NSString*>* result = [NSMutableArray array];
            BOOL (^isUsableFile)(NSString*) = ^BOOL(NSString* path) {
                NSDictionary* attrs = [fm attributesOfItemAtPath:path error:nil];
                return [fm isReadableFileAtPath:path] &&
                    [attrs[NSFileType] isEqualToString:NSFileTypeRegular] &&
                    [attrs[NSFileSize] unsignedLongLongValue] > 0;
            };
            for (NSString* name in requiredFiles)
            {
                NSString* path = [folder stringByAppendingPathComponent:name];
                if ([name isEqualToString:@"fsgame.ltx"] && ![fm isReadableFileAtPath:path] &&
                    [fm isReadableFileAtPath:bundledDescriptor])
                    path = bundledDescriptor;
                if (!isUsableFile(path))
                    [result addObject:name];
            }
            if (requireSocArchiveSet)
            {
                // Some retail 1.0006 distributions number the nine base archives
                // db1-db9; others also include db0. Accept either layout.
                NSUInteger numberedArchives = 0;
                for (int i = 0; i <= 9; ++i)
                {
                    NSString* name = [NSString stringWithFormat:@"gamedata.db%d", i];
                    if (isUsableFile([folder stringByAppendingPathComponent:name]))
                        ++numberedArchives;
                }
                if (numberedArchives < 9)
                    [result addObject:[NSString stringWithFormat:@"gamedata.db0–db9 (at least 9 archives; found %lu)",
                        (unsigned long)numberedArchives]];
            }
            if (requireClearSkyPatch10)
            {
                NSString* patchFolder = [folder stringByAppendingPathComponent:@"patches"];
                NSArray<NSString*>* patchEntries = [fm contentsOfDirectoryAtPath:patchFolder error:nil] ?: @[];
                BOOL (^hasPatch)(NSString*) = ^BOOL(NSString* prefix) {
                    for (NSString* name in patchEntries)
                    {
                        NSString* lower = name.lowercaseString;
                        if ([lower hasPrefix:prefix] && [lower hasSuffix:@".db"] &&
                            isUsableFile([patchFolder stringByAppendingPathComponent:name]))
                            return YES;
                    }
                    return NO;
                };

                NSArray<NSString*>* intermediatePrefixes =
                    @[@"xpatch_03", @"xpatch_04", @"xpatch_05", @"xpatch_07", @"xpatch_08"];
                BOOL hasIntermediateChain = NO;
                for (NSString* prefix in intermediatePrefixes)
                    if (hasPatch(prefix))
                    {
                        hasIntermediateChain = YES;
                        break;
                    }

                if (!hasPatch(@"xpatch_10"))
                    [result addObject:@"patches/xpatch_10*.db (final 1.5.10 archive)"];

                // GOG may contain only the consolidated final archive. If any
                // Steam/retail intermediate is present, require the complete
                // chain so a partially copied GameData folder is rejected.
                if (hasIntermediateChain)
                    for (NSString* prefix in intermediatePrefixes)
                        if (!hasPatch(prefix))
                            [result addObject:[NSString stringWithFormat:
                                @"patches/%@*.db (incomplete 1.5.10 Steam patch chain)", prefix]];

                NSLog(@"OpenXRay Clear Sky patches: %@", patchEntries);
            }
            // Localization is installed separately in some Steam/retail editions.
            BOOL hasLocalization = NO;
            NSString* localization = [folder stringByAppendingPathComponent:@"localization"];
            for (NSString* relative in [fm enumeratorAtPath:localization])
            {
                if (![relative.pathExtension.lowercaseString isEqualToString:@"db"])
                    continue;
                if (isUsableFile([localization stringByAppendingPathComponent:relative]))
                {
                    hasLocalization = YES;
                    break;
                }
            }
            if (requireLocalization && !hasLocalization)
                [result addObject:@"localization/<language>/*.db"];
            return result;
        };

        NSString* game = nil;
        UIWindow* setupWindow = nil;
        UIWindow* previousWindow = UIApplication.sharedApplication.keyWindow;
        while (!game)
        {
            for (NSString* candidate in @[external, data, legacy])
                if (missing(candidate).count == 0) { game = candidate; break; }
            if (game) break;

            if (!setupWindow)
            {
                setupWindow = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
                UIViewController* vc = [UIViewController new];
                vc.view.backgroundColor = UIColor.blackColor;
                setupWindow.rootViewController = vc;
                setupWindow.windowLevel = UIWindowLevelAlert;
                [setupWindow makeKeyAndVisible];
            }
            NSString* message = [NSString stringWithFormat:
                @"Скопируйте содержимое корневой папки оригинальной игры прямо в Файлы → На iPhone → %@ → GameData (не создавайте внутри ещё одну папку GameData). Затем вернитесь и нажмите Проверить.\n\nCopy the contents of the original game folder directly into Files → On My iPhone → %@ → GameData (do not add another nested GameData folder), then tap Retry.\n\nMissing / отсутствуют:\n%@",
                appName, appName, [missing(external) componentsJoinedByString:@"\n"]];
            __block bool retry = false;
            UIAlertController* alert = [UIAlertController alertControllerWithTitle:@"Game data / Ресурсы игры"
                message:message preferredStyle:UIAlertControllerStyleAlert];
            [alert addAction:[UIAlertAction actionWithTitle:@"Проверить / Retry" style:UIAlertActionStyleDefault
                handler:^(UIAlertAction*) { retry = true; }]];
            [setupWindow.rootViewController presentViewController:alert animated:NO completion:nil];
            while (!retry || setupWindow.rootViewController.presentedViewController)
                [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.1]];
        }
        if (setupWindow)
        {
            setupWindow.hidden = YES;
            [previousWindow makeKeyWindow];
        }
        NSLog(@"OpenXRay filesystem: selected %@", game);
        NSString* root = prepare_resource_root(game);
        set_env("XRAY_APP_PATH", root);

        // Папка игрока: сохранения, user.ltx, раскладка, моды (gamedata) -- в «Документах» приложения, их видно
        // в «Файлах» («На iPhone» -> имя игры) и через Finder/iTunes, как папку «STALKER ...» в памяти Android.
        [NSFileManager.defaultManager createDirectoryAtPath:[documents stringByAppendingPathComponent:@"gamedata"]
                                withIntermediateDirectories:YES attributes:nil error:nil];
        set_env("XR_USER_ROOT", documents);
        setup_site_ping();
        update_check_at_launch(documents);

        set_env("XR_DEVICE_NAME", device_name());
        setenv("XR_DEVICE_TABLET", UIDevice.currentDevice.userInterfaceIdiom == UIUserInterfaceIdiomPad ? "1" : "0", 1);
        // Живая консоль (android_cmd.txt рядом с fsgame.ltx) -- по файлу live_console в «Документах» и всегда в
        // отладочной сборке без данных в бандле (её ставят только с компьютера разработчика).
        const bool live = game != data ||
            [NSFileManager.defaultManager fileExistsAtPath:[documents stringByAppendingPathComponent:@"live_console"]];
        setenv("XR_LIVE_CONSOLE", live ? "1" : "0", 1);

        setup_audio_session();
        UIApplication.sharedApplication.idleTimerDisabled = YES; // экран не гаснет посреди игры

        // Аргументы запуска -- из бандла (у каждой части свои: -cs, -soc, -cop ...), см. ios/package_ipa.sh.
        args[0] = 0;
        NSString* line = [NSString stringWithContentsOfFile:[data stringByAppendingPathComponent:@"ios_args.txt"]
                                                   encoding:NSUTF8StringEncoding error:nil];
        line = [line stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
        if (line.length)
            strlcpy(args, line.UTF8String, args_size);
        NSLog(@"OpenXRay: resources %@, player folder %@, args \"%s\"", root, documents, args);
    }
}

// Масштаб экрана: пикселей панели на точку UIKit (iPhone 17 -- 3).
extern "C" float xr_ios_screen_scale()
{
    return float(UIScreen.mainScreen.nativeScale);
}

// Установка и удаление модов (ios_mod_installer.mm): окно выбора -- UIDocumentPickerViewController, разбор -- libarchive.
extern "C" void xr_ios_mod_command(const char* cmd);
extern "C" bool xr_ios_mod_status(char* out, size_t size);

// Метод MainActivity, возвращающий строку (на Android -- через JNI): modStatus.
extern "C" bool xr_ios_get_str(const char* method, char* out, size_t size)
{
    if (!strcmp(method, "modStatus"))
        return xr_ios_mod_status(out, size);
    return false;
}

extern "C" bool xr_ios_call_bool(const char* method)
{
    if (!strcmp(method, "isAudioFocusLost"))
        return g_audio_interrupted.load();
    if (!strcmp(method, "hasModsAccess"))
        return true; // «Документы» приложения доступны всегда, разрешение не нужно
    return false;
}

extern "C" void xr_ios_call(const char* method, const char* utf8_arg)
{
    @autoreleasepool
    {
        NSString* arg = utf8_arg ? [NSString stringWithUTF8String:utf8_arg] : nil;
        if (!strcmp(method, "imeShow"))
        {
            if (!g_ime)
                g_ime = [XRImeOverlay new];
            [g_ime show:arg ?: @""];
        }
        else if (!strcmp(method, "imeHide"))
            [g_ime hide];
        else if (!strcmp(method, "modCommand") && utf8_arg)
            xr_ios_mod_command(utf8_arg);
        else if (!strcmp(method, "touchLayoutExport") && arg)
            layout_export(arg);
        else if (!strcmp(method, "touchLayoutImport") && arg)
            layout_import(arg);
        else if (!strcmp(method, "sendLogs"))
            xr_ios_show_report(); // форма отчёта (ios_report.mm)
        else if (!strcmp(method, "exitAnimated"))
        {
            // Настройки и журнал движок уже записал. Своей анимации выхода у iOS нет -- приложение просто закрывается.
            _exit(0);
        }
        // requestModsAccess: на iOS спрашивать нечего.
    }
}

extern "C" bool xr_ios_ime_take(char* utf8_out, size_t size)
{
    std::scoped_lock guard(g_ime_lock);
    if (!g_ime_has_pending)
        return false;
    g_ime_has_pending = false;
    strlcpy(utf8_out, g_ime_pending.c_str(), size);
    return true;
}
