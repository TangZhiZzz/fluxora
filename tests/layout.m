#import "views.m"

static NSEvent *command(NSWindow *win, NSString *key) {
    return [NSEvent keyEventWithType:NSEventTypeKeyDown location:NSZeroPoint
                      modifierFlags:NSEventModifierFlagCommand timestamp:0 windowNumber:win.windowNumber
                            context:nil characters:key charactersIgnoringModifiers:key isARepeat:NO keyCode:0];
}

static void checkSize(NSWindow *win, NSSize full) {
    NSRect small = NSMakeRect(10, 60, 600, 490);
    NSRect large = NSMakeRect(0, 0, 1440, 900);
    NSView *body = win.contentView;
    for (int i = 0; i < 2; i++) {
        fitWindow(win, small);
        NSCAssert(NSContainsRect(small, win.frame), @"小屏幕越界");
        NSScrollView *scroll = (NSScrollView *)win.contentView;
        NSCAssert([scroll isKindOfClass:NSScrollView.class] && scroll.documentView == body, @"滚动容器异常");
        NSCAssert(NSEqualSizes(body.frame.size, full), @"内容被压缩");
        NSCAssert(NSMaxY(scroll.documentVisibleRect) >= full.height - 1, @"窗口未定位到顶部");
        [body scrollPoint:NSMakePoint(full.width, 0)];
        NSCAssert(NSMinY(scroll.documentVisibleRect) == 0 &&
                  NSMaxX(scroll.documentVisibleRect) >= full.width - 1, @"底部或右侧无法到达");
        fitWindow(win, large);
        NSCAssert(win.contentView == body && NSEqualSizes(body.frame.size, full), @"大屏恢复异常");
    }
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSCAssert([NSProcessInfo.processInfo.arguments containsObject:@"--check"], @"仅允许使用测试数据库");
        NSStatusItem *item = [NSStatusBar.systemStatusBar statusItemWithLength:100];
        setupUI(item);
        NSArray *titles = @[ @"通用", @"外观", @"监控与提醒", @"流量额度", @"数据管理", @"关于" ];
        NSCAssert([titles isEqual:[sidebar.buttons valueForKey:@"title"]], @"设置顺序异常");
        for (NSButton *entry in sidebar.buttons) {
            [sidebar select:entry];
            NSView *page = sidebar.pages[entry.tag];
            NSCAssert(!page.hidden, @"当前页面未显示");
            if (entry.tag)
                NSCAssert([[page.subviews.firstObject stringValue] isEqual:entry.title], @"侧栏与页面标题不符");
        }
        NSCAssert([sidebar.quotaLabel isDescendantOf:sidebar.pages[3]] &&
                  [sidebar.storage isDescendantOf:sidebar.pages[4]] &&
                  [sidebar.check isDescendantOf:sidebar.pages.lastObject], @"设置内容与选项错位");
        [sidebar select:sidebar.buttons.firstObject];
        NSWindow *main = dashboard.window, *settings = ui.settings;
        NSString *name = [@"很长的示例应用名称" stringByPaddingToLength:110 withString:@" 示例进程" startingAtIndex:0];
        NSString *rows = [NSString stringWithFormat:
            @"合计\t1 MB/s\t0\t1 MB\t0\t1 MB\t1000000\t0\t1000000\t0\t1000000\n"
             "%@\t1 MB/s\t0\t1 MB\t0\t1 MB\t1000000\t0\t1000000\t0\t1000000", name];
        double points[] = {1, 2, -1, -1, 3, 4};
        for (NSString *style in @[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]) {
            main.appearance = settings.appearance = [NSAppearance appearanceNamed:style];
            showPanelImpl(17);
            refreshUI(item, @"↓ 123.45 MB/s\n↑ 999 KB/s", points, 3, rows, 123, 456);
            NSCAssert([dashboard.names[0].toolTip isEqual:name] &&
                      dashboard.names[0].lineBreakMode == NSLineBreakByTruncatingMiddle, @"长应用名未保留");
            for (int i = 0; i < 2; i++) {
                NSTextField *label = [item.button viewWithTag:100 + i];
                NSCAssert(label.intrinsicContentSize.width <= label.frame.size.width, @"大号状态栏文字被截断");
            }
            for (NSInteger i = 0; i < dashboard.pages.count; i++) {
                dashboard.tabs.selectedSegment = i;
                [dashboard select:nil];
                [main display];
                [dashboard.gear performClick:nil];
                NSCAssert(settings.visible && settings == ui.settings, @"齿轮未打开唯一设置窗口");
                [settings performClose:nil];
                NSCAssert(!settings.visible && dashboard.tabs.selectedSegment == i, @"设置关闭后页面改变");
                NSCAssert(![dashboard handleKey:command(main, @",")] && settings.visible, @"快捷键打开失败");
                [settings display];
                NSCAssert(![dashboard handleKey:command(settings, @"w")] && !settings.visible &&
                          main.visible && dashboard.tabs.selectedSegment == i, @"快捷键关闭后页面改变");
            }
            checkSize(main, NSMakeSize(882, 694));
            checkSize(settings, NSMakeSize(660, 566));
        }
        [main orderOut:nil];
        benchmarking = YES;
        refreshUI(item, @"↓ 1 B/s\n↑ 2 B/s", points, 2, rows, 10, 20);
        NSCAssert(ui.pendingSamples && ui.plot.points.count == 3, @"隐藏菜单发生重绘");
        points[0] = 999;
        attachPlot([NSMenuItem new]);
        NSCAssert(!ui.pendingSamples && ui.plot.points.count == 2 && [ui.plot.points[0][0] intValue] == 1,
                  @"打开菜单未读取独立的最新快照");
        NSLog(@"明暗外观、小屏滚动、长名称、大字号、设置入口与菜单快照检查通过");
    }
}
