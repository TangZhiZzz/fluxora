use std::{collections::BTreeMap, ffi::CStr, io, mem::size_of, ptr};
pub type Map = BTreeMap<String, [u64; 2]>;

pub fn snapshot() -> io::Result<Map> {
    let mut mib = [libc::CTL_NET, libc::PF_ROUTE, 0, 0, libc::NET_RT_IFLIST2, 0];
    let mut buf = vec![0u8; 65536];
    loop {
        let mut len = buf.len();
        // sysctl 只写入传入的缓冲区，网卡较多时扩大后重试。
        if unsafe {
            libc::sysctl(
                mib.as_mut_ptr(),
                6,
                buf.as_mut_ptr().cast(),
                &mut len,
                ptr::null_mut(),
                0,
            )
        } == 0
        {
            buf.truncate(len);
            break;
        }
        let err = io::Error::last_os_error();
        if err.raw_os_error() != Some(libc::ENOMEM) || buf.len() >= 4194304 {
            return Err(err);
        }
        buf.resize(buf.len() * 2, 0);
    }
    let mut data = &buf[..];
    let mut map = Map::new();
    while data.len() >= 4 {
        let n = u16::from_ne_bytes([data[0], data[1]]) as usize;
        if n < 4 || n > data.len() {
            return Err(io::ErrorKind::InvalidData.into());
        }
        if data[3] as i32 == libc::RTM_IFINFO2 && n >= size_of::<libc::if_msghdr2>() {
            // 路由消息按字节排列，读取前已验证长度。
            let h = unsafe { data.as_ptr().cast::<libc::if_msghdr2>().read_unaligned() };
            let mut name = [0; libc::IF_NAMESIZE];
            if h.ifm_flags & libc::IFF_UP != 0
                && h.ifm_flags & libc::IFF_LOOPBACK == 0
                && !unsafe { libc::if_indextoname(h.ifm_index.into(), name.as_mut_ptr()) }.is_null()
            {
                let key = unsafe { CStr::from_ptr(name.as_ptr()) }
                    .to_string_lossy()
                    .into_owned();
                map.insert(key, [h.ifm_data.ifi_ibytes, h.ifm_data.ifi_obytes]);
            }
        }
        data = &data[n..];
    }
    Ok(map)
}
pub fn delta(prev: &Map, now: &Map, selected: &str) -> [u64; 2] {
    let mut sum = [0; 2];
    for (name, v) in now {
        if !(if selected.is_empty() {
            name.starts_with("en")
        } else {
            name == selected
        }) {
            continue;
        }
        if let Some(old) = prev.get(name) {
            for i in 0..2 {
                sum[i] += v[i].saturating_sub(old[i]);
            }
        }
    }
    sum
}
pub fn amount(mut n: f64) -> String {
    for u in ["B", "KB", "MB", "GB", "TB", "PB"] {
        if n < 999.5 || u == "PB" {
            return if n < 10. && u != "B" {
                format!("{n:.1} {u}")
            } else {
                format!("{n:.0} {u}")
            };
        }
        n /= 1000.;
    }
    unreachable!()
}
#[test]
fn traffic() {
    let a = Map::from([("en0".into(), [10, 100]), ("utun1".into(), [10, 20])]);
    let b = Map::from([
        ("en0".into(), [50, 1]),
        ("utun1".into(), [19, 28]),
        ("en1".into(), [500, 700]),
    ]);
    assert_eq!(delta(&a, &b, ""), [40, 0]);
    assert_eq!(delta(&a, &b, "utun1"), [9, 8]);
    assert_eq!(delta(&b, &a, "en1"), [0, 0]);
}
#[test]
fn units() {
    assert_eq!(amount(1500000.), "1.5 MB");
    assert_eq!(amount(0.), "0 B");
}

// 计数器异常或网卡集合变化时仍保留能核对的增量，不据此推算瞬时速率。
pub fn sample(prev: &Map, now: &Map, selected: &str, seconds: f64) -> ([u64; 2], Option<[f64; 2]>) {
    let diff = delta(prev, now, selected);
    let included = |name: &&String| {
        if selected.is_empty() {
            name.starts_with("en")
        } else {
            name.as_str() == selected
        }
    };
    let mut keys = now.keys().filter(included).peekable();
    let valid = (0.25..=3.).contains(&seconds)
        && keys.peek().is_some()
        && keys.clone().eq(prev.keys().filter(included))
        && keys.all(|k| now[k][0] >= prev[k][0] && now[k][1] >= prev[k][1]);
    (diff, valid.then(|| diff.map(|n| n as f64 / seconds)))
}

#[test]
fn gaps_and_recovery() {
    let a = Map::from([("en0".into(), [10, 20])]);
    let mut b = Map::from([("en0".into(), [20, 30])]);
    for seconds in [0., 0.01, 3600.] {
        assert_eq!(sample(&a, &b, "", seconds), ([10, 10], None));
    }
    assert_eq!(sample(&b, &b, "", 1.), ([0, 0], Some([0., 0.])));
    assert_eq!(sample(&a, &b, "", 2.), ([10, 10], Some([5., 5.])));
    assert_eq!(sample(&b, &a, "", 1.), ([0, 0], None));
    b.insert("en1".into(), [700, 800]);
    assert_eq!(sample(&a, &b, "", 1.), ([10, 10], None));
    assert_eq!(sample(&a, &b, "en0", 1.).1, Some([10., 10.]));
    assert_eq!(sample(&b, &a, "en1", 1.), ([0, 0], None));
    assert_eq!(sample(&Map::new(), &a, "", 1.), ([0, 0], None));
}
