use crate::net::{Map, amount};
use std::{
    process::Command,
    sync::mpsc::{self, Receiver},
    time::SystemTime,
};

fn parse(data: &str) -> Map {
    data.lines()
        .filter_map(|line| {
            let mut fields = line.trim_end_matches(',').rsplitn(3, ',');
            let up = fields.next()?.parse().ok()?;
            let down = fields.next()?.parse().ok()?;
            let key = fields.next()?;
            key.rsplit_once('.')?.1.parse::<u32>().ok()?;
            Some((key.to_owned(), [down, up]))
        })
        .collect()
}
fn accumulate(
    prev: &Map,
    next: &Map,
    total: &mut Map,
    owners: &crate::identity::Identities,
) -> Map {
    let mut current = Map::new();
    for (id, counts) in next {
        let Some(old) = prev.get(id) else { continue };
        let Some((name, _)) = id.rsplit_once('.') else {
            continue;
        };
        let name = owners.get(id, name);
        for i in 0..2 {
            let n = counts[i].saturating_sub(old[i]);
            if n > 0 {
                current.entry(name.into()).or_default()[i] += n;
                total.entry(name.into()).or_default()[i] += n;
            }
        }
    }
    current
}
#[derive(Default)]
pub struct Apps {
    prev: Map,
    owners: crate::identity::Identities,
    total: Map,
    last: Option<SystemTime>,
    rx: Option<Receiver<Map>>,
    pub rows: String,
}
impl Apps {
    pub fn prev_count(&self) -> usize {
        self.prev.len()
    }
    pub fn sample(&mut self, bits: bool) {
        if let Some(rx) = &self.rx {
            let map = match rx.try_recv() {
                Ok(data) => data,
                Err(mpsc::TryRecvError::Empty) => return,
                Err(mpsc::TryRecvError::Disconnected) => Map::new(),
            };
            self.rx = None;
            if map.is_empty() {
                self.rows = "无法读取 nettop 数据".into();
                unsafe {
                    crate::recordApps(&objc2_foundation::NSString::from_str(""), 0.);
                }
                self.prev.clear();
                self.last = None;
                return;
            }
            let now = SystemTime::now();
            let dt = self
                .last
                .replace(now)
                .and_then(|t| now.duration_since(t).ok())
                .map_or(0., |v| v.as_secs_f64());
            let dt = if (0.25..=7.).contains(&dt) { dt } else { 0. };
            self.owners.refresh(map.keys().cloned(), &mut self.prev);
            let current = accumulate(&self.prev, &map, &mut self.total, &self.owners);
            self.owners.publish(&self.prev, &map, dt, bits);
            self.prev = map;
            self.rows = render(&self.total, &current, dt, bits);
            unsafe {
                crate::recordApps(&objc2_foundation::NSString::from_str(&self.rows), dt);
            }
        }
        if self
            .last
            .is_some_and(|t| t.elapsed().is_ok_and(|d| d.as_secs() < 2))
        {
            return;
        }
        let (tx, rx) = mpsc::channel();
        self.rx = Some(rx);
        std::thread::spawn(move || {
            let map = Command::new("/usr/bin/nettop")
                .args(["-P", "-L", "1", "-n", "-J", "bytes_in,bytes_out"])
                .output()
                .ok()
                .filter(|o| o.status.success())
                .map(|o| parse(&String::from_utf8_lossy(&o.stdout)))
                .unwrap_or_default();
            let _ = tx.send(map);
        });
    }
}
#[test]
fn grouped() {
    let a = parse(",bytes_in,bytes_out,\na.b.1,5,8,\na.b.2,6,3,");
    let b = parse("a.b.1,8,6,\na.b.2,9,5,\nnew.3,500,400,");
    let mut total = Map::new();
    assert_eq!(
        accumulate(&a, &b, &mut total, &Default::default())["a.b"],
        [6, 2]
    );
    assert_eq!(total.len(), 1);
}

// 第一行用于固定合计栏，后五列保留未舍入数值供表头排序。
fn render(total: &Map, current: &Map, dt: f64, bits: bool) -> String {
    let mut sums = [0u64; 4];
    let format_row = |name: &str, [d, u, td, tu]: [u64; 4]| {
        let name = name.replace(['\t', '\n', '\r'], " ");
        let combined = td + tu;
        let rate = |bytes: u64| {
            if dt > 0. {
                crate::speed(bytes as f64 / dt, bits)
            } else {
                "—".to_string()
            }
        };
        format!(
            "{name}\t{}\t{}\t{}\t{}\t{}\t{d}\t{u}\t{td}\t{tu}\t{combined}",
            rate(d),
            rate(u),
            amount(td as f64),
            amount(tu as f64),
            amount(combined as f64)
        )
    };
    let mut rows = Vec::new();
    for (name, [td, tu]) in total {
        let [d, u] = current.get(name).copied().unwrap_or_default();
        let values = [d, u, *td, *tu];
        for (sum, value) in sums.iter_mut().zip(values) {
            *sum += value;
        }
        rows.push(format_row(name, values));
    }
    rows.insert(0, format_row("合计", sums));
    rows.join("\n")
}
#[test]
fn sum_before_rounding() {
    let total = Map::from([("a".into(), [1000000, 15]), ("b".into(), [900000, 10])]);
    let active = Map::from([("a".into(), [5000, 80])]);
    let rows = render(&total, &active, 2., false);
    assert_eq!(
        rows.lines().next().unwrap(),
        "合计\t2.5 KB/s\t40 B/s\t1.9 MB\t25 B\t1.9 MB\t5000\t80\t1900000\t25\t1900025"
    );
    assert!(
        rows.lines()
            .last()
            .unwrap()
            .ends_with("\t0\t0\t900000\t10\t900010")
    );
}

#[test]
fn combined_traffic() {
    let total = Map::from([("a".into(), [750000, 500000]), ("b".into(), [0, 750000])]);
    let text = render(&total, &Map::new(), 3., true);
    let values: Vec<_> = text
        .lines()
        .map(|line| line.split('\t').nth(5).unwrap())
        .collect();
    assert_eq!(values, ["2.0 MB", "1.2 MB", "750 KB"]);
}

#[test]
fn suspended_rates_keep_totals() {
    let total = Map::from([("A".into(), [123, 456])]);
    let row = render(&total, &total, 0., false);
    assert!(row.starts_with("合计\t—\t—\t123 B\t456 B\t579 B"));
}

#[test]
fn exited_process_keeps_totals_without_new_traffic() {
    let mut totals = Map::from([("helper".into(), [4, 8])]);
    let before = parse("helper.1,100,10,\nhelper.2,120,20,");
    let after = parse("helper.2,123,22,");
    let diff = accumulate(&before, &after, &mut totals, &Default::default());
    assert_eq!(diff["helper"], [3, 2]);
    assert_eq!(totals["helper"], [7, 10]);
    assert!(accumulate(&after, &Map::new(), &mut totals, &Default::default()).is_empty());
    assert_eq!(totals["helper"], [7, 10]);
}
