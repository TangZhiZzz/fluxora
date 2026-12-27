#import "views.m"
static void snap(NSWindow *win, NSString *path) {
    [win orderFrontRegardless];
    [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.35]];
    NSView *v = win.contentView;
    [v layoutSubtreeIfNeeded];
    NSBitmapImageRep *rep = [v bitmapImageRepForCachingDisplayInRect:v.bounds];
    [v cacheDisplayInRect:v.bounds toBitmapImageRep:rep];
    NSImage *pic = [[NSImage alloc] initWithSize:v.bounds.size];
    [pic lockFocus];
    [NSColor.windowBackgroundColor setFill];
    NSRectFill(v.bounds);
    [rep drawInRect:v.bounds
              fromRect:NSZeroRect
             operation:NSCompositingOperationSourceOver
              fraction:1
        respectFlipped:NO
                 hints:nil];
    [pic unlockFocus];
    [[[NSBitmapImageRep imageRepWithData:pic.TIFFRepresentation]
        representationUsingType:NSBitmapImageFileTypePNG
                     properties:@{}] writeToFile:path atomically:YES];
}
int main(int argc, char **argv) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSCAssert([NSProcessInfo.processInfo.arguments containsObject:@"--check"], @"测试必须使用内存数据库");
        NSStatusItem *item = [NSStatusBar.systemStatusBar statusItemWithLength:100];
        setupUI(item);
        NSCAssert(checking && db && !dbError, @"数据库初始化失败");
        NSCAssert(newer(@"v9.0.0") && !newer(@"v0.9.9"), @"更新版本比较异常");
        NSCAssert(validHost(@"localhost") && !validHost(@"-f") && !validHost(@"a b"), @"主机名校验异常");
        NSCAssert(pingTime(@"64 bytes ttl=1 time=2.33 ms") == 2.33, @"延迟解析失败");
        recordNetwork(@"en0\t300\t400\nen1\t700\t1600", true);
        recordNetwork(@"en0\t3000\t4000", false);
        saveDelta(day([NSCalendar.currentCalendar dateByAddingUnit:NSCalendarUnitDay
                                                             value:-1
                                                            toDate:NSDate.date
                                                           options:0]),
                  @"", 9, 0);
        NSString *demo =
            @"合计\t1.9 MB/s\t0\t1.9 MB\t500 KB\t2.4 MB\t1900000\t0\t1900000\t500000\t2400000\n示例 A\t900 "
            @"KB/s\t0 B/s\t900 KB\t500 KB\t1.4 MB\t900000\t0\t900000\t500000\t1400000\n示例 B\t1 MB/s\t0 "
            @"B/s\t1 MB\t0 B\t1 MB\t1000000\t0\t1000000\t0\t1000000";
        recordApps(demo, 1);
        [ui loadRows:demo];
        tools.summary.stringValue = @"●  网络路径可用";
        double demoTraffic[120];
        for (int i = 0; i < 60; i++) {
            demoTraffic[i * 2] = 1e6 * (1.2 + sin(i * 0.3) + 0.4 * cos(i * 0.7));
            demoTraffic[i * 2 + 1] = 1e5 * (2 + cos(i * 0.45));
        }
        [dashboard.window orderFrontRegardless];
        NSString *adapters = @"en0\nen1\nutun0";
        chooseInterface(adapters);
        NSCAssert([dashboard.scope.stringValue containsString:@"en0、en1"] &&
                  ![dashboard.scope.stringValue containsString:@"utun0"], @"自动汇总范围不正确");
        for (int i = 0; i < 3; i++) {
            [dashboard.adapter selectItemAtIndex:i == 2 ? 0 : 1];
            [dashboard pick:nil];
            NSCAssert(dashboard.window.attachedSheet, @"网卡切换缺少确认");
            NSCAssert(!strcmp(chooseInterface(adapters), i == 2 ? "en0" : ""), @"确认前范围被修改");
            [dashboard.window endSheet:dashboard.window.attachedSheet
                            returnCode:i ? NSAlertSecondButtonReturn : NSAlertFirstButtonReturn];
            [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.5]];
            NSCAssert(!strcmp(chooseInterface(adapters), i == 1 ? "en0" : ""), @"确认或取消结果错误");
            if (i == 1) {
                NSCAssert(!strcmp(chooseInterface(@"en1"), "en0") &&
                          [dashboard.scope.stringValue containsString:@"离线"], @"离线网卡选择丢失");
                chooseInterface(adapters);
                NSCAssert(![dashboard.scope.stringValue containsString:@"离线"], @"重连提示未恢复");
            }
        }
        refreshUI(item, @"↓ 1.9 MB/s\n↑ 210 KB/s", demoTraffic, 60, demo, 183000000, 14000000);
        snap(dashboard.window, @"dist/overview.png");
        [dashboard apps:nil];
        ui.chosen = @"示例 B";
        [ui updatePlot];
        ui.search.stringValue = @"示例 B";
        [ui filterApps:nil];
        NSCAssert(ui.rows.count == 1 && [ui.subtotal.stringValue containsString:@"1 项"] &&
                  ui.table.selectedRow == 0, @"搜索小计或选中行错误");
        NSArray *exported = [ui exportApps];
        NSCAssert(exported.count == 2 && [exported[1][5] longLongValue] == 1000000 &&
                  [ui.subtotal.stringValue containsString:@"1.00 MB"], @"筛选导出与小计不符");
        showPanelImpl(17);
        showPanelImpl(10);
        NSCAssert(ui.rows.count == 1 && ui.apps == records.panel && ui.apps != ui.settings, @"页面状态异常");
        ui.search.stringValue = @"";
        [ui filterApps:nil];
        snap(ui.apps, @"dist/apps-v1.png");
        [ui.apps orderOut:nil];
        [records refresh:nil];
        NSCAssert(records.rows.count == 1 && records.plot.points.count == 1 &&
                      [records.plot.points[0][0] intValue] == 4000,
                  @"今日流量错误");
        [records.scope selectItemWithTitle:@"自动汇总"];
        [records refresh:nil];
        NSCAssert([records.exportData[1][1] isEqual:@"1000"], @"自动汇总重复");
        [records.scope selectItemWithTitle:@"自动 · en1"];
        [records refresh:nil];
        NSCAssert([records.exportData[1][1] isEqual:@"700"], @"自动模式网卡明细错误");
        [records.scope selectItemWithTitle:@"en0"];
        [records.kind selectItemAtIndex:4];
        [records refresh:nil];
        NSCAssert([records.exportData[1][1] isEqual:@"3000"] && [records.plot.points[0][1] intValue] == 4000,
                  @"网卡小时明细和导出不一致");
        [records.scope selectItemAtIndex:0];
        [records.kind selectItemAtIndex:0];
        [records.range selectItemAtIndex:1];
        [records refresh:nil];
        NSCAssert([records.plot.points[0][0] intValue] == 9, @"昨日错误");
        [records.kind selectItemAtIndex:1];
        [records.range selectItemAtIndex:0];
        [records refresh:nil];
        NSCAssert(records.rows.count == 2, @"应用统计错误");
        dashboard.tabs.selectedSegment = 2;
        [dashboard select:nil];
        snap(records.panel, @"dist/history-v1.png");
        [records.panel orderOut:nil];
        event(@"链路", @"网络断开", -1, -1);
        [records.kind selectItemAtIndex:3];
        [records refresh:nil];
        NSCAssert(records.rows.count == 1, @"断网历史错误");
        [tools details:nil];
        [tools.host setStringValue:@"127.0.0.1"];
        [tools execute:nil];
        FluxoraSpeed *s = ui.speed;
        [s.mode selectItemAtIndex:3];
        [s updateMode:nil];
        NSString *url = [NSString stringWithUTF8String:argv[1]];
        s.address.stringValue = [NSString stringWithFormat:@"%@?private=1 %@?private=2", url, url];
        [s run:nil];
        [s run:nil];
        NSCAssert(!s.task, @"取消测速失败");
        showPanelImpl(6);
        [s run:nil];
        NSCAssert(s.task, @"测试任务未启动");
        [dashboard.window performClose:nil];
        NSCAssert(!s.task && !dashboard.window.visible, @"关闭主窗口后测速未停止");
        showPanelImpl(6);
        [s run:nil];
        showPanelImpl(17);
        NSDate *limit = [NSDate dateWithTimeIntervalSinceNow:12];
        while ((s.task || !tools.run.enabled || tools.reading) && limit.timeIntervalSinceNow > 0)
            [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        NSCAssert(s.batchBytes == 2000000, @"下载响应字节不符");
        NSCAssert(s.successCount == 2, @"多节点失败");
        NSCAssert([tools.output.string containsString:@"time="], @"本机 Ping 异常");
        for (NSButton *entry in sidebar.buttons)
            [sidebar select:entry];
        [sidebar select:sidebar.buttons[1]];
        NSInteger active = dashboard.tabs.selectedSegment;
        showPanelImpl(9);
        NSCAssert(ui.settings.visible && dashboard.tabs.selectedSegment == active &&
                      dashboard.pages.count == 5,
                  @"设置不应改变主窗口页面");
        snap(ui.settings, @"dist/appearance-v1.png");
        [ui.settings orderOut:nil];
        NSCAssert([tools.info.stringValue containsString:@"IPv4"], @"本机详情异常");
        [records.kind selectItemAtIndex:2];
        [records refresh:nil];
        NSCAssert(records.rows.count == 2 && [records.rows[0][1] isEqual:@"127.0.0.1"],
                  @"测速历史或隐私校验错误");
        NSCAssert(validHost(@"::1") && !validHost(@"2001:::1") && [tools.info.stringValue containsString:@"IPv6"], @"IPv6 异常");
        [records.kind selectItemAtIndex:6];
        [records refresh:nil];
        NSCAssert(records.rows.count == 1 && [records.rows[0][4] intValue] == 2, @"节点汇总异常");
        s.address.stringValue = [NSString stringWithFormat:@"%@/redirect %@/slow %@/timeout", url, url, url];
        [s run:nil];
        limit = [NSDate dateWithTimeIntervalSinceNow:18];
        while (s.task && limit.timeIntervalSinceNow > 0)
            [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        NSCAssert(!s.task && s.successCount == 1, @"异常节点未正确处理");
        [records refresh:nil];
        NSCAssert([records.rows[0][3] isEqual:@"60.00%"], @"测速成功率错误");
        [records.kind selectItemAtIndex:7];
        [records refresh:nil];
        NSCAssert([records.rows[0][4] isEqual:@"超时"] && [records.rows[2][4] isEqual:@"HTTP 302"],
                  @"失败原因错误");
        NSCAssert([records.exportData[2][5] longLongValue] == 1000000, @"测速导出字节丢失");
        NSCAssert([probeStatus(@"unknown host", -1) isEqual:@"解析失败"] &&
                  [probeStatus(@"100.0% packet loss", -1) isEqual:@"Ping 超时"] &&
                  [probeStatus(@"network unreachable", -1) isEqual:@"探测失败"] &&
                  pingTime(@"time=invalid") < 0, @"网络探测结果分类失败");
        event(@"探测", @"解析失败", -1, 100);
        NSCAssert([query(@"SELECT count(*) FROM events WHERE type='链路'", @[]).firstObject[0] intValue] == 1,
                  @"单次探测不应改变断网记录");
        [records.kind selectItemAtIndex:5];
        [records refresh:nil];
        NSCAssert(records.rows.count == 1 && [records.rows[0][2] isEqual:@"—"], @"探测历史异常");
        NSCAssert(!dbError, @"SQLite 异常");
        NSString *csv = makeCSV(@[ @[ @"=cmd", @"a,b", @"a\"b", @"流光" ] ]);
        NSCAssert([csv containsString:@"'=cmd"] && [csv containsString:@"a\"\"b"], @"CSV 转义错误");
        updateSources(@"示例 B\tApp.123\n示例 B\tHelper.456\n");
        NSCAssert([ui.sources[@"示例 B"] count] == 2, @"辅助进程列表错误");
        query(@"INSERT INTO tests VALUES(datetime('now','localtime'),'example.test',50,1,'')", @[]);
        NSData *snapshot = historyBackup();
        NSMutableDictionary *oldFormat = [NSPropertyListSerialization propertyListWithData:snapshot
            options:NSPropertyListMutableContainers format:nil error:nil];
        oldFormat[@"format"] = @"Fluxora-1";
        [oldFormat removeObjectForKey:@"downloads"];
        NSData *oldFile = [NSPropertyListSerialization dataWithPropertyList:oldFormat
            format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
        NSCAssert(restoreHistory(oldFile) && query(@"SELECT * FROM fileRuns", @[]).count == 1 &&
                  restoreHistory(snapshot) && query(@"SELECT * FROM fileRuns", @[]).count == 6,
                  @"旧备份兼容或新下载记录恢复失败");
        NSCAssert(snapshot.length && !restoreHistory([NSData data]), @"非法备份未拒绝");
        NSCAssert(pruneHistory(1, YES) == 1 && pruneHistory(1, NO) == 1, @"清理预览与删除不一致");
        NSCAssert(restoreHistory(snapshot), @"备份恢复失败");
        NSCAssert(pruneHistory(1, YES) == 1, @"未恢复昨日记录");
        NSMutableDictionary *bad = [NSPropertyListSerialization propertyListWithData:snapshot
            options:NSPropertyListMutableContainers format:nil error:nil];
        [bad[@"hourly"] addObject:[bad[@"hourly"] firstObject]];
        NSData *duplicate = [NSPropertyListSerialization dataWithPropertyList:bad
            format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
        NSCAssert(!restoreHistory(duplicate) && !dbError && pruneHistory(1, YES) == 1, @"恢复失败未回滚");
        NSCalendar *cal = [NSCalendar calendarWithIdentifier:NSCalendarIdentifierGregorian];
        NSDate *march = [cal dateWithEra:1 year:2024 month:3 day:1 hour:12 minute:0 second:0 nanosecond:0];
        NSCAssert([cycleStart(march, 28) isEqual:@"2024-02-28"], @"闰年账期错误");
        saveNetwork(march, @"en9", 42, 84);
        saveNetwork([march dateByAddingTimeInterval:7200], @"en9", 1, 2);
        [records.kind selectItemAtIndex:4];
        [records.range selectItemAtIndex:5];
        [records refresh:nil];
        [records.scope selectItemWithTitle:@"en9"];
        [records refresh:nil];
        NSCAssert(records.plot.points.count == 3 && [records.plot.points[1][0] intValue] < 0 &&
                  records.rows.count == 2, @"小时缺口处理错误");
        NSCAssert(restoreHistory(snapshot), @"恢复测试数据失败");
        NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
        sqlite3 *copy = NULL;
        NSCAssert(sqlite3_open(path.fileSystemRepresentation, &copy) == SQLITE_OK, @"临时数据库不可用");
        sqlite3_backup *backup = sqlite3_backup_init(copy, "main", db, "main");
        NSCAssert(backup && sqlite3_backup_step(backup, -1) == SQLITE_DONE, @"写入失败");
        sqlite3_backup_finish(backup);
        sqlite3_close(copy);
        sqlite3_close(db);
        NSCAssert(sqlite3_open(path.fileSystemRepresentation, &db) == SQLITE_OK, @"无法重开");
        NSArray *saved = query(@"SELECT (SELECT sum(down) FROM daily WHERE name='') + (SELECT sum(down) FROM hourly)", @[]);
        NSCAssert([saved[0][0] intValue] == 4009, @"重开历史不一致");
        sqlite3_close(db);
        db = NULL;
        NSCAssert(sqlite3_open(":memory:", &db) == SQLITE_OK, @"升级样例无法创建");
        query(@"CREATE TABLE daily(day TEXT,name TEXT,down INTEGER,up INTEGER,PRIMARY KEY(day,name))", @[]);
        query(@"CREATE TABLE events(at TEXT,type TEXT,node TEXT,down REAL,up REAL)", @[]);
        query(@"INSERT INTO daily VALUES('2024-02-29','',123,456)", @[]);
        query(@"INSERT INTO daily VALUES('2024-02-29','示例',123,456)", @[]);
        prepareSchema();
        query(@"INSERT INTO hourly VALUES('2024-02-29',23,'en0',7,8)", @[]);
        query(@"INSERT INTO hourly VALUES('2024-03-01',0,'自动汇总',100,200)", @[]);
        NSArray *sum = query(@"SELECT day,sum(down),sum(up) FROM usage GROUP BY day ORDER BY day", @[]);
        NSCAssert(!dbError && sum.count == 2 && [sum[0][1] intValue] == 130 &&
                  [sum[0][2] intValue] == 464 && [sum[1][1] intValue] == 100, @"旧库跨日升级错误");
        NSCAssert([query(@"SELECT down FROM daily WHERE name=''", @[]).firstObject[0] intValue] == 123,
                  @"旧版历史被覆盖");
        query(@"INSERT INTO hourly VALUES('2024-03-01',1,'en0',15,15)", @[]);
        query(@"INSERT INTO hourly VALUES('2024-02-23',0,'en0',0,0)", @[]);
        [records.kind selectItemAtIndex:0];
        [records.range selectItemAtIndex:4];
        records.start.dateValue = records.end.dateValue = march;
        [records refresh:nil];
        [records.scope selectItemWithTitle:@"en0"];
        [records refresh:nil];
        NSCAssert([records.comparisonText.stringValue containsString:@"2024-02-29"] &&
                  [records.comparisonText.stringValue containsString:@"+100.0%"] &&
                  [records.exportData[1][3] isEqual:@"30"], @"对比范围或网卡过滤错误");
        [records.comparison selectItemAtIndex:CompareWeek];
        [records refresh:nil];
        NSCAssert([records.comparisonText.stringValue containsString:@"增加 30 B"] &&
                  ![records.comparisonText.stringValue containsString:@"%"], @"零用量不能作分母");
        [records.comparison selectItemAtIndex:CompareMonth];
        [records refresh:nil];
        NSCAssert([records.comparisonText.stringValue containsString:@"无记录"], @"缺失数据误作零值");
        records.start.dateValue = records.end.dateValue = [cal dateByAddingUnit:NSCalendarUnitDay value:30 toDate:march options:0];
        query(@"INSERT INTO hourly VALUES('2024-03-31',0,'en0',5,5)", @[]);
        [records refresh:nil];
        NSCAssert([records.comparisonText.stringValue containsString:@"2024-02-29"] &&
                  [records.comparisonText.stringValue containsString:@"减少 5 B"], @"闰年月底对比错误");
        dashboard.tabs.selectedSegment = 2;
        [dashboard select:nil];
        NSCAssert(!records.comparison.isHiddenOrHasHiddenAncestor, @"历史对比控件不可见");
        snap(records.panel, @"dist/comparison.png");
        [records.comparison selectItemAtIndex:CompareOff];
        [records refresh:nil];
        NSCAssert(!records.comparisonText.stringValue.length && records.rows.count == 1, @"关闭对比异常");
        [records.comparison selectItemAtIndex:ComparePrevious];
        records.end.dateValue = march;
        [records refresh:nil];
        NSCAssert(records.rows.count == 0 && !records.comparisonText.stringValue.length &&
                  [records.summary.stringValue containsString:@"起始日期"], @"日期反向后结果未清空");
        [records.kind selectItemAtIndex:1];
        records.start.dateValue = march;
        query(@"INSERT INTO daily VALUES('2024-03-01','示例',123,456)", @[]);
        query(@"INSERT INTO daily VALUES('2024-03-01','其他',999,999)", @[]);
        [records refresh:nil];
        query(@"INSERT INTO daily VALUES('2024-02-29','减少示例',900,100)", @[]);
        query(@"INSERT INTO daily VALUES('2024-03-01','减少示例',400,100)", @[]);
        [records.app selectItemAtIndex:0];
        [records refresh:nil];
        NSCAssert(!records.table.tableColumns[5].hidden && [records.rows[0][5] isEqual:@"无记录"] &&
                  [records.rows[1][5] isEqual:@"持平"] && [records.rows[2][5] containsString:@"减少"] &&
                  [records.exportData[3][8] longLongValue] == -500 &&
                  [makeCSV(records.exportData) containsString:@"\"-500\""], @"应用增减与导出不一致");
        snap(records.panel, @"dist/app-comparison.png");
        NSCAssert(NSMaxX([records.table rectOfColumn:5]) <= records.table.enclosingScrollView.contentSize.width,
                  @"应用变化列超出可见范围");
        [records.app selectItemWithTitle:@"示例"];
        [records refresh:nil];
        NSCAssert([records.comparisonText.stringValue containsString:@"持平"] &&
                  [records.exportData[1][3] isEqual:@"579"], @"应用对比未沿用筛选");
        [records.range selectItemAtIndex:5];
        [records refresh:nil];
        NSCAssert(records.comparison.hidden && records.comparisonText.hidden, @"全部范围应隐藏对比");
        for (NSString *zone in @[ @"Asia/Shanghai", @"America/Los_Angeles", @"Europe/Berlin" ]) {
            NSCalendar *local = [NSCalendar calendarWithIdentifier:NSCalendarIdentifierGregorian];
            local.timeZone = [NSTimeZone timeZoneWithName:zone];
            NSDate *first = [local dateWithEra:1 year:2024 month:3 day:10 hour:20 minute:0 second:0 nanosecond:0];
            NSDate *last = [local dateWithEra:1 year:2024 month:3 day:11 hour:1 minute:0 second:0 nanosecond:0];
            NSArray *previous = comparisonDates(local, first, last, ComparePrevious);
            NSCAssert([local component:NSCalendarUnitDay fromDate:previous[0]] == 8 &&
                      [local component:NSCalendarUnitDay fromDate:previous[1]] == 9, @"自然日计算错误");
        }
        NSCAssert(!dbError, @"历史对比 SQL 错误");
        sqlite3_close(db);
        db = NULL;
        [NSFileManager.defaultManager removeItemAtPath:path error:nil];
        NSLog(@"本地历史、应用筛选、网络详情、Ping 与多节点测速通过");
    }
}
