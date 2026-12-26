mod apps;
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
use std::{
    cell::RefCell,
    process::Command,
    sync::mpsc::{self, Receiver},
    time::Instant,
};
#[link(name = "AppKit", kind = "framework")]
unsafe extern "C" {
    static NSRunLoopCommonModes: *const NSString;
}
type Obj = *mut AnyObject;
#[derive(Default)]
struct Monitor {
    item: Obj,
    prev: net::Map,
    last: Option<Instant>,
    selected: String,
    total: [u64; 2],
    history: Vec<[f64; 2]>,
    result: String,
    job: Option<Receiver<String>>,
    bits: bool,
    apps: apps::Apps,
}
thread_local! {static STATE:RefCell<Monitor>=RefCell::default();}
unsafe extern "C" {
    fn setupUI(item: Obj);
    fn attachPlot(row: Obj);
    fn showPanel(tag: i32);
    fn options() -> i32;
    fn toggleBits();
    fn refreshUI(item: Obj, title: &NSString, data: *const f64, count: i32, rows: &NSString);
    fn checkUI(item: Obj);
}
fn speed(n: f64, bits: bool) -> String {
    if bits {
        format!("{:.2} Mbps", n * 8e-6)
    } else {
        format!("{}/s", net::amount(n))
    }
}
fn measure() -> String {
    let Ok(out) = Command::new("/usr/bin/networkQuality")
        .args(["-c"])
        .output()
    else {
        return "无法启动测速".into();
    };
    if out.status.success() {
        let s = String::from_utf8_lossy(&out.stdout);
        let read = |key: &str| {
            s.split_once(&format!("\"{key}\""))?
                .1
                .split_once(':')?
                .1
                .split([',', '}'])
                .next()?
                .trim()
                .parse::<f64>()
                .ok()
        };
        if let (Some(d), Some(u)) = (read("dl_throughput"), read("ul_throughput")) {
            return format!("↓ {:.1}   ↑ {:.1} Mbps", d / 1e6, u / 1e6);
        }
    }
    "测速失败，请检查网络".into()
}
impl Monitor {
    fn tick(&mut self) {
        if let Some(rx) = &self.job
            && let Ok(s) = rx.try_recv()
        {
            self.result = s;
            self.job = None
        }
        let flags = unsafe { options() };
        self.bits = flags & 1 != 0;
        if flags & 2 == 0 {
            self.apps.sample(self.bits);
        } else {
            self.apps = apps::Apps::default();
            self.apps.rows = "统计已暂停".into();
        }
        let now = Instant::now();
        let title = if let Ok(map) = net::snapshot() {
            let dt = self
                .last
                .replace(now)
                .map_or(1., |t| now.duration_since(t).as_secs_f64().max(0.001));
            let diff = net::delta(&self.prev, &map, &self.selected);
            self.prev = map;
            for (total, d) in self.total.iter_mut().zip(diff) {
                *total += d
            }
            let rates = diff.map(|x| x as f64 / dt);
            self.history.push(rates);
            if self.history.len() > 60 {
                self.history.remove(0);
            }
            if !self.selected.is_empty() && !self.prev.contains_key(&self.selected) {
                format!("{} 离线", self.selected)
            } else {
                format!(
                    "↓ {}\n↑ {}",
                    speed(rates[0], self.bits),
                    speed(rates[1], self.bits)
                )
            }
        } else {
            "网络采样失败".into()
        };
        unsafe {
            refreshUI(
                self.item,
                &NSString::from_str(&title),
                self.history.as_ptr().cast(),
                self.history.len() as i32,
                &NSString::from_str(&self.apps.rows),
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
            1 => "network",
            2 => "square.stack.3d.up",
            3 if title.starts_with("utun") => "lock.shield",
            3 => "cable.connector",
            4 => "arrow.left.arrow.right",
            5 => "arrow.counterclockwise",
            6 => "speedometer",
            7 => "network",
            9 => "gearshape",
            10 => "chart.bar",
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
 let root=add(&format!("监控网卡    {}",if s.selected.is_empty(){"自动汇总"}else{&s.selected}),1);
 let sub:Retained<AnyObject>=msg_send![class!(NSMenu),new];
 let _:()=msg_send![root,setSubmenu:&*sub];
 let p=Retained::as_ptr(&sub) as Obj;
 let auto=row(p,self,"自动汇总 (en*)",2);
 if s.selected.is_empty(){let _:()=msg_send![auto,setState:1isize];}
 for name in s.prev.keys(){
 let entry=row(p,self,name,3);
 if name==&s.selected{let _:()=msg_send![entry,setState:1isize];}
 }
 add(if s.bits{"切换到字节/秒"}else{"切换到 Mbps"},4);
 add("应用流量…",10);
 add("清零统计",5);
 line(menu);
 if !s.result.is_empty(){add(&s.result,0);}
 add(if s.job.is_some(){"正在测速…"}else{"开始系统测速（消耗流量）"},if s.job.is_some(){0}else{6});
 add("打开网络设置…",7);
 line(menu);
 add("流速设置…",9);
 add("退出流速",8);
 });
 }
 #[unsafe(method(choose:))]
 fn choose(&self,item:Obj){
 STATE.with_borrow_mut(|s|unsafe{
 let tag:isize=msg_send![item,tag];
 match tag{
 2|3=>{let title:Retained<NSString>=msg_send![item,title];s.selected=if tag==2{String::new()}else{title.to_string()};s.reset();}
 4=>{toggleBits();s.bits = !s.bits;},
 9|10=>showPanel(tag as i32),
 5=>{s.reset();s.apps=apps::Apps::default();},
 6=>{let(tx,rx)=mpsc::channel();s.job=Some(rx);s.result.clear();std::thread::spawn(move||{let _=tx.send(measure());});}
 7=>{let _=Command::new("/usr/bin/open").arg("x-apple.systempreferences:com.apple.Network-Settings.extension").status();}
 8=>{let app:Obj=msg_send![class!(NSApplication),sharedApplication];let _:()=msg_send![app,terminate:self];}
 _=>{}
 }
 });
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
            let _: () = msg_send![&*handler,menuNeedsUpdate:&*menu];
            let until: Obj = msg_send![class!(NSDate),dateWithTimeIntervalSinceNow:2.3f64];
            let _: () = msg_send![run,runUntilDate:until];
            STATE.with_borrow(|s| {
                checkUI(s.item);
                assert!(s.history.len() >= 3);
                println!("采样进程数 {}", s.apps.prev_count());
            });
            let count: isize = msg_send![&*menu, numberOfItems];
            assert!(count >= 10);
            let quit: Obj = msg_send![&*menu,itemAtIndex:count-1];
            let image: Obj = msg_send![quit, image];
            assert!(!image.is_null());
            println!("菜单和定时采样正常");
            return;
        }
        let _: () = msg_send![app, run];
    });
}
use objc2::ClassType;
