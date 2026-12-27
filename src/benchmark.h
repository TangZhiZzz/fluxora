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
void runBenchmark(int seconds) {
    if (!benchmarking || !db || dbError || seconds < 3 || seconds > 28800)
        abort();
    printf("page,elapsed_s,cpu_percent,rss_mib,interrupt_wakeups,db_pages_written,max_tick_s\n");
    for (int page = -1; page < 2; page++) {
        if (page >= 0) {
            dashboard.tabs.selectedSegment = page;
            [dashboard select:nil];
            [dashboard.window orderBack:nil];
        }
        NSString *name = (@[ @"menu", @"overview", @"apps" ])[page + 1];
        int writes = 0, high = 0;
        sqlite3_db_status(db, SQLITE_DBSTATUS_CACHE_WRITE, &writes, &high, 1);
        struct rusage_info_v2 base = usageSnapshot();
        NSTimeInterval start = NSProcessInfo.processInfo.systemUptime;
        maxTick = 0;
        double elapsed = 0;
        while (elapsed < seconds) {
            @autoreleasepool {
                [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:MIN(60, seconds - elapsed)]];
                struct rusage_info_v2 now = usageSnapshot();
                elapsed = NSProcessInfo.processInfo.systemUptime - start;
                sqlite3_db_status(db, SQLITE_DBSTATUS_CACHE_WRITE, &writes, &high, 0);
                printf("%s,%.2f,%.2f,%.2f,%llu,%d,%.3f\n", name.UTF8String, elapsed,
                       100 * (cpuSeconds(now) - cpuSeconds(base)) / elapsed, now.ri_resident_size / 1048576.,
                       (unsigned long long)(now.ri_interrupt_wkups - base.ri_interrupt_wkups), writes, maxTick);
                fflush(stdout);
            }
        }
    }
    if (dbError || ![query(@"PRAGMA quick_check", @[]).firstObject[0] isEqual:@"ok"])
        abort();
    sqlite3_close(db);
    db = NULL;
    [NSFileManager.defaultManager removeItemAtPath:dbPath error:nil];
}
