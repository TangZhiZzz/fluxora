#import <sqlite3.h>
static sqlite3 *db;
static BOOL checking, benchmarking;
static double maxTick;
static unsigned benchmarkTicks;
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
static void prepareSchema(void);
static void startRecords(void) {
    checking = [NSProcessInfo.processInfo.arguments containsObject:@"--check"];
    benchmarking = checking && [NSProcessInfo.processInfo.arguments containsObject:@"--benchmark"];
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
    if (benchmarking)
        dbPath = [NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    if (sqlite3_open(dbPath.fileSystemRepresentation, &db) != SQLITE_OK) {
        dbError = @"无法打开数据库";
        sqlite3_close(db);
        db = NULL;
        return;
    }
    prepareSchema();
}
static void prepareSchema(void) {
    sqlite3_busy_timeout(db, 200);
    query(@"PRAGMA journal_mode=WAL", @[]);
    query(@"PRAGMA synchronous=NORMAL", @[]);
    query(@"CREATE TABLE IF NOT EXISTS daily(day TEXT, name TEXT, down INTEGER, up INTEGER, PRIMARY "
          @"KEY(day,name))",
          @[]);
    query(@"CREATE TABLE IF NOT EXISTS hourly(day TEXT, hour INTEGER, scope TEXT, down INTEGER, up INTEGER, "
          @"PRIMARY KEY(day,hour,scope))", @[]);
    query(@"CREATE TEMP VIEW usage AS SELECT day,hour,scope,down,up FROM hourly UNION ALL "
          @"SELECT day,-1,'旧版汇总',down,up FROM daily WHERE name=''", @[]);
    query(@"CREATE TABLE IF NOT EXISTS probes(at TEXT,state TEXT,ms REAL,loss REAL)", @[]);
    query(@"CREATE INDEX IF NOT EXISTS probes_at ON probes(at)", @[]);
    query(@"CREATE TABLE IF NOT EXISTS tests(at TEXT,node TEXT,speed REAL,seconds REAL,reason TEXT)", @[]);
    // 旧版仍会按五列写入 tests，新记录独立保存实际下载字节，回退不改变旧表结构。
    query(@"CREATE TABLE IF NOT EXISTS downloads(at TEXT,node TEXT,speed REAL,seconds REAL,reason TEXT,bytes INTEGER)", @[]);
    query(@"CREATE TEMP VIEW fileRuns AS SELECT at,node,speed,seconds,reason,bytes,rowid AS seq,1 AS recent FROM downloads "
          @"UNION ALL SELECT at,node,speed,seconds,reason,NULL,rowid,0 FROM tests", @[]);
    query(@"CREATE TABLE IF NOT EXISTS events(at TEXT, type TEXT, node TEXT, down REAL, up REAL)", @[]);
}
static void saveDelta(NSString *date, NSString *name, uint64_t d, uint64_t u) {
    if ((d || u) && ![prefs() boolForKey:@"private"])
        query(@"INSERT INTO daily VALUES(?,?,?,?) ON CONFLICT(day,name) DO UPDATE SET "
              @"down=down+excluded.down,up=up+excluded.up",
              @[ date, name, @(d), @(u) ]);
}
static void event(NSString *type, NSString *node, double down, double up) {
    if ([prefs() boolForKey:@"private"])
        return;
    if ([type isEqual:@"探测"])
        query(@"INSERT INTO probes VALUES(datetime('now','localtime'),?,?,?)", @[ node, @(down), @(up) ]);
    else
        query(@"INSERT INTO events VALUES(datetime('now','localtime'),?,?,?,?)",
              @[ type, node ?: @"", @(down), @(up) ]);
}
static void saveNetwork(NSDate *date, NSString *scope, uint64_t d, uint64_t u) {
    if ([prefs() boolForKey:@"private"])
        return;
    NSInteger hour = [NSCalendar.currentCalendar component:NSCalendarUnitHour fromDate:date];
    // 零字节也标记已采样小时，同一小时内不反复改写空闲记录。
    NSString *sql = (d || u)
        ? @"INSERT INTO hourly VALUES(?,?,?,?,?) ON CONFLICT(day,hour,scope) DO UPDATE SET "
          @"down=down+excluded.down,up=up+excluded.up"
        : @"INSERT OR IGNORE INTO hourly VALUES(?,?,?,?,?)";
    query(sql, @[ day(date), @(hour), scope.length ? scope : @"自动汇总", @(d), @(u) ]);
}
void recordNetwork(NSString *rows, bool automatic) {
    if (!db || !rows.length || [prefs() boolForKey:@"private"])
        return;
    NSDate *date = NSDate.date;
    if (sqlite3_exec(db, "BEGIN", NULL, NULL, NULL) != SQLITE_OK) {
        dbError = @(sqlite3_errmsg(db));
        return;
    }
    for (NSString *line in [rows componentsSeparatedByString:@"\n"]) {
        NSArray *fields = [line componentsSeparatedByString:@"\t"];
        if (fields.count != 3)
            continue;
        NSString *scope = automatic ? [@"自动 · " stringByAppendingString:fields[0]] : fields[0];
        saveNetwork(date, scope, [fields[1] longLongValue], [fields[2] longLongValue]);
    }
    query(dbError ? @"ROLLBACK" : @"COMMIT", @[]);
}
static BOOL quietNow(void);
static void warnUser(NSString *text) {
    if (checking || quietNow())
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
    if (dt <= 0) {
        [streak removeAllObjects];
        for (NSMutableArray *samples in series.allValues) {
            [samples addObject:@[ @(-1), @(-1) ]];
            if (samples.count > 60)
                [samples removeObjectAtIndex:0];
        }
    }
    NSString *today = day(NSDate.date);
    BOOL save = ![prefs() boolForKey:@"private"];
    if (save)
        query(@"BEGIN", @[]);
    NSDictionary *limits = [prefs() dictionaryForKey:@"appLimits"];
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
        if (dt <= 0)
            continue;
        NSMutableArray *samples = series[name];
        if (!samples)
            series[name] = samples = [NSMutableArray array];
        [samples addObject:@[ @(d / dt), @(u / dt) ]];
        if (samples.count > 60)
            [samples removeObjectAtIndex:0];
        double rate = (d + u) / dt / 1e6;
        double limit = limits[name] ? [limits[name] doubleValue] : [prefs() boolForKey:@"alert"] ? threshold() : 0;
        if (limit <= 0 || rate < limit || quietNow()) {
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
            if (![value isKindOfClass:NSNumber.class] && s.length &&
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
// 前一时段按本地自然日计算，跨夏令时也保持相同的日历天数。
typedef NS_ENUM(NSInteger, ComparisonMode) {
    CompareAuto, ComparePrevious, CompareWeek, CompareMonth, CompareOff
};
static NSArray<NSDate *> *comparisonDates(NSCalendar *cal, NSDate *first, NSDate *last, ComparisonMode mode) {
    NSDate *a = [cal startOfDayForDate:first], *b = [cal startOfDayForDate:last];
    if ([a compare:b] == NSOrderedDescending || mode == CompareOff)
        return nil;
    NSCalendarUnit unit = mode == CompareMonth ? NSCalendarUnitMonth : NSCalendarUnitDay;
    NSInteger shift = mode == CompareMonth ? -1 : -7;
    if (mode == ComparePrevious)
        shift = -1 - [cal components:NSCalendarUnitDay fromDate:a toDate:b options:0].day;
    NSDate *from = [cal dateByAddingUnit:unit value:shift toDate:a options:0];
    NSDate *to = [cal dateByAddingUnit:unit value:shift toDate:b options:0];
    return from && to ? @[ from, to ] : nil;
}
static NSString *usageChange(double current, double prior) {
    double diff = current - prior;
    if (diff == 0)
        return @"持平";
    NSString *delta = [NSString stringWithFormat:@"%@ %@", diff > 0 ? @"增加" : @"减少", amount(fabs(diff))];
    return prior > 0 ? [delta stringByAppendingFormat:@"（%+.1f%%）", 100 * diff / prior] : delta;
}
@interface Records : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@property NSWindow *panel;
@property NSPopUpButton *range, *kind, *scope, *app, *order, *comparison;
@property NSArray *exportData;
@property NSDatePicker *start, *end;
@property NSTextField *summary, *comparisonText;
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
    self.kind = popup(v, @[ @"网卡日用量", @"应用用量", @"测速记录", @"断网记录", @"网卡小时用量", @"延迟与丢包", @"节点对比", @"测速明细" ], 12, 503, 140, self,
                      @selector(refresh:));
    self.range = popup(v, @[ @"今日", @"昨日", @"本周", @"本月", @"自定义", @"全部" ], 155, 503, 102, self,
                       @selector(refresh:));
    self.start = [self dateField:263];
    self.end = [self dateField:409];
    button(v, @"刷新", 617, 502, 70, self, @selector(refresh:));
    button(v, @"导出 CSV", 685, 502, 108, self, @selector(export:));
    self.scope = popup(v, @[ @"全部范围" ], 12, 462, 165, self, @selector(refresh:));
    self.app = popup(v, @[ @"所有应用" ], 12, 462, 165, self, @selector(refresh:));
    self.app.hidden = YES;
    self.order = popup(v, @[ @"平均速度优先", @"耗时最短优先", @"成功率优先" ], 12, 462, 165, self, @selector(refresh:));
    self.order.hidden = YES;
    self.summary = label(v, NSMakeRect(185, 460, 607, 30), @"", 14);
    self.comparison = popup(v, @[ @"自动对比", @"前一时段", @"往前一周", @"往前一月", @"关闭对比" ],
                            12, 427, 165, self, @selector(refresh:));
    self.comparisonText = label(v, NSMakeRect(185, 428, 607, 24), @"", 13);
    self.comparisonText.textColor = NSColor.secondaryLabelColor;
    self.comparisonText.lineBreakMode = NSLineBreakByTruncatingTail;
    self.plot = [[FluxoraPlot alloc] initWithFrame:NSMakeRect(0, 302, 806, 152)];
    [v addSubview:self.plot];
    NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(16, 18, 774, 276)];
    scroll.hasVerticalScroller = YES;
    self.table = [[NSTableView alloc] initWithFrame:scroll.bounds];
    self.table.allowsColumnReordering = NO;
    self.table.columnAutoresizingStyle = NSTableViewNoColumnAutoresizing;
    self.table.intercellSpacing = NSMakeSize(4, 2);
    self.table.headerView.frame = NSMakeRect(0, 0, 774, 26);
    for (int i = 0; i < 6; i++) {
        NSTableColumn *c = [[NSTableColumn alloc] initWithIdentifier:@(i).stringValue];
        c.width = i == 0 ? 210 : i == 1 ? 190 : i == 5 ? 185 : 106;
        c.hidden = i == 5;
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
    NSInteger index = c.identifier.integerValue;
    if (index >= [self.rows[r] count])
        return nil;
    NSTextField *f = [NSTextField labelWithString:self.rows[r][index]];
    f.lineBreakMode = NSLineBreakByTruncatingTail;
    f.toolTip = f.stringValue;
    return f;
}
- (void)export:(id)sender {
    exportRows(self.panel, self.exportData ?: [@[ self.headers ] arrayByAddingObjectsFromArray:self.rows]);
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

    NSMutableArray *data = [NSMutableArray array], *points = [NSMutableArray array];
    self.order.hidden = k != 6;
    self.scope.hidden = k != 0 && k != 4;
    self.app.hidden = k != 1;
    self.exportData = nil;
    BOOL usage = k < 2 || k == 4;
    BOOL showComparison = usage && r != 5;
    self.comparison.hidden = self.comparisonText.hidden = !showComparison;
    self.comparisonText.stringValue = @"";
    self.comparisonText.toolTip = nil;
    CGFloat offset = showComparison ? 34 : 0;
    [self.plot setFrameOrigin:NSMakePoint(0, 302 - offset)];
    [self.table.enclosingScrollView setFrameSize:NSMakeSize(774, 276 - offset)];
    BOOL perApp = NO;
    if (usage) {
        BOOL apps = k == 1, hourly = k == 4;
        NSPopUpButton *filter = apps ? self.app : self.scope;
        NSString *old = filter.titleOfSelectedItem;
        NSMutableArray *choices = [NSMutableArray arrayWithObject:apps ? @"所有应用" : @"全部范围"];
        NSString *list = apps ? @"SELECT DISTINCT name FROM daily WHERE name<>'' ORDER BY name"
                              : @"SELECT DISTINCT scope FROM usage ORDER BY scope";
        for (NSArray *row in query(list, @[]))
            if (!hourly || ![row[0] isEqual:@"旧版汇总"])
                [choices addObject:row[0]];
        if (!apps && ![choices containsObject:@"自动汇总"] &&
            [choices indexOfObjectPassingTest:^BOOL(NSString *name, NSUInteger i, BOOL *stop) {
                return [name hasPrefix:@"自动 · "];
            }] != NSNotFound)
            [choices insertObject:@"自动汇总" atIndex:1];
        if (![filter.itemTitles isEqual:choices]) {
            [filter removeAllItems];
            [filter addItemsWithTitles:choices];
            if ([choices containsObject:old])
                [filter selectItemWithTitle:old];
        }
        NSString *selected = filter.indexOfSelectedItem > 0 ? filter.titleOfSelectedItem : @"";
        NSString *source = apps ? @"daily WHERE name<>'' AND (?='' OR name=?)"
                          : hourly ? @"usage WHERE hour>=0 AND (?1='' OR scope=?2 OR (?2='自动汇总' AND scope GLOB '自动 · *'))"
                                   : @"usage WHERE (?1='' OR scope=?2 OR (?2='自动汇总' AND scope GLOB '自动 · *'))";
        NSString *bucket = hourly ? @"day||printf(' %02d:00',hour)" : @"day";
        NSString *column = apps && !selected.length ? @"name" : bucket;
        NSString *ordering = apps && !selected.length ? @"sum(down+up) DESC,name" : @"1 DESC";
        NSString *sql = [NSString stringWithFormat:
            @"SELECT %@,sum(down),sum(up) FROM %@ AND day BETWEEN ? AND ? GROUP BY 1 ORDER BY %@",
            column, source, ordering];
        NSArray *args = @[ selected, selected, left, right ];
        NSArray *rows = query(sql, args);
        ComparisonMode mode = self.comparison.indexOfSelectedItem;
        if (mode == CompareAuto)
            mode = r == 4 ? ComparePrevious : r == 3 ? CompareMonth : CompareWeek;
        NSArray *dates = showComparison ? comparisonDates(cal, a, b, mode) : nil;
        perApp = dates && apps && !selected.length;
        NSMutableDictionary *baseline = [NSMutableDictionary dictionary];
        if (perApp) {
            for (NSArray *prior in query(@"SELECT name,sum(down+up) FROM daily WHERE name<>'' AND "
                                          @"day BETWEEN ? AND ? GROUP BY name", @[ day(dates[0]), day(dates[1]) ]))
                baseline[prior[0]] = prior[1];
        }
        self.headers = @[ apps && !selected.length ? @"应用 / 进程" : hourly ? @"小时" : @"日期",
                          @"下载", @"上传", @"总计", @"占比" ];
        NSMutableArray *raw = [NSMutableArray arrayWithObject:@[
            self.headers[0], @"下载（字节）", @"上传（字节）", @"总计（字节）", @"统计范围" ]];
        if (perApp) {
            self.headers = [self.headers arrayByAddingObject:@"较对比期"];
            raw[0] = [raw[0] arrayByAddingObjectsFromArray:@[
                @"对比开始", @"对比结束", @"对比期总计（字节）", @"增减（字节）" ]];
        }
        for (NSArray *row in rows) {
            long long total = [row[1] longLongValue] + [row[2] longLongValue];
            NSMutableArray *fields = [@[ row[0], row[1], row[2], @(total).stringValue, filter.titleOfSelectedItem ] mutableCopy];
            if (perApp) {
                NSString *before = baseline[row[0]];
                [fields addObjectsFromArray:@[ day(dates[0]), day(dates[1]), before ?: @"",
                    before ? (id)@(total - before.longLongValue) : @"" ]];
            }
            [raw addObject:fields];
        }
        self.exportData = raw;
        double d = 0, u = 0;
        for (NSArray *row in rows) {
            d += [row[1] doubleValue];
            u += [row[2] doubleValue];
        }
        for (NSArray *row in rows) {
            double x = [row[1] doubleValue], y = [row[2] doubleValue];
            NSArray *cells = @[ row[0], amount(x), amount(y), amount(x + y),
                [NSString stringWithFormat:@"%.1f%%", 100 * (x + y) / MAX(1, d + u)] ];
            if (perApp) {
                NSString *before = baseline[row[0]];
                cells = [cells arrayByAddingObject:before ? usageChange(x + y, before.doubleValue) : @"无记录"];
            }
            [data addObject:cells];
        }
        self.summary.stringValue =
            [NSString stringWithFormat:@"总计 %@     ↓ %@     ↑ %@", amount(d + u), amount(d), amount(u)];
        NSString *trend = [NSString stringWithFormat:
            @"SELECT %@,sum(down),sum(up) FROM %@ AND day BETWEEN ? AND ? GROUP BY 1 ORDER BY 1 DESC LIMIT 60",
            bucket, source];
        NSArray *samples = query(trend, args);
        // 按本地日期标签排列，保留没有数据的小时或日期。夏令时重复小时合并在同一格。
        NSDateFormatter *axis = [NSDateFormatter new];
        axis.locale = [NSLocale localeWithLocaleIdentifier:@"en_US_POSIX"];
        axis.timeZone = [NSTimeZone timeZoneForSecondsFromGMT:0];
        axis.dateFormat = hourly ? @"yyyy-MM-dd HH:mm" : @"yyyy-MM-dd";
        double step = hourly ? 3600 : 86400;
        NSMutableDictionary *values = [NSMutableDictionary dictionary];
        for (NSArray *row in samples)
            values[row[0]] = @[ row[1], row[2] ];
        NSDate *first = samples.count ? [axis dateFromString:samples.lastObject[0]] : nil;
        NSDate *last = samples.count ? [axis dateFromString:samples.firstObject[0]] : nil;
        NSInteger missing = 0;
        NSString *begin = nil;
        for (NSDate *t = last; first && t && [t compare:first] != NSOrderedAscending && points.count < 60;
             t = [t dateByAddingTimeInterval:-step]) {
            begin = [axis stringFromDate:t];
            if (!values[begin])
                missing++;
            [points insertObject:values[begin] ?: @[ @(-1), @(-1) ] atIndex:0];
        }
        self.plot.summary = hourly ? @"↓ 每小时下载\n↑ 每小时上传" : @"↓ 每日下载\n↑ 每日上传";
        self.plot.caption = begin ? [NSString stringWithFormat:@"曲线 %@ 至 %@ · %ld 个%@无记录 · 表格及导出覆盖所选范围",
            begin, samples.firstObject[0], (long)missing, hourly ? @"小时" : @"日期"]
            : hourly ? @"旧版汇总不含小时明细" : @"所选范围没有样本";
        if (dates && rows.count) {
            NSString *from = day(dates[0]), *to = day(dates[1]);
            NSString *compare = [NSString stringWithFormat:
                @"SELECT sum(down),sum(up),count(DISTINCT day) FROM %@ AND day BETWEEN ? AND ?", source];
            NSArray *prior = query(compare, @[ selected, selected, from, to ]).firstObject;
            NSString *span = [from isEqual:to] ? from : [NSString stringWithFormat:@"%@ 至 %@", from, to];
            NSString *period = mode == ComparePrevious ? @"前一时段" : mode == CompareWeek ? @"往前一周" : @"往前一月";
            NSString *prefix = [NSString stringWithFormat:@"%@  %@  ·  ", period, span];
            if ([prior[2] integerValue] > 0) {
                double down = [prior[0] doubleValue], up = [prior[1] doubleValue];
                self.comparisonText.stringValue = [prefix stringByAppendingFormat:@"%@  ·  %@",
                    amount(down + up), usageChange(d + u, down + up)];
                self.comparisonText.toolTip = [NSString stringWithFormat:@"%@\n对比期有记录 %@ 天，下载 %@，上传 %@。按已保存用量比较，今日可能尚未结束。",
                    self.comparisonText.stringValue, prior[2], amount(down), amount(up)];
            } else {
                self.comparisonText.stringValue = [prefix stringByAppendingString:@"无记录"];
            }
        }
    } else if (k == 5) {
        self.headers = @[ @"时间", @"探测状态", @"延迟 ms", @"丢包率 %", @"方式" ];
        NSArray *rows = query(@"SELECT at,state,ms,loss FROM probes WHERE at BETWEEN ? AND ?||' 23:59:59' "
                              @"ORDER BY at DESC,rowid DESC LIMIT 1000", @[ left, right ]);
        for (NSArray *row in rows) {
            double ms = [row[2] doubleValue], loss = [row[3] doubleValue];
            [data addObject:@[ row[0], row[1], ms < 0 ? @"—" : [NSString stringWithFormat:@"%.1f", ms],
                               [NSString stringWithFormat:@"%.1f", loss], @"Ping" ]];
            if (points.count < 60)
                [points insertObject:@[ @(ms), @(loss) ] atIndex:0];
        }
        self.summary.stringValue = @"最近 1000 条 · 丢包率按最多 60 次探测计算，含解析失败";
        self.plot.summary = @"延迟 ms\n丢包率 %";
        self.plot.caption = @"最近 60 次探测 · 两条曲线共用数值刻度，未响应时延迟留空";
    } else if (k == 6 || k == 7) {
        BOOL grouped = k == 6;
        self.headers = grouped ? @[ @"节点", @"平均下载 Mbps", @"平均耗时 秒", @"成功率", @"次数", @"下载量" ]
                               : @[ @"时间", @"节点", @"下载 Mbps", @"耗时 秒", @"结果", @"下载量" ];
        NSString *sort = @[ @"2 DESC", @"3 ASC", @"4 DESC" ][self.order.indexOfSelectedItem];
        NSString *sql = grouped ? [NSString stringWithFormat:
            @"SELECT node,avg(CASE WHEN reason='' THEN speed END),avg(CASE WHEN reason='' THEN seconds END),"
             "100.0*avg(reason=''),count(*),sum(bytes) FROM fileRuns WHERE substr(at,1,10) BETWEEN ? AND ? "
             "GROUP BY node ORDER BY %@ NULLS LAST,node", sort]
            : @"SELECT at,node,speed,seconds,reason,bytes FROM fileRuns WHERE substr(at,1,10) BETWEEN ? AND ? ORDER BY at DESC,recent DESC,seq DESC";
        NSMutableArray *raw = [NSMutableArray arrayWithObject:[[self.headers subarrayWithRange:NSMakeRange(0,5)]
            arrayByAddingObject:@"已知下载量（字节）"]];
        for (NSArray *row in query(sql, @[ left, right ])) {
            NSString *(^fmt)(NSString *) = ^NSString *(NSString *v) {
                return v.length ? [NSString stringWithFormat:@"%.2f", v.doubleValue] : @"—";
            };
            if (grouped)
                [data addObject:@[ row[0], fmt(row[1]), fmt(row[2]), [fmt(row[3]) stringByAppendingString:@"%"], row[4] ]];
            else
                [data addObject:@[ row[0], row[1], [row[4] length] ? @"—" : fmt(row[2]), fmt(row[3]),
                                   [row[4] length] ? row[4] : @"成功" ]];
            NSArray *cells = data.lastObject;
            [raw addObject:[cells arrayByAddingObject:row[5]]];
            data[data.count - 1] = [cells arrayByAddingObject:[row[5] length] ? amount([row[5] doubleValue]) : @"—"];

        }
        self.exportData = raw;
        self.summary.stringValue = grouped ? @"按主机汇总 · 速度和耗时只计算成功的文件测速" : @"文件测速 · 已下载的响应内容，不含协议开销";
        self.plot.summary = @"";
        self.plot.caption = @"取消的任务不计入成功率 · 旧记录没有下载量，汇总只包含已知字节";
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
    if (k == 2 || k == 3)
        self.plot.caption = k == 3 ? @"网络路径变化见下表" : @"所选范围内最近 60 个有效样本";
    BOOL files = k == 6 || k == 7;
    self.plot.hidden = k == 3 || files;
    if (self.plot.hidden) {
        [self.table.enclosingScrollView setFrameSize:NSMakeSize(774, 425)];
        if (files)
            self.summary.toolTip = self.plot.caption;
    }
    if (!files)
        self.summary.toolTip = self.summary.stringValue;
    self.plot.points = points;
    self.plot.needsDisplay = YES;
    self.table.tableColumns[5].hidden = !perApp && !files;
    self.table.tableColumns[5].width = files ? 94 : 185;
    self.table.tableColumns[0].width = perApp ? 165 : files ? 165 : 210;
    self.table.tableColumns[1].width = perApp ? 98 : files ? 150 : 190;
    self.table.tableColumns[2].width = perApp ? 98 : 106;
    self.table.tableColumns[3].width = perApp ? 98 : 106;
    self.table.tableColumns[4].width = perApp ? 68 : files ? 92 : 106;
    self.rows = data;
    for (NSUInteger i = 0; i < self.headers.count; i++)
        self.table.tableColumns[i].title = self.headers[i];
    [self.table reloadData];
}
@end
