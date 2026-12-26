#ifndef FLOW_VERSION
#define FLOW_VERSION "1.1.0"
#endif
static NSString *version(void) { return @FLOW_VERSION; }
static NSArray *fontNames(void) { return @[ @"系统", @"Menlo", @"Helvetica Neue", @"Courier" ]; }
static NSFont *rateFont(CGFloat size) {
    NSInteger index = [prefs() integerForKey:@"font"];
    NSInteger weight = [prefs() integerForKey:@"weight"];
    if (index > 0 && index < fontNames().count) {
        NSFont *font = [NSFont fontWithName:fontNames()[index] size:size];
        if (font)
            return weight == 2
                       ? font
                       : [NSFontManager.sharedFontManager convertFont:font toHaveTrait:NSBoldFontMask];
    }
    return [NSFont monospacedDigitSystemFontOfSize:size
                                            weight:weight == 2   ? NSFontWeightRegular
                                                   : weight == 1 ? NSFontWeightMedium
                                                                 : NSFontWeightBold];
}
static NSString *styled(NSString *line, int index) {
    NSInteger style = [prefs() integerForKey:@"arrow"];
    NSArray *arrows = @[ @[ @"↓", @"↑" ], @[ @"▼", @"▲" ], @[ @"下", @"上" ], @[ @"D", @"U" ] ];
    if (style < 0 || style >= arrows.count || line.length < 2)
        return line;
    return [arrows[style][index] stringByAppendingString:[line substringFromIndex:1]];
}
static BOOL newer(NSString *tag) {
    if ([tag hasPrefix:@"v"])
        tag = [tag substringFromIndex:1];
    if (!tag.length ||
        [tag rangeOfCharacterFromSet:[[NSCharacterSet characterSetWithCharactersInString:@"0123456789."]
                                         invertedSet]]
                .location != NSNotFound)
        return NO;
    return [tag compare:version() options:NSNumericSearch] == NSOrderedDescending;
}
@interface Sidebar : NSObject
@property NSArray<NSView *> *pages;
@property NSArray<NSButton *> *buttons;
@property NSTextField *update, *storage, *sample;
@property NSButton *check;
@end
static Sidebar *sidebar;
static void showPanelImpl(int tag);
@implementation Sidebar
- (void)select:(NSButton *)sender {
    for (int i = 0; i < self.pages.count; i++) {
        self.pages[i].hidden = i != sender.tag;
        self.buttons[i].state = i == sender.tag;
    }
    self.storage.stringValue = dbError ?: dbPath;
    [ui syncDisplay];
}
- (void)open:(NSButton *)b {
    showPanelImpl((int)b.tag);
}
- (void)apply:(NSControl *)sender {
    if ([sender isKindOfClass:NSPopUpButton.class])
        [prefs() setInteger:((NSPopUpButton *)sender).indexOfSelectedItem forKey:sender.identifier];
    else
        [prefs() setBool:((NSButton *)sender).state forKey:sender.identifier];
    if ([sender.identifier isEqual:@"autoCheck"] && [prefs() boolForKey:@"autoCheck"])
        [self checkNow:nil];
    [ui syncDisplay];
    self.sample.font = rateFont(17);
    self.sample.stringValue =
        [NSString stringWithFormat:@"%@     %@", styled(@"↓ 2.5 MB/s", 0), styled(@"↑ 420 KB/s", 1)];
}
- (void)option:(NSView *)v key:(NSString *)key name:(NSString *)text y:(int)y list:(NSArray *)items {
    label(v, NSMakeRect(26, y, 212, 22), text, 13);
    NSPopUpButton *b = popup(v, items, 248, y - 3, 226, self, @selector(apply:));
    b.identifier = key;
    [b selectItemAtIndex:MAX(0, MIN((NSInteger)items.count - 1, [prefs() integerForKey:key]))];
}
- (void)flag:(NSView *)v key:(NSString *)key name:(NSString *)text y:(int)y {
    NSButton *b = [NSButton checkboxWithTitle:text target:self action:@selector(apply:)];
    b.frame = NSMakeRect(24, y, 450, 26);
    b.identifier = key;
    b.state = [prefs() boolForKey:key];
    [v addSubview:b];
}
- (void)link:(NSView *)v title:(NSString *)title y:(int)y tag:(int)tag {
    button(v, title, 21, y, 234, self, @selector(open:)).tag = tag;
}
- (void)describe:(NSView *)v text:(NSString *)s y:(int)y {
    NSTextField *f = label(v, NSMakeRect(26, y, 442, 60), s, 13);
    f.maximumNumberOfLines = 3;
    f.lineBreakMode = NSLineBreakByWordWrapping;
    f.textColor = NSColor.secondaryLabelColor;
}
- (void)releases:(id)sender {
    [NSWorkspace.sharedWorkspace
        openURL:[NSURL URLWithString:@"https://github.com/TangZhiZzz/netfluss-rs/releases"]];
}
- (void)checkNow:(id)sender {
    if (!self.check.enabled || checking)
        return;
    [prefs() setDouble:NSDate.date.timeIntervalSince1970 forKey:@"lastCheck"];
    self.check.enabled = NO;
    self.update.stringValue = @"正在检查 GitHub Release…";
    runTool(@"/usr/bin/curl",
            @[
                @"-q", @"-fsS", @"--max-time", @"12",
                @"https://api.github.com/repos/TangZhiZzz/netfluss-rs/releases/latest"
            ],
            15, ^(NSString *s, BOOL success) {
                self.check.enabled = YES;
                id obj = [NSJSONSerialization JSONObjectWithData:[s dataUsingEncoding:NSUTF8StringEncoding]
                                                         options:0
                                                           error:nil];
                NSString *tag = [obj isKindOfClass:NSDictionary.class] ? obj[@"tag_name"] : nil;
                if (!success || ![tag isKindOfClass:NSString.class]) {
                    self.update.stringValue = @"检查失败，请稍后重试。";
                    return;
                }
                BOOL upgrade = newer(tag);
                self.update.stringValue = [NSString
                    stringWithFormat:upgrade ? @"可下载新版 %@" : @"最新公开版本 %@，暂时无需更新", tag];
                if (upgrade)
                    warnUser(self.update.stringValue);
            });
}
- (void)folder:(id)sender {
    if (!checking)
        [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[ [NSURL fileURLWithPath:dbPath] ]];
}
- (void)erase:(id)sender {
    NSAlert *a = [NSAlert new];
    a.messageText = @"删除全部本地历史？";
    a.informativeText = @"网卡、应用、测速及断网历史将删除，无法撤销。当前会话统计仍会保留。";
    [a addButtonWithTitle:@"取消"];
    [a addButtonWithTitle:@"删除历史"];
    [a beginSheetModalForWindow:ui.settings
              completionHandler:^(NSModalResponse r) {
                  if (r != NSAlertSecondButtonReturn)
                      return;
                  query(@"BEGIN", @[]);
                  query(@"DELETE FROM daily", @[]);
                  query(@"DELETE FROM events", @[]);
                  query(@"COMMIT", @[]);
                  [records refresh:nil];
                  self.storage.stringValue = dbError ?: @"本地历史已删除";
              }];
}
- (void)install {
    NSArray *titles =
        @[ @"通用", @"外观", @"流量统计", @"网络监控", @"网络测速", @"通知提醒", @"数据管理", @"关于" ];
    NSArray *icons = @[
        @"gearshape", @"paintbrush", @"chart.bar", @"waveform.path.ecg", @"speedometer", @"bell",
        @"externaldrive", @"info.circle"
    ];
    NSView *general = ui.settings.contentView;
    [ui.settings setContentView:[NSView new]];
    [ui.settings setContentSize:NSMakeSize(660, 566)];
    [ui.settings center];
    NSView *root = ui.settings.contentView;
    NSVisualEffectView *side = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0, 0, 160, 566)];
    side.material = NSVisualEffectMaterialSidebar;
    [root addSubview:side];
    NSMutableArray *pages = [NSMutableArray array], *buttons = [NSMutableArray array];
    for (int i = 0; i < 8; i++) {
        NSButton *b = button(side, titles[i], 10, 508 - 43 * i, 140, self, @selector(select:));
        b.tag = i;
        b.image = [NSImage imageWithSystemSymbolName:icons[i] accessibilityDescription:nil];
        b.imagePosition = NSImageLeading;
        b.bezelStyle = NSBezelStylePush;
        [b setButtonType:NSButtonTypePushOnPushOff];
        [buttons addObject:b];
        NSView *v = i ? [NSView new] : general;
        v.frame = NSMakeRect(160, 0, 500, 566);
        [root addSubview:v];
        [pages addObject:v];
        if (i)
            label(v, NSMakeRect(26, 502, 430, 32), titles[i], 21);
    }
    self.buttons = buttons;
    self.pages = pages;
    label(side, NSMakeRect(26, 24, 120, 20), [@"流速  " stringByAppendingString:version()], 12).textColor =
        NSColor.secondaryLabelColor;
    NSView *v = pages[1];
    [self option:v key:@"font" name:@"菜单栏字体" y:448 list:fontNames()];
    [self option:v key:@"size" name:@"字号" y:405 list:@[ @"标准", @"小", @"大" ]];
    [self option:v key:@"weight" name:@"字重（系统字体）" y:362 list:@[ @"粗体", @"中等", @"常规" ]];
    [self option:v key:@"arrow" name:@"方向标记" y:319 list:@[ @"↓  ↑", @"▼  ▲", @"下  上", @"D  U" ]];
    [self flag:v key:@"back" name:@"使用半透明圆角背景" y:264];
    [self flag:v key:@"idle" name:@"空闲时隐藏数字，保留菜单入口" y:226];
    [self flag:v key:@"hot" name:@"超过提醒阈值时显示红色" y:188];
    self.sample = label(v, NSMakeRect(26, 114, 440, 35), @"", 17);
    self.sample.font = rateFont(17);
    self.sample.stringValue =
        [NSString stringWithFormat:@"%@     %@", styled(@"↓ 2.5 MB/s", 0), styled(@"↑ 420 KB/s", 1)];
    [self describe:v text:@"字体和标记示例。布局、单位与配色可在「通用」中调整。" y:32];
    v = pages[2];
    [self
        describe:v
            text:
                @"按外层应用包合并可识别的辅助进程。点击应用查看最近约 3 分钟的流量曲线，支持筛选和导出 CSV。"
               y:416];
    [self link:v title:@"应用流量" y:360 tag:10];
    [self link:v title:@"历史流量" y:314 tag:11];
    v = pages[3];
    [self flag:v key:@"latency" name:@"菜单栏显示延迟（需启动持续 Ping）" y:447];
    [self describe:v
              text:@"持续 Ping 每 5 "
                   @"秒探测一次目标。可在网络详情中启动或停止，重新启动流速时沿用上次状态。断网记录基于本机网"
                   @"络路径。"
                 y:358];
    [self link:v title:@"网络详情与延迟" y:307 tag:12];
    [self link:v title:@"网络工具箱" y:260 tag:13];
    [self link:v title:@"查看断网记录" y:213 tag:15];
    v = pages[4];
    [self describe:v
              text:@"可选择系统测速、单个文件或一组文件直链。多节点测试按顺序运行，每个地址最多下载 10 "
                   @"秒。历史仅记录主机名和结果。"
                 y:409];
    [self link:v title:@"网络测速" y:352 tag:6];
    [self link:v title:@"测速历史" y:306 tag:14];
    v = pages[5];
    [self flag:v key:@"alert" name:@"应用连续 3 次采样达到阈值时弹窗" y:446];
    [self option:v
             key:@"limit"
            name:@"带宽阈值"
               y:390
            list:@[ @"10 MB/s", @"1 MB/s", @"5 MB/s", @"20 MB/s", @"50 MB/s", @"100 MB/s" ]];
    [self flag:v key:@"linkAlert" name:@"断网与恢复时弹窗" y:332];
    [self describe:v text:@"提醒在屏幕右上角停留 7 秒。同一应用的带宽提醒间隔至少 5 分钟。" y:248];
    v = pages[6];
    [self flag:v key:@"private" name:@"暂停保存历史（保留已有记录）" y:450];
    [self describe:v
              text:@"SQLite 数据库仅存放在本机，默认保留至手动删除。按日保存网卡与应用流量，不记录访问内容。"
                 y:365];
    self.storage = label(v, NSMakeRect(26, 300, 443, 54), dbPath, 12);
    self.storage.selectable = YES;
    self.storage.maximumNumberOfLines = 3;
    self.storage.lineBreakMode = NSLineBreakByCharWrapping;
    button(v, @"在访达中显示", 20, 248, 170, self, @selector(folder:));
    button(v, @"删除本地历史…", 206, 248, 180, self, @selector(erase:));
    v = pages[7];
    label(v, NSMakeRect(25, 425, 420, 37), [@"流速  " stringByAppendingString:version()], 24);
    [self flag:v key:@"autoCheck" name:@"每天自动检查 GitHub Release" y:364];
    self.check = button(v, @"检查更新", 20, 304, 140, self, @selector(checkNow:));
    button(v, @"打开下载页面 ↗", 177, 304, 180, self, @selector(releases:));
    self.update = label(v, NSMakeRect(26, 252, 445, 32), @"检查后会提示可下载的新版本。", 13);
    [self select:buttons.firstObject];
}
@end
