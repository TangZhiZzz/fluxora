#import <sqlite3.h>
static sqlite3 *db;
static BOOL checking;
static NSString *dbPath, *dbError;
static NSMutableDictionary<NSString *, NSMutableArray *> *series;
static NSMutableDictionary *streak;
static NSMutableDictionary *lastWarning;
static NSTextField *notice;
static NSString *latencyText = @"";
static NSString *day(NSDate *date) {
    static NSDateFormatter *fmt;
    if (!fmt) {
        fmt = [NSDateFormatter new];
        fmt.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
        fmt.dateFormat = @"yyyy-MM-dd";
    }
    fmt.timeZone = NSTimeZone.localTimeZone;
    return [fmt stringFromDate:date];
}
static NSString *amount(double bytes) {
    NSArray *units = @[ @"B", @"KB", @"MB", @"GB", @"TB", @"PB" ];
    NSInteger i = 0;
    while (bytes >= 999.5 && i < 5) {
        bytes /= 1000;
        i++;
    }
    return [NSString stringWithFormat:(i && bytes < 10 ? @"%.2f %@" : @"%.0f %@"), bytes, units[i]];
}
static NSArray *query(NSString *sql, NSArray *args) {
    if (!db)
        return @[];
    sqlite3_stmt *stmt = NULL;
    NSMutableArray *rows = [NSMutableArray array];
    int rc = sqlite3_prepare_v2(db, sql.UTF8String, -1, &stmt, NULL);
    if (rc == SQLITE_OK) {
        int index = 1;
        for (id x in args) {
            if ([x isKindOfClass:NSNumber.class])
                sqlite3_bind_double(stmt, index++, [x doubleValue]);
            else
                sqlite3_bind_text(stmt, index++, [x UTF8String], -1, SQLITE_TRANSIENT);
        }
        while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
            NSMutableArray *row = [NSMutableArray array];
            for (int i = 0; i < sqlite3_column_count(stmt); i++) {
                const unsigned char *s = sqlite3_column_text(stmt, i);
                [row addObject:s ? @((const char *)s) : @""];
            }
            [rows addObject:row];
        }
    }
    if (rc != SQLITE_DONE)
        dbError = @(sqlite3_errmsg(db));
    sqlite3_finalize(stmt);
    return rows;
}
static void startRecords(void) {
    checking = [NSProcessInfo.processInfo.arguments containsObject:@"--check"];
    series = [NSMutableDictionary dictionary];
    streak = [NSMutableDictionary dictionary];
    lastWarning = [NSMutableDictionary dictionary];
    NSString *folder =
        [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Application Support/Fluxora"];
    if (!checking)
        [NSFileManager.defaultManager createDirectoryAtPath:folder
                                withIntermediateDirectories:YES
                                                 attributes:@{
                                                     NSFilePosixPermissions : @0700
                                                 }
                                                      error:nil];
    dbPath = checking ? @":memory:" : [folder stringByAppendingPathComponent:@"Fluxora.sqlite3"];
    if (sqlite3_open(dbPath.fileSystemRepresentation, &db) != SQLITE_OK) {
        dbError = @"无法打开数据库";
        sqlite3_close(db);
        db = NULL;
        return;
    }
    sqlite3_busy_timeout(db, 200);
    query(@"PRAGMA journal_mode=WAL", @[]);
    query(@"PRAGMA synchronous=NORMAL", @[]);
    query(@"CREATE TABLE IF NOT EXISTS daily(day TEXT, name TEXT, down INTEGER, up INTEGER, PRIMARY "
          @"KEY(day,name))",
          @[]);
    query(@"CREATE TABLE IF NOT EXISTS events(at TEXT, type TEXT, node TEXT, down REAL, up REAL)", @[]);
}
static void saveDelta(NSString *date, NSString *name, uint64_t d, uint64_t u) {
    if ((d || u) && ![prefs() boolForKey:@"private"])
        query(@"INSERT INTO daily VALUES(?,?,?,?) ON CONFLICT(day,name) DO UPDATE SET "
              @"down=down+excluded.down,up=up+excluded.up",
              @[ date, name, @(d), @(u) ]);
}
static void event(NSString *type, NSString *node, double down, double up) {
    if (![prefs() boolForKey:@"private"])
        query(@"INSERT INTO events VALUES(datetime('now','localtime'),?,?,?,?)",
              @[ type, node ?: @"", @(down), @(up) ]);
}
void recordNetwork(uint64_t d, uint64_t u) { saveDelta(day(NSDate.date), @"", d, u); }
static void warnUser(NSString *text) {
    if (checking)
        return;
    notice.stringValue = text;
    NSWindow *w = notice.window;
    NSRect area = NSScreen.mainScreen.visibleFrame;
    [w setFrameTopLeftPoint:NSMakePoint(NSMaxX(area) - w.frame.size.width - 16, NSMaxY(area) - 16)];
    [w orderFrontRegardless];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 7 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        if ([notice.stringValue isEqual:text])
            [w orderOut:nil];
    });
}
static double threshold(void) {
    NSInteger i = [prefs() integerForKey:@"limit"];
    return [@[ @10, @1, @5, @20, @50, @100 ][i >= 0 && i < 6 ? i : 0] doubleValue];
}
void recordApps(NSString *text, double dt) {
    NSString *today = day(NSDate.date);
    BOOL save = ![prefs() boolForKey:@"private"];
    if (save)
        query(@"BEGIN", @[]);
    BOOL header = YES;
    for (NSString *line in [text componentsSeparatedByString:@"\n"]) {
        if (header) {
            header = NO;
            continue;
        }
        NSArray *a = [line componentsSeparatedByString:@"\t"];
        if (a.count != 11)
            continue;
        NSString *name = a[0];
        uint64_t d = [a[6] longLongValue], u = [a[7] longLongValue];
        if (save && (d || u))
            saveDelta(today, name, d, u);
        NSMutableArray *samples = series[name];
        if (!samples)
            series[name] = samples = [NSMutableArray array];
        [samples addObject:@[ @(d / dt), @(u / dt) ]];
        if (samples.count > 60)
            [samples removeObjectAtIndex:0];
        double rate = (d + u) / dt / 1e6;
        if (![prefs() boolForKey:@"alert"] || rate < threshold()) {
            [streak removeObjectForKey:name];
            continue;
        }
        streak[name] = @([streak[name] intValue] + 1);
        if ([streak[name] intValue] >= 3 &&
            (!lastWarning[name] || [lastWarning[name] timeIntervalSinceNow] < -300)) {
            lastWarning[name] = NSDate.date;
            warnUser([NSString stringWithFormat:@"%@ 持续占用 %.1f MB/s", name, rate]);
        }
    }
    if (save)
        query(@"COMMIT", @[]);
}
static NSButton *button(NSView *v, NSString *title, int x, int y, int width, id target, SEL action) {
    NSButton *b = [NSButton buttonWithTitle:title target:target action:action];
    b.frame = NSMakeRect(x, y, width, 30);
    [v addSubview:b];
    return b;
}
static NSPopUpButton *popup(NSView *v, NSArray *items, int x, int y, int width, id target, SEL action) {
    NSPopUpButton *p = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(x, y, width, 28)];
    [p addItemsWithTitles:items];
    p.target = target;
    p.action = action;
    [v addSubview:p];
    return p;
}
static NSString *makeCSV(NSArray *rows) {
    NSMutableString *csv = [NSMutableString stringWithString:@"\uFEFF"];
    for (NSArray *row in rows) {
        NSMutableArray *cells = [NSMutableArray array];
        for (id value in row) {
            NSString *s = [[value description] stringByReplacingOccurrencesOfString:@"\"" withString:@"\"\""];
            if (s.length &&
                [s rangeOfCharacterFromSet:[NSCharacterSet characterSetWithCharactersInString:@"=+-@\t\r"]]
                        .location == 0)
                s = [@"'" stringByAppendingString:s];
            [cells addObject:[NSString stringWithFormat:@"\"%@\"", s]];
        }
        [csv appendFormat:@"%@\r\n", [cells componentsJoinedByString:@","]];
    }
    return csv;
}
static void exportRows(NSWindow *window, NSArray *rows) {
    NSString *csv = makeCSV(rows);
    NSSavePanel *save = NSSavePanel.savePanel;
    save.nameFieldStringValue = [NSString stringWithFormat:@"Fluxora-%@.csv", day(NSDate.date)];
    [save beginSheetModalForWindow:window
                 completionHandler:^(NSModalResponse r) {
                     if (r == NSModalResponseOK) {
                         NSError *e = nil;
                         if (![csv writeToURL:save.URL atomically:YES encoding:NSUTF8StringEncoding error:&e])
                             [NSApp presentError:e];
                     }
                 }];
}
@interface Records : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@property NSWindow *panel;
@property NSPopUpButton *range, *kind;
@property NSDatePicker *start, *end;
@property NSTextField *summary;
@property NSTableView *table;
@property FluxoraPlot *plot;
@property NSArray *rows, *headers;
@end
static Records *records;
@implementation Records
- (NSDatePicker *)dateField:(int)x {
    NSDatePicker *f = [[NSDatePicker alloc] initWithFrame:NSMakeRect(x, 503, 138, 28)];
    f.datePickerElements = NSDatePickerElementFlagYearMonthDay;
    f.dateValue = NSDate.date;
    f.target = self;
    f.action = @selector(refresh:);
    [self.panel.contentView addSubview:f];
    return f;
}
- (instancetype)init {
    if (!(self = [super init]))
        return nil;
    self.panel = window(@"流光 · 历史记录", 806, 550);
    NSView *v = self.panel.contentView;
    self.kind = popup(v, @[ @"网卡日用量", @"应用用量", @"测速记录", @"断网记录" ], 12, 503, 140, self,
                      @selector(refresh:));
    self.range = popup(v, @[ @"今日", @"昨日", @"本周", @"本月", @"自定义", @"全部" ], 155, 503, 102, self,
                       @selector(refresh:));
    self.start = [self dateField:263];
    self.end = [self dateField:409];
    button(v, @"刷新", 617, 502, 70, self, @selector(refresh:));
    button(v, @"导出 CSV", 685, 502, 108, self, @selector(export:));
    self.summary = label(v, NSMakeRect(20, 460, 770, 30), @"", 16);
    self.plot = [[FluxoraPlot alloc] initWithFrame:NSMakeRect(0, 302, 806, 152)];
    [v addSubview:self.plot];
    NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(16, 18, 774, 276)];
    scroll.hasVerticalScroller = YES;
    self.table = [[NSTableView alloc] initWithFrame:scroll.bounds];
    self.table.headerView.frame = NSMakeRect(0, 0, 774, 26);
    for (int i = 0; i < 5; i++) {
        NSTableColumn *c = [[NSTableColumn alloc] initWithIdentifier:@(i).stringValue];
        c.width = i == 0 ? 210 : i == 1 ? 190 : 106;
        [self.table addTableColumn:c];
    }
    self.table.delegate = self;
    self.table.dataSource = self;
    self.table.rowHeight = 24;
    self.table.usesAlternatingRowBackgroundColors = YES;
    scroll.documentView = self.table;
    [v addSubview:scroll];
    return self;
}
- (NSInteger)numberOfRowsInTableView:(NSTableView *)t {
    return self.rows.count;
}
- (NSView *)tableView:(NSTableView *)t viewForTableColumn:(NSTableColumn *)c row:(NSInteger)r {
    NSTextField *f = [NSTextField labelWithString:self.rows[r][c.identifier.integerValue]];
    f.toolTip = f.stringValue;
    return f;
}
- (void)export:(id)sender {
    exportRows(self.panel, [@[ self.headers ] arrayByAddingObjectsFromArray:self.rows]);
}
- (void)refresh:(id)sender {
    NSInteger k = self.kind.indexOfSelectedItem, r = self.range.indexOfSelectedItem;
    NSCalendar *cal = [NSCalendar calendarWithIdentifier:NSCalendarIdentifierGregorian];
    cal.firstWeekday = 2;
    NSDate *a = NSDate.date, *b = a;
    self.start.enabled = self.end.enabled = r == 4;
    if (r == 1)
        a = b = [cal dateByAddingUnit:NSCalendarUnitDay value:-1 toDate:a options:0];
    if (r == 2 || r == 3) {
        NSDate *floor = nil;
        [cal rangeOfUnit:r == 2 ? NSCalendarUnitWeekOfYear : NSCalendarUnitMonth
               startDate:&floor
                interval:NULL
                 forDate:a];
        if (floor)
            a = floor;
    }
    if (r == 4) {
        a = self.start.dateValue;
        b = self.end.dateValue;
    }
    if (r == 5)
        a = [NSDate dateWithTimeIntervalSince1970:86400];
    if (r != 4) {
        self.start.dateValue = a;
        self.end.dateValue = b;
    }
    NSString *left = day(a), *right = day(b);
    NSArray *bounds = @[ left, right ];
    NSMutableArray *data = [NSMutableArray array], *points = [NSMutableArray array];
    if (k < 2) {
        self.headers = @[ k ? @"应用 / 进程" : @"日期", @"下载", @"上传", @"总计", @"占比" ];
        NSString *sql =
            k ? @"SELECT name,sum(down),sum(up) FROM daily WHERE name<>'' AND day BETWEEN ? AND ? GROUP BY "
                @"name ORDER BY sum(down+up) DESC"
              : @"SELECT day,down,up FROM daily WHERE name='' AND day BETWEEN ? AND ? ORDER BY day DESC";
        NSArray *rows = query(sql, bounds);
        double d = 0, u = 0;
        for (NSArray *row in rows) {
            d += [row[1] doubleValue];
            u += [row[2] doubleValue];
        }
        for (NSArray *row in rows) {
            double x = [row[1] doubleValue], y = [row[2] doubleValue];
            [data addObject:@[
                row[0], amount(x), amount(y), amount(x + y),
                [NSString stringWithFormat:@"%.1f%%", 100 * (x + y) / MAX(1, d + u)]
            ]];
        }
        self.summary.stringValue =
            [NSString stringWithFormat:@"总计 %@     ↓ %@     ↑ %@", amount(d + u), amount(d), amount(u)];
        for (NSArray *row in query(@"SELECT day,sum(down),sum(up) FROM daily WHERE (name='')=? AND day "
                                   @"BETWEEN ? AND ? GROUP BY day ORDER BY day DESC LIMIT 60",
                                   @[ @(k == 0), left, right ])
                 .reverseObjectEnumerator)
            [points addObject:@[ row[1], row[2] ]];
        self.plot.summary = @"↓ 每日下载\n↑ 每日上传";
    } else {
        self.headers = k == 3 ? @[ @"时间", @"网络状态", @"", @"", @"类型" ]
                              : @[ @"时间", @"节点", @"下载 Mbps", @"上传 Mbps", @"方式" ];
        NSArray *rows = query(@"SELECT at,node,printf('%.2f',down),printf('%.2f',up),type FROM events WHERE "
                              @"substr(at,1,10) BETWEEN ? AND ? AND (type='链路')=? ORDER BY rowid DESC",
                              @[ left, right, @(k == 3) ]);
        for (NSArray *row in rows) {
            [data addObject:@[
                row[0], row[1], k == 3 ? @"—" : row[2], [row[3] doubleValue] < 0 ? @"—" : row[3], row[4]
            ]];
            if (k == 2 && points.count < 60)
                [points insertObject:@[ row[2], @(MAX(0, [row[3] doubleValue])) ] atIndex:0];
        }
        self.summary.stringValue = [NSString
            stringWithFormat:@"%lu 条记录 · %@", (unsigned long)data.count,
                             k == 2 ? @"按完成时间排列" : @"本机网络路径变化，未检测外网服务可用性"];
        self.plot.summary = k == 2 ? @"↓ 下载 Mbps\n↑ 上传 Mbps" : @"";
    }
    if (!data.count)
        self.summary.stringValue = @"所选日期暂无记录";
    if ([left compare:right] == NSOrderedDescending)
        self.summary.stringValue = @"起始日期不能晚于结束日期";
    if (dbError)
        self.summary.stringValue = dbError;
    self.plot.caption = k == 3 ? @"网络路径变化见下表" : @"所选范围内最近 60 个有效样本";
    self.plot.points = points;
    self.plot.needsDisplay = YES;
    self.rows = data;
    for (int i = 0; i < 5; i++)
        self.table.tableColumns[i].title = self.headers[i];
    [self.table reloadData];
}
@end
