// 优先按最外层应用包归并辅助进程，无法读取路径时保留进程名称。
use std::{
    collections::{BTreeMap, BTreeSet},
    path::Path,
};
#[derive(Default)]
pub struct Identities {
    groups: BTreeMap<String, String>,
    starts: BTreeMap<String, (u64, u64)>,
    labels: BTreeMap<String, String>,
}
fn start(pid: i32) -> Option<(u64, u64)> {
    let mut info = std::mem::MaybeUninit::<libc::proc_bsdinfo>::uninit();
    let size = std::mem::size_of_val(&info) as i32;
    // 仅在系统完整写入结构后读取进程创建时间。
    unsafe {
        if libc::proc_pidinfo(
            pid,
            libc::PROC_PIDTBSDINFO,
            0,
            info.as_mut_ptr().cast(),
            size,
        ) != size
        {
            return None;
        }
        let info = info.assume_init();
        Some((info.pbi_start_tvsec, info.pbi_start_tvusec))
    }
}
unsafe extern "C" {
    fn bundleID(path: &objc2_foundation::NSString) -> *const libc::c_char;
    fn updateSources(rows: &objc2_foundation::NSString);
}
fn owner(path: &str) -> Option<&str> {
    let (prefix, _) = path.split_once(".app/")?;
    Path::new(prefix).file_name()?.to_str()
}
impl Identities {
    fn label(&mut self, name: &str, bundle: &str) -> String {
        if bundle.is_empty() {
            return name.to_owned();
        }
        if let Some(label) = self.labels.get(bundle) {
            return label.clone();
        }
        let label = if self.labels.values().any(|v| v == name) {
            format!("{name} · {bundle}")
        } else {
            name.to_owned()
        };
        self.labels.insert(bundle.to_owned(), label.clone());
        label
    }
    pub fn refresh(&mut self, ids: impl Iterator<Item = String>, prev: &mut crate::net::Map) {
        let ids: BTreeSet<_> = ids.collect();
        self.groups.retain(|key, _| ids.contains(key));
        self.starts.retain(|key, _| ids.contains(key));
        for key in ids {
            let Some((name, pid)) = key.rsplit_once('.') else {
                continue;
            };
            let Ok(pid) = pid.parse::<i32>() else {
                continue;
            };
            if self.unchanged(&key, start(pid), prev) {
                continue;
            }
            let mut buf = [0u8; 4096];
            let n = unsafe { libc::proc_pidpath(pid, buf.as_mut_ptr().cast(), buf.len() as u32) };
            let path =
                std::str::from_utf8(&buf[..(n.max(0) as usize).min(buf.len())]).unwrap_or("");
            let group = if let Some(app) = owner(path) {
                let prefix = path.split_once(".app/").unwrap().0;
                let root = objc2_foundation::NSString::from_str(&format!("{prefix}.app"));
                // 在当前自动释放池释放前复制包标识。
                let id = unsafe { std::ffi::CStr::from_ptr(bundleID(&root)) }.to_string_lossy();
                self.label(app, &id)
            } else {
                name.to_owned()
            };
            self.groups.insert(key, group);
        }
    }
    // PID 被系统复用时不能拿新进程的累计量减去旧进程的读数。
    fn unchanged(
        &mut self,
        key: &str,
        stamp: Option<(u64, u64)>,
        prev: &mut crate::net::Map,
    ) -> bool {
        if let Some(t) = stamp {
            let previous = self.starts.insert(key.to_owned(), t);
            if previous != Some(t) {
                prev.remove(key);
                return false;
            }
        }
        self.groups.contains_key(key)
    }
    pub fn publish(
        &self,
        previous: &crate::net::Map,
        current: &crate::net::Map,
        seconds: f64,
        bits: bool,
    ) {
        let mut text = String::new();
        let clean = |s: &str| s.replace(['\t', '\n', '\r'], " ");
        for (id, group) in &self.groups {
            let Some((name, pid)) = id.rsplit_once('.') else {
                continue;
            };
            let rate = match (previous.get(id), current.get(id)) {
                (Some(old), Some(now)) if seconds > 0. && old[0] <= now[0] && old[1] <= now[1] => {
                    let speed = |i: usize| crate::speed((now[i] - old[i]) as f64 / seconds, bits);
                    format!("↓ {}    ↑ {}", speed(0), speed(1))
                }
                _ => "等待基线".to_owned(),
            };
            text.push_str(&format!(
                "{}\t{}  ·  PID {}  ·  {}\n",
                clean(group),
                clean(name),
                pid,
                rate
            ));
        }
        unsafe {
            updateSources(&objc2_foundation::NSString::from_str(&text));
        }
    }
    pub fn get<'a>(&'a self, key: &str, default: &'a str) -> &'a str {
        self.groups.get(key).map(String::as_str).unwrap_or(default)
    }
}
#[test]
fn helper() {
    assert_eq!(
        owner("/Applications/Google Chrome.app/Contents/Frameworks/Helper.app/Contents/MacOS/A"),
        Some("Google Chrome")
    );
    assert_eq!(owner("/usr/libexec/a"), None);
}

#[test]
fn distinguish_bundles() {
    let mut ids = Identities::default();
    assert_eq!(ids.label("示例", "example.a"), "示例");
    assert_eq!(ids.label("辅助进程", "example.a"), "示例");
    assert_eq!(ids.label("示例", "example.b"), "示例 · example.b");
}

#[test]
fn reused_pid_drops_only_old_baseline() {
    let mut ids = Identities::default();
    let key = "helper.42";
    ids.groups.insert(key.into(), "示例".into());
    ids.starts.insert(key.into(), (1, 1));
    let mut prev = crate::net::Map::from([(key.into(), [100, 200]), ("other.1".into(), [8, 9])]);
    assert!(ids.unchanged(key, Some((1, 1)), &mut prev));
    assert!(!ids.unchanged(key, Some((2, 1)), &mut prev));
    assert!(!prev.contains_key(key));
    assert_eq!(prev["other.1"], [8, 9]);
}
