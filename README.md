![流光应用图标](assets/preview.png)

# Fluxora · 流光

**让每一字节，都清晰可见。**  Every byte in sight.

macOS 菜单栏网络监控工具。Rust 负责网卡采样、按进程统计和菜单逻辑，原生 AppKit 视图使用 Objective-C 编写。

## 数据兼容性

应用标识为 `io.github.tangzhizzz.fluxora`，安装收据标识为 `io.github.tangzhizzz.fluxora.pkg`。从使用不同应用标识的版本升级时，请先备份数据。程序只读取下文列出的数据库路径，不自动导入其他应用的偏好或数据库。

## 安装

在 [Releases](https://github.com/TangZhiZzz/fluxora/releases) 下载 Apple Silicon 版 ZIP，解压后将「Fluxora.app」拖到「应用程序」，再打开。需要 macOS 13 或更高版本。应用仅本地临时签名，未经过 Apple 公证，系统可能阻止打开。可在本机从源码构建。

## v1.1.0 主窗口

点击菜单栏网速可查看实时曲线和本次累计量，菜单仅保留「打开流光」「设置」「退出流光」。主窗口的「总览」显示实时速率、本次用量、收发趋势和全系统最活跃的三个应用。网卡选择、清零本次和系统网络设置都在总览页。

顶部导航保留总览、应用流量、历史记录、网络测速和网络工具。v1.1.1 起，点击右上角齿轮即可打开独立设置窗口。切换页面会保留搜索条件和进行中的测速。⌘, 打开设置，⌘W 关闭主窗口并停止正在进行的测速，菜单栏监控继续运行。命令行加 `--open` 可在启动时直接打开总览。

## v1.0.0 使用指南

- **历史流量**。网卡与应用分开汇总。选择今日、昨日、本周（周一开始）、本月、全部或自定义日期。曲线展示范围内最近 60 个有数据的日期，表格与 CSV 覆盖整个所选范围。每日用量按本地采样结束时间归属，不追溯应用未运行时的流量。
- **应用流量**。按可执行文件所在的最外层应用包归并子进程。无权限解析的进程沿用进程名。可搜索或仅查看系统能识别的运行中应用。点击某行查看最近 60 次采样，进度条表示当前带宽占比。筛选不改变底部合计，CSV 导出当前列表。
- **网络详情与延迟**。显示主 IPv4、网关、DNS、Wi-Fi 信号及协商速率。持续 Ping 默认关闭，开启后每 5 秒采样，显示最近 60 次的超时比例和相邻成功样本的平均绝对延迟差。目标可能屏蔽 ICMP。关闭窗口不会停止探测，点击「停止持续 Ping」可关闭。断网记录由 macOS 网络路径状态变化触发，仅反映本机连接。
- **工具箱**。支持 IPv4 或域名的 Ping、DNS 查询、路由追踪及综合诊断。公网 IP 查询只在点击运行时访问 api.ipify.org。
- **测速与断网记录**。多节点测速按空格分隔 2 至 8 个下载直链，顺序执行，每个最多 10 秒。成功结果保存主机名、时间、方式及速率，不写入完整 URL。使用系统默认测速时节点标记为系统默认。
- **流光设置**。通用、外观、监控与提醒、数据管理和关于。可选择字体、字号、字重、标记、圆角底色、空闲隐藏数字和阈值变色。悬停查看速率峰值。连续三个应用采样达到阈值可触发 7 秒应用内浮窗，同一应用冷却 5 分钟。
- **检查更新**。可手动检查或启用每日检查 GitHub Release。仅提示并打开下载页，安装由用户决定。

### 本机数据

SQLite 文件位于 `~/Library/Application Support/Fluxora/Fluxora.sqlite3`。网卡记录汇总当前监测范围，切换网卡后当日数据会继续累加。应用记录按名称汇总，可能包含敏感的应用名。默认保留到手动删除。在数据管理中可暂停保存或清除历史。清零本次统计不影响历史。持续 Ping、主动提醒和自动检查更新默认关闭。

## v0.3.0 应用流量与网络测速

「应用流量」默认按实时收发总速降序排列。点击列头按名称、下载、上传或累计流量排序，再点一次反转顺序。「总计」列显示每个应用的累计下载与累计上传之和，支持升降序。底部固定合计栏按未舍入的数据求和，包含全部已统计条目。短时进程和虚拟网卡可能导致合计与菜单栏网卡统计不同。

「网络测速」仅在点击开始后联网。可随时停止，关闭窗口也会中止。自定义模式各自保留本次运行最近 8 个地址，退出即清除。

- 系统默认使用 macOS networkQuality 测试上下行。
- 自定义文件地址使用 HTTP(S) 大文件直链测下载，最多 10 秒，不跟随重定向，不保存文件。小文件、服务器限速及连接延迟会影响结果。
- 自定义网络质量配置需要兼容 networkQuality 的配置 URL，可测上下行。只使用可信配置，配置可能指向其他服务器。

使用 `./package.sh` 生成安装到「应用程序」的 PKG。安装前请先退出旧版。本地构建未使用 Developer ID 签名或公证。

## v0.2.1 设置面板

点击菜单栏网速 →「设置」。顶部用示例速率预览布局、顺序、单位和配色。选择「双色」后，点击色块可分别调整上传和下载颜色。菜单栏在下次采样时更新。「恢复显示默认值」仅重置外观和单位，保留应用统计和登录项。关闭应用统计前会要求确认。

## v0.2.0

- 菜单栏上方青色显示下载，下方橙色显示上传。点开菜单查看最近 60 次采样的实时曲线，两条线共用纵轴，约每秒刷新。
- 「流光设置」可选择并排显示、系统文字颜色、Mbps 单位以及暂停应用统计。偏好在本机保存，暂停会清空本次应用记录。
- 「登录 Mac 时自动启动」默认关闭。流光使用 SMAppService 注册登录项。若需要批准，请前往系统设置 → 通用 → 登录项。
- 「应用流量」显示系统范围的实时速率与累计收发量。约每 3 秒调用一次 nettop，先按进程名和 PID 计算增量，再合并同名进程。辅助进程可能单列，新进程首次采样前及短时进程的流量可能漏计。从 v1.0.0 起会在本机保存每日用量。
- 默认汇总启用的 en* 网卡，包含局域网通信。切换网卡会清零网卡统计，应用统计独立于该筛选。「清零本次统计」重置两类数据。
- 系统测速使用 networkQuality，会消耗实际外网流量，遵循系统路由。结果显示在测速窗口。

## 开发

在 Apple Silicon Mac 安装 Rust stable 与 Xcode Command Line Tools 后执行以下命令。

```sh
cargo test --locked
./tests/check.sh  # 需要 Python 3 和图形桌面，仅使用本机测试服务
cargo clippy --locked -- -D warnings
./build.sh
target/release/fluxora --probe
dist/Fluxora.app/Contents/MacOS/Fluxora --check
open dist/Fluxora.app
```

--probe 采样一秒。--check 需要图形桌面，检查菜单、视图、定时器和采样。Swift 脚本仅用于重新生成图标。

```sh
mkdir -p target/Fluxora.iconset
swift assets/Icon.swift
iconutil -c icns target/Fluxora.iconset -o assets/Fluxora.icns
cp target/Fluxora.iconset/icon_128x128.png assets/preview.png
```

## GitHub Actions 发布

[发布流光](.github/workflows/release.yml) 在推送正式版本标签时运行。普通 main 提交不会创建 Release。每次发布前先核对 Cargo.toml、Cargo.lock、build.sh 和 src/settings.h 的版本，递增 CFBundleVersion，执行本机界面测试，再将通过验证的提交推送至 main。

例如，发布下一个版本时，在对应提交上执行以下命令。

```sh
git tag -a v1.2.1 -m '流光 1.2.1'
git push origin v1.2.1
```

若标签早于工作流创建，或需要重试尚未发布的已有标签，在 [Actions](https://github.com/TangZhiZzz/fluxora/actions/workflows/release.yml) 选择 Run workflow，使用 main 并输入标签。也可以执行 `gh workflow run release.yml --ref main -f tag=v1.2.0`。已发布的版本不自动覆盖。勾选「仅验证构建与下载」或增加 `-f verify_only=true` 即可演练而不发布。

构建任务在 macOS 上检查格式、单元测试、Clippy、版本、安装位置与应用临时签名。独立发布任务使用 GitHub 自动提供的 GITHUB_TOKEN，在核对标签提交和 SHA-256 后发布 PKG、ZIP 与 SHA256SUMS.txt。下载两个包及校验文件后，在同一目录运行 `shasum -a 256 -c SHA256SUMS.txt`。工作流不包含 Apple 开发者签名或公证，图形桌面与登录项仍需本机验证。
