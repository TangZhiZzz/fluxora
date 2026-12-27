// 在主线程管理测速生命周期，工具输出只在任务结束时读取。
// 菜单栏应用没有常规的编辑菜单，地址栏自行响应常用快捷键。
@interface FluxoraAddress : NSComboBox
@end
@implementation FluxoraAddress
- (BOOL)performKeyEquivalent:(NSEvent *)event {
    if ((event.modifierFlags & NSEventModifierFlagDeviceIndependentFlagsMask) == NSEventModifierFlagCommand) {
        NSString *action =
            @{@"v" : @"paste:",
              @"c" : @"copy:",
              @"a" : @"selectAll:",
              @"x" : @"cut:",
              @"z" : @"undo:"}[event.charactersIgnoringModifiers];
        if (action && self.currentEditor)
            return [NSApp sendAction:NSSelectorFromString(action) to:self.currentEditor from:self];
    }
    return [super performKeyEquivalent:event];
}
@end

@interface FluxoraSpeed : NSObject <NSWindowDelegate>
@property NSWindow *panel;
@property NSPopUpButton *mode;
@property NSTextField *hint, *status, *down, *up;
@property FluxoraAddress *address;
@property NSArray<NSMutableArray<NSString *> *> *history;
@property NSButton *start;
@property NSProgressIndicator *progress;
@property NSTask *task;
@property NSArray<NSString *> *nodes;
@property NSInteger cursor, successCount;
@property NSString *node;
@property NSTimeInterval started;
@property uint64_t bytes, batchBytes;
@property double duration;
@end

@implementation FluxoraSpeed
- (instancetype)init {
    if (!(self = [super init]))
        return nil;
    self.panel = window(@"网络测速", 510, 354);
    self.panel.delegate = self;
    NSView *v = self.panel.contentView;
    label(v, NSMakeRect(24, 303, 100, 22), @"测速方式", 14);
    self.mode = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(125, 300, 362, 28)];
    [self.mode addItemsWithTitles:@[
        @"系统默认 · 下载与上传", @"自定义文件地址 · 仅下载", @"自定义网络质量配置 · 下载与上传",
        @"多节点 · 依次下载"
    ]];
    self.mode.target = self;
    self.mode.action = @selector(updateMode:);
    [v addSubview:self.mode];
    self.history =
        @[ [NSMutableArray array], [NSMutableArray array], [NSMutableArray array], [NSMutableArray array] ];
    self.address = [[FluxoraAddress alloc] initWithFrame:NSMakeRect(24, 259, 462, 28)];
    self.address.lineBreakMode = NSLineBreakByTruncatingMiddle;
    [self.address setAccessibilityLabel:@"测速地址"];
    [v addSubview:self.address];
    self.hint = label(v, NSMakeRect(24, 207, 462, 44), @"", 12);
    self.hint.maximumNumberOfLines = 2;
    self.hint.lineBreakMode = NSLineBreakByWordWrapping;
    self.hint.textColor = NSColor.secondaryLabelColor;
    label(v, NSMakeRect(24, 174, 201, 20), @"↓ 下载速度", 13);
    label(v, NSMakeRect(262, 174, 201, 20), @"↑ 上传速度", 13);
    self.down = label(v, NSMakeRect(24, 129, 225, 38), @"—", 24);
    self.up = label(v, NSMakeRect(262, 129, 225, 38), @"—", 24);
    self.progress = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(24, 108, 462, 10)];
    self.progress.indeterminate = YES;
    self.progress.displayedWhenStopped = NO;
    [v addSubview:self.progress];
    self.status = label(v, NSMakeRect(24, 67, 462, 36), @"", 12);
    self.status.maximumNumberOfLines = 2;
    self.status.lineBreakMode = NSLineBreakByWordWrapping;
    self.start = [NSButton buttonWithTitle:@"开始测速" target:self action:@selector(run:)];
    self.start.frame = NSMakeRect(364, 20, 126, 34);
    self.start.keyEquivalent = @"\r";
    [v addSubview:self.start];
    label(v, NSMakeRect(24, 25, 335, 22), @"使用系统路由，测速会消耗实际网络流量。", 12).textColor =
        NSColor.secondaryLabelColor;
    [NSNotificationCenter.defaultCenter addObserver:self
                                           selector:@selector(onQuit:)
                                               name:NSApplicationWillTerminateNotification
                                             object:nil];
    [self updateMode:nil];
    return self;
}
- (void)updateMode:(id)sender {
    NSInteger mode = self.mode.indexOfSelectedItem;
    self.address.enabled = mode != 0;
    [self.address removeAllItems];
    [self.address addItemsWithObjectValues:self.history[mode]];
    self.address.stringValue = self.history[mode].firstObject ?: @"";
    self.address.placeholderString = @[
        @"由 macOS 自动选择服务器", @"https://example.com/test.bin", @"https://example.com/config.json",
        @"多个文件直链用空格分隔"
    ][mode];
    self.hint.stringValue = @[
        @"通过 macOS networkQuality 测试上下行带宽，最长约 30 秒。",
        @"输入可信的大文件直链，最多下载 10 秒，不保存文件。小文件、网页或限速服务器可能低估带宽。",
        @"仅支持 networkQuality 配置 URL。配置可指定其他收发服务器，请只使用可信来源。",
        @"用空格分隔 2 至 8 个 HTTP(S) 大文件直链。每个节点最多下载 10 秒，结果可在测速历史中对比。"
    ][mode];
    self.down.stringValue = self.up.stringValue = @"—";
    self.status.stringValue = @"准备就绪";
}
- (void)busy:(BOOL)running {
    self.mode.enabled = !running;
    self.address.enabled = !running && self.mode.indexOfSelectedItem != 0;
    self.start.title = running ? @"停止测速" : @"开始测速";
    if (running)
        [self.progress startAnimation:nil];
    else
        [self.progress stopAnimation:nil];
}
- (void)cancel {
    NSTask *task = self.task;
    self.task = nil;
    if (task.running)
        [task terminate];
    [self busy:NO];
    self.status.stringValue = @"测速已停止";
}
- (void)onQuit:(NSNotification *)note {
    if (self.task)
        [self cancel];
}
- (void)windowWillClose:(NSNotification *)note {
    if (self.task)
        [self cancel];
}
- (void)finish:(NSTask *)task output:(NSData *)data {
    if (self.task != task)
        return;
    self.task = nil;
    [self busy:NO];
    int code = task.terminationStatus;
    self.status.stringValue = @"测速失败，请检查网络、地址及服务器是否支持所选方式。";
    if (self.mode.indexOfSelectedItem == 1 || self.mode.indexOfSelectedItem == 3) {
        NSString *text = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
        NSArray *values = [text componentsSeparatedByString:@"|"];
        if (values.count != 3)
            return;
        NSInteger http = [values[0] integerValue];
        self.bytes = MAX(0, [values[1] longLongValue]);
        self.batchBytes += self.bytes;
        self.duration = [values[2] doubleValue];
        if (http >= 300) {
            self.status.stringValue =
                [NSString stringWithFormat:@"HTTP %ld，请填写可直接下载的文件地址。", (long)http];
            return;
        }
        double bytes = [values[1] doubleValue], seconds = [values[2] doubleValue];
        if ((code != 0 && code != 28) || http < 200 || bytes <= 0 || seconds <= 0)
            return;
        self.down.stringValue = [NSString stringWithFormat:@"%.2f Mbps", bytes * 8e-6 / seconds];
        event(self.mode.indexOfSelectedItem == 3 ? @"多节点" : @"文件", self.node,
              self.down.stringValue.doubleValue, -1);
        self.successCount++;
        self.status.stringValue =
            [NSString stringWithFormat:@"已下载 %.2f MB，耗时 %.2f 秒。%@", bytes / 1e6, seconds,
                                       seconds < 1 ? @"样本较短，建议使用更大的文件。" : @""];
    } else {
        if (code != 0 || !data.length)
            return;
        id json = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
        if (![json isKindOfClass:NSDictionary.class])
            return;
        NSNumber *d = json[@"dl_throughput"], *u = json[@"ul_throughput"];
        if (![d isKindOfClass:NSNumber.class] || ![u isKindOfClass:NSNumber.class])
            return;
        self.down.stringValue = [NSString stringWithFormat:@"%.2f Mbps", d.doubleValue / 1e6];
        self.up.stringValue = [NSString stringWithFormat:@"%.2f Mbps", u.doubleValue / 1e6];
        event(@"网络质量", self.node ?: @"系统默认", self.down.stringValue.doubleValue,
              self.up.stringValue.doubleValue);
        self.status.stringValue = @"上下行测速完成";
    }
}
- (void)run:(id)sender {
    if (self.task) {
        [self cancel];
        return;
    }
    NSInteger mode = self.mode.indexOfSelectedItem;
    NSString *url = [self.address.stringValue
        stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    self.nodes =
        mode == 3 ? [url componentsSeparatedByCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet]
                  : @[ url ];
    if (mode == 3) {
        self.nodes = [self.nodes filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"length > 0"]];
        if (self.nodes.count < 2 || self.nodes.count > 8) {
            self.status.stringValue = @"请用空格分隔 2 至 8 个文件直链。";
            return;
        }
    }
    for (NSString *node in self.nodes) {
        NSURLComponents *parts = [NSURLComponents componentsWithString:node];
        self.down.stringValue = self.up.stringValue = @"—";
        if (mode && (!parts.host.length || !parts.URL || parts.user || parts.password ||
                     !([parts.scheme.lowercaseString isEqual:@"https"] ||
                       [parts.scheme.lowercaseString isEqual:@"http"]))) {
            self.status.stringValue = @"请输入有效的 HTTP 或 HTTPS 地址，不要包含用户名或密码。";
            return;
        }
    }
    self.batchBytes = 0;
    self.cursor = 0;
    self.successCount = 0;
    [self nextNode];
}
- (void)nextNode {
    NSInteger mode = self.mode.indexOfSelectedItem;
    NSString *url = self.address.stringValue;
    NSURLComponents *parts = [NSURLComponents componentsWithString:self.nodes[self.cursor++]];
    self.node = parts.host;
    self.duration = self.bytes = 0;
    self.down.stringValue = self.up.stringValue = @"—";
    if (mode == 3)
        mode = 1;
    NSTask *task = [NSTask new];
    task.executableURL = [NSURL fileURLWithPath:mode == 1 ? @"/usr/bin/curl" : @"/usr/bin/networkQuality"];
    if (mode == 1) {
        task.arguments = @[
            @"-q", @"--globoff", @"--proto", @"=http,https", @"--silent", @"--max-time", @"10",
            @"--connect-timeout", @"5", @"--output", @"/dev/null", @"--write-out",
            @"%{http_code}|%{size_download}|%{time_total}", @"--url", parts.URL.absoluteString
        ];
    } else {
        task.arguments =
            mode == 2 ? @[ @"-c", @"-M", @"30", @"-C", parts.URL.absoluteString ] : @[ @"-c", @"-M", @"30" ];
    }
    NSPipe *pipe = [NSPipe pipe];
    task.standardOutput = pipe;
    task.standardError = NSFileHandle.fileHandleWithNullDevice;
    self.task = task;
    NSError *error = nil;
    self.started = NSProcessInfo.processInfo.systemUptime;
    if (![task launchAndReturnError:&error]) {
        self.task = nil;
        self.status.stringValue = error.localizedDescription;
        return;
    }
    if (mode && self.cursor == 1) {
        NSMutableArray *recent = self.history[self.mode.indexOfSelectedItem];
        [recent removeObject:url];
        [recent insertObject:url atIndex:0];
        if (recent.count > 8)
            [recent removeLastObject];
        [self.address removeAllItems];
        [self.address addItemsWithObjectValues:recent];
        self.address.stringValue = url;
    }
    self.status.stringValue =
        [NSString stringWithFormat:@"正在测速 %ld / %lu   %@", (long)self.cursor,
                                   (unsigned long)self.nodes.count, self.node ?: @"系统默认"];
    [self busy:YES];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        NSData *data = [pipe.fileHandleForReading readDataToEndOfFile];
        [task waitUntilExit];
        dispatch_async(dispatch_get_main_queue(), ^{
            if (task != self.task)
                return;
            NSInteger successes = self.successCount;
            [self finish:task output:data];
            if (mode == 1 && ![prefs() boolForKey:@"private"]) {
                BOOL ok = self.successCount > successes;
                NSString *reason = ok ? @"" : [self.status.stringValue hasPrefix:@"HTTP"]
                    ? [self.status.stringValue componentsSeparatedByString:@"，"].firstObject
                    : task.terminationStatus == 28 ? @"超时" : task.terminationStatus == 6 ? @"解析失败"
                    : task.terminationStatus == 7 ? @"连接失败" : @"下载失败";
                query(@"INSERT INTO downloads VALUES(datetime('now','localtime'),?,?,?,?,?)",
                      @[ self.node, @(ok ? self.down.stringValue.doubleValue : 0),
                         @(self.duration ?: NSProcessInfo.processInfo.systemUptime - self.started), reason, @(self.bytes) ]);
            }
            if (pageVisible(2))
                [records refresh:nil];
            if (self.cursor < self.nodes.count)
                [self nextNode];
            else if (self.nodes.count > 1)
                self.status.stringValue =
                    [NSString stringWithFormat:@"成功 %ld / %lu 个节点，已下载 %@。%@", (long)self.successCount,
                                               (unsigned long)self.nodes.count, amount(self.batchBytes),
                                               [prefs() boolForKey:@"private"]
                                                   ? @"历史记录已暂停。"
                                                   : @"在历史记录的「测速明细」查看结果。"];
        });
    });
}
@end
