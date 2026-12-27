mod apps;
mod identity;
mod net;
fn probe() -> std::io::Result<()> {
    let a = net::snapshot()?;
    std::thread::sleep(std::time::Duration::from_secs(1));
    let b = net::snapshot()?;
    println!(
        "网卡 {:?}，一秒流量 {:?}",
        b.keys(),
        net::delta(&a, &b, "").map(|v| net::amount(v as f64))
    );
    Ok(())
}
use objc2::{
    class, define_class, msg_send,
    rc::{Retained, autoreleasepool},
    runtime::{AnyObject, Bool, NSObject},
    sel,
};
use objc2_foundation::NSString;
use std::{cell::RefCell, ffi::CStr, time::SystemTime};
#[link(name = "AppKit", kind = "framework")]
unsafe extern "C" {
    static NSRunLoopCommonModes: *const NSString;
}
type Obj = *mut AnyObject;
#[derive(Default)]
struct Monitor {
    item: Obj,
    prev: net::Map,
    last: Option<SystemTime>,
    selected: String,
    total: [u64; 2],
    history: Vec<[f64; 2]>,
    bits: bool,
    apps: apps::Apps,
}
thread_local! {static STATE:RefCell<Monitor>=RefCell::default();}
unsafe extern "C" {
    fn setupUI(item: Obj);
    fn attachPlot(row: Obj);
    fn showPanel(tag: i32);
    fn options() -> i32;
    fn consumeClear() -> bool;
    fn chooseInterface(names: &NSString) -> *const libc::c_char;
    fn refreshUI(
        item: Obj,
        title: &NSString,
        data: *const f64,
        count: i32,
        rows: &NSString,
        down: u64,
        up: u64,
    );
    fn clearSamples();
    fn recordNetwork(rows: &NSString, automatic: bool);
    fn recordApps(rows: &NSString, seconds: f64);
    fn checkUI(item: Obj);
    fn runBenchmark(seconds: i32, extra: i32) -> i32;
}
fn speed(n: f64, bits: bool) -> String {
    if bits {
        format!("{:.2} Mbps", n * 8e-6)
    } else {
        format!("{}/s", net::amount(n))
    }
}
impl Monitor {
    fn tick(&mut self) {
        if unsafe { consumeClear() } {
            self.reset();
            self.apps = apps::Apps::default();
            unsafe {
                clearSamples();
            }
        }
        let flags = unsafe { options() };
        self.bits = flags & 1 != 0;
        if flags & 2 == 0 {
            self.apps.sample(self.bits);
        } else {
            self.apps = apps::Apps::default();
            self.apps.rows = "统计已暂停".into();
        }
        let now = SystemTime::now();
        let title = if let Ok(map) = net::snapshot() {
            let names = map
                .keys()
                .map(String::as_str)
                .collect::<Vec<_>>()
                .join("\n");
            // 在当前自动释放池内读取 AppKit 返回的 UTF-8 字符串。
            let selected = unsafe { CStr::from_ptr(chooseInterface(&NSString::from_str(&names))) }
                .to_string_lossy();
            if selected != self.selected {
                self.selected = selected.into_owned();
                self.reset();
            }
            let dt = self
                .last
                .replace(now)
                .and_then(|t| now.duration_since(t).ok())
                .map_or(0., |d| d.as_secs_f64());
            let (diff, rates) = net::sample(&self.prev, &map, &self.selected, dt);
            let rates = if flags & 4 == 0 {
                rates
            } else {
                self.last = None;
                None
            };
            if rates.is_some() || diff != [0, 0] {
                let rows = net::changes(&self.prev, &map, &self.selected)
                    .map(|(name, [d, u])| format!("{name}\t{d}\t{u}"))
                    .collect::<Vec<_>>()
                    .join("\n");
                unsafe {
                    recordNetwork(&NSString::from_str(&rows), self.selected.is_empty());
                }
            }
            self.prev = map;
            for (total, d) in self.total.iter_mut().zip(diff) {
                *total += d
            }
            self.history.push(rates.unwrap_or([-1.; 2]));
            if self.selected.is_empty() && !self.prev.keys().any(|n| n.starts_with("en")) {
                "暂无可用网卡".into()
            } else if !self.selected.is_empty() && !self.prev.contains_key(&self.selected) {
                format!("{} 离线", self.selected)
            } else if flags & 4 != 0 {
                "网络路径不可用".into()
            } else if let Some(rates) = rates {
                format!(
                    "↓ {}\n↑ {}",
                    speed(rates[0], self.bits),
                    speed(rates[1], self.bits)
                )
            } else {
                "建立采样基线".into()
            }
        } else {
            self.last = None;
            self.history.push([-1.; 2]);
            "网络采样失败".into()
        };
        if self.history.len() > 60 {
            self.history.remove(0);
        }
        unsafe {
            refreshUI(
                self.item,
                &NSString::from_str(&title),
                self.history.as_ptr().cast(),
                self.history.len() as i32,
                &NSString::from_str(&self.apps.rows),
                self.total[0],
                self.total[1],
            );
        }
    }
    fn reset(&mut self) {
        self.total = [0; 2];
        self.history.clear();
        self.last = None;
        self.prev.clear();
    }
}
// 系统符号随菜单的深浅色和选中状态自动调整。
fn symbol(name: &str) -> Obj {
    let nil: Obj = std::ptr::null_mut();
    unsafe {
        msg_send![class!(NSImage),imageWithSystemSymbolName:&*NSString::from_str(name), accessibilityDescription:nil]
    }
}
fn row(menu: Obj, target: &Handler, title: &str, tag: isize) -> Obj {
    unsafe {
        let item: Obj = msg_send![menu,addItemWithTitle:&*NSString::from_str(title), action:sel!(choose:), keyEquivalent:&*NSString::from_str("")];
        let _: () = msg_send![item,setTarget:target];
        let _: () = msg_send![item,setTag:tag];
        let _: () = msg_send![item,setEnabled:Bool::new(tag!=0)];
        let icon = match tag {
            17 => "macwindow",
            9 => "gearshape",
            8 => "power",
            _ => return item,
        };
        let _: () = msg_send![item,setImage:symbol(icon)];
        item
    }
}
fn line(menu: Obj) {
    unsafe {
        let sep: Obj = msg_send![class!(NSMenuItem), separatorItem];
        let _: () = msg_send![menu,addItem:sep];
    }
}
define_class!(
 #[unsafe(super(NSObject))]
 struct Handler;
 impl Handler{
 #[unsafe(method(tick:))]
 fn tick(&self,_timer:Obj){STATE.with_borrow_mut(Monitor::tick)}
 #[unsafe(method(menuNeedsUpdate:))]
 fn update(&self,menu:Obj){
 STATE.with_borrow(|s|unsafe{
 let _:()=msg_send![menu,removeAllItems];
 let add=|title:&str,tag|row(menu,self,title,tag);
 attachPlot(add("",0));
 let [d,u]=s.total.map(|x|net::amount(x as f64));
 add(&format!("累计    ↓ {d}      ↑ {u}"),0);
 line(menu);
 add("打开流光…",17);
 add("设置…",9);
 line(menu);
 add("退出流光",8);
 });
 }
 #[unsafe(method(choose:))]
 fn choose(&self,item:Obj){
 unsafe{
 let tag:isize=msg_send![item,tag];
 match tag{
 17|9=>showPanel(tag as i32),
 8=>{let app:Obj=msg_send![class!(NSApplication),sharedApplication];let _:()=msg_send![app,terminate:self];}
 _=>{}
 }
 }
 }
 }
);
fn main() {
    if std::env::args().any(|a| a == "--probe") {
        probe().unwrap();
        return;
    }
    // 所有 AppKit 对象仅在主线程使用，菜单和处理器保留到事件循环结束。
    autoreleasepool(|_| unsafe {
        let app: Obj = msg_send![class!(NSApplication), sharedApplication];
        let _: Bool = msg_send![app,setActivationPolicy:1isize];
        let bar: Obj = msg_send![class!(NSStatusBar), systemStatusBar];
        let item: Retained<AnyObject> = msg_send![bar,statusItemWithLength:-1.0f64];
        let handler: Retained<Handler> = msg_send![Handler::class(), new];
        let menu: Retained<AnyObject> = msg_send![class!(NSMenu), new];
        let _: () = msg_send![&*menu,setAutoenablesItems:Bool::NO];
        let _: () = msg_send![&*menu,setDelegate:&*handler];
        let _: () = msg_send![&*item,setMenu:&*menu];
        STATE.with_borrow_mut(|s| {
            s.item = Retained::as_ptr(&item) as Obj;
            setupUI(s.item);
            s.tick()
        });
        let nil: Obj = std::ptr::null_mut();
        let timer: Obj = msg_send![class!(NSTimer),timerWithTimeInterval:1.0f64, target:&*handler, selector:sel!(tick:), userInfo:nil, repeats:Bool::YES];
        let run: Obj = msg_send![class!(NSRunLoop), mainRunLoop];
        let _: () = msg_send![run,addTimer:timer, forMode:NSRunLoopCommonModes];
        if std::env::args().any(|a| a == "--check") {
            if let Some(n) = std::env::args()
                .skip_while(|arg| arg != "--benchmark")
                .nth(1)
            {
                let extra = std::env::args()
                    .skip_while(|arg| arg != "--background-seconds")
                    .nth(1)
                    .map_or(0, |s| s.parse().expect("请输入后台测试秒数"));
                std::process::exit(runBenchmark(
                    n.parse().expect("请输入每种状态的测试秒数"),
                    extra,
                ));
            }
            let _: () = msg_send![&*handler,menuNeedsUpdate:&*menu];
            let until: Obj = msg_send![class!(NSDate),dateWithTimeIntervalSinceNow:2.3f64];
            let _: () = msg_send![run,runUntilDate:until];
            STATE.with_borrow(|s| {
                checkUI(s.item);
                assert!(s.history.len() >= 3);
                println!("采样进程数 {}", s.apps.prev_count());
            });
            let count: isize = msg_send![&*menu, numberOfItems];
            assert_eq!(count, 7);
            let quit: Obj = msg_send![&*menu,itemAtIndex:count-1];
            let image: Obj = msg_send![quit, image];
            assert!(!image.is_null());
            println!("菜单和定时采样正常");
            return;
        }
        if std::env::args().any(|a| a == "--open") {
            showPanel(17);
        }
        let _: () = msg_send![app, run];
    });
}
use objc2::ClassType;
