# Avaota F2 + OV13850 USB 摄像头

把 Avaota F2 通过 USB OTG 接到 Windows，选择 **Avaota F2 OV13850** 即可预览。主机可在 720P、1080P、2K 三档之间切换，板端使用硬件 MJPEG 编码。

[下载 v0.4.0 固件](https://github.com/dshanpi/avaota-f2-patches/releases/download/v0.4.0/v861_avaota_f2_ov13850_uvc_720p1080p1440p30_release_nor.img) · [全部附件与校验值](https://github.com/dshanpi/avaota-f2-patches/releases/tag/v0.4.0) · [测试方法](test/README.md) · [实机验证报告](docs/validation.md)

| 适用硬件 | 说明 |
|---|---|
| 开发板 | Avaota F2，V861，16 MiB SPI NOR。请勿刷入 eMMC 或其他板型 |
| 摄像头 | OV13850 四 Lane 模组、配套转接板和排线，接开发板 4 Lane MCSI 接口 |
| USB | USB 2.0 High-Speed 数据连接，单路 MJPEG，无音频 |
| 分辨率 | 1280×720、1920×1080、2560×1440，均为 30 fps。默认索引为 720P，主机可另选 |
| 固件用途 | USB 摄像头。开机不启动 ADB，无需联网或 TF 卡。RTSP 与 TF WiFi 方案见 [v0.3.0](https://github.com/dshanpi/avaota-f2-patches/releases/tag/v0.3.0) |

## 快速使用

1. 备份板上数据。关机接好 OV13850，按转接板标识核对排线方向。使用支持数据传输的 USB 线连接开发板 OTG 口与电脑。
2. 从 Release 下载 `.img` 和 `SHA256SUMS`。在 Windows 下载目录运行 `Get-FileHash -Algorithm SHA256 .\v861_avaota_f2_ov13850_uvc_720p1080p1440p30_release_nor.img`，将结果与清单中同名文件对照。
3. 让开发板进入 FEL 下载模式。若有串口，可重启后打断 U-Boot 自动启动，在 U-Boot 命令行执行 `efex`。用 LYNX 选择对应开发板端口和 NOR 镜像，完成烧录后保持 USB 连接到 Windows。
4. 在 OBS 添加「视频采集设备」，选择 **Avaota F2 OV13850**。将「分辨率/FPS 类型」设为「自定义」，视频格式选 MJPEG，帧率选 30。修改设备属性里的分辨率即可切换，调整画布大小只会缩放预览。
5. 换档时有短暂停顿。主机打开摄像头才开始采集。没有画面时先关闭其他预览软件，确认 USB 设备没有被直通到虚拟机，再按[串口检查步骤](test/README.md)排查。

## 从 Tina V861 v1.1 编译

以下命令在 Ubuntu 执行。使用全新的 SDK，现有工程请先备份。源码包与 Git 分支任选其一。源码包解压后将 `p` 设为含有 `source`、`test` 的目录，跳过克隆命令即可。工程路径请避免空格。

```bash
git clone --branch uvc-ov13850 --single-branch https://github.com/dshanpi/avaota-f2-patches.git "$HOME/avaota-f2-uvc"
p="$HOME/avaota-f2-uvc"
(cd "$p" && sha256sum -c SHA256SUMS)
cd "$HOME/tina-v861-v1.1"
cp -a "$p/source/." ./
```

也可在原始 SDK 根目录使用以下补丁代替上面的 `cp -a`。选择一种即可。补丁仅覆盖 SDK 侧文件，仍需保留仓库的 `test/uvc` 和 `source` 供最后打包使用。

```bash
git apply --check --whitespace=nowarn "$p/patches/avaota-f2-uvc-ov13850.patch"
git apply --whitespace=nowarn "$p/patches/avaota-f2-uvc-ov13850.patch"
```

完成覆盖或打补丁后，在 SDK 根目录依次执行。**必须执行最后的 install.sh，并烧录该步骤完成后的镜像**。第一次构建提供工具链、MPP 和 ISP 库，打包脚本再编译应用、重建 rootfs、核对程序和启动脚本并重新打包。

```bash
./build.sh autoconfig -i v861 -o openwrt -b avaota_f2 -n nor -k linux-6.6-xuantie -a riscv32
./build.sh loadconfig
./build.sh openwrt_rootfs defconfig
./build.sh
bash "$p/test/uvc/install.sh"
sha256sum out/v861_linux_avaota_f2_uart0_nor.img
```

脚本临时将程序放入 OpenWrt 的 `files/usr/bin/f2-uvc`，打包完成时移除临时副本。若重新构建 rootfs，请再次执行 `install.sh`。程序可以单独[复编与验证](test/README.md)。

## 目录与改动

| 目录或文件 | 内容 |
|---|---|
| [source](source/) | 按 SDK 相对路径组织的 13 个文件，含板级配置、OV13850 驱动、ISP610 参数、模块打包和启动脚本 |
| [patches](patches/) | 相对于 Tina V861 v1.1 原始 SDK 的完整覆盖差异 |
| [test/uvc](test/uvc/) | 板端 UVC 程序源码、编译和固件打包脚本 |
| [test/windows](test/windows/) | Windows Media Foundation 连续切换测试源码 |
| [source-manifest.json](source-manifest.json) | SDK 侧文件路径和 SHA-256 |
| [SHA256SUMS](SHA256SUMS) | 仓库源码、文档与补丁的校验清单。Release 附件有独立清单 |

`board.dts` 选择 OV13850、MIPI 接口和 USB 设备模式相关配置。内核和 OpenWrt 配置启用传感器、UVC 模块和编码依赖。启动脚本 `S00mpp` 加载摄像头模块，`load_script.conf` 取消开机启动 ADB，`S51uvc` 设置 USB 描述符并守护 UVC 应用。

在一块开发板和一台 Windows 主机上完成两轮共 240 次切换，4,114 帧全部通过尺寸检查和解码。进程异常退出会触发 USB 重连，部分软件需重新打开预览。测试条件、偶发延迟与限制见[验证报告](docs/validation.md)。

为复现已测固件，保留了构建时的板级配置，包括 I²C 工具和未启用的 GC2093 模块定义。UVC 镜像选用 OV13850。原始 SDK 与本分支的具体差异见[完整补丁](patches/avaota-f2-uvc-ov13850.patch)。

本版本用于开发板演示与二次开发，保留串口 root 控制台和 SDK 示例 USB 标识 `1f3a:100d`。产品化前请配置适合产品的访问控制及 USB 标识。
