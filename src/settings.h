#import "storage.h"
static NSString *version(void) { return @FLUXORA_VERSION; }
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
@interface PreferenceRow : NSButton
@property NSString *symbol;
@end
@implementation PreferenceRow
- (void)drawRect:(NSRect)rect {
    BOOL selected = self.state == NSControlStateValueOn;
    if (selected || self.highlighted) {
        [(selected ? NSColor.controlAccentColor : NSColor.quaternaryLabelColor) setFill];
        [[NSBezierPath bezierPathWithRoundedRect:NSInsetRect(self.bounds, 0, 1) xRadius:8 yRadius:8] fill];
    }
    NSColor *color = selected ? NSColor.whiteColor : NSColor.labelColor;
    NSImage *symbol = [NSImage imageWithSystemSymbolName:self.symbol accessibilityDescription:nil];
    NSImageSymbolConfiguration *config =
        [NSImageSymbolConfiguration configurationWithPointSize:15 weight:NSFontWeightMedium];
    symbol = [symbol imageWithSymbolConfiguration:config];
    NSImage *tinted = [NSImage imageWithSize:symbol.size
                                     flipped:NO
                              drawingHandler:^BOOL(NSRect r) {
                                  [symbol drawInRect:r];
                                  [(selected ? color : NSColor.secondaryLabelColor) setFill];
                                  NSRectFillUsingOperation(r, NSCompositingOperationSourceIn);
                                  return YES;
                              }];
    [tinted drawAtPoint:NSMakePoint(21 - tinted.size.width / 2,
                                    (self.bounds.size.height - tinted.size.height) / 2)
               fromRect:NSZeroRect
              operation:NSCompositingOperationSourceOver
               fraction:1];
    NSDictionary *style = @{
        NSFontAttributeName : [NSFont systemFontOfSize:13
                                                weight:selected ? NSFontWeightSemibold : NSFontWeightRegular],
        NSForegroundColorAttributeName : color
    };
    [self.title
           drawAtPoint:NSMakePoint(
                           41, (self.bounds.size.height - [self.title sizeWithAttributes:style].height) / 2)
        withAttributes:style];
}
@end
@interface Sidebar : NSObject
@property NSArray<NSView *> *pages;
@property NSArray<NSButton *> *buttons;
@property NSTextField *update, *storage, *sample, *quotaLabel;
@property NSButton *check;
@end
static Sidebar *sidebar;
static void showPanelImpl(int tag);
@implementation Sidebar
- (void)select:(NSButton *)sender {
    for (int i = 0; i < self.pages.count; i++) {
        self.pages[i].hidden = i != sender.tag;
        self.buttons[i].state = i == sender.tag;
        self.buttons[i].needsDisplay = YES;
    }
    self.storage.stringValue = dbError ?: dbPath;
    self.quotaLabel.stringValue = quotaStatus(NO);
    [ui syncDisplay];
}
- (void)open:(NSButton *)b {
    [ui.settings orderOut:nil];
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
    self.quotaLabel.stringValue = quotaStatus(NO);
    self.sample.font = rateFont(17);
    self.sample.stringValue =
        [NSString stringWithFormat:@"%@     %@", styled(@"↓ 2.5 MB/s", 0), styled(@"↑ 420 KB/s", 1)];
}
- (void)option:(NSView *)v key:(NSString *)key name:(NSString *)text y:(int)y list:(NSArray *)items {
    label(v, NSMakeRect(36, y, 202, 22), text, 13);
    NSPopUpButton *b = popup(v, items, 237, y - 3, 228, self, @selector(apply:));
    b.identifier = key;
    [b selectItemAtIndex:MAX(0, MIN((NSInteger)items.count - 1, [prefs() integerForKey:key]))];
}
- (void)flag:(NSView *)v key:(NSString *)key name:(NSString *)text y:(int)y {
    NSButton *b = [NSButton checkboxWithTitle:text target:self action:@selector(apply:)];
    b.frame = NSMakeRect(34, y, 430, 26);
    b.identifier = key;
    b.state = [prefs() boolForKey:key];
    [v addSubview:b];
}
- (void)link:(NSView *)v title:(NSString *)title y:(int)y tag:(int)tag {
    button(v, title, 21, y, 234, self, @selector(open:)).tag = tag;
}
- (void)describe:(NSView *)v text:(NSString *)s y:(int)y {
    NSTextField *f = label(v, NSMakeRect(36, y, 425, 60), s, 13);
    f.maximumNumberOfLines = 3;
    f.lineBreakMode = NSLineBreakByWordWrapping;
    f.textColor = NSColor.secondaryLabelColor;
}
- (void)releases:(id)sender {
    [NSWorkspace.sharedWorkspace
        openURL:[NSURL URLWithString:@"https://github.com/TangZhiZzz/fluxora/releases"]];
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
                @"https://api.github.com/repos/TangZhiZzz/fluxora/releases/latest"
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
                  query(@"DELETE FROM hourly", @[]);
                  query(@"DELETE FROM probes", @[]);
                  query(@"DELETE FROM tests", @[]);
                  query(@"DELETE FROM downloads", @[]);
                  query(@"DELETE FROM events", @[]);
                  query(@"COMMIT", @[]);
                  [records refresh:nil];
                  self.storage.stringValue = dbError ?: @"本地历史已删除";
              }];
}
- (void)backup:(id)sender {
    NSSavePanel *panel = NSSavePanel.savePanel;
    panel.nameFieldStringValue = [NSString stringWithFormat:@"Fluxora-%@.fluxora", day(NSDate.date)];
    panel.message = @"包含应用名称、网络记录与测速主机名。文件未加密，请妥善保管。";
    [panel beginSheetModalForWindow:ui.settings completionHandler:^(NSModalResponse result) {
        if (result != NSModalResponseOK)
            return;
        if ([panel.URL.path isEqual:dbPath] || ![panel.URL.pathExtension isEqual:@"fluxora"]) {
            self.storage.stringValue = @"请保存为独立的 .fluxora 文件";
            return;
        }
        self.storage.stringValue = [historyBackup() writeToURL:panel.URL atomically:YES] ? @"备份完成" : @"备份失败";
    }];
}
- (void)restore:(id)sender {
    NSOpenPanel *panel = NSOpenPanel.openPanel;
    panel.allowsMultipleSelection = NO;
    [panel beginSheetModalForWindow:ui.settings completionHandler:^(NSModalResponse result) {
        if (result != NSModalResponseOK)
            return;
        NSData *data = [NSData dataWithContentsOfURL:panel.URL];
        NSAlert *alert = [NSAlert new];
        alert.messageText = @"用备份替换全部本地历史？";
        alert.informativeText = @"当前历史会被覆盖。设置与本次流量不变，自动清理策略仍会生效。";
        [alert addButtonWithTitle:@"取消"];
        [alert addButtonWithTitle:@"替换历史"];
        [alert beginSheetModalForWindow:ui.settings completionHandler:^(NSModalResponse reply) {
            if (reply != NSAlertSecondButtonReturn)
                return;
            self.storage.stringValue = restoreHistory(data) ? @"已恢复历史" : @"恢复失败，请检查备份格式和数据库状态";
            [records refresh:nil];
        }];
    }];
}
- (void)retention:(NSPopUpButton *)menu {
    NSInteger days = menu.selectedItem.tag;
    if (!days) {
        [prefs() removeObjectForKey:@"retention"];
        return;
    }
    [menu selectItemWithTag:[prefs() integerForKey:@"retention"]];
    NSAlert *alert = [NSAlert new];
    alert.messageText = [NSString stringWithFormat:@"仅保留最近 %ld 天？", (long)days];
    alert.informativeText = [NSString stringWithFormat:@"将删除 %@ 之前的 %ld 条记录，以后按天清理。建议先备份。",
        cutoff(days), (long)pruneHistory(days, YES)];
    [alert addButtonWithTitle:@"取消"];
    [alert addButtonWithTitle:@"启用并清理"];
    [alert beginSheetModalForWindow:ui.settings completionHandler:^(NSModalResponse result) {
        if (result == NSAlertSecondButtonReturn) {
            pruneHistory(days, NO);
            if (!dbError) {
                [prefs() setInteger:days forKey:@"retention"];
                [menu selectItemWithTag:days];
            }
            [records refresh:nil];
            self.storage.stringValue = dbError ?: @"历史保留策略已更新";
        }
    }];
}
- (void)maintenance {
    static NSString *lastDay;
    NSString *today = day(NSDate.date);
    if (!checking && ![lastDay isEqual:today]) {
        pruneHistory([prefs() integerForKey:@"retention"], NO);
        lastDay = today;
    }
    self.quotaLabel.stringValue = quotaStatus(![prefs() boolForKey:@"private"]);
}
- (void)install {
    NSArray *titles = @[ @"通用", @"外观", @"监控与提醒", @"流量额度", @"数据管理", @"关于" ];
    NSArray *icons = @[ @"gearshape", @"paintbrush", @"bell", @"gauge.medium", @"externaldrive", @"info.circle" ];
    NSView *general = ui.settings.contentView;
    [ui.settings setContentView:[NSView new]];
    [ui.settings setContentSize:NSMakeSize(660, 566)];
    [ui.settings center];
    NSView *root = ui.settings.contentView;
    NSVisualEffectView *side = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0, 0, 160, 566)];
    side.material = NSVisualEffectMaterialSidebar;
    [root addSubview:side];
    NSMutableArray *pages = [NSMutableArray array], *buttons = [NSMutableArray array];
    label(side, NSMakeRect(20, 519, 120, 22), @"流光设置", 14);
    for (int i = 0; i < titles.count; i++) {
        PreferenceRow *b = [[PreferenceRow alloc] initWithFrame:NSMakeRect(10, 467 - 40 * i, 140, 36)];
        b.tag = i;
        b.symbol = icons[i];
        b.title = titles[i];
        b.bordered = NO;
        b.target = self;
        b.action = @selector(select:);
        [b setAccessibilityLabel:b.title];
        [side addSubview:b];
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
    label(side, NSMakeRect(26, 24, 120, 20), [@"Fluxora  " stringByAppendingString:version()], 12).textColor =
        NSColor.secondaryLabelColor;
    NSView *v = pages[1];
    for (NSValue *val in @[
             [NSValue valueWithRect:NSMakeRect(18, 297, 464, 188)],
             [NSValue valueWithRect:NSMakeRect(18, 169, 464, 116)],
             [NSValue valueWithRect:NSMakeRect(18, 30, 464, 126)]
         ]) {
        NSBox *box = [[NSBox alloc] initWithFrame:val.rectValue];
        box.boxType = NSBoxCustom;
        box.titlePosition = NSNoTitle;
        box.cornerRadius = 12;
        box.borderWidth = 1;
        box.borderColor = NSColor.separatorColor;
        box.fillColor = NSColor.controlBackgroundColor;
        [v addSubview:box];
    }
    [self option:v key:@"font" name:@"菜单栏字体" y:448 list:fontNames()];
    [self option:v key:@"size" name:@"字号" y:405 list:@[ @"标准", @"小", @"大" ]];
    [self option:v key:@"weight" name:@"字重（系统字体）" y:362 list:@[ @"粗体", @"中等", @"常规" ]];
    [self option:v key:@"arrow" name:@"方向标记" y:319 list:@[ @"↓  ↑", @"▼  ▲", @"下  上", @"D  U" ]];
    [self flag:v key:@"back" name:@"使用半透明圆角背景" y:247];
    [self flag:v key:@"idle" name:@"空闲时隐藏数字，保留菜单入口" y:214];
    [self flag:v key:@"hot" name:@"超过提醒阈值时显示红色" y:181];
    self.sample = label(v, NSMakeRect(36, 94, 427, 35), @"", 17);
    self.sample.font = rateFont(17);
    self.sample.stringValue =
        [NSString stringWithFormat:@"%@     %@", styled(@"↓ 2.5 MB/s", 0), styled(@"↑ 420 KB/s", 1)];
    [self describe:v text:@"菜单栏预览 · 布局、单位和配色可在「通用」中调整。" y:24];
    v = pages[2];
    [self flag:v key:@"alert" name:@"应用连续 3 次采样达到阈值时弹窗" y:446];
    [self option:v
             key:@"limit"
            name:@"带宽阈值"
               y:390
            list:@[ @"10 MB/s", @"1 MB/s", @"5 MB/s", @"20 MB/s", @"50 MB/s", @"100 MB/s" ]];
    [self flag:v key:@"linkAlert" name:@"断网与恢复时弹窗" y:332];
    [self describe:v text:@"提醒在屏幕右上角停留 7 秒。同一应用的带宽提醒间隔至少 5 分钟。" y:248];
    [self flag:v key:@"latency" name:@"在菜单栏显示延迟" y:206];
    [self describe:v text:@"在「网络工具」中开启持续 Ping 后，每 5 秒刷新一次延迟。" y:128];
    [self link:v title:@"打开网络工具" y:100 tag:12];
    [self flag:v key:@"quiet" name:@"夜间静音（22:00 至次日 08:00）" y:45];
    v = pages[3];
    [self option:v key:@"quota" name:@"月度额度" y:444 list:@[ @"关闭", @"10 GB", @"30 GB", @"50 GB", @"100 GB", @"200 GB", @"500 GB", @"1 TB" ]];
    NSMutableArray *days = [NSMutableArray array];
    for (int i = 1; i <= 28; i++)
        [days addObject:[NSString stringWithFormat:@"每月 %d 日", i]];
    [self option:v key:@"cycle" name:@"账期开始日" y:390 list:days];
    [self option:v key:@"quotaPercent" name:@"提醒阈值" y:336 list:@[ @"80%", @"90%", @"100%" ]];
    self.quotaLabel = label(v, NSMakeRect(36, 256, 444, 38), @"", 16);
    [self describe:v text:@"按本机已保存的全部网卡历史估算，每分钟检查一次。停用历史或删除记录会影响估算，实际用量以运营商为准。" y:160];
    v = pages[4];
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
    button(v, @"备份历史…", 20, 199, 170, self, @selector(backup:));
    button(v, @"恢复历史…", 206, 199, 180, self, @selector(restore:));
    label(v, NSMakeRect(30, 141, 155, 24), @"历史保留期限", 13);
    NSPopUpButton *keep = popup(v, @[ @"手动清理", @"30 天", @"90 天", @"365 天" ], 199, 139, 185, self, @selector(retention:));
    for (NSInteger i = 0; i < 4; i++)
        [keep itemAtIndex:i].tag = [@[ @0, @30, @90, @365 ][i] integerValue];
    [keep selectItemWithTag:[prefs() integerForKey:@"retention"]];
    v = pages[5];
    label(v, NSMakeRect(25, 425, 420, 37), [@"Fluxora  " stringByAppendingString:version()], 24);
    [self flag:v key:@"autoCheck" name:@"每天自动检查 GitHub Release" y:364];
    self.check = button(v, @"检查更新", 20, 304, 140, self, @selector(checkNow:));
    button(v, @"打开下载页面 ↗", 177, 304, 180, self, @selector(releases:));
    self.update = label(v, NSMakeRect(26, 252, 445, 32), @"检查后会提示可下载的新版本。", 13);
    [self select:buttons.firstObject];
}
@end
