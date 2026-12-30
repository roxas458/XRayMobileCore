// «Отправить логи» на iPhone: та же форма отчёта, что на Android (ReportActivity.kt). Игрок пишет, что случилось и при
// каких обстоятельствах, при желании прикрепляет фото, видео и сохранения; всё уходит на сайт (api/report.php) кусками
// по 4 МБ. Если сайт недоступен -- кнопка «Поделиться» отдаёт архив журналов в любое приложение, как раньше.

#import <UIKit/UIKit.h>
#import <PhotosUI/PhotosUI.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <sys/sysctl.h>

// ios_platform.mm
NSString* xr_ios_build_logs_zip();
bool xr_ios_write_zip(NSString* zipPath, NSArray<NSString*>* files);
UIViewController* xr_ios_top_vc();

namespace
{
constexpr NSUInteger kChunk = 4u << 20;
constexpr unsigned long long kMaxMedia = 200ull << 20;

BOOL russian()
{
    NSString* l = NSLocale.preferredLanguages.firstObject ?: @"";
    return [l hasPrefix:@"ru"] || [l hasPrefix:@"uk"] || [l hasPrefix:@"be"];
}

NSString* tr(NSString* ru, NSString* en) { return russian() ? ru : en; }

NSString* info_value(NSString* key, NSString* fallback)
{
    id v = [NSBundle.mainBundle objectForInfoDictionaryKey:key];
    return v ? [NSString stringWithFormat:@"%@", v] : fallback;
}

NSString* game_key()
{
    // The embedded game argument is independent of Bundle ID changes during re-signing.
    NSString* args = [NSString stringWithContentsOfFile:[[NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"Data"]
                                                            stringByAppendingPathComponent:@"ios_args.txt"]
                                               encoding:NSUTF8StringEncoding error:nil];
    for (NSString* tok in [args componentsSeparatedByCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet])
    {
        if ([tok isEqualToString:@"-cs"])
            return @"cs";
        if ([tok isEqualToString:@"-cop"])
            return @"cop";
        if ([tok isEqualToString:@"-soc"])
            return @"soc";
    }

    NSString* b = NSBundle.mainBundle.bundleIdentifier ?: @"";
    if ([b containsString:@"clearsky"])
        return @"cs";
    if ([b containsString:@"callofpripyat"])
        return @"cop";
    if ([b containsString:@"shadowofchernobyl"])
        return @"soc";

    NSString* name = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleDisplayName"] ?: @"";
    NSString* lowerName = name.lowercaseString;
    if ([lowerName containsString:@"clear sky"])
        return @"cs";
    if ([lowerName containsString:@"call of pripyat"])
        return @"cop";
    if ([lowerName containsString:@"shadow of chernobyl"])
        return @"soc";
    return @"unknown";
}

NSString* device_model()
{
    char name[64] = "iOS";
    size_t size = sizeof(name);
    sysctlbyname("hw.machine", name, &size, nullptr, 0);
    return [NSString stringWithFormat:@"Apple %s", name];
}

NSString* documents_dir()
{
    return NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
}

NSString* url_encode(NSString* s)
{
    NSCharacterSet* ok = [NSCharacterSet characterSetWithCharactersInString:
        @"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~"];
    return [s stringByAddingPercentEncodingWithAllowedCharacters:ok] ?: @"";
}

// POST на сайт с перебором адресов (как SiteLink.post). Вызывается с фонового потока.
NSDictionary* post_site(NSString* contentType, NSData* body)
{
    for (NSString* host in @[ @"https://mobilestalker.ru", @"http://mobilestalker.ru" ])
    {
        NSMutableURLRequest* req = [NSMutableURLRequest requestWithURL:
            [NSURL URLWithString:[host stringByAppendingString:@"/api/report.php"]]];
        req.HTTPMethod = @"POST";
        req.timeoutInterval = 30;
        [req setValue:contentType forHTTPHeaderField:@"Content-Type"];
        [req setValue:[@"StalkerMobile/" stringByAppendingString:game_key()] forHTTPHeaderField:@"User-Agent"];
        dispatch_semaphore_t done = dispatch_semaphore_create(0);
        __block NSData* answer = nil;
        __block NSInteger code = 0;
        [[NSURLSession.sharedSession uploadTaskWithRequest:req fromData:body
            completionHandler:^(NSData* data, NSURLResponse* resp, NSError* err) {
                if (!err && [resp isKindOfClass:NSHTTPURLResponse.class])
                {
                    code = ((NSHTTPURLResponse*)resp).statusCode;
                    answer = data;
                }
                dispatch_semaphore_signal(done);
            }] resume];
        dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
        if (code >= 200 && code < 300 && answer)
        {
            id json = [NSJSONSerialization JSONObjectWithData:answer options:0 error:nil];
            if ([json isKindOfClass:NSDictionary.class])
                return json;
        }
    }
    return nil;
}

NSDictionary* post_form(NSDictionary<NSString*, NSString*>* fields)
{
    NSMutableArray<NSString*>* parts = [NSMutableArray array];
    for (NSString* k in fields)
        [parts addObject:[NSString stringWithFormat:@"%@=%@", url_encode(k), url_encode(fields[k])]];
    return post_site(@"application/x-www-form-urlencoded", [[parts componentsJoinedByString:@"&"] dataUsingEncoding:NSUTF8StringEncoding]);
}

NSDictionary* post_chunk(NSDictionary<NSString*, NSString*>* fields, NSData* chunk)
{
    NSString* boundary = [NSString stringWithFormat:@"----sm%08x%08x", arc4random(), arc4random()];
    NSMutableData* body = [NSMutableData data];
    auto add = [body](NSString* s) { [body appendData:[s dataUsingEncoding:NSUTF8StringEncoding]]; };
    for (NSString* k in fields)
        add([NSString stringWithFormat:@"--%@\r\nContent-Disposition: form-data; name=\"%@\"\r\n\r\n%@\r\n", boundary, k, fields[k]]);
    add([NSString stringWithFormat:@"--%@\r\nContent-Disposition: form-data; name=\"chunk\"; filename=\"chunk.bin\"\r\n"
                                   @"Content-Type: application/octet-stream\r\n\r\n", boundary]);
    [body appendData:chunk];
    add([NSString stringWithFormat:@"\r\n--%@--\r\n", boundary]);
    return post_site([@"multipart/form-data; boundary=" stringByAppendingString:boundary], body);
}

unsigned long long file_size(NSString* path)
{
    return [NSFileManager.defaultManager attributesOfItemAtPath:path error:nil].fileSize;
}

NSString* size_text(unsigned long long bytes)
{
    const unsigned long long kb = bytes >> 10;
    return kb > 1024 ? [NSString stringWithFormat:@"%llu MB", kb >> 10] : [NSString stringWithFormat:@"%llu KB", kb];
}
} // namespace

// --- выбор сохранений ------------------------------------------------------------------------------------------------
@interface XRSavePicker : UITableViewController
@property (nonatomic, strong) NSArray<NSString*>* saves;      // полные пути основных файлов, новые сверху
@property (nonatomic, strong) NSMutableArray<NSString*>* picked;
@property (nonatomic, copy) void (^done)(NSArray<NSString*>*);
@end

@implementation XRSavePicker
- (void)viewDidLoad
{
    [super viewDidLoad];
    self.title = tr(@"Выберите до трёх сохранений", @"Pick up to three saves");
    self.navigationItem.rightBarButtonItem = [[UIBarButtonItem alloc] initWithTitle:tr(@"Готово", @"Done")
        style:UIBarButtonItemStyleDone target:self action:@selector(finish)];
}
- (void)finish
{
    void (^cb)(NSArray<NSString*>*) = self.done;
    NSArray* result = [self.picked copy];
    [self dismissViewControllerAnimated:YES completion:^{ if (cb) cb(result); }];
}
- (NSInteger)tableView:(UITableView*)t numberOfRowsInSection:(NSInteger)s { return self.saves.count; }
- (UITableViewCell*)tableView:(UITableView*)t cellForRowAtIndexPath:(NSIndexPath*)p
{
    UITableViewCell* c = [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:nil];
    NSString* path = self.saves[p.row];
    c.textLabel.text = path.lastPathComponent.stringByDeletingPathExtension;
    NSDate* m = [NSFileManager.defaultManager attributesOfItemAtPath:path error:nil].fileModificationDate;
    NSDateFormatter* df = [NSDateFormatter new];
    df.dateFormat = @"dd.MM.yyyy HH:mm";
    c.detailTextLabel.text = [NSString stringWithFormat:@"%@  (%@)", m ? [df stringFromDate:m] : @"", size_text(file_size(path))];
    c.accessoryType = [self.picked containsObject:path] ? UITableViewCellAccessoryCheckmark : UITableViewCellAccessoryNone;
    return c;
}
- (void)tableView:(UITableView*)t didSelectRowAtIndexPath:(NSIndexPath*)p
{
    NSString* path = self.saves[p.row];
    if ([self.picked containsObject:path])
        [self.picked removeObject:path];
    else if (self.picked.count < 3)
        [self.picked addObject:path];
    [t reloadData];
}
@end

// --- форма -----------------------------------------------------------------------------------------------------------
@interface XRReportController : UIViewController <PHPickerViewControllerDelegate>
@end

@implementation XRReportController
{
    UITextView* _desc;
    UITextView* _steps;
    UITextField* _contact;
    UISwitch* _withLogs;
    UIStackView* _list;
    UIProgressView* _bar;
    UILabel* _status;
    UIButton* _send;
    UIButton* _share;
    UIButton* _addMedia;
    UIButton* _addSaves;
    NSMutableArray<NSString*>* _media; // копии во временной папке
    NSMutableArray<NSString*>* _saves;
    BOOL _sending;
    BOOL _cancelled;
}

- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskLandscape; }

- (UILabel*)label:(NSString*)text size:(CGFloat)size color:(UIColor*)color
{
    UILabel* l = [UILabel new];
    l.text = text;
    l.font = [UIFont systemFontOfSize:size];
    l.textColor = color;
    l.numberOfLines = 0;
    return l;
}

- (UIButton*)button:(NSString*)title action:(SEL)action
{
    UIButton* b = [UIButton buttonWithType:UIButtonTypeSystem];
    [b setTitle:title forState:UIControlStateNormal];
    b.titleLabel.font = [UIFont systemFontOfSize:17 weight:UIFontWeightSemibold];
    b.backgroundColor = [UIColor colorWithWhite:0.22 alpha:1];
    b.layer.cornerRadius = 8;
    [b.heightAnchor constraintGreaterThanOrEqualToConstant:44].active = YES;
    [b addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
    return b;
}

- (UITextView*)editor
{
    UITextView* v = [UITextView new];
    v.font = [UIFont systemFontOfSize:16];
    v.textColor = UIColor.whiteColor;
    v.backgroundColor = [UIColor colorWithWhite:0.15 alpha:1];
    v.layer.cornerRadius = 8;
    [v.heightAnchor constraintEqualToConstant:76].active = YES;
    return v;
}

- (void)viewDidLoad
{
    [super viewDidLoad];
    _media = [NSMutableArray array];
    _saves = [NSMutableArray array];
    self.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;
    self.view.backgroundColor = [UIColor colorWithWhite:0.07 alpha:1];

    UIScrollView* scroll = [UIScrollView new];
    scroll.translatesAutoresizingMaskIntoConstraints = NO;
    scroll.keyboardDismissMode = UIScrollViewKeyboardDismissModeInteractive;
    [self.view addSubview:scroll];
    UIStackView* col = [UIStackView new];
    col.axis = UILayoutConstraintAxisVertical;
    col.spacing = 8;
    col.translatesAutoresizingMaskIntoConstraints = NO;
    [scroll addSubview:col];
    UILayoutGuide* safe = self.view.safeAreaLayoutGuide;
    [NSLayoutConstraint activateConstraints:@[
        [scroll.topAnchor constraintEqualToAnchor:safe.topAnchor],
        [scroll.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor],
        [scroll.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor],
        // над клавиатурой
        [scroll.bottomAnchor constraintEqualToAnchor:self.view.keyboardLayoutGuide.topAnchor],
        [col.topAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.topAnchor constant:16],
        [col.bottomAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.bottomAnchor constant:-16],
        [col.leadingAnchor constraintEqualToAnchor:scroll.frameLayoutGuide.leadingAnchor constant:16],
        [col.trailingAnchor constraintEqualToAnchor:scroll.frameLayoutGuide.trailingAnchor constant:-16],
    ]];

    [col addArrangedSubview:[self label:tr(@"Отправить отчёт разработчику", @"Send a report to the developer") size:20 color:UIColor.whiteColor]];
    [col addArrangedSubview:[self label:tr(@"Журналы игры уйдут на сайт вместе с описанием. В них нет личных данных: только технические записи игры.",
        @"The game logs are sent to the site together with your description. They contain no personal data, only technical game records.")
        size:13 color:UIColor.grayColor]];
    [col addArrangedSubview:[self label:tr(@"Что случилось (например: игра вылетает при загрузке сохранения)",
        @"What happened (for example: the game crashes when loading a save)") size:14 color:UIColor.lightGrayColor]];
    _desc = [self editor];
    [col addArrangedSubview:_desc];
    [col addArrangedSubview:[self label:tr(@"При каких обстоятельствах (что делали перед этим, в каком месте игры)",
        @"Under what circumstances (what you did before it, where in the game)") size:14 color:UIColor.lightGrayColor]];
    _steps = [self editor];
    [col addArrangedSubview:_steps];
    [col addArrangedSubview:[self label:tr(@"Как с вами связаться (необязательно)", @"How to contact you (optional)") size:14 color:UIColor.lightGrayColor]];
    _contact = [UITextField new];
    _contact.borderStyle = UITextBorderStyleRoundedRect;
    _contact.placeholder = tr(@"Telegram, почта", @"Telegram, e-mail");
    _contact.autocorrectionType = UITextAutocorrectionTypeNo;
    _contact.autocapitalizationType = UITextAutocapitalizationTypeNone;
    [col addArrangedSubview:_contact];

    UIStackView* logsRow = [UIStackView new];
    logsRow.spacing = 12;
    _withLogs = [UISwitch new];
    _withLogs.on = YES;
    [logsRow addArrangedSubview:_withLogs];
    [logsRow addArrangedSubview:[self label:tr(@"Приложить журналы игры", @"Attach the game logs") size:16 color:UIColor.whiteColor]];
    [col addArrangedSubview:logsRow];

    _list = [UIStackView new];
    _list.axis = UILayoutConstraintAxisVertical;
    _list.spacing = 4;
    [col addArrangedSubview:_list];
    _addMedia = [self button:tr(@"Прикрепить фото или видео", @"Attach a photo or video") action:@selector(pickMedia)];
    [col addArrangedSubview:_addMedia];
    _addSaves = [self button:tr(@"Приложить сохранения игры (до 3)", @"Attach game saves (up to 3)") action:@selector(pickSaves)];
    [col addArrangedSubview:_addSaves];

    _bar = [[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault];
    _bar.hidden = YES;
    [col addArrangedSubview:_bar];
    _status = [self label:@"" size:15 color:UIColor.whiteColor];
    [col addArrangedSubview:_status];

    UIStackView* row = [UIStackView new];
    row.spacing = 12;
    row.distribution = UIStackViewDistributionFillEqually;
    _share = [self button:tr(@"Поделиться архивом", @"Share the archive") action:@selector(shareArchive)];
    _share.hidden = YES;
    [row addArrangedSubview:_share];
    [row addArrangedSubview:[self button:tr(@"Закрыть", @"Close") action:@selector(closeForm)]];
    _send = [self button:tr(@"Отправить", @"Send") action:@selector(startSend)];
    [row addArrangedSubview:_send];
    [col addArrangedSubview:row];
}

- (void)closeForm
{
    _cancelled = YES;
    [self.view endEditing:YES];
    [self dismissViewControllerAnimated:YES completion:nil];
}

- (void)redraw
{
    for (UIView* v in _list.arrangedSubviews.copy)
        [v removeFromSuperview];
    NSMutableArray<NSString*>* all = [NSMutableArray arrayWithArray:_saves];
    [all addObjectsFromArray:_media];
    for (NSString* path in all)
    {
        const BOOL save = [_saves containsObject:path];
        UIButton* b = [UIButton buttonWithType:UIButtonTypeSystem];
        b.contentHorizontalAlignment = UIControlContentHorizontalAlignmentLeft;
        NSString* name = save ? [tr(@"Сохранение: ", @"Save: ") stringByAppendingString:path.lastPathComponent.stringByDeletingPathExtension]
                              : [NSString stringWithFormat:@"%@  (%@)", path.lastPathComponent, size_text(file_size(path))];
        [b setTitle:[@"✕  " stringByAppendingString:name] forState:UIControlStateNormal];
        __weak XRReportController* weakSelf = self;
        [b addAction:[UIAction actionWithHandler:^(UIAction*) { [weakSelf removeAttachment:path]; }] forControlEvents:UIControlEventTouchUpInside];
        [_list addArrangedSubview:b];
    }
}

- (void)removeAttachment:(NSString*)path
{
    if (_sending)
        return;
    [_saves removeObject:path];
    [_media removeObject:path];
    [self redraw];
}

- (void)pickMedia
{
    if (_media.count >= 5)
    {
        _status.text = tr(@"Не больше пяти файлов.", @"No more than five files.");
        return;
    }
    PHPickerConfiguration* cfg = [PHPickerConfiguration new];
    cfg.selectionLimit = 5 - _media.count;
    cfg.preferredAssetRepresentationMode = PHPickerConfigurationAssetRepresentationModeCompatible;
    PHPickerViewController* picker = [[PHPickerViewController alloc] initWithConfiguration:cfg];
    picker.delegate = self;
    [self presentViewController:picker animated:YES completion:nil];
}

- (void)picker:(PHPickerViewController*)picker didFinishPicking:(NSArray<PHPickerResult*>*)results
{
    [picker dismissViewControllerAnimated:YES completion:nil];
    for (PHPickerResult* r in results)
    {
        NSItemProvider* p = r.itemProvider;
        NSString* type = [p hasItemConformingToTypeIdentifier:UTTypeMovie.identifier] ? UTTypeMovie.identifier : UTTypeImage.identifier;
        [p loadFileRepresentationForTypeIdentifier:type completionHandler:^(NSURL* url, NSError*) {
            if (!url)
                return;
            // файл живёт только внутри этого блока -- копия во временную папку
            NSString* copy = [NSTemporaryDirectory() stringByAppendingPathComponent:
                [NSString stringWithFormat:@"report_%08x_%@", arc4random(), url.lastPathComponent]];
            if (![NSFileManager.defaultManager copyItemAtPath:url.path toPath:copy error:nil])
                return;
            dispatch_async(dispatch_get_main_queue(), ^{ [self addMedia:copy]; });
        }];
    }
}

- (void)addMedia:(NSString*)path
{
    if (file_size(path) > kMaxMedia)
    {
        _status.text = tr(@"Файл больше 200 МБ.", @"The file is larger than 200 MB.");
        return;
    }
    if (_media.count < 5)
        [_media addObject:path];
    [self redraw];
}

- (NSArray<NSString*>*)listSaves
{
    NSString* dir = [documents_dir() stringByAppendingPathComponent:@"savedgames"];
    NSMutableArray<NSString*>* out = [NSMutableArray array];
    for (NSString* name in [NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:nil])
    {
        NSString* ext = name.pathExtension.lowercaseString;
        if ([ext isEqualToString:@"scop"] || [ext isEqualToString:@"sav"])
            [out addObject:[dir stringByAppendingPathComponent:name]];
    }
    [out sortUsingComparator:^NSComparisonResult(NSString* a, NSString* b) {
        NSDate* ma = [NSFileManager.defaultManager attributesOfItemAtPath:a error:nil].fileModificationDate ?: NSDate.distantPast;
        NSDate* mb = [NSFileManager.defaultManager attributesOfItemAtPath:b error:nil].fileModificationDate ?: NSDate.distantPast;
        return [mb compare:ma];
    }];
    return out;
}

- (void)pickSaves
{
    NSArray<NSString*>* all = [self listSaves];
    if (!all.count)
    {
        _status.text = tr(@"Сохранений не найдено.", @"No saves found.");
        return;
    }
    XRSavePicker* list = [[XRSavePicker alloc] initWithStyle:UITableViewStylePlain];
    list.saves = all;
    list.picked = [_saves mutableCopy];
    __weak XRReportController* weakSelf = self;
    list.done = ^(NSArray<NSString*>* picked) { [weakSelf setSaves:picked]; };
    UINavigationController* nav = [[UINavigationController alloc] initWithRootViewController:list];
    nav.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;
    [self presentViewController:nav animated:YES completion:nil];
}

- (void)setSaves:(NSArray<NSString*>*)picked
{
    [_saves setArray:picked];
    [self redraw];
}

- (void)shareArchive
{
    NSString* zip = xr_ios_build_logs_zip();
    if (!zip)
        return;
    UIActivityViewController* share = [[UIActivityViewController alloc]
        initWithActivityItems:@[ [NSURL fileURLWithPath:zip] ] applicationActivities:nil];
    share.popoverPresentationController.sourceView = _share;
    share.popoverPresentationController.sourceRect = _share.bounds;
    [self presentViewController:share animated:YES completion:nil];
}

// Один архив на сохранение: основной файл, снимок, погода -- всё, что начинается с его имени через точку.
- (NSString*)zipSave:(NSString*)main
{
    NSString* dir = main.stringByDeletingLastPathComponent;
    NSString* stem = main.lastPathComponent.stringByDeletingPathExtension;
    NSMutableArray<NSString*>* parts = [NSMutableArray array];
    for (NSString* name in [NSFileManager.defaultManager contentsOfDirectoryAtPath:dir error:nil])
        if ([name hasPrefix:[stem stringByAppendingString:@"."]])
            [parts addObject:[dir stringByAppendingPathComponent:name]];
    NSString* zip = [NSTemporaryDirectory() stringByAppendingPathComponent:[NSString stringWithFormat:@"save_%08x.zip", arc4random()]];
    return xr_ios_write_zip(zip, parts) ? zip : nil;
}

- (void)setBusy:(BOOL)busy
{
    _sending = busy;
    _send.enabled = !busy;
    _addMedia.enabled = !busy;
    _addSaves.enabled = !busy;
    _desc.editable = !busy;
    _steps.editable = !busy;
    _contact.enabled = !busy;
    _bar.hidden = !busy;
}

- (void)startSend
{
    if (_sending)
        return;
    NSString* d = [_desc.text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    if (!d.length)
    {
        _status.text = tr(@"Опишите, что случилось.", @"Describe what happened.");
        [_desc becomeFirstResponder];
        return;
    }
    [self.view endEditing:YES];
    [self setBusy:YES];
    _cancelled = NO;
    _share.hidden = YES;
    _bar.progress = 0;
    _status.text = tr(@"Подготовка...", @"Preparing...");
    NSString* steps = [_steps.text copy] ?: @"";
    NSString* contact = [_contact.text copy] ?: @"";
    const BOOL logs = _withLogs.on;
    NSArray<NSString*>* saves = [_saves copy];
    NSArray<NSString*>* media = [_media copy];
    NSString* osVersion = [@"iOS " stringByAppendingString:UIDevice.currentDevice.systemVersion ?: @""];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        NSString* error = [self upload:d steps:steps contact:contact logs:logs saves:saves media:media os:osVersion];
        dispatch_async(dispatch_get_main_queue(), ^{ [self finished:error]; });
    });
}

- (void)finished:(NSString*)error
{
    [self setBusy:NO];
    if (!error)
    {
        _status.text = tr(@"Отчёт отправлен. Спасибо!", @"Report sent. Thank you!");
        _send.hidden = YES;
        _addMedia.hidden = YES;
        _addSaves.hidden = YES;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 2500 * NSEC_PER_MSEC), dispatch_get_main_queue(), ^{
            if (self.presentingViewController && !self.presentedViewController)
                [self closeForm];
        });
        return;
    }
    _status.text = [NSString stringWithFormat:@"%@%@\n%@", tr(@"Не удалось отправить: ", @"Could not send: "), error,
        tr(@"Проверьте интернет и повторите, либо поделитесь архивом журналов.", @"Check your connection and retry, or share the log archive.")];
    _share.hidden = NO;
}

- (void)progress:(float)value text:(NSString*)text
{
    dispatch_async(dispatch_get_main_queue(), ^{
        self->_bar.progress = value;
        self->_status.text = text;
    });
}

// nil -- отправлено; иначе текст ошибки. Фоновый поток.
- (NSString*)upload:(NSString*)desc steps:(NSString*)steps contact:(NSString*)contact logs:(BOOL)logs
              saves:(NSArray<NSString*>*)saves media:(NSArray<NSString*>*)media os:(NSString*)os
{
    NSMutableArray<NSArray<NSString*>*>* items = [NSMutableArray array]; // вид, путь
    if (logs)
    {
        NSString* zip = xr_ios_build_logs_zip();
        if (zip)
            [items addObject:@[ @"logs", zip ]];
    }
    [self progress:0 text:tr(@"Упаковка сохранений...", @"Packing saves...")];
    for (NSString* s in saves)
    {
        NSString* zip = [self zipSave:s];
        if (zip)
            [items addObject:@[ @"save", zip ]];
    }
    for (NSString* m in media)
        [items addObject:@[ @"media", m ]];
    unsigned long long total = 1, sent = 0;
    for (NSArray<NSString*>* it in items)
        total += file_size(it[1]);

    NSString* language = [NSLocale.preferredLanguages.firstObject ?: @"" componentsSeparatedByString:@"-"].firstObject;
    NSDictionary* begin = post_form(@{
        @"a" : @"begin", @"g" : game_key(), @"v" : info_value(@"XRVersionCode", @"0"),
        @"vn" : [info_value(@"XRVersionName", info_value(@"CFBundleShortVersionString", @"")) stringByAppendingString:@" iOS"],
        @"dev" : device_model(), @"os" : os, @"lang" : language ?: @"", @"desc" : desc, @"steps" : steps, @"contact" : contact
    });
    if (!begin)
        return tr(@"сайт не отвечает", @"the site does not respond");
    if (![begin[@"ok"] boolValue])
        return [NSString stringWithFormat:@"%@", begin[@"error"] ?: @"?"];
    NSString* rid = begin[@"rid"];
    NSString* token = begin[@"tok"];

    for (NSArray<NSString*>* it in items)
    {
        NSString* path = it[1];
        const unsigned long long size = file_size(path);
        if (!size)
            continue;
        NSFileHandle* f = [NSFileHandle fileHandleForReadingAtPath:path];
        const unsigned long long n = (size + kChunk - 1) / kChunk;
        NSString* fid = [NSString stringWithFormat:@"%08x", arc4random()];
        NSString* name = path.lastPathComponent;
        for (unsigned long long i = 0; i < n; ++i)
        {
            if (_cancelled)
                return tr(@"отменено", @"cancelled");
            @autoreleasepool
            {
                NSData* chunk = [f readDataOfLength:kChunk];
                BOOL ok = NO;
                for (int attempt = 0; attempt < 3 && !ok && !_cancelled; ++attempt)
                {
                    NSDictionary* r = post_chunk(@{
                        @"a" : @"file", @"rid" : rid, @"tok" : token, @"name" : name, @"kind" : it[0], @"fid" : fid,
                        @"i" : [NSString stringWithFormat:@"%llu", i], @"n" : [NSString stringWithFormat:@"%llu", n]
                    }, chunk);
                    ok = [r[@"ok"] boolValue];
                }
                if (!ok)
                    return [NSString stringWithFormat:tr(@"обрыв при отправке файла «%@»", @"connection lost while sending \"%@\""), name];
                sent += chunk.length;
                [self progress:float(double(sent) / double(total))
                          text:[NSString stringWithFormat:@"%@%@  %llu%%", tr(@"Отправка: ", @"Sending: "), name, sent * 100 / total]];
            }
        }
        [f closeFile];
    }
    NSDictionary* end = post_form(@{ @"a" : @"end", @"rid" : rid, @"tok" : token });
    return [end[@"ok"] boolValue] ? nil : tr(@"отчёт не закрылся", @"the report was not closed");
}
@end

void xr_ios_show_report()
{
    dispatch_async(dispatch_get_main_queue(), ^{
        UIViewController* top = xr_ios_top_vc();
        if (!top || [top isKindOfClass:XRReportController.class])
            return;
        XRReportController* form = [XRReportController new];
        form.modalPresentationStyle = UIModalPresentationFullScreen;
        [top presentViewController:form animated:YES completion:nil];
    });
}
