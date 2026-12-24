将 **Avaota F2 + OV13850** 通过 USB 接到 Windows，直接作为 MJPEG 摄像头使用。支持 **720P30、1080P30、2560×1440 30 fps**，可在电脑端切换分辨率。应用异常退出时，板端自动重新启动应用并重连 USB。

适用 **V861 Avaota F2，16 MiB SPI NOR，OV13850 四 Lane 模组**。本版使用 USB OTG 高速数据连接，不提供麦克风，默认不启动 ADB。需要 RTSP 推流与 TF WiFi 的用户请使用 [v0.3.0](https://github.com/dshanpi/avaota-f2-patches/releases/tag/v0.3.0)。

### 快速使用

1. 下载下方的 `.img` 和 `SHA256SUMS`，校验文件并备份板上数据。
2. 断电接好 OV13850，连接 USB OTG 数据线，进入 FEL 模式后使用 LYNX 烧录 NOR 镜像。
3. 在 Windows OBS 中添加视频采集设备 **Avaota F2 OV13850**，选择 MJPEG、自定义分辨率和 30 fps。

[使用及编译说明](https://github.com/dshanpi/avaota-f2-patches/blob/v0.4.0/README.md) · [串口检查与 Windows 测试](https://github.com/dshanpi/avaota-f2-patches/blob/v0.4.0/test/README.md) · [实机验证报告](https://github.com/dshanpi/avaota-f2-patches/blob/v0.4.0/docs/validation.md)

### 下载内容

| 附件 | 用途 |
|---|---|
| `v861_avaota_f2_ov13850_uvc_720p1080p1440p30_release_nor.img` | 实机验证的 SPI NOR 烧录镜像 |
| `avaota-f2-uvc-ov13850-v0.4.0.zip` | SDK 覆盖文件、完整补丁、应用及测试源码、编译脚本和文档 |
| `avaota-f2-uvc-ov13850.patch` | 针对原始 Tina V861 v1.1 的 SDK 补丁，和源码包的 source 目录二选一，应用打包仍需源码包 |
| `f2-uvc-riscv32-v0.4.0.tar.gz` | 板端可执行程序和启动脚本，固件已内置 |
| `uvc-switch.exe` | Windows 64 位切换测试程序 |
| `UVC_GUIDE.md`、`VALIDATION.md` | 离线使用说明及测试结果 |
| `SHA256SUMS` | 上述附件的 SHA-256 |

### 实测与限制

在一块开发板和一台 Windows 主机上，两轮各 120 次换档均成功，4,114 帧全部解码通过。三档分别录制 60 秒，实测 30.000、30.000、30.002 fps。空闲和三档推流时强制结束应用，四次均自动恢复，重新打开预览后正常出图。

换档首帧中位耗时约 0.64 秒。测试中 Windows 有两次同档读取间隔超过 100 毫秒，最长 229 毫秒，随后自行恢复。应用异常退出时 USB 会短暂断开，部分播放器需重新打开预览。此版本用于开发板演示与二次开发。
