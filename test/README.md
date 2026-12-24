# OV13850 USB 摄像头测试

烧录 [v0.4.0 固件](https://github.com/dshanpi/avaota-f2-patches/releases/tag/v0.4.0) 后即可使用，无需在板上手动启动应用。测试前先关闭其他摄像头预览程序。OBS 使用步骤见[首页](../README.md)。

## Windows 录像和解码

Windows FFmpeg 验证命令，使用支持 DirectShow 的版本。仅列举格式的第一条命令会在列完后退出。

```powershell
ffmpeg -hide_banner -list_options true -f dshow -i "video=Avaota F2 OV13850"
foreach ($size in "1280x720","1920x1080","2560x1440","1280x720") {
    $file = "$size-$(Get-Date -Format HHmmss).mkv"
    ffmpeg -hide_banner -f dshow -rtbufsize 32M -video_size $size -framerate 30 -vcodec mjpeg -i "video=Avaota F2 OV13850" -t 10 -an -c:v copy $file
    ffmpeg -v error -xerror -i $file -f null -
}
```

## 串口检查

115200 8N1。启动脚本按 function_name 查找 UVC 输出节点。摄像头由主机打开时才开始采集。

```sh
cat /sys/class/udc/*/state /sys/class/udc/*/current_speed
lsmod | grep -E 'ov13850|usb_sunxi_f_uvc'
tail -30 /tmp/f2-uvc.log
dmesg | tail -30
```

## 进程异常恢复

启动脚本只运行一个守护进程。UVC 应用退出后，它保存上一次日志，断开 USB 约一秒，再重新连接并启动应用。Windows 可能需要关闭再打开原预览窗口。正常换档不会重启进程或重新枚举 USB。需要手动停用时请用下列命令，否则直接结束应用会触发恢复。

```sh
/etc/init.d/S51uvc stop
/etc/init.d/S51uvc start
pidof f2-uvc
grep '^uvc:' /tmp/f2-uvc.log | tail -10
```

异常退出时，/tmp/f2-uvc.restart 记录最近一次退出码和系统运行时间，/tmp/f2-uvc.prev 保存上一轮日志。重启开发板后清空。此机制处理应用退出，不检测进程卡死、硬件断线或内核故障。服务运行期间将高于 4 的内核控制台日志级别降至 4，减少串口输出对 USB 时序的影响。可用 dmesg 查看内核日志，正常停服务时恢复原日志级别。

## Windows 连续切换分辨率

[uvc-switch.cpp](windows/uvc-switch.cpp) 使用 Windows Media Foundation。在安装了带 Media Foundation 头文件和导入库的 MinGW-w64 或 TDM-GCC 的 Windows 上打开 PowerShell，切换到仓库根目录。也可直接下载 Release 中的 `uvc-switch.exe`，在其所在目录运行后两条命令。

```powershell
cd test/windows
g++ -O2 -std=c++17 uvc-switch.cpp -o uvc-switch.exe -lmfplat -lmf -lmfreadwrite -lmfuuid -lole32 -luuid
.\uvc-switch.exe 120 31
.\uvc-switch.exe 120 3
```

第一项参数是切换次数，第二项是每档读取的帧数。程序只打开一次设备，按 720P → 1080P → 2K → 720P → 2K → 1080P → 720P 循环。首次打开不算切换。每次检查 JPEG 起止标记与帧内宽高，输出首帧耗时、最大读取间隔、错误数和短时间内按时间戳估算的帧率。三帧样本只用于换档压力测试，评估实际帧率请做连续录像。

两次正常结束时分别显示 `switches=120 total_frames=3751 errors=0` 和 `switches=120 total_frames=363 errors=0`，进程返回码为 0。该工具不保存画面，也不做完整解码。上面的 FFmpeg 命令可单独验证解码。详见[实测记录](../docs/validation.md)。

## 单独编译板端程序

在按[主页步骤](../README.md)覆盖 SDK 并完成首次构建之后，从 SDK 根目录运行。下例假定分支检出到 `~/avaota-f2-uvc`。

```bash
cd ~/tina-v861-v1.1
p="$HOME/avaota-f2-uvc"
bash "$p/test/uvc/build-app.sh"
file "$p/test/uvc/f2-uvc"
```

`f2-uvc` 是板端 RISC-V 程序，Release 中的板端应用包同时提供对应的 `S51uvc`。将应用编入固件请执行 `bash "$p/test/uvc/install.sh"`。脚本会再次编译应用，校验 rootfs 中的文件并打包。

## 故障定位

- 找不到摄像头时，确认 `state` 为 `configured`，`current_speed` 为 `high-speed`。检查 USB 线、OTG 口和虚拟机 USB 直通设置。
- 已识别但无画面时，检查 `pidof f2-uvc`、传感器模块、排线方向和日志中的 `uvc: stream`、`uvc: sent`。
- 串口停流日志中的 `run` 和 `total_dropped` 是当前进程的累计采集段数与应用丢帧数，进程重启后清零。
