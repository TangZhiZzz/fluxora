#import <arpa/inet.h>
#import <Network/Network.h>
#import <CoreWLAN/CoreWLAN.h>
#import <SystemConfiguration/SystemConfiguration.h>

static NSString *localInfo(void) {
    NSDictionary *ip = CFBridgingRelease(SCDynamicStoreCopyValue(NULL, CFSTR("State:/Network/Global/IPv4")));
    NSDictionary *dns = CFBridgingRelease(SCDynamicStoreCopyValue(NULL, CFSTR("State:/Network/Global/DNS")));
    NSDictionary *ip6 = CFBridgingRelease(SCDynamicStoreCopyValue(NULL, CFSTR("State:/Network/Global/IPv6")));
    NSString *iface = ip[@"PrimaryInterface"] ?: ip6[@"PrimaryInterface"] ?: @"—";
    NSString *v6 = ip6[@"PrimaryInterface"] ?: iface;
    NSString *key6 = [NSString stringWithFormat:@"State:/Network/Interface/%@/IPv6", v6];
    NSDictionary *addresses6 = CFBridgingRelease(SCDynamicStoreCopyValue(NULL, (__bridge CFStringRef)key6));
    NSString *key = [NSString stringWithFormat:@"State:/Network/Interface/%@/IPv4", iface];
    NSDictionary *addresses = CFBridgingRelease(SCDynamicStoreCopyValue(NULL, (__bridge CFStringRef)key));
    CWInterface *wifi = CWWiFiClient.sharedWiFiClient.interface;
    NSInteger signal = wifi.rssiValue;
    NSString *radio = signal ? [NSString stringWithFormat:@"%@  ·  %ld dBm  ·  %.0f Mbps", wifi.interfaceName,
                                                          (long)signal, wifi.transmitRate]
                             : @"无可用信号数据";
    return [NSString
        stringWithFormat:@"主接口    %@     本机 IPv4    %@\n网关       %@\nDNS        %@\nWi-Fi      %@\nIPv6 (%@)    %@",
                         iface, [addresses[@"Addresses"] componentsJoinedByString:@", "] ?: @"—",
                         ip[@"Router"] ?: @"—",
                         [dns[@"ServerAddresses"] componentsJoinedByString:@", "] ?: @"—", radio, v6,
                         [addresses6[@"Addresses"] componentsJoinedByString:@", "] ?: @"—"];
}
// 参数逐个传递，外部命令在后台执行并限制运行时间。
static void runTool(NSString *file, NSArray *args, int seconds, void (^done)(NSString *, BOOL)) {
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        NSTask *task = [NSTask new];
        task.executableURL = [NSURL fileURLWithPath:file];
        task.arguments = args;
        NSPipe *out = [NSPipe pipe];
        task.standardOutput = out;
        task.standardError = out;
        NSError *error = nil;
        NSString *text = nil;
        BOOL ok = NO;
        if ([task launchAndReturnError:&error]) {
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, seconds * NSEC_PER_SEC),
                           dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
                               if (task.running)
                                   [task terminate];
                           });
            NSData *data = [out.fileHandleForReading readDataToEndOfFile];
            [task waitUntilExit];
            text = [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
            ok = task.terminationStatus == 0;
            if (task.terminationReason == NSTaskTerminationReasonUncaughtSignal &&
                task.terminationStatus == SIGTERM)
                text = [@"请求超时\n" stringByAppendingString:text ?: @""];
        }
        NSString *value = text.length ? text : error.localizedDescription ?: @"请求超时或无结果";
        dispatch_async(dispatch_get_main_queue(), ^{
            done(value, ok);
        });
    });
}
static BOOL ipv6(NSString *name) {
    struct in6_addr addr;
    return name.length && inet_pton(AF_INET6, name.UTF8String, &addr) == 1;
}
static BOOL validHost(NSString *name) {
    if (ipv6(name))
        return YES;
    NSCharacterSet *bad = [[NSCharacterSet
        characterSetWithCharactersInString:
            @"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-"] invertedSet];
    return name.length > 0 && name.length <= 253 &&
           [name rangeOfCharacterFromSet:bad].location == NSNotFound && ![name hasPrefix:@"-"] &&
           ![name hasPrefix:@"."];
}
static NSString *probeStatus(NSString *output, double ms) {
    if (ms >= 0)
        return @"响应";
    for (NSString *pattern in @[ @"unknown host", @"cannot resolve", @"nodename nor servname",
                                 @"name or service not known", @"getaddrinfo" ])
        if ([output localizedCaseInsensitiveContainsString:pattern])
            return @"解析失败";
    if ([output containsString:@"100.0% packet loss"] || [output containsString:@"100% packet loss"] ||
        [output localizedCaseInsensitiveContainsString:@"timeout"] || [output containsString:@"请求超时"])
        return @"Ping 超时";
    return @"探测失败";
}
static double pingTime(NSString *s) {
    NSRange loc = [s rangeOfString:@"time="];
    if (loc.location == NSNotFound)
        loc = [s rangeOfString:@"time<"];
    if (loc.location == NSNotFound)
        return -1;
    double ms;
    NSScanner *scanner = [NSScanner scannerWithString:[s substringFromIndex:NSMaxRange(loc)]];
    return [scanner scanDouble:&ms] && isfinite(ms) && ms >= 0 ? ms : -1;
}
@interface FluxoraTools : NSObject
@property NSWindow *panel;
@property NSPopUpButton *mode;
@property NSTextField *host, *stats, *summary, *info;
@property NSButton *run, *monitor;
@property NSTextView *output;
@property NSMutableArray *samples;
@property BOOL pending, reading, offline;
@property NSString *target;
@property nw_path_monitor_t path;
@end
static FluxoraTools *tools;
@implementation FluxoraTools
- (instancetype)init {
    if (!(self = [super init]))
        return nil;
    self.panel = window(@"网络详情与工具箱", 660, 548);
    NSView *v = self.panel.contentView;
    self.summary = label(v, NSMakeRect(20, 498, 490, 28), @"等待系统路径…", 17);
    button(v, @"刷新详情", 507, 498, 130, self, @selector(details:));
    self.info = label(v, NSMakeRect(21, 396, 620, 95), @"读取中…", 13);
    self.info.maximumNumberOfLines = 5;
    self.info.selectable = YES;
    self.stats = label(v, NSMakeRect(20, 357, 620, 28), @"持续监控默认关闭 · 每 5 秒采样一次", 13);
    self.host = [[NSTextField alloc] initWithFrame:NSMakeRect(22, 316, 285, 27)];
    self.host.placeholderString = @"域名、IPv4 或 IPv6";
    self.host.stringValue = [prefs() stringForKey:@"host"] ?: @"1.1.1.1";
    [v addSubview:self.host];
    self.mode = popup(v, @[ @"Ping 测试", @"DNS 查询", @"路由追踪", @"公网 IP · ipify", @"连接诊断" ], 312,
                      315, 165, self, @selector(modeChanged:));
    self.run = button(v, @"运行", 482, 314, 157, self, @selector(execute:));
    self.monitor = button(v, @"开始持续 Ping", 16, 273, 152, self, @selector(toggle:));
    label(v, NSMakeRect(177, 276, 465, 21), @"持续监控使用启动时的目标，关闭窗口后继续运行。", 12).textColor =
        NSColor.secondaryLabelColor;
    NSScrollView *scroll = [[NSScrollView alloc] initWithFrame:NSMakeRect(20, 20, 620, 242)];
    scroll.hasVerticalScroller = YES;
    self.output = [[NSTextView alloc] initWithFrame:scroll.bounds];
    self.output.editable = NO;
    self.output.textContainerInset = NSMakeSize(10, 10);
    self.output.font = [NSFont monospacedSystemFontOfSize:12 weight:0];
    self.output.string = @"选择工具后点击运行。公网 IP 查询会访问 "
                         @"api.ipify.org。\n连接诊断会对填写的目标执行 DNS 查询和 Ping。";
    scroll.documentView = self.output;
    [v addSubview:scroll];
    self.samples = [NSMutableArray array];
    if (!checking) {
        self.path = nw_path_monitor_create();
        nw_path_monitor_set_queue(self.path, dispatch_get_main_queue());
        __block NSInteger last = -1;
        __block NSDate *lost = nil;
        nw_path_monitor_set_update_handler(self.path, ^(nw_path_t path) {
            BOOL up = nw_path_get_status(path) == nw_path_status_satisfied;
            self.offline = !up;
            if (last != -1 && last != up) {
                if (!up)
                    lost = NSDate.date;
                NSString *status = up && lost ? [NSString stringWithFormat:@"恢复 · 断开 %.0f 秒", -lost.timeIntervalSinceNow]
                                               : up ? @"网络恢复" : @"网络断开";
                event(@"链路", status, -1, -1);
                if ([prefs() boolForKey:@"linkAlert"])
                    warnUser(up ? @"网络已恢复" : @"网络已断开");
            }
            last = up;
            self.summary.stringValue = up ? @"●  网络路径可用" : @"○  网络路径不可用";
            if (pageVisible(4))
                [self details:nil];
        });
        nw_path_monitor_start(self.path);
        if ([prefs() boolForKey:@"probing"] && validHost(self.host.stringValue))
            [self toggle:nil];
    }
    return self;
}
- (void)details:(id)sender {
    if (self.reading)
        return;
    self.reading = YES;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        NSString *s = localInfo();
        dispatch_async(dispatch_get_main_queue(), ^{
            self.info.stringValue = s;
            self.info.toolTip = s;
            self.reading = NO;
        });
    });
}
- (void)modeChanged:(id)sender {
    self.host.enabled = self.mode.indexOfSelectedItem != 3;
}
- (void)toggle:(id)sender {
    if (!self.target && !validHost(self.host.stringValue)) {
        self.output.string = @"请填写域名、IPv4 或 IPv6 地址。";
        return;
    }
    self.target = self.target ? nil : self.host.stringValue;
    if (self.target)
        [prefs() setObject:self.target forKey:@"host"];
    [prefs() setBool:self.target != nil forKey:@"probing"];
    [self.samples removeAllObjects];
    latencyText = @"";
    self.monitor.title = self.target ? @"停止持续 Ping" : @"开始持续 Ping";
    self.stats.stringValue = self.target ? @"等待采样…" : @"持续监控已关闭";
    [self probe];
}
- (void)probe {
    if (!self.target || self.pending)
        return;
    self.pending = YES;
    NSString *host = self.target;
    NSArray *args = ipv6(host) ? @[ @"-n", @"-c", @"1", host ] : @[ @"-n", @"-c", @"1", @"-W", @"1500", host ];
    runTool(ipv6(host) ? @"/sbin/ping6" : @"/sbin/ping", args, 4, ^(NSString *s, BOOL ok) {
        self.pending = NO;
        if (host != self.target)
            return;
        double ms = ok ? pingTime(s) : -1;
        [self.samples addObject:@(ms)];
        if (self.samples.count > 60)
            [self.samples removeObjectAtIndex:0];
        int missing = 0, pairs = 0;
        double prev = -1, jitter = 0;
        for (NSNumber *number in self.samples) {
            double v = number.doubleValue;
            if (v < 0)
                missing++;
            else if (prev >= 0) {
                jitter += fabs(v - prev);
                pairs++;
            }
            prev = v;
        }
        NSString *result = probeStatus(s, ms);
        event(@"探测", result, ms, 100. * missing / self.samples.count);
        latencyText = ms < 0 ? result : [NSString stringWithFormat:@"%.1f ms", ms];
        self.stats.stringValue =
            [NSString stringWithFormat:@"%@   ·   %@   ·   丢包 %.1f%%   ·   抖动 %@   ·   %lu 次", host,
                                       latencyText, 100. * missing / self.samples.count,
                                       pairs ? [NSString stringWithFormat:@"%.1f ms", jitter / pairs] : @"—",
                                       (unsigned long)self.samples.count];
        self.stats.toolTip = self.stats.stringValue;
    });
}
- (void)execute:(id)sender {
    NSInteger i = self.mode.indexOfSelectedItem;
    NSString *h = self.host.stringValue;
    if (i != 3 && !validHost(h)) {
        self.output.string = @"请填写域名、IPv4 或 IPv6 地址，不含协议或路径。";
        return;
    }
    self.run.enabled = NO;
    self.output.string = @"执行中…";
    void (^done)(NSString *, BOOL) = ^(NSString *s, BOOL ok) {
        self.run.enabled = YES;
        self.output.string = s;
    };
    NSString *pingTool = ipv6(h) ? @"/sbin/ping6" : @"/sbin/ping";
    NSArray *ping = ipv6(h) ? @[ @"-n", @"-c", @"4", h ] : @[ @"-n", @"-c", @"4", @"-W", @"1500", h ];
    NSArray *dns = ipv6(h) ? @[ @"+time=3", @"+tries=1", @"+short", @"-x", h ] : @[ @"+time=3", @"+tries=1", @"+short", h ];
    switch (i) {
    case 0:
        runTool(pingTool, ping, 10, done);
        break;
    case 1:
        runTool(@"/usr/bin/dig", dns, 6, done);
        break;
    case 2:
        runTool(ipv6(h) ? @"/usr/sbin/traceroute6" : @"/usr/sbin/traceroute", @[ @"-n", @"-m", @"20", @"-w", @"1", @"-q", @"1", h ], 25, done);
        break;
    case 3:
        runTool(@"/usr/bin/curl", @[ @"-q", @"-fsS", @"--max-time", @"7", @"https://api.ipify.org" ], 9,
                done);
        break;
    case 4:
        runTool(@"/usr/bin/dig", dns, 6, ^(NSString *s, BOOL ok) {
            runTool(pingTool, ping, 10, ^(NSString *p, BOOL success) {
                done([NSString stringWithFormat:@"%@\nDNS 查询\n%@\nPing %@\n%@", self.summary.stringValue, s,
                                                success ? @"可达" : @"未收到响应，目标可能禁用 ICMP", p],
                     success);
            });
        });
        break;
    }
}
@end
