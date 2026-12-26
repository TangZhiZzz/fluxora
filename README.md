![流速图标](assets/preview.png)

# 流速 · netfluss-rs

使用 Rust 与 AppKit 实现的 macOS 菜单栏网络监控工具，独立于 NetFluss。

## 使用

双击 dist/流速.app。菜单栏每秒显示下载与上传速度，点击查看最近 30 个样本的趋势、峰值和本次累计流量。两条趋势各自按峰值缩放，重新打开菜单刷新详情。

默认汇总已启用的 en* 网卡，包含局域网通信。通过「监控网卡」可单选其他接口，切换后累计清零。单位可在十进制字节/秒与 Mbps 间切换。退出后清除数据与偏好。

系统测速会调用 macOS networkQuality 产生实际外网流量，使用系统路由，不绑定所选网卡。稍后重新打开菜单查看结果。常规监控只读取本地计数器。

## 构建与验证

在 macOS 上安装 Rust stable 和 Xcode Command Line Tools 后执行：

```sh
cargo test --locked
cargo clippy --locked -- -D warnings
./build.sh
target/release/netfluss-rs --probe
target/release/netfluss-rs --check
open dist/流速.app
```

--probe 采样一秒，--check 需要图形桌面并检查菜单与定时器。构建产物采用本地临时签名，未公证。

## v0.1.0

首版提供网卡级监控。暂未实现按应用统计、跨会话历史、Wi-Fi 切换、VPN、DNS 配置和路由器管理。

## v0.1.1

新增双色箭头应用图标、原生菜单符号和网卡选中标记。应用仍由 Rust 实现，Swift 脚本仅用于重新生成图标。

```sh
mkdir -p target/Flow.iconset
swift assets/Icon.swift
iconutil -c icns target/Flow.iconset -o assets/Flow.icns
cp target/Flow.iconset/icon_128x128.png assets/preview.png
```
