#import <Cocoa/Cocoa.h>
#import <ServiceManagement/ServiceManagement.h>

static NSUserDefaults *prefs(void) { return NSUserDefaults.standardUserDefaults; }
static NSColor *ink(int i) {
    NSArray *rgb = [prefs() arrayForKey:i ? @"upColor" : @"downColor"];
    if (rgb.count == 3)
        return [NSColor colorWithSRGBRed:[rgb[0] doubleValue]
                                   green:[rgb[1] doubleValue]
                                    blue:[rgb[2] doubleValue]
                                   alpha:1];
    return i ? NSColor.systemOrangeColor : NSColor.systemTealColor;
}
static NSTextField *label(NSView *parent, NSRect frame, NSString *text, CGFloat size) {
    NSTextField *field = [NSTextField labelWithString:text];
    field.frame = frame;
    field.font = [NSFont systemFontOfSize:size weight:NSFontWeightMedium];
    [parent addSubview:field];
    return field;
}
@interface FluxoraPlot : NSView
@property NSArray<NSArray<NSNumber *> *> *points;
@property NSString *summary, *caption;
@end
@implementation FluxoraPlot
- (void)drawRect:(NSRect)dirty {
    CGFloat w = self.bounds.size.width - 36, h = 84;
    double peak = 1;
    for (NSArray *v in self.points)
        for (NSNumber *n in v)
            peak = MAX(peak, n.doubleValue);
    [NSColor.separatorColor setStroke];
    for (int i = 0; i < 4; i++)
        [NSBezierPath strokeLineFromPoint:NSMakePoint(18, 26 + i * h / 3)
                                  toPoint:NSMakePoint(18 + w, 26 + i * h / 3)];
    for (int i = 0; i < 2; i++) {
        NSBezierPath *path = [NSBezierPath bezierPath];
        path.lineWidth = 2;
        path.lineJoinStyle = NSLineJoinStyleRound;
        NSInteger j = 0;
        BOOL connected = NO;
        for (NSArray *v in self.points) {
            if ([v[i] doubleValue] < 0) {
                if (i == 0 && !self.caption) {
                    [NSColor.tertiaryLabelColor setFill];
                    NSRectFill(NSMakeRect(18 + w * (60. - self.points.count + j) / 59., 26, 2, 7));
                }
                connected = NO;
                j++;
                continue;
            }
            NSPoint pt =
                NSMakePoint(18 + w * (self.caption ? (double)j / MAX(1., (double)self.points.count - 1)
                                                   : (60. - self.points.count + j) / 59.),
                            26 + h * [v[i] doubleValue] / peak);
            j++;
            if (connected) {
                [path lineToPoint:pt];
            } else {
                [path moveToPoint:pt];
                if (j == self.points.count || [self.points[j][i] doubleValue] < 0) {
                    [ink(i) setFill];
                    [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(pt.x - 3, pt.y - 3, 6, 6)] fill];
                }
            }
            connected = YES;
        }
        [ink(i) setStroke];
        [path stroke];
    }
    NSDictionary *small = @{
        NSFontAttributeName : [NSFont systemFontOfSize:11],
        NSForegroundColorAttributeName : NSColor.secondaryLabelColor
    };
    [(self.caption ?: @"最近 60 次采样 · 灰标为缺口") drawAtPoint:NSMakePoint(18, 5) withAttributes:small];
    [(self.caption ? @"" : @"现在") drawAtPoint:NSMakePoint(w - 6, 5) withAttributes:small];
    NSArray *titles = [self.summary componentsSeparatedByString:@"\n"];
    for (int i = 0; i < MIN(2, titles.count); i++)
        [titles[i] drawAtPoint:NSMakePoint(18 + i * w / 2, 122)
                withAttributes:@{
                    NSFontAttributeName : [NSFont monospacedDigitSystemFontOfSize:13
                                                                           weight:NSFontWeightSemibold],
                    NSForegroundColorAttributeName : ink(i)
                }];
}
@end

@class FluxoraSpeed;
@interface FluxoraUI : NSObject <NSTableViewDataSource, NSTableViewDelegate>
- (void)syncDisplay;
@property NSWindow *settings, *apps;
@property FluxoraPlot *plot;
@property NSArray *rows, *rawRows;
@property NSArray<NSTextField *> *footer;
@property NSString *lastRows;
@property BOOL tableDirty;
@property NSData *pendingSamples;
- (void)sortTraffic;
@property FluxoraSpeed *speed;
@property NSTableView *table;
@property NSSearchField *search;
@property NSButton *hide;
@property FluxoraPlot *detail;
@property NSString *chosen;
@property NSTextField *subtotal;
@property NSDictionary *icons, *sources;
@property double bandwidth;
@property NSTextField *hint;
@property NSSwitch *login, *stats;
@property NSArray<NSSegmentedControl *> *segments;
@property NSArray<NSColorWell *> *wells;
@property NSArray<NSTextField *> *preview;
@end
static FluxoraUI *ui;
const char *bundleID(NSString *path) {
    return [NSBundle bundleWithPath:path].bundleIdentifier.UTF8String ?: "";
}
void updateSources(NSString *text) {
    NSMutableDictionary *sources = [NSMutableDictionary dictionary];
    for (NSString *line in [text componentsSeparatedByString:@"\n"]) {
        NSArray *parts = [line componentsSeparatedByString:@"\t"];
        if (parts.count != 2)
            continue;
        if (!sources[parts[0]])
            sources[parts[0]] = [NSMutableArray array];
        [sources[parts[0]] addObject:parts[1]];
    }
    ui.sources = sources;
}
static NSWindow *window(NSString *title, int w, int h) {
    NSWindow *win =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, w, h)
                                    styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                              NSWindowStyleMaskMiniaturizable
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    win.releasedWhenClosed = NO;
    win.title = title;
    [win center];
    return win;
}
static BOOL pageVisible(int page);
#import "records.h"
#import "tools.h"
#import "speed.h"
#import "settings.h"
@implementation FluxoraUI
- (void)loginState {
    SMAppServiceStatus status = SMAppService.mainAppService.status;
    self.login.state = status == SMAppServiceStatusEnabled || status == SMAppServiceStatusRequiresApproval;
    self.hint.stringValue = status == SMAppServiceStatusRequiresApproval
                                ? @"等待批准，请打开登录项允许「流光」。"
                            : status == SMAppServiceStatusEnabled ? @"登录后自动在菜单栏运行。"
                                                                  : @"建议先将流光移至「应用程序」。";
    self.hint.toolTip = self.hint.stringValue;
}
- (void)syncDisplay {
    BOOL single = [prefs() boolForKey:@"single"], bits = [prefs() boolForKey:@"bits"];
    BOOL mono = [prefs() boolForKey:@"mono"], reverse = [prefs() boolForKey:@"reverse"];
    NSArray *titles = bits ? @[ @"↓ 20.00 Mbps", @"↑ 3.36 Mbps" ] : @[ @"↓ 2.5 MB/s", @"↑ 420 KB/s" ];
    for (NSSegmentedControl *control in self.segments)
        control.selectedSegment = [prefs() boolForKey:control.identifier];
    for (int i = 0; i < 2; i++) {
        NSColorWell *well = self.wells[i];
        well.enabled = !mono;
        if (!well.active)
            well.color = ink(i);
        NSTextField *f = self.preview[i];
        int pos = reverse ? 1 - i : i;
        f.stringValue = titles[i];
        f.textColor = mono ? NSColor.labelColor : ink(i);
        f.frame = single ? NSMakeRect(142 + pos * 151, 25, 148, 22) : NSMakeRect(216, 36 - pos * 23, 148, 22);
    }
    self.stats.state = ![prefs() boolForKey:@"pauseApps"];
}
- (void)change:(NSControl *)sender {
    if (sender == self.login) {
        NSError *error = nil;
        if (self.login.state)
            [SMAppService.mainAppService registerAndReturnError:&error];
        else
            [SMAppService.mainAppService unregisterAndReturnError:&error];
        [self loginState];
        if (error) {
            self.hint.stringValue = error.localizedDescription;
            self.hint.toolTip = error.localizedDescription;
        }
    } else if (sender == self.stats) {
        if (!self.stats.state) {
            NSAlert *alert = [NSAlert new];
            alert.messageText = @"关闭应用流量统计？";
            alert.informativeText = @"关闭后将清空本次应用统计，保留历史。网卡累计流量不受影响。";
            [alert addButtonWithTitle:@"取消"];
            [alert addButtonWithTitle:@"关闭并清空"];
            if ([alert runModal] != NSAlertSecondButtonReturn) {
                self.stats.state = NSControlStateValueOn;
                return;
            }
        }
        [prefs() setBool:!self.stats.state forKey:@"pauseApps"];
        if (!self.stats.state) {
            self.sources = nil;
            [series removeAllObjects];
            [streak removeAllObjects];
            self.chosen = nil;
        }
    } else if ([sender isKindOfClass:NSColorWell.class]) {
        NSColor *c = [[(NSColorWell *)sender color] colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
        if (c)
            [prefs() setObject:@[ @(c.redComponent), @(c.greenComponent), @(c.blueComponent) ]
                        forKey:sender.identifier];
    } else {
        [prefs() setBool:((NSSegmentedControl *)sender).selectedSegment == 1 forKey:sender.identifier];
    }
    [self syncDisplay];
}
- (void)resetDisplay:(id)sender {
    for (NSColorWell *well in self.wells)
        [well deactivate];
    for (NSString *key in @[ @"single", @"reverse", @"mono", @"bits", @"downColor", @"upColor" ])
        [prefs() removeObjectForKey:key];
    [self syncDisplay];
}
- (void)openLogin:(id)sender {
    [SMAppService openSystemSettingsLoginItems];
}
static NSView *card(NSView *v, int y, int height) {
    NSBox *box = [[NSBox alloc] initWithFrame:NSMakeRect(20, y, 460, height)];
    box.boxType = NSBoxCustom;
    box.titlePosition = NSNoTitle;
    box.cornerRadius = 12;
    box.borderWidth = 1;
    box.borderColor = NSColor.separatorColor;
    box.fillColor = NSColor.controlBackgroundColor;
    box.contentViewMargins = NSZeroSize;
    [v addSubview:box];
    return box.contentView;
}
static void divider(NSView *v, int y) {
    NSBox *line = [[NSBox alloc] initWithFrame:NSMakeRect(16, y, 426, 1)];
    line.boxType = NSBoxSeparator;
    [v addSubview:line];
}
- (NSSwitch *)toggle:(NSView *)v y:(int)y name:(NSString *)name {
    NSSwitch *b = [[NSSwitch alloc] initWithFrame:NSMakeRect(401, y, 42, 26)];
    b.target = self;
    b.action = @selector(change:);
    [b setAccessibilityLabel:name];
    [v addSubview:b];
    return b;
}
- (void)preferences {
    self.settings = window(@"流光设置", 500, 566);
    NSView *v = self.settings.contentView;
    NSView *sample = card(v, 476, 72);
    label(sample, NSMakeRect(17, 36, 120, 20), @"菜单栏预览", 14);
    label(sample, NSMakeRect(17, 15, 120, 17), @"示例网速", 11).textColor = NSColor.secondaryLabelColor;
    NSMutableArray *preview = [NSMutableArray array];
    for (int i = 0; i < 2; i++) {
        NSTextField *f = label(sample, NSZeroRect, @"", 16);
        f.font = [NSFont monospacedDigitSystemFontOfSize:16 weight:NSFontWeightSemibold];
        f.alignment = NSTextAlignmentCenter;
        [preview addObject:f];
    }
    self.preview = preview;
    label(v, NSMakeRect(24, 440, 160, 21), @"显示", 14);
    NSButton *reset = [NSButton buttonWithTitle:@"恢复显示默认值"
                                         target:self
                                         action:@selector(resetDisplay:)];
    reset.bordered = NO;
    reset.contentTintColor = NSColor.controlAccentColor;
    reset.frame = NSMakeRect(353, 439, 126, 24);
    [v addSubview:reset];
    NSView *display = card(v, 209, 226);
    NSArray *names = @[ @"排列方式", @"显示顺序", @"速度单位", @"文字颜色" ];
    NSArray *keys = @[ @"single", @"reverse", @"bits", @"mono" ];
    NSArray *choices = @[
        @[ @"上下双行", @"左右并排" ], @[ @"下载优先", @"上传优先" ], @[ @"字节 / 秒", @"Mbps" ],
        @[ @"双色", @"系统文字色" ]
    ];
    NSMutableArray *segments = [NSMutableArray array];
    for (int i = 0; i < 4; i++) {
        int y = 189 - i * 44;
        label(display, NSMakeRect(17, y + 2, 130, 21), names[i], 13);
        NSSegmentedControl *b =
            [NSSegmentedControl segmentedControlWithLabels:choices[i]
                                              trackingMode:NSSegmentSwitchTrackingSelectOne
                                                    target:self
                                                    action:@selector(change:)];
        b.frame = NSMakeRect(196, y, 246, 27);
        b.segmentDistribution = NSSegmentDistributionFillEqually;
        b.identifier = keys[i];
        [b setAccessibilityLabel:names[i]];
        [display addSubview:b];
        [segments addObject:b];
        divider(display, y - 8);
    }
    self.segments = segments;
    NSMutableArray *wells = [NSMutableArray array];
    for (int i = 0; i < 2; i++) {
        int x = 17 + 223 * i;
        NSString *name = i ? @"↑  上传颜色" : @"↓  下载颜色";
        label(display, NSMakeRect(x, 13, 105, 21), name, 13);
        NSColorWell *well = [[NSColorWell alloc] initWithFrame:NSMakeRect(x + 142, 11, 58, 27)];
        well.colorWellStyle = NSColorWellStyleMinimal;
        well.identifier = i ? @"upColor" : @"downColor";
        well.target = self;
        well.action = @selector(change:);
        [well setAccessibilityLabel:name];
        [display addSubview:well];
        [wells addObject:well];
    }
    self.wells = wells;
    label(v, NSMakeRect(24, 173, 200, 21), @"统计与启动", 14);
    NSView *system = card(v, 44, 124);
    label(system, NSMakeRect(17, 91, 240, 21), @"按应用统计流量", 13);
    label(system, NSMakeRect(17, 71, 365, 18), @"约每 3 秒采样一次，历史保存选项位于「数据管理」。", 12)
        .textColor = NSColor.secondaryLabelColor;
    self.stats = [self toggle:system y:79 name:@"按应用统计流量"];
    divider(system, 61);
    label(system, NSMakeRect(17, 30, 250, 21), @"登录 Mac 时自动启动", 13);
    self.login = [self toggle:system y:18 name:@"登录 Mac 时自动启动"];
    self.hint = label(system, NSMakeRect(17, 9, 375, 18), @"", 12);
    self.hint.textColor = NSColor.secondaryLabelColor;
    NSButton *manage = [NSButton buttonWithTitle:@"管理登录项 ↗" target:self action:@selector(openLogin:)];
    manage.bordered = NO;
    manage.frame = NSMakeRect(350, 9, 130, 24);
    manage.contentTintColor = NSColor.controlAccentColor;
    [v addSubview:manage];
    label(v, NSMakeRect(24, 11, 270, 18), @"更改会自动保存", 12).textColor = NSColor.secondaryLabelColor;
    [self loginState];
    [self syncDisplay];
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(activated:)
                                                 name:NSApplicationDidBecomeActiveNotification
                                               object:nil];
}
- (void)activated:(NSNotification *)note {
    if (self.settings.visible)
        [self loginState];
}
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
    return self.rows.count;
}
- (NSView *)tableView:(NSTableView *)tableView viewForTableColumn:(NSTableColumn *)column row:(NSInteger)row {
    NSInteger i = column.identifier.integerValue;
    NSArray *entry = self.rows[row];
    if (i == 0) {
        NSView *cell = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 195, 26)];
        NSImageView *icon = [[NSImageView alloc] initWithFrame:NSMakeRect(0, 2, 20, 20)];
        icon.image = self.icons[entry[0]]
                         ?: [NSImage imageWithSystemSymbolName:@"gearshape" accessibilityDescription:nil];
        [cell addSubview:icon];
        NSTextField *name = label(cell, NSMakeRect(25, 6, 166, 18), entry[0], 12);
        name.lineBreakMode = NSLineBreakByTruncatingMiddle;
        name.toolTip = entry[0];
        double ratio = ([entry[6] doubleValue] + [entry[7] doubleValue]) / MAX(1, self.bandwidth);
        NSView *bar = [[NSView alloc] initWithFrame:NSMakeRect(25, 1, 166 * ratio, 3)];
        bar.wantsLayer = YES;
        bar.layer.backgroundColor = NSColor.controlAccentColor.CGColor;
        [cell addSubview:bar];
        cell.toolTip = [NSString stringWithFormat:@"%@ · 实时占比 %.1f%%", entry[0], ratio * 100];
        return cell;
    }
    NSString *text = entry[i];
    NSTextField *f = [NSTextField labelWithString:text];
    f.toolTip = text;
    f.font = [NSFont monospacedDigitSystemFontOfSize:12 weight:NSFontWeightMedium];
    if (i == 1 || i == 2)
        f.textColor = ink((int)i - 1);
    return f;
}
- (void)sortTraffic {
    self.tableDirty = NO;
    NSSortDescriptor *d = self.table.sortDescriptors.firstObject;
    NSInteger col = d ? d.key.integerValue : -1;
    BOOL asc = d.ascending;
    NSArray *filtered = [self.rawRows
        filteredArrayUsingPredicate:[NSPredicate predicateWithBlock:^BOOL(NSArray *row,
                                                                          NSDictionary *bindings) {
            NSString *n = row[0];
            if (self.hide.state && !self.icons[n] && ![n containsString:@"…"])
                return NO;
            return !self.search.stringValue.length ||
                   [n localizedCaseInsensitiveContainsString:self.search.stringValue];
        }]];
    self.rows = [filtered sortedArrayUsingComparator:^NSComparisonResult(NSArray *a, NSArray *b) {
        NSComparisonResult r;
        if (col == 0)
            r = [a[0] localizedStandardCompare:b[0]];
        else {
            long long x = col < 0 ? [a[6] longLongValue] + [a[7] longLongValue] : [a[col + 5] longLongValue];
            long long y = col < 0 ? [b[6] longLongValue] + [b[7] longLongValue] : [b[col + 5] longLongValue];
            r = x < y ? NSOrderedAscending : x > y ? NSOrderedDescending : NSOrderedSame;
        }
        if (!r)
            return [a[0] localizedStandardCompare:b[0]];
        return asc ? r : -r;
    }];
    NSClipView *clip = self.table.enclosingScrollView.contentView;
    NSPoint origin = clip.bounds.origin;
    [self.table reloadData];
    NSInteger match = NSNotFound;
    uint64_t down = 0, up = 0;
    for (NSInteger i = 0; i < self.rows.count; i++) {
        NSArray *row = self.rows[i];
        if ([self.chosen isEqual:row[0]])
            match = i;
        down += [row[8] longLongValue];
        up += [row[9] longLongValue];
    }
    if (match != NSNotFound)
        [self.table selectRowIndexes:[NSIndexSet indexSetWithIndex:match] byExtendingSelection:NO];
    else
        [self.table deselectAll:nil];
    [clip scrollToPoint:[clip constrainBoundsRect:NSMakeRect(origin.x, origin.y, clip.bounds.size.width,
                                                            clip.bounds.size.height)].origin];
    self.subtotal.stringValue = ![self.lastRows containsString:@"\t"] ? (self.lastRows.length ? self.lastRows : @"等待采样…")
        : self.search.stringValue.length || self.hide.state
        ? [NSString stringWithFormat:@"筛选结果小计 · %lu 项    ↓ %@    ↑ %@    总计 %@",
           (unsigned long)self.rows.count, amount(down), amount(up), amount(down + up)]
        : @"约每 3 秒更新。双击应用查看归并进程或设置带宽提醒。短时进程可能漏计。";
    [self updatePlot];
}
- (void)tableView:(NSTableView *)table sortDescriptorsDidChange:(NSArray *)previous {
    [self sortTraffic];
}
- (void)updatePlot {
    NSArray *points = series[self.chosen ?: @""] ?: @[];
    self.detail.points = points;
    NSArray *last = points.lastObject;
    self.detail.summary = last && [last[0] doubleValue] < 0 ? @"等待有效采样…" : last ? [NSString stringWithFormat:@"↓ %@/s\n↑ %@/s", amount([last[0] doubleValue]),
                                                            amount([last[1] doubleValue])]
                               : @"点击应用行查看曲线";
    self.detail.caption = self.chosen ? [NSString stringWithFormat:@"%@ · 最近 %lu 个样本", self.chosen,
                                                                   (unsigned long)points.count]
                                      : @"进度条表示当前收发速率占比";
    self.detail.needsDisplay = YES;
}
- (void)selectApp:(id)sender {
    NSInteger r = self.table.clickedRow;
    if (r >= 0 && r < self.rows.count) {
        self.chosen = self.rows[r][0];
        [self updatePlot];
    }
}
- (void)appOptions:(id)sender {
    NSInteger row = self.table.clickedRow;
    if (row < 0 || row >= self.rows.count || ![self.lastRows containsString:@"\t"])
        return;
    NSString *name = self.rows[row][0];
    NSAlert *panel = [NSAlert new];
    panel.messageText = name;
    panel.informativeText = @"打开时的进程快照。连续 3 次达到所选带宽阈值后提醒。";
    NSView *view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 480, 225)];
    NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 46, 480, 179)];
    scroll.hasVerticalScroller = YES;
    NSTextView *text = [[NSTextView alloc] initWithFrame:scroll.bounds];
    text.editable = NO;
    text.font = [NSFont monospacedSystemFontOfSize:12 weight:NSFontWeightRegular];
    text.textContainerInset = NSMakeSize(6, 6);
    text.string = [self.sources[name] componentsJoinedByString:@"\n"] ?: @"当前无活跃进程";
    scroll.documentView = text;
    [view addSubview:scroll];
    NSArray *limits = @[ @0, @-1, @1, @5, @10, @20, @50, @100 ];
    NSPopUpButton *choice = popup(view, @[ @"跟随全局提醒", @"此应用静音", @"1 MB/s", @"5 MB/s",
        @"10 MB/s", @"20 MB/s", @"50 MB/s", @"100 MB/s" ], 0, 5, 260, nil, NULL);
    NSUInteger index = [limits indexOfObject:[prefs() dictionaryForKey:@"appLimits"][name] ?: @0];
    [choice selectItemAtIndex:index == NSNotFound ? 0 : index];
    panel.accessoryView = view;
    [panel addButtonWithTitle:@"保存"];
    [panel addButtonWithTitle:@"取消"];
    [panel beginSheetModalForWindow:self.apps completionHandler:^(NSModalResponse result) {
        if (result != NSAlertFirstButtonReturn)
            return;
        NSMutableDictionary *rules = [[prefs() dictionaryForKey:@"appLimits"] mutableCopy] ?: [NSMutableDictionary dictionary];
        if (choice.indexOfSelectedItem == 0)
            [rules removeObjectForKey:name];
        else
            rules[name] = limits[choice.indexOfSelectedItem];
        [prefs() setObject:rules forKey:@"appLimits"];
        [streak removeObjectForKey:name];
    }];
}
- (void)filterApps:(id)sender {
    [self sortTraffic];
}
- (NSArray *)exportApps {
    NSMutableArray *lines = [NSMutableArray arrayWithObject:@[
        @"应用", @"下载速度", @"上传速度", @"累计下载（字节）", @"累计上传（字节）", @"总计（字节）"
    ]];
    for (NSArray *a in self.rows)
        if ([self.lastRows containsString:@"\t"] && ![a[0] isEqual:@"等待活跃应用…"])
            [lines addObject:@[ a[0], a[1], a[2], a[8], a[9], a[10] ]];
    return lines;
}
- (void)saveApps:(id)sender {
    exportRows(self.apps, [self exportApps]);
}
- (void)defaultOrder:(id)sender {
    self.table.sortDescriptors = @[];
}
- (void)loadRows:(NSString *)rows {
    if ([self.lastRows isEqual:rows])
        return;
    self.lastRows = rows;
    if (![rows containsString:@"\t"])
        self.sources = nil;
    NSMutableArray *entries = [NSMutableArray array];
    NSArray *sum = nil;
    for (NSString *line in [rows componentsSeparatedByString:@"\n"]) {
        NSArray *fields = [line componentsSeparatedByString:@"\t"];
        if (fields.count != 11)
            continue;
        if (!sum)
            sum = fields;
        else
            [entries addObject:fields];
    }
    for (int i = 0; i < 6; i++) {
        NSTextField *f = self.footer[i];
        f.stringValue = i == 0 ? [NSString stringWithFormat:@"全部合计 · %lu 项", (unsigned long)entries.count]
                        : sum  ? sum[i]
                               : @"—";
        f.toolTip = f.stringValue;
    }
    if (!entries.count)
        [entries addObject:@[
            !sum && rows.length ? rows : @"等待活跃应用…", @"—", @"—", @"—", @"—", @"—", @"0", @"0", @"0",
            @"0", @"0"
        ]];
    self.bandwidth = [sum[6] doubleValue] + [sum[7] doubleValue];
    self.rawRows = entries;
    self.tableDirty = YES;
    if ((checking && !benchmarking) || !self.table.isHiddenOrHasHiddenAncestor)
        [self sortTraffic];
}
- (void)openHistory:(id)sender {
    showPanelImpl(16);
    if (self.chosen && [records.app itemWithTitle:self.chosen]) {
        [records.app selectItemWithTitle:self.chosen];
        [records refresh:nil];
    }
}
- (void)traffic {
    self.apps = window(@"应用流量", 882, 642);
    NSView *v = self.apps.contentView;
    self.search = [[NSSearchField alloc] initWithFrame:NSMakeRect(20, 596, 225, 28)];
    self.search.placeholderString = @"搜索应用或进程";
    self.search.target = self;
    self.search.action = @selector(filterApps:);
    self.search.sendsSearchStringImmediately = YES;
    [v addSubview:self.search];
    self.hide = [NSButton checkboxWithTitle:@"仅显示已识别应用" target:self action:@selector(filterApps:)];
    self.hide.frame = NSMakeRect(260, 596, 169, 27);
    [v addSubview:self.hide];
    button(v, @"历史流量", 465, 594, 115, self, @selector(openHistory:));
    button(v, @"导出 CSV", 582, 594, 121, self, @selector(saveApps:));
    self.detail = [[FluxoraPlot alloc] initWithFrame:NSMakeRect(12, 437, 858, 152)];
    [v addSubview:self.detail];
    NSButton *reset = [NSButton buttonWithTitle:@"按实时总速排序"
                                         target:self
                                         action:@selector(defaultOrder:)];
    reset.frame = NSMakeRect(713, 594, 155, 30);
    [v addSubview:reset];
    NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(14, 82, 854, 350)];
    scroll.hasVerticalScroller = YES;
    self.table = [[NSTableView alloc] initWithFrame:scroll.bounds];
    self.table.target = self;
    self.table.action = @selector(selectApp:);
    self.table.doubleAction = @selector(appOptions:);
    self.table.allowsColumnReordering = NO;
    self.table.columnAutoresizingStyle = NSTableViewNoColumnAutoresizing;
    self.table.intercellSpacing = NSMakeSize(6, 2);
    NSArray *names = @[ @"应用 / 进程", @"↓ 下载", @"↑ 上传", @"累计下载", @"累计上传", @"总计" ];
    NSMutableArray *footer = [NSMutableArray array];
    for (int i = 0; i < 6; i++) {
        NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:@(i).stringValue];
        col.title = names[i];
        col.width = i ? 117 : 195;
        col.resizingMask = NSTableColumnNoResizing;
        col.sortDescriptorPrototype = [NSSortDescriptor sortDescriptorWithKey:col.identifier
                                                                    ascending:i == 0];
        [self.table addTableColumn:col];
        NSRect rect = [self.table rectOfColumn:i];
        NSTextField *f = label(v, NSMakeRect(17 + rect.origin.x, 48, col.width, 21), @"—", 13);
        f.font = [NSFont monospacedDigitSystemFontOfSize:13 weight:NSFontWeightSemibold];
        if (i == 1 || i == 2)
            f.textColor = ink(i - 1);
        [footer addObject:f];
    }
    self.footer = footer;
    self.table.delegate = self;
    self.table.dataSource = self;
    self.table.rowHeight = 24;
    self.table.usesAlternatingRowBackgroundColors = YES;
    scroll.documentView = self.table;
    [v addSubview:scroll];
    self.subtotal = label(v, NSMakeRect(18, 13, 745, 20),
          @"约每 3 秒更新。双击应用查看归并进程或设置带宽提醒。短时进程可能漏计。", 12);
    self.subtotal.textColor = NSColor.secondaryLabelColor;
}
@end

// 让鼠标事件落到状态栏按钮，避免文字挡住菜单。
@interface RateLabel : NSTextField
@end
@implementation RateLabel
- (NSView *)hitTest:(NSPoint)point {
    return nil;
}
@end
#import "dashboard.h"
#import "benchmark.h"
void setupUI(NSStatusItem *item) {
    startRecords();
    ui = [FluxoraUI new];
    ui.plot = [[FluxoraPlot alloc] initWithFrame:NSMakeRect(0, 0, 330, 152)];
    [ui preferences];
    [ui traffic];
    ui.speed = [FluxoraSpeed new];
    records = [Records new];
    tools = [FluxoraTools new];
    sidebar = [Sidebar new];
    [sidebar install];
    dashboard = [Dashboard new];
    NSWindow *toast =
        [[NSPanel alloc] initWithContentRect:NSMakeRect(0, 0, 388, 64)
                                   styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskNonactivatingPanel
                                     backing:NSBackingStoreBuffered
                                       defer:NO];
    toast.releasedWhenClosed = NO;
    toast.title = @"流光提醒";
    toast.level = NSFloatingWindowLevel;
    notice = label(toast.contentView, NSMakeRect(14, 12, 360, 42), @"", 14);
    notice.maximumNumberOfLines = 2;
    static NSWindow *held;
    held = toast;
    for (int i = 0; i < 2; i++) {
        RateLabel *f = [RateLabel labelWithString:@""];
        [item.button addSubview:f];
        f.tag = 100 + i;
        f.alignment = NSTextAlignmentCenter;
        f.drawsBackground = NO;
    }
}
void clearSamples(void) {
    [series removeAllObjects];
    [streak removeAllObjects];
    ui.chosen = nil;
    [ui updatePlot];
}
static void presentSamples(void) {
    if (!ui.pendingSamples)
        return;
    const double *data = ui.pendingSamples.bytes;
    NSUInteger count = ui.pendingSamples.length / (2 * sizeof(double));
    NSMutableArray *points = [NSMutableArray arrayWithCapacity:count];
    for (NSUInteger i = 0; i < count; i++)
        [points addObject:@[ @(data[2 * i]), @(data[2 * i + 1]) ]];
    ui.plot.points = points;
    ui.pendingSamples = nil;
    ui.plot.needsDisplay = YES;
}
void attachPlot(NSMenuItem *row) {
    presentSamples();
    row.view = ui.plot;
}
int options(void) { return [prefs() boolForKey:@"bits"] + 2 * [prefs() boolForKey:@"pauseApps"] + 4 * tools.offline; }
void refreshUI(NSStatusItem *item, NSString *title, const double *data, int count, NSString *rows,
               uint64_t down, uint64_t up) {
    BOOL single = [prefs() boolForKey:@"single"];
    NSArray *parts = [title componentsSeparatedByString:@"\n"];
    static unsigned ticks;
    if (benchmarking) {
        benchmarkTicks++;
        static double previous;
        double now = NSProcessInfo.processInfo.systemUptime;
        if (previous)
            maxTick = MAX(maxTick, now - previous);
        previous = now;
    }
    if (ticks % 60 == 0)
        [sidebar maintenance];
    if (ticks % 5 == 0) {
        [tools probe];
        if (pageVisible(4))
            [tools details:nil];
    }
    static unsigned nextIcons;
    if ((pageVisible(0) || pageVisible(1)) && ticks >= nextIcons) {
        nextIcons = ticks + 15;
        NSMutableDictionary *icons = [NSMutableDictionary dictionary];
        for (NSRunningApplication *app in NSWorkspace.sharedWorkspace.runningApplications) {
            if (!app.bundleURL || app.activationPolicy == NSApplicationActivationPolicyProhibited)
                continue;
            static NSCache *cache;
            if (!cache) {
                cache = [NSCache new];
                cache.countLimit = 128;
            }
            NSImage *icon = [cache objectForKey:app.bundleURL];
            if (!icon) {
                icon = app.icon;
                if (icon)
                    [cache setObject:icon forKey:app.bundleURL];
            }
            if (!icon)
                continue;
            for (NSString *name in @[
                     app.bundleURL.lastPathComponent.stringByDeletingPathExtension, app.localizedName ?: @"",
                     app.executableURL.lastPathComponent ?: @""
                 ])
                if (name.length)
                    icons[name] = icon;
        }
        if (![icons isEqual:ui.icons]) {
            ui.icons = icons;
            ui.tableDirty = YES;
        }
    }
    if (ticks % 15 == 0 && pageVisible(2))
        [records refresh:nil];
    if (!checking && [prefs() boolForKey:@"autoCheck"] && ticks % 300 == 0 &&
        NSDate.date.timeIntervalSince1970 - [prefs() doubleForKey:@"lastCheck"] >= 86400)
        [sidebar checkNow:nil];
    ticks++;
    BOOL idle = [prefs() boolForKey:@"idle"] && count && data[2 * count - 2] == 0 &&
                data[2 * count - 1] == 0 && parts.count == 2;
    BOOL delay = [prefs() boolForKey:@"latency"] && latencyText.length;
    CGFloat base = idle ? 32 : single ? 200 : 100;
    CGFloat w = base + (delay ? 72 : 0);
    item.length = w;
    CGFloat h = MAX(22, item.button.bounds.size.height);
    for (int i = 0; i < 2; i++) {
        NSTextField *f = [item.button viewWithTag:100 + i];
        f.stringValue = idle               ? (i ? @"" : @"↕")
                        : parts.count == 2 ? styled(parts[i], i)
                        : i < parts.count  ? parts[i]
                                           : @"";
        f.textColor = [prefs() boolForKey:@"mono"] ? NSColor.labelColor : ink(i);
        if ([prefs() boolForKey:@"hot"] && count && data[2 * count - 2 + i] >= threshold() * 1e6)
            f.textColor = NSColor.systemRedColor;
        NSInteger scale = [prefs() integerForKey:@"size"];
        CGFloat size = (single ? 12 : 10) + (scale == 1 ? -1 : scale == 2 ? (single ? 2 : 1) : 0);
        while (size > 8 &&
               [f.stringValue sizeWithAttributes:@{NSFontAttributeName : rateFont(size)}].width > 92)
            size -= 0.5;
        f.font = rateFont(size);
        int pos = parts.count == 2 && [prefs() boolForKey:@"reverse"] ? 1 - i : i;
        f.frame = idle     ? NSMakeRect(0, (h - 16) / 2, base, 16)
                  : single ? NSMakeRect(pos * base / 2, (h - 18) / 2, base / 2, 18)
                           : NSMakeRect(0, (1 - pos) * h / 2 - 1, base, h / 2 + 2);
        f.wantsLayer = YES;
        f.layer.cornerRadius = 5;
        f.layer.backgroundColor =
            ([prefs() boolForKey:@"back"] ? [NSColor.labelColor colorWithAlphaComponent:0.12]
                                          : NSColor.clearColor)
                .CGColor;
    }
    item.button.toolTip = [title stringByReplacingOccurrencesOfString:@"\n" withString:@"    "];
    RateLabel *lat = [item.button viewWithTag:102];
    if (!lat) {
        lat = [RateLabel labelWithString:@""];
        lat.tag = 102;
        lat.font = [NSFont monospacedDigitSystemFontOfSize:11 weight:0];
        [item.button addSubview:lat];
    }
    lat.hidden = !delay;
    lat.frame = NSMakeRect(base, (h - 16) / 2, 72, 16);
    lat.stringValue = latencyText;
    if (latencyText.length)
        item.button.toolTip = [item.button.toolTip stringByAppendingFormat:@"\n%@", tools.stats.stringValue];
    if (count) {
        double maxDown = 0, maxUp = 0;
        for (int j = 0; j < count; j++) {
            maxDown = MAX(maxDown, data[2 * j]);
            maxUp = MAX(maxUp, data[2 * j + 1]);
        }
        item.button.toolTip =
            [item.button.toolTip stringByAppendingFormat:@"\n最近 %d 次采样峰值  ↓ %@/s  ↑ %@/s", count,
                                                         amount(maxDown), amount(maxUp)];
    }
    [item.button setAccessibilityLabel:item.button.toolTip];
    // Rust 的采样数组只在本次调用期间有效。菜单打开前只保留一份连续的字节副本。
    ui.pendingSamples = [NSData dataWithBytes:data length:sizeof(double) * 2 * count];
    ui.plot.summary = title;
    if ((checking && !benchmarking) || pageVisible(0) || ui.plot.window.visible)
        presentSamples();
    if ((checking && !benchmarking) || pageVisible(0) || pageVisible(1))
        [ui loadRows:rows];
    if ((checking && !benchmarking) || pageVisible(0))
        [dashboard update:parts down:down up:up];
    if (pageVisible(1)) {
        if (ui.tableDirty)
            [ui sortTraffic];
        else
            [ui updatePlot];
    }
}
void checkUI(NSStatusItem *item) {
    for (int i = 0; i < dashboard.pages.count; i++) {
        dashboard.tabs.selectedSegment = i;
        [dashboard select:nil];
        NSCAssert(dashboard.pages[i].window == dashboard.window && !dashboard.pages[i].hidden,
                  @"主页面不可见");
        for (NSView *v in dashboard.pages)
            NSCAssert(v.hidden == (v != dashboard.pages[i]), @"页面重叠");
    }
    dashboard.tabs.selectedSegment = 0;
    [dashboard select:nil];
    NSString *old = ui.lastRows;
    [ui loadRows:@"合计\t1.9 MB/s\t0\t1.9 MB\t500 KB\t2.4 MB\t1900000\t0\t1900000\t500000\t2400000\nA\t900 "
                 @"KB/s\t0\t900 KB\t500 KB\t1.4 MB\t900000\t0\t900000\t500000\t1400000\nB\t1 MB/s\t0\t1 "
                 @"MB\t0\t1 MB\t1000000\t0\t1000000\t0\t1000000"];
    NSCAssert([ui.footer[5].stringValue isEqual:@"2.4 MB"], @"总计错误");
    for (int i = 1; i <= 5; i += 2) {
        NSSortDescriptor *sort = ui.table.tableColumns[i].sortDescriptorPrototype;
        ui.table.sortDescriptors = @[ sort ];
        NSCAssert([ui.rows[0][0] isEqual:(i == 5 ? @"A" : @"B")], @"数值降序失败");
        ui.table.sortDescriptors = @[ sort.reversedSortDescriptor ];
        NSCAssert([ui.rows[0][0] isEqual:(i == 5 ? @"B" : @"A")] &&
                      [ui.footer[3].stringValue isEqual:@"1.9 MB"],
                  @"升序或合计错误");
    }
    [ui defaultOrder:nil];
    [ui loadRows:old];
    [ui.speed.mode selectItemAtIndex:1];
    [ui.speed updateMode:nil];
    ui.speed.address.stringValue = @"file:///invalid";
    [ui.speed run:nil];
    NSCAssert(!ui.speed.task && [ui.speed.status.stringValue containsString:@"HTTP"], @"地址校验异常");
    NSCAssert([item.button viewWithTag:100] && [item.button viewWithTag:101], @"网速标签未加载");
    NSCAssert(ui.plot.points.count >= 3 && ui.settings && ui.table.numberOfRows > 0, @"视图未就绪");
    for (int i = 0; i < 2; i++) {
        NSTextField *f = [item.button viewWithTag:100 + i];
        NSCAssert(f.intrinsicContentSize.width <= f.frame.size.width && [f hitTest:NSMakePoint(1, 1)] == nil,
                  @"状态栏文字异常");
    }
    BOOL horizontal = [prefs() boolForKey:@"single"];
    BOOL reversed = [prefs() boolForKey:@"reverse"];
    for (int i = 0; i < 2; i++) {
        NSTextField *f = [item.button viewWithTag:100 + i];
        NSCAssert([ui.preview[i].stringValue containsString:@"Mbps"] == [prefs() boolForKey:@"bits"],
                  @"预览单位不一致");
        NSCAssert(ui.preview[i].intrinsicContentSize.width <= ui.preview[i].frame.size.width, @"预览截断");
        if (![prefs() boolForKey:@"idle"] && f.stringValue.length && ui.plot.summary.length &&
            [ui.plot.summary containsString:@"\n"]) {
            BOOL first = (i == 0) != reversed;
            NSCAssert(first == (horizontal ? f.frame.origin.x == 0 : f.frame.origin.y > 0), @"网速顺序异常");
        }
    }
    NSView *v = ui.settings.contentView;
    if ([NSProcessInfo.processInfo.arguments containsObject:@"--dark-preview"])
        ui.settings.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    [v layoutSubtreeIfNeeded];
    NSBitmapImageRep *rep = [v bitmapImageRepForCachingDisplayInRect:v.bounds];
    [v cacheDisplayInRect:v.bounds toBitmapImageRep:rep];
    NSString *path = NSProcessInfo.processInfo.environment[@"FLUXORA_PREVIEW"];
    if (path) {
        NSImage *preview = [[NSImage alloc] initWithSize:v.bounds.size];
        [preview lockFocus];
        [v.effectiveAppearance performAsCurrentDrawingAppearance:^{
            [NSColor.windowBackgroundColor setFill];
            NSRectFill(v.bounds);
            [rep drawInRect:v.bounds
                      fromRect:NSZeroRect
                     operation:NSCompositingOperationSourceOver
                      fraction:1
                respectFlipped:NO
                         hints:nil];
        }];
        [preview unlockFocus];
        NSBitmapImageRep *snapshot = [NSBitmapImageRep imageRepWithData:preview.TIFFRepresentation];
        [[snapshot representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:path
                                                                                     atomically:YES];
    }
    NSImage *canvas = [[NSImage alloc] initWithSize:ui.plot.bounds.size];
    [canvas lockFocus];
    [ui.plot drawRect:ui.plot.bounds];
    [canvas unlockFocus];
}
