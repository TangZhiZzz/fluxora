// 独立公网检查只请求本仓库公开的发布说明，不读取本机设置中的测速地址。
#import "views.m"
int main(void) {
    @autoreleasepool {
        if (![NSProcessInfo.processInfo.arguments containsObject:@"--check"])
            return 2;
        [NSApplication sharedApplication];
        setupUI([NSStatusBar.systemStatusBar statusItemWithLength:100]);
        NSCAssert(checking && !benchmarking && !dbError, @"需要内存数据库");
        FluxoraSpeed *speed = ui.speed;
        [speed.mode selectItemAtIndex:1];
        [speed updateMode:nil];
        speed.address.stringValue = @"https://api.github.com/repos/TangZhiZzz/fluxora/releases/tags/v1.2.1";
        [speed run:nil];
        NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:14];
        while (speed.task && deadline.timeIntervalSinceNow > 0)
            [NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        NSArray *row = query(@"SELECT at,node,seconds,bytes,reason FROM downloads", @[]).firstObject;
        if (!row || speed.task)
            return 1;
        NSLog(@"%@ %@ · %@ 秒 · %@ 字节 · %@", row[0], row[1], row[2], row[3], [row[4] length] ? row[4] : @"完成");
        return [row[1] isEqual:@"api.github.com"] && [row[3] longLongValue] > 0 && ![row[4] length] ? 0 : 1;
    }
}
