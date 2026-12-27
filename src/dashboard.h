// 所有业务页面共用一个窗口，保留切换前的筛选、排序和测速状态。
@interface Dashboard : NSObject <NSWindowDelegate, NSApplicationDelegate>
@property NSWindow *window;
@property NSArray<NSView *> *pages;
@property NSSegmentedControl *tabs;
@property NSPopUpButton *adapter;
@property NSArray<NSString *> *interfaces;
@property NSArray<NSTextField *> *values;
@property NSArray<NSTextField *> *names, *rates;
@property NSArray<NSImageView *> *icons;
@property FluxoraPlot *chart;
@property NSTextField *state, *scope;
@property BOOL reset;
@property(copy) NSString *selectedName;
@end
static Dashboard *dashboard;
static BOOL pageVisible(int page) {
    return dashboard.window.visible && dashboard.tabs.selectedSegment == page;
}
@implementation Dashboard
- (NSView *)box:(NSView *)root rect:(NSRect)frame {
    NSBox *box = [[NSBox alloc] initWithFrame:frame];
    box.boxType = NSBoxCustom;
    box.titlePosition = NSNoTitle;
    box.cornerRadius = 14;
    box.borderWidth = 1;
    box.borderColor = NSColor.separatorColor;
    box.fillColor = NSColor.controlBackgroundColor;
    box.contentViewMargins = NSZeroSize;
    [root addSubview:box];
    return box.contentView;
}
- (NSView *)overview {
    NSView *v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 882, 642)];
    self.state = label(v, NSMakeRect(26, 591, 440, 26), @"网络概览", 17);
    label(v, NSMakeRect(503, 592, 74, 21), @"监控网卡", 13);
    self.adapter = popup(v, @[ @"自动汇总 (en*)" ], 575, 589, 174, self, @selector(pick:));
    button(v, @"清零本次", 750, 588, 110, self, @selector(confirm:));
    NSMutableArray *fields = [NSMutableArray array];
    NSArray *titles = @[ @"↓  下载速度", @"↑  上传速度", @"本次总流量" ];
    for (int i = 0; i < 3; i++) {
        NSView *tile = [self box:v rect:NSMakeRect(24 + i * 282, 478, 270, 96)];
        NSTextField *t = label(tile, NSMakeRect(18, 57, 232, 21), titles[i], 13);
        t.textColor = NSColor.secondaryLabelColor;
        NSTextField *f = label(tile, NSMakeRect(18, 13, 235, 39), @"—", 26);
        f.font = [NSFont monospacedDigitSystemFontOfSize:26 weight:NSFontWeightSemibold];
        [fields addObject:f];
    }
    self.values = fields;
    NSView *trend = [self box:v rect:NSMakeRect(24, 258, 834, 206)];
    label(trend, NSMakeRect(18, 163, 400, 23), @"实时流量  ·  最近 60 次采样", 15);
    self.chart = [[FluxoraPlot alloc] initWithFrame:NSMakeRect(0, 5, 830, 152)];
    [trend addSubview:self.chart];
    NSView *list = [self box:v rect:NSMakeRect(24, 55, 834, 188)];
    label(list, NSMakeRect(18, 145, 350, 23), @"活跃应用  ·  全系统", 15);
    button(list, @"查看全部 ›", 705, 141, 110, self, @selector(apps:));
    NSMutableArray *names = [NSMutableArray array], *rates = [NSMutableArray array],
                   *icons = [NSMutableArray array];
    for (int i = 0; i < 3; i++) {
        int y = 101 - i * 41;
        NSImageView *icon = [[NSImageView alloc] initWithFrame:NSMakeRect(18, y, 25, 25)];
        [list addSubview:icon];
        [icons addObject:icon];
        [names addObject:label(list, NSMakeRect(53, y, 375, 22), @"", 13)];
        for (int j = 0; j < 2; j++) {
            NSTextField *f = label(list, NSMakeRect(431 + j * 194, y, 178, 22), @"", 13);
            f.alignment = NSTextAlignmentRight;
            [rates addObject:f];
        }
    }
    self.names = names;
    self.icons = icons;
    self.rates = rates;
    self.selectedName = @"";
    self.scope = label(v, NSMakeRect(27, 16, 665, 21), @"正在读取网卡…", 12);
    self.scope.textColor = NSColor.secondaryLabelColor;
    self.scope.lineBreakMode = NSLineBreakByTruncatingTail;
    button(v, @"系统网络设置…", 705, 11, 155, self, @selector(network:));
    return v;
}
- (void)network:(id)sender {
    [NSWorkspace.sharedWorkspace
        openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.Network-Settings.extension"]];
}
- (void)apps:(id)sender {
    showPanelImpl(10);
}
- (void)refreshScope {
    NSString *name = self.selectedName;
    if (name.length) {
        if (![self.interfaces containsObject:name])
            name = [name stringByAppendingString:@"（离线）"];
    } else {
        NSArray *active = [self.interfaces filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"SELF BEGINSWITH 'en'"]];
        name = active.count ? [active componentsJoinedByString:@"、"] : @"暂无可用的 en* 网卡";
    }
    self.scope.stringValue = [NSString stringWithFormat:@"本次网卡统计范围：%@　·　应用统计包含所有网卡", name];
    self.scope.toolTip = self.scope.stringValue;
}
- (void)pick:(id)sender {
    NSString *next = self.adapter.indexOfSelectedItem > 0 ? self.adapter.titleOfSelectedItem : @"";
    if ([next isEqual:self.selectedName])
        return;
    // 等待确认时，采样和界面都保持原范围。
    if (self.selectedName.length)
        [self.adapter selectItemWithTitle:self.selectedName];
    else
        [self.adapter selectItemAtIndex:0];
    NSAlert *alert = [NSAlert new];
    alert.messageText = [NSString stringWithFormat:@"切换到%@？", next.length ? next : @"自动汇总 (en*)"];
    alert.informativeText = @"切换后，本次网卡流量从零开始，实时曲线重新绘制。应用统计和已保存的历史记录会保留。";
    [alert addButtonWithTitle:@"取消"];
    [alert addButtonWithTitle:@"切换"];
    [alert beginSheetModalForWindow:self.window completionHandler:^(NSModalResponse result) {
        if (result != NSAlertSecondButtonReturn)
            return;
        self.selectedName = next;
        if (next.length) {
            if (![self.interfaces containsObject:next])
                [self.adapter addItemWithTitle:next];
            [self.adapter selectItemWithTitle:next];
        } else {
            [self.adapter selectItemAtIndex:0];
        }
        self.interfaces = nil;
    }];
}
- (void)confirm:(id)sender {
    NSAlert *alert = [NSAlert new];
    alert.messageText = @"清零本次流量统计？";
    alert.informativeText = @"重置网卡与应用的本次累计值，保留已保存的历史记录。";
    [alert addButtonWithTitle:@"取消"];
    [alert addButtonWithTitle:@"清零"];
    [alert beginSheetModalForWindow:self.window
                  completionHandler:^(NSModalResponse result) {
                      if (result == NSAlertSecondButtonReturn)
                          self.reset = YES;
                  }];
}
- (void)update:(NSArray *)parts down:(uint64_t)d up:(uint64_t)u {
    self.state.stringValue = tools.summary.stringValue;
    for (int i = 0; i < 2; i++) {
        self.values[i].textColor = ink(i);
        self.values[i].stringValue = parts.count == 2 ? [parts[i] substringFromIndex:2]
                                     : i              ? @"—"
                                                      : parts.firstObject;
    }
    self.values[2].stringValue = amount(d + u);
    self.chart.points = ui.plot.points;
    self.chart.summary = [NSString stringWithFormat:@"↓ 本次下载  %@\n↑ 本次上传  %@", amount(d), amount(u)];
    self.chart.needsDisplay = YES;
    NSMutableArray *top = [NSMutableArray array];
    for (NSArray *row in ui.rawRows) {
        double value = [row[6] doubleValue] + [row[7] doubleValue];
        if (value <= 0 || [row[1] isEqual:@"—"])
            continue;
        NSInteger j = 0;
        while (j < top.count && [top[j][6] doubleValue] + [top[j][7] doubleValue] >= value)
            j++;
        if (j < 3) {
            [top insertObject:row atIndex:j];
            if (top.count > 3)
                [top removeLastObject];
        }
    }
    for (int i = 0; i < 3; i++) {
        NSArray *row = i < top.count ? top[i] : nil;
        self.names[i].stringValue =
            row ? row[0]
            : i ? @""
                : ([prefs() boolForKey:@"pauseApps"] ? @"应用统计已暂停"
                    : [ui.lastRows hasPrefix:@"无法读取"] ? @"应用采样失败" : @"暂无活跃应用");
        self.icons[i].image = row ? (ui.icons[row[0]]
                                         ?: [NSImage imageWithSystemSymbolName:@"app"
                                                      accessibilityDescription:nil])
                                  : nil;
        for (int j = 0; j < 2; j++) {
            NSTextField *field = self.rates[2 * i + j];
            field.textColor = ink(j);
            field.stringValue = row ? [NSString stringWithFormat:@"%@ %@", j ? @"↑" : @"↓", row[j + 1]] : @"";
        }
    }
}
- (void)select:(id)sender {
    NSInteger page = self.tabs.selectedSegment;
    [self.window makeFirstResponder:nil];
    for (int i = 0; i < self.pages.count; i++)
        self.pages[i].hidden = i != page;
    if (page == 1)
        [ui updatePlot];
    if (page == 2)
        [records refresh:nil];
    if (page == 3) {
        ui.speed.down.textColor = ink(0);
        ui.speed.up.textColor = ink(1);
    }
    if (page == 4)
        [tools details:nil];
}
- (void)preferences:(id)sender {
    showPanelImpl(9);
}
- (BOOL)applicationShouldHandleReopen:(NSApplication *)app hasVisibleWindows:(BOOL)visible {
    showPanelImpl(17);
    return NO;
}
- (void)windowWillClose:(NSNotification *)note {
    if (ui.speed.task)
        [ui.speed cancel];
}
- (instancetype)init {
    if (!(self = [super init]))
        return nil;
    self.window = window(@"Fluxora · 流光", 882, 694);
    self.window.delegate = self;
    if (!checking) {
        NSApp.delegate = self;
        [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown
                                              handler:^NSEvent *(NSEvent *e) {
                                                  if ((e.window == self.window || e.window == ui.settings) &&
                                                      !e.window.attachedSheet &&
                                                      (e.modifierFlags &
                                                       NSEventModifierFlagDeviceIndependentFlagsMask) ==
                                                          NSEventModifierFlagCommand) {
                                                      if ([e.charactersIgnoringModifiers isEqual:@"w"]) {
                                                          [e.window performClose:nil];
                                                          return nil;
                                                      }
                                                      if ([e.charactersIgnoringModifiers isEqual:@","]) {
                                                          showPanelImpl(9);
                                                          return nil;
                                                      }
                                                  }
                                                  return e;
                                              }];
    }
    NSView *root = self.window.contentView;
    self.tabs = [NSSegmentedControl
        segmentedControlWithLabels:@[ @"总览", @"应用流量", @"历史记录", @"网络测速", @"网络工具" ]
                      trackingMode:NSSegmentSwitchTrackingSelectOne
                            target:self
                            action:@selector(select:)];
    self.tabs.frame = NSMakeRect(151, 650, 580, 32);
    self.tabs.segmentDistribution = NSSegmentDistributionFillEqually;
    [root addSubview:self.tabs];
    NSButton *gear = [NSButton buttonWithImage:[NSImage imageWithSystemSymbolName:@"gearshape"
                                                         accessibilityDescription:@"设置"]
                                        target:self
                                        action:@selector(preferences:)];
    gear.frame = NSMakeRect(819, 650, 38, 32);
    gear.bordered = NO;
    gear.toolTip = @"流光设置  ⌘,";
    gear.contentTintColor = NSColor.labelColor;
    gear.image = [gear.image imageWithSymbolConfiguration:[NSImageSymbolConfiguration
                                                              configurationWithPointSize:17
                                                                                  weight:NSFontWeightMedium]];
    [root addSubview:gear];
    NSMutableArray *pages = [NSMutableArray arrayWithObject:[self overview]];
    for (NSWindow *host in @[ ui.apps, records.panel, ui.speed.panel, tools.panel ]) {
        NSView *v = host.contentView;
        host.contentView = [NSView new];
        [pages addObject:v];
    }
    self.pages = pages;
    for (NSView *page in pages) {
        page.autoresizingMask = NSViewNotSizable;
        [page setFrameOrigin:NSMakePoint(floor((882 - page.frame.size.width) / 2),
                                         floor((642 - page.frame.size.height) / 2))];
        [root addSubview:page];
    }
    ui.apps = records.panel = ui.speed.panel = tools.panel = self.window;
    self.tabs.selectedSegment = 0;
    [self select:nil];
    return self;
}
@end
void showPanel(int tag) { showPanelImpl(tag); }
static void showPanelImpl(int tag) {
    if (tag == 9) {
        [ui loginState];
        [ui syncDisplay];
        [NSApp activateIgnoringOtherApps:YES];
        [ui.settings makeKeyAndOrderFront:nil];
        return;
    }
    NSInteger page = tag == 10 ? 1 : tag == 6 ? 3 : tag == 12 || tag == 13 ? 4 : 0;
    if (tag == 11 || tag == 14 || tag == 15 || tag == 16) {
        page = 2;
        [records.kind selectItemAtIndex:tag == 11 ? 0 : tag == 16 ? 1 : tag == 14 ? 2 : 3];
        [records.range selectItemAtIndex:tag == 14 || tag == 15 ? 5 : 3];
    }
    dashboard.tabs.selectedSegment = page;
    [dashboard select:nil];
    [NSApp activateIgnoringOtherApps:YES];
    [dashboard.window makeKeyAndOrderFront:nil];
    if (tag == 13)
        [dashboard.window makeFirstResponder:tools.host];
}
BOOL consumeClear(void) {
    BOOL value = dashboard.reset;
    dashboard.reset = NO;
    return value;
}
const char *chooseInterface(NSString *interfaces) {
    NSArray *names = interfaces.length ? [interfaces componentsSeparatedByString:@"\n"] : @[];
    NSPopUpButton *popup = dashboard.adapter;
    NSString *selected = dashboard.selectedName;
    if (![dashboard.interfaces isEqual:names]) {
        dashboard.interfaces = names;
        [popup removeAllItems];
        [popup addItemWithTitle:@"自动汇总 (en*)"];
        [popup addItemsWithTitles:names];
        if (selected.length) {
            if (![names containsObject:selected])
                [popup addItemWithTitle:selected];
            [popup selectItemWithTitle:selected];
        }
        [dashboard refreshScope];
    }
    return dashboard.selectedName.UTF8String;
}
