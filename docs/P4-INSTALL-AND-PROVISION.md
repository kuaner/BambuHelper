# P4 固件安装、配网与看板语言

本文适用于 Waveshare ESP32-P4-WIFI6-Touch-LCD-7B。下列命令从项目根目录运行。

## 1. 下载并校验发布固件

先核实开发板 ESP32-P4 芯片版本：Rev1.3 / pre-v3 使用
`ws_p4_lcd_7b_rev1_camera`；Rev3.1 及以上使用 `ws_p4_lcd_7b_camera`。
Rev3.0 样片不要自行按 Rev3.1 处理。可先按下一节读取芯片信息，再选择文件。
这两种构建都带实验性的云端实景功能，板型必须匹配。

有 GitHub CLI 的 macOS 可用以下命令下载最新 Release；也可从
[项目 Releases](https://github.com/kuaner/BambuHelper/releases) 手动下载同名文件与
`SHA256SUMS.txt`。需要指定旧版时，将 `P4_TAG` 改为该 Release 的 tag。

```sh
P4_TAG="$(gh release view --repo kuaner/BambuHelper --json tagName --jq .tagName)"
P4_BOARD=ws_p4_lcd_7b_rev1_camera  # 按实际芯片改为另一项
P4_RELEASE_DIR=".cache/p4-release-guide/$P4_TAG"
P4_IMAGE="BambuHelper-${P4_BOARD}-${P4_TAG}-Full.bin"
mkdir -p "$P4_RELEASE_DIR"
gh release download "$P4_TAG" --repo kuaner/BambuHelper \
  --pattern "$P4_IMAGE" --pattern SHA256SUMS.txt --dir "$P4_RELEASE_DIR" --skip-existing
P4_EXPECTED="$(awk -v f="$P4_IMAGE" '$2 == f || $2 == "./" f {print $1}' "$P4_RELEASE_DIR/SHA256SUMS.txt")"
test "${#P4_EXPECTED}" -eq 64 && \
  printf '%s  %s\n' "$P4_EXPECTED" "$P4_RELEASE_DIR/$P4_IMAGE" | shasum -a 256 -c
```

看到校验 `OK` 后再继续。若文件名或清单缺失，请回到 Release 核对标签和板型。

## 2. USB 刷写与首次配网

**完整 `Full.bin` 从 `0x0` 写入，会覆盖 NVS `0x9000–0xDFFF`，从而清除 Wi-Fi、
账号、打印机和实景设置；即使没有 `--erase-all` 也一样。**完整镜像合并时在组件间
填充 `0xFF`。初装、修复或更换分区表时才按下列步骤完整刷写，并准备好重新配网和导入。
不需要擦除整片 Flash，也不要刷写板载独立的 ESP32-C6。

macOS 安装 esptool 并查看串口（需要 Python 3）：

```sh
python3 -m venv .cache/p4-esptool-venv
.cache/p4-esptool-venv/bin/python -m pip install 'esptool==5.3.0'
ls /dev/cu.*
```

连接 P4 的 USB-Serial/JTAG 接口，结合插拔前后的列表选择新增的 `/dev/cu.*`；
不要照抄其他人的串口。读取芯片型号和版本可能会重置设备：

```sh
P4_PORT=/dev/cu.替换为实际串口
.cache/p4-esptool-venv/bin/python -m esptool --port "$P4_PORT" chip-id
```

按读取结果重新核对 `P4_BOARD`、下载文件和 SHA256，然后执行：

```sh
.cache/p4-esptool-venv/bin/python -m esptool --chip esp32p4 --port "$P4_PORT" \
  --baud 460800 write-flash 0x0 "$P4_RELEASE_DIR/$P4_IMAGE"
```

刷后按屏幕提示配网：连接 `BambuHelper-XXXX` 热点，密码 `bambu1234`，访问
`http://192.168.4.1` 填写家庭 Wi-Fi。设备加入网络后使用屏幕显示的 IP 配置；手机或
Mac 也应回到同一个可信局域网。实际热点状态以设备屏幕为准。

从 `v4.2.0` 起，打开设备网页，在 **Print screen → P4 dashboard language / 看板语言**
选择 English 或简体中文，点击 **Apply Display Settings**。新安装首次使用英文，保留旧版显示配置升级时
首次使用中文。网页备份通过 `display.dashboardLanguage` 保存 `en` 或 `zh-CN`，导入旧备份时保留当前选择。
界面语言与打印机账号地区独立。可在首页和详情页切换对照，并检查独立 AMS 总览和待机时钟的打印信息。
**Colors** 中的自定义仪表标签优先，
**Clock** 中的 12/24 小时制也适用于首页、预计完成时间和实景时间。网页、传统 Gauges 界面及
官方 HMS 故障正文沿用上游英文。

2026-12-04 已用合成数据完成双语桌面预览，并编译 Rev1.3 和 Rev3.1+ 实景固件。设备上的切换与
重启恢复仍待实测。

已有设备做普通更新时，之前实测的保留 NVS 路径是使用**兼容分区布局**的源码构建，
`pio run -e <实际环境> -t upload --upload-port "$P4_PORT"` 分段写入；不是写入
`Full.bin`。构建需要 Python 3.10–3.14 和 PlatformIO，详见
[硬件说明](ESP32-P4-7B.md)。手动 OTA 只能用于相同芯片版本和相同有无实景构建；
尚未宣称完整 OTA 流程经过实机验收。
