// 备份只包含固定字段的数据，不导入外部 SQL、表结构或设置。
static NSArray *historyTables(void) {
    return @[ @"daily", @"hourly", @"events", @"tests", @"probes", @"downloads" ];
}
static NSUInteger historyWidth(NSString *table) {
    if ([table isEqual:@"downloads"])
        return 6;
    return [table isEqual:@"daily"] || [table isEqual:@"probes"] ? 4 : 5;
}
static NSData *historyBackup(void) {
    NSMutableDictionary *snapshot = [@{ @"format": @"Fluxora-2" } mutableCopy];
    for (NSString *table in historyTables())
        snapshot[table] = query([@"SELECT * FROM " stringByAppendingString:table], @[]);
    return dbError ? nil : [NSPropertyListSerialization dataWithPropertyList:snapshot
        format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
}
static BOOL restoreHistory(NSData *data) {
    if (!data.length || !db || dbError)
        return NO;
    id snapshot = [NSPropertyListSerialization propertyListWithData:data options:0 format:nil error:nil];
    if (![snapshot isKindOfClass:NSDictionary.class])
        return NO;
    if ([snapshot[@"format"] isEqual:@"Fluxora-1"]) {
        NSMutableDictionary *converted = [snapshot mutableCopy];
        converted[@"downloads"] = @[];
        snapshot = converted;
    } else if (![snapshot[@"format"] isEqual:@"Fluxora-2"])
        return NO;
    for (NSString *table in historyTables()) {
        if (![snapshot[table] isKindOfClass:NSArray.class])
            return NO;
        for (id row in snapshot[table]) {
            if (![row isKindOfClass:NSArray.class] || [row count] != historyWidth(table))
                return NO;
            for (id value in row)
                if (![value isKindOfClass:NSString.class] || [value length] > 4096)
                    return NO;
            if ([table isEqual:@"daily"] || [table isEqual:@"hourly"]) {
                for (NSUInteger i = [row count] - 2; i < [row count]; i++)
                    if ([row[i] longLongValue] < 0 || ![row[i] isEqual:@([row[i] longLongValue]).stringValue])
                        return NO;
            }
        }
    }
    if (sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) != SQLITE_OK)
        return NO;
    for (NSString *table in historyTables()) {
        query([@"DELETE FROM " stringByAppendingString:table], @[]);
        NSString *sql = [NSString stringWithFormat:@"INSERT INTO %@ VALUES(%@)", table,
                         @[ @"?,?,?,?", @"?,?,?,?,?", @"?,?,?,?,?,?" ][historyWidth(table) - 4]];
        for (NSArray *row in snapshot[table]) {
            query(sql, row);
            if (dbError)
                break;
        }
        if (dbError)
            break;
    }
    if (!dbError)
        query(@"COMMIT", @[]);
    if (!dbError)
        return YES;
    dbError = nil;
    query(@"ROLLBACK", @[]);
    return NO;
}
static NSString *cutoff(NSInteger days) {
    return day([NSCalendar.currentCalendar dateByAddingUnit:NSCalendarUnitDay value:1-days toDate:NSDate.date options:0]);
}
static NSInteger pruneHistory(NSInteger days, BOOL preview) {
    if (days <= 0 || !db || dbError)
        return 0;
    NSInteger count = 0;
    if (!preview && sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL) != SQLITE_OK)
        return 0;
    for (NSString *table in historyTables()) {
        NSString *column = [table isEqual:@"daily"] || [table isEqual:@"hourly"] ? @"day" : @"substr(at,1,10)";
        NSString *sql = [NSString stringWithFormat:@"%@ FROM %@ WHERE %@ < ?",
            preview ? @"SELECT count(*)" : @"DELETE", table, column];
        NSArray *rows = query(sql, @[ cutoff(days) ]);
        if (dbError)
            break;
        count += preview ? [rows.firstObject[0] integerValue] : sqlite3_changes(db);
    }
    if (!preview)
        query(dbError ? @"ROLLBACK" : @"COMMIT", @[]);
    return count;
}
static NSString *cycleStart(NSDate *date, NSInteger start) {
    NSCalendar *cal = [NSCalendar calendarWithIdentifier:NSCalendarIdentifierGregorian];
    NSDateComponents *parts = [cal components:NSCalendarUnitYear | NSCalendarUnitMonth | NSCalendarUnitDay fromDate:date];
    if (parts.day < start)
        parts.month--;
    parts.day = start;
    return day([cal dateFromComponents:parts]);
}
static BOOL quietNow(void) {
    NSInteger hour = [NSCalendar.currentCalendar component:NSCalendarUnitHour fromDate:NSDate.date];
    return [prefs() boolForKey:@"quiet"] && (hour >= 22 || hour < 8);
}
static NSString *quotaStatus(BOOL notify) {
    NSInteger limit = [@[ @0, @10, @30, @50, @100, @200, @500, @1000 ][MAX(0, MIN(7, [prefs() integerForKey:@"quota"]))] integerValue];
    if (!limit)
        return @"未启用月度额度";
    NSInteger percent = 80 + 10 * MAX(0, MIN(2, [prefs() integerForKey:@"quotaPercent"]));
    NSString *start = cycleStart(NSDate.date, MAX(1, MIN(28, [prefs() integerForKey:@"cycle"] + 1)));
    NSArray *rows = query(@"SELECT sum(down+up) FROM usage WHERE day BETWEEN ? AND ?", @[ start, day(NSDate.date) ]);
    double used = [rows.firstObject[0] doubleValue];
    NSString *text = [NSString stringWithFormat:@"%@ 起已用 %@ / %ld GB", start, amount(used), (long)limit];
    NSString *key = [NSString stringWithFormat:@"%@-%ld-%ld", start, (long)limit, (long)percent];
    if (notify && !checking && !quietNow() && !dbError && used >= limit * 1e9 * percent / 100 &&
        ![[prefs() stringForKey:@"quotaWarned"] isEqual:key]) {
        warnUser(text);
        [prefs() setObject:key forKey:@"quotaWarned"];
    }
    return text;
}
