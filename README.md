![流速应用图标](assets/preview.png)

# 流速 · netfluss-rs

macOS 菜单栏网络监控工具。Rust 负责网卡采样、按进程统计和菜单逻辑，原生 AppKit 视图使用 Objective-C 编写。项目独立于 NetFluss。

## 安装

在 [Releases](https://github.com/TangZhiZzz/netfluss-rs/releases) 下载 Apple Silicon 版 ZIP，解压后将「流速.app」拖到「应用程序」，再打开。需要 macOS 13 或更高版本。应用仅本地临时签名，未经过 Apple 公证，系统可能阻止打开。可在本机从源码构建。

## v0.3.0 应用流量与网络测速

「应用流量」默认按实时收发总速降序排列。点击列头按名称、下载、上传或累计流量排序，再点一次反转顺序。「总计」列显示每个应用的累计下载与累计上传之和，支持升降序。底部固定合计栏按未舍入的数据求和，包含全部已统计条目。短时进程和虚拟网卡可能导致合计与菜单栏网卡统计不同。

「网络测速」仅在点击开始后联网。可随时停止，关闭窗口也会中止。自定义模式各自保留本次运行最近 8 个地址，退出即清除。

- 系统默认使用 macOS networkQuality 测试上下行。
- 自定义文件地址使用 HTTP(S) 大文件直链测下载，最多 10 秒，不跟随重定向，不保存文件。小文件、服务器限速及连接延迟会影响结果。
- 自定义网络质量配置需要兼容 networkQuality 的配置 URL，可测上下行。只使用可信配置，配置可能指向其他服务器。

使用 `./package.sh` 生成安装到「应用程序」的 PKG。安装前请先退出旧版。本地构建未使用 Developer ID 签名或公证。

## v0.2.1 设置面板

点击菜单栏网速 →「流速设置」。顶部用示例速率预览布局、顺序、单位和配色。选择「双色」后，点击色块可分别调整上传和下载颜色。菜单栏在下次采样时更新。「恢复显示默认值」仅重置外观和单位，保留应用统计和登录项。关闭应用统计前会要求确认。

## v0.2.0

- 菜单栏上方青色显示下载，下方橙色显示上传。点开菜单查看最近 60 次采样的实时曲线，两条线共用纵轴，约每秒刷新。
- 「流速设置」可选择并排显示、系统文字颜色、Mbps 单位以及暂停应用统计。偏好在本机保存，暂停会清空应用记录。
- 「登录 Mac 时自动启动」默认关闭。流速使用 SMAppService 注册登录项。若需要批准，请前往系统设置 → 通用 → 登录项。
- 「应用流量」显示系统范围的实时速率与累计收发量。约每 3 秒调用一次 nettop，先按进程名和 PID 计算增量，再合并同名进程。辅助进程可能单列，新进程首次采样前及短时进程的流量可能漏计。统计只保存在内存中。
- 默认汇总启用的 en* 网卡，包含局域网通信。切换网卡会清零网卡统计，应用统计独立于该筛选。「清零统计」重置两类数据。
- 系统测速使用 networkQuality，会消耗实际外网流量，遵循系统路由。结果显示在测速窗口。

## 开发

在 Apple Silicon Mac 安装 Rust stable 与 Xcode Command Line Tools 后执行以下命令。

```sh
cargo test --locked
cargo clippy --locked -- -D warnings
./build.sh
target/release/netfluss-rs --probe
dist/流速.app/Contents/MacOS/NetFlow --check
open dist/流速.app
```

--probe 采样一秒。--check 需要图形桌面，检查菜单、视图、定时器和采样。Swift 脚本仅用于重新生成图标。

```sh
mkdir -p target/Flow.iconset
swift assets/Icon.swift
iconutil -c icns target/Flow.iconset -o assets/Flow.icns
cp target/Flow.iconset/icon_128x128.png assets/preview.png
```
