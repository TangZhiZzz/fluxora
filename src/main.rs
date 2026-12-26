mod net;
fn main() -> std::io::Result<()> {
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
