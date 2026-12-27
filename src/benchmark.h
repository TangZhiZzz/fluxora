// 仅在 --check --benchmark 下使用，数据写入单独的临时数据库。
#import <libproc.h>
#import <mach/mach_time.h>
static struct rusage_info_v2 usageSnapshot(void) {
    struct rusage_info_v2 value = {0};
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V2, (rusage_info_t *)&value))
        abort();
    return value;
}
static double cpuSeconds(struct rusage_info_v2 value) {
    mach_timebase_info_data_t scale;
    mach_timebase_info(&scale);
    return (value.ri_user_time + value.ri_system_time) * 1e-9 * scale.numer / scale.denom;
}
static BOOL measurePage(NSInteger page, NSString *name, int duration) {
    if (page < 0) {
        [dashboard.window orderOut:nil];
    } else {
        dashboard.tabs.selectedSegment = page;
        [dashboard select:nil];
        fitWindow(dashboard.window, NSScreen.mainScreen.visibleFrame);
        [dashboard.window orderBack:nil];
        [dashboard.window display];
    }
    int writes = 0, high = 0;
    sqlite3_db_status(db, SQLITE_DBSTATUS_CACHE_WRITE, &writes, &high, 1);
    struct rusage_info_v2 base = usageSnapshot();
    NSTimeInterval start = NSProcessInfo.processInfo.systemUptime;
    maxTick = 0;
    double elapsed = 0;
    unsigned samples = benchmarkTicks;
    while (elapsed < duration) {
        @autoreleasepool {
            double next = MIN(duration, elapsed + 60);
            do {
                // 每秒释放 AppKit 的临时对象，避免把整分钟的缓存计入常驻内存。
                @autoreleasepool {
                    [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:MIN(1, next - elapsed)]];
                }
                if (dbError || (page < 0 ? dashboard.window.visible : !pageVisible((int)page))) {
                    fprintf(stderr, "测试中止：页面状态或数据库异常\n");
                    return NO;
                }
                elapsed = NSProcessInfo.processInfo.systemUptime - start;
            } while (elapsed < next);
            struct rusage_info_v2 now = usageSnapshot();
            sqlite3_db_status(db, SQLITE_DBSTATUS_CACHE_WRITE, &writes, &high, 0);
            printf("%s,%.2f,%.2f,%.2f,%llu,%d,%.3f,%u\n", name.UTF8String, elapsed,
                   100 * (cpuSeconds(now) - cpuSeconds(base)) / elapsed, now.ri_resident_size / 1048576.,
                   (unsigned long long)(now.ri_interrupt_wkups - base.ri_interrupt_wkups), writes, maxTick,
                   benchmarkTicks - samples);
            fflush(stdout);
        }
    }
    return benchmarkTicks > samples;
}
int runBenchmark(int seconds, int extra) {
    if (!benchmarking || !db || dbError || seconds < 3 || seconds > 28800 ||
        extra < 0 || extra > 28800)
        return 2;
    printf("page,elapsed_s,cpu_percent,rss_mib,interrupt_wakeups,db_pages_written,max_tick_s,samples\n");
    fflush(stdout);
    BOOL ok = measurePage(-1, @"menu", seconds) && measurePage(0, @"overview", seconds) &&
              measurePage(1, @"apps", seconds) && (!extra || measurePage(-1, @"background", extra));
    BOOL valid = !dbError && [query(@"PRAGMA quick_check", @[]).firstObject[0] isEqual:@"ok"];
    fprintf(stderr, "SQLite quick_check: %s\n", valid ? "ok" : "failed");
    sqlite3_close(db);
    db = NULL;
    [NSFileManager.defaultManager removeItemAtPath:dbPath error:nil];
    return ok && valid ? 0 : 1;
}
