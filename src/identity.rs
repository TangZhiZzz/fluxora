// 优先按最外层应用包归并辅助进程，无法读取路径时保留进程名称。
use std::{
    collections::{BTreeMap, BTreeSet},
    path::Path,
};
#[derive(Default)]
pub struct Identities(BTreeMap<String, String>);
fn owner(path: &str) -> Option<&str> {
    let (prefix, _) = path.split_once(".app/")?;
    Path::new(prefix).file_name()?.to_str()
}
impl Identities {
    pub fn refresh(&mut self, ids: impl Iterator<Item = String>) {
        let ids: BTreeSet<_> = ids.collect();
        self.0.retain(|key, _| ids.contains(key));
        for key in ids {
            if self.0.contains_key(&key) {
                continue;
            }
            let Some((name, pid)) = key.rsplit_once('.') else {
                continue;
            };
            let mut buf = [0u8; 4096];
            let n = unsafe {
                libc::proc_pidpath(
                    pid.parse().unwrap_or(-1),
                    buf.as_mut_ptr().cast(),
                    buf.len() as u32,
                )
            };
            let path =
                std::str::from_utf8(&buf[..(n.max(0) as usize).min(buf.len())]).unwrap_or("");
            let group = owner(path).unwrap_or(name).to_string();
            self.0.insert(key, group);
        }
    }
    pub fn get<'a>(&'a self, key: &str, default: &'a str) -> &'a str {
        self.0.get(key).map(String::as_str).unwrap_or(default)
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
