use crate::net::{Map, amount};
use std::{
    process::Command,
    sync::mpsc::{self, Receiver},
    time::Instant,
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
fn accumulate(prev: &Map, next: &Map, total: &mut Map) -> Map {
    let mut current = Map::new();
    for (id, counts) in next {
        let Some(old) = prev.get(id) else { continue };
        let Some((name, _)) = id.rsplit_once('.') else {
            continue;
        };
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
    total: Map,
    last: Option<Instant>,
    rx: Option<Receiver<Map>>,
    pub rows: String,
}
impl Apps {
    pub fn prev_count(&self) -> usize {
        self.prev.len()
    }
    pub fn sample(&mut self, bits: bool) {
        if let Some(rx) = &self.rx {
            let Ok(map) = rx.try_recv() else { return };
            self.rx = None;
            if map.is_empty() {
                self.rows = "无法读取 nettop 数据".into();
                self.prev.clear();
                self.last = None;
                return;
            }
            let now = Instant::now();
            let dt = self
                .last
                .replace(now)
                .map_or(1., |t| now.duration_since(t).as_secs_f64().max(0.001));
            let current = accumulate(&self.prev, &map, &mut self.total);
            self.prev = map;
            let mut list: Vec<_> = self.total.iter().collect();
            list.sort_by_key(|(k, v)| {
                std::cmp::Reverse((current.get(*k).map_or(0, |a| a[0] + a[1]), v[0] + v[1]))
            });
            self.rows = list
                .into_iter()
                .map(|(k, v)| {
                    let [d, u] = current
                        .get(k)
                        .copied()
                        .unwrap_or_default()
                        .map(|n| crate::speed(n as f64 / dt, bits));
                    format!(
                        "{k}\t{d}\t{u}\t{}\t{}",
                        amount(v[0] as f64),
                        amount(v[1] as f64)
                    )
                })
                .collect::<Vec<_>>()
                .join("\n");
        }
        if self.last.is_some_and(|t| t.elapsed().as_secs() < 2) {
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
    assert_eq!(accumulate(&a, &b, &mut total)["a.b"], [6, 2]);
    assert_eq!(total.len(), 1);
}
