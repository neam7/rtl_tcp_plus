<p align="center">
<a href="../README.md">English</a> ·
<a href="README_ES.md">Español</a> ·
<a href="README_IT.md">Italiano</a> ·
<a href="README_FR.md">Français</a> ·
<a href="README_PT.md">Português</a> ·
<a href="README_JA.md">日本語</a> ·
<b>中文</b>
</p>

# rtl_tcp_plus

一个面向 RTL-SDR（包括支持 HF 的 RTL-SDR Blog V4）的流媒体服务器。它像 SpyServer 一样，只发送频段中**窄而已滤波的一小段**，
而不是全部原始 IQ。目标是做一个通过 Wi-Fi 也能保持流畅、并覆盖接收器所能到达的所有频段的远程接收机，供
[DX Pocket](../../DXPocket) 和任何其他 SpyServer 客户端使用。

许可证：BSD 三条款（见 `LICENSE`）。从零编写，没有使用其他项目的代码。

## 目录

**[第 1 部分 · 在 Linux 上安装](#p1)**
1. [你需要什么](#p1-1)
2. [安装 RTL-SDR Blog 驱动和 `rtl_tcp`](#p1-2)
3. [编译并安装 `rtl_tcp_plus`](#p1-3)
4. [运行](#p1-4)
5. [让它一直运行](#p1-5)
6. [连接 DX Pocket](#p1-6)
7. [网络与安全](#p1-7)
8. [故障排除](#p1-8)

**[第 2 部分 · 技术说明](#p2)**
1. [为什么要做](#p2-1)
2. [设计](#p2-2)
3. [信号路径](#p2-3)
4. [窗口与重新调谐](#p2-4)
5. [协议](#p2-5)
6. [选项](#p2-6)
7. [状态](#p2-7)
8. [测量结果](#p2-8)
9. [编译与测试](#p2-9)

---

<a id="p1"></a>
# 第 1 部分 · 在 Linux 上安装

下面的步骤适用于 Debian、Ubuntu 和 Raspberry Pi OS（`apt`）；也列出了 Fedora 和 Arch 的软件包名。服务器已用真实的
RTL-SDR Blog V4，从局域网中的另一台机器上测试过（见[状态](#p2-7)）。本部分的 Linux 命令遵循各驱动的说明和本项目的
`Makefile`；并非每一条都为这份指南重新运行过，如果有哪条失败，请告诉我们。

<a id="p1-1"></a>
## 1.1 你需要什么

- 一台 Linux 电脑或开发板（像 Raspberry Pi 这样的 ARM64 理论上可以；它的 CPU 占用**尚未测量**），并与手机在同一网络。
- 一个 RTL-SDR 接收器。要在 **RTL-SDR Blog V4** 上使用 HF（低于 28.8 MHz），需要驱动的 Blog 版本。
- C 编译器、`make`、`git`、`cmake` 以及 `libusb` 头文件。

```
# Debian, Ubuntu, Raspberry Pi OS
sudo apt update
sudo apt install build-essential git cmake pkg-config libusb-1.0-0-dev

# Fedora
sudo dnf install gcc make git cmake pkgconf-pkg-config libusb1-devel

# Arch
sudo pacman -S base-devel git cmake libusb
```

<a id="p1-2"></a>
## 1.2 安装 RTL-SDR Blog 驱动和 `rtl_tcp`

`rtl_tcp_plus` 不直接与 USB 接收器通信：它读取本机的 `rtl_tcp`，后者带有 GPL 的 `librtlsdr`。请使用 **RTL-SDR Blog**
分支，这样 V4 的上变频器（HF）才能工作。

如果你从发行版安装了 `rtl-sdr`，请先删除，免得它盖住 Blog 版本：

```
sudo apt purge ^librtlsdr
sudo apt remove rtl-sdr
```

然后编译并安装 Blog 驱动：

```
git clone https://github.com/rtlsdrblog/rtl-sdr-blog
cd rtl-sdr-blog
mkdir build && cd build
cmake ../ -DINSTALL_UDEV_RULES=ON
make
sudo make install
sudo cp ../rtl-sdr.rules /etc/udev/rules.d/
sudo ldconfig
```

不让内核把接收器当作电视棒使用，然后拔下再插上（或重启）：

```
echo 'blacklist dvb_usb_rtl28xxu' | sudo tee /etc/modprobe.d/blacklist-dvb_usb_rtl28xxu.conf
```

检查接收器是否正常：

```
rtl_test -t
```

<a id="p1-3"></a>
## 1.3 编译并安装 `rtl_tcp_plus`

```
git clone https://github.com/neam7/rtl_tcp_plus.git
cd rtl_tcp_plus
make                  # build/rtl_tcp_plus
make test             # 滤波器和调谐器的单元测试
sudo make install     # /usr/local/bin/rtl_tcp_plus   (用 PREFIX=... 修改)
```

只需要 C 编译器、`libm` 和 pthreads。

<a id="p1-4"></a>
## 1.4 运行

两个程序，在两个终端里运行（或者让[监控脚本](#p1-5)来做）：

```
rtl_tcp -a 127.0.0.1 -p 1234      # 接收器；只能从本机访问
rtl_tcp_plus -p 5555              # SpyServer 客户端连接这里
```

`rtl_tcp_plus -h` 会列出选项（[选项](#p2-6)）。只有客户端正在接收时才会打开接收器。它**一次只服务一个客户端**；第二个客户端要等
第一个离开。

<a id="p1-5"></a>
## 1.5 让它一直运行

`contrib/rtl-tcp-monitor.sh` 会同时启动 `rtl_tcp`（仅本机）和 `rtl_tcp_plus`，任何一个停止后，10 秒后两者一起重启。
复制它，修改开头的路径（`RTL_TCP`、`RTL_TCP_PLUS`，以及指向作者个人主目录的 **`LOG`**），并设为可执行：

```
sudo install -m 755 contrib/rtl-tcp-monitor.sh /usr/local/bin/rtl-tcp-monitor.sh
```

要开机自动启动，可以用 `systemd` 单元（这是示例，这里没有测试），保存为 `/etc/systemd/system/rtl-tcp-plus.service`：

```
[Unit]
Description=rtl_tcp 和 rtl_tcp_plus（供 DX Pocket 使用）
After=network-online.target
Wants=network-online.target

[Service]
ExecStart=/usr/local/bin/rtl-tcp-monitor.sh
Restart=always

[Install]
WantedBy=multi-user.target
```

```
sudo systemctl daemon-reload
sudo systemctl enable --now rtl-tcp-plus
```

脚本需要 `bash` 4.3 或更高版本（`wait -n`）。

<a id="p1-6"></a>
## 1.6 连接 DX Pocket

在 DX Pocket 中打开 **Remote SDR**，选择 **Airspy** 键（SpyServer），输入电脑的地址，例如 `spy://192.168.1.50:5555` 或
`192.168.1.50:5555`。不要用 RTL-SDR 键（`rtl://`）：那个是给不带本服务器的普通 `rtl_tcp` 用的。

<a id="p1-7"></a>
## 1.7 网络与安全

- `rtl_tcp_plus` 监听电脑的**所有**网络接口，并且**没有密码，也没有加密**。请在家庭网络中使用，或通过 WireGuard 之类的 VPN 使用。
  **不要在路由器上转发 5555 端口。**
- `rtl_tcp` 必须保持在 `127.0.0.1`，这样原始数据流不会暴露出去。
- 如果使用防火墙，只对自己的网络开放该端口，例如用 `ufw`：

```
sudo ufw allow from 192.168.1.0/24 to any port 5555 proto tcp
```

<a id="p1-8"></a>
## 1.8 故障排除

| 现象 | 检查什么 |
|---|---|
| `rtl_test` 提示 `usb_claim_interface error -6`，或找不到设备 | 内核驱动占用了接收器：按 1.2 步骤做 `blacklist`，拔插接收器，或重启。 |
| 只有 root 才能用 | 缺少 udev 规则：把 `rtl-sdr.rules` 复制到 `/etc/udev/rules.d/`，再重新插入接收器。 |
| V4 上没有 HF | 你用的是发行版的 `rtl_tcp`，不是 Blog 版。用 `which rtl_tcp` 检查，并按 1.2 重新安装。 |
| DX Pocket 连不上 | 它在运行吗？`ss -ltnp \| grep -E '1234\|5555'` 应该显示两个端口。同一网络吗？防火墙呢？ |
| 声音断续，或瀑布图很慢 | 保持默认的 `-r 1024000`。Wi-Fi 较弱时，把电脑靠近一些，或改用网线。 |
| 第二部手机连不上 | 一次只有一个客户端：等第一个离开。 |

---

<a id="p2"></a>
# 第 2 部分 · 技术说明

<a id="p2-1"></a>
## 2.1 为什么要做

`rtl_tcp` 会发送接收器产生的每一个采样：240 kHz 时是 3.8 Mbit/s，宽带 FM 时是 15 Mbit/s。Wi-Fi 一旦停顿一秒，数据流就会迟到，
瀑布图就会爬行。在接收器旁边做滤波和抽取的服务器，发送量少 5 到 20 倍，并且可以在不触碰硬件的情况下，在已捕获的频段内重新调谐
（默认速率下约 800 kHz）。

<a id="p2-2"></a>
## 2.2 设计

```
RTL-SDR --USB--> rtl_tcp（RTL-SDR Blog 版本，未修改，GPL）
                   | localhost, 1.024 MS/s (-r), 8 位 IQ
                   v
              rtl_tcp_plus (BSD-3)  --Wi-Fi-->  SpyServer 客户端
                 u8 -> float
                 软件调谐器 (NCO)        src/nco.c
                 半带抽取器              src/decimator.c
```

`rtl_tcp` 有意保持为独立程序：它带有 GPL 的 `librtlsdr`，通过套接字与它通信，可以让这份代码保持在自己的许可证之下。
V4 上的 HF 能工作，是因为 Blog 版的 `rtl_tcp` 会控制上变频器。

| 文件 | 作用 |
|---|---|
| `src/main.c` | 选项与启动。 |
| `src/rtlsrc.c` | 通过 `rtl_tcp` 访问接收器：连接、读取 12 字节问候、发送命令、读取 IQ。 |
| `src/nco.c` | 软件调谐器：把已捕获频段内的信号移到 0 Hz；相位连续，所以重新调谐不会有咔嗒声。 |
| `src/decimator.c` | 1 到 8 级二分之一半带级联；滤波器保留自己的状态，所以任何块大小都得到相同的数据流。 |
| `src/spyserver.c` | SpyServer 协议、数据流线程和发往客户端的队列。 |

<a id="p2-3"></a>
## 2.3 信号路径

1. 从 `rtl_tcp` 读取每块 16384 字节（8192 个复数采样）的无符号 8 位 IQ。
2. 转成 float，范围大约是 -1 到 1。
3. 与 NCO 混频：目标信号移到 0 Hz。
4. 按客户端要求的次数做 2 抽取（最多 7 级）。
5. 以 8 位或 16 位 IQ 发送，并带上客户端设定的数字增益。

发送的 IQ 速率等于接收器速率右移级数：1.024 MS/s 依次得到 512、256、128 kS/s，以此类推。

<a id="p2-4"></a>
## 2.4 窗口与重新调谐

接收器以固定速率运行（除非另行指定，为 1.024 MS/s），客户端在其中移动时它保持不动；这种移动就是软件混频器。可用窗口是中心两侧
各接收器速率的 39 %，并且接收器被调谐到离目标信号该速率 1/8 的位置，这样它的直流尖峰不会挡路。只有目标信号靠近窗口边缘时，
才会重新调谐接收器。

`-r` 设置接收器速率。设为 2.048 MS/s 时，调谐器会放进约 2 MHz，因此你所听电台周围的强台会让它过载。下面是在一个微弱的本地 FM
电台旁边有强台的情况下测得的（RTL-SDR Blog V4，每项三次）：

| 接收器速率 | 包络下陷 | FM 信号标准差 |
|---|---|---|
| 2.048 MS/s | 6.9 到 7.1 % | 82 kHz（主要是噪声） |
| 1.024 MS/s | 2.3 到 2.4 % | 39 kHz |

较低速率的代价是，重新调谐接收器之前的窗口约为 800 kHz，而不是 1.6 MHz；对于 HF 和业余无线电频段，这已经足够。

<a id="p2-5"></a>
## 2.5 协议

**面向接收器（`rtl_tcp`）：** 一条命令是一个字节加一个大端序 32 位数值。

| 字节 | 命令 |
|---|---|
| `0x01` | 频率 |
| `0x02` | 采样率 |
| `0x03` | 增益模式（1 = 手动） |
| `0x05` | 频率校正（ppm） |
| `0x08` | AGC 模式 |
| `0x0d` | 按索引设置调谐器增益 |
| `0x0e` | 偏置器 Bias tee（已定义，未使用） |

**面向客户端（SpyServer）：** 版本 2.0.1700（代码写作 `(2 << 24) | 1700`），小端序。客户端发送 HELLO；服务器回答 DEVICE_INFO
（设备类型 3，RTL-SDR）和 CLIENT_SYNC；客户端发送设置（IQ 格式、频率、抽取、增益、数字增益、开始流传输）；随后返回 IQ 消息
（8 位为类型 100，16 位为 101）。PING 会得到回应。一次只有一个客户端；数据流带有队列，跟不上的客户端会收到最新的数据，
而不是越来越长的延迟（被丢弃的块会被计数，并在客户端离开时记录下来）。

<a id="p2-6"></a>
## 2.6 选项

| 选项 | 含义 | 默认值 |
|---|---|---|
| `-p port` | SpyServer 客户端连接的端口 | 5555 |
| `-H host` | 带有接收器的 `rtl_tcp` 所在主机 | 127.0.0.1 |
| `-P port` | 它的端口 | 1234 |
| `-g step` | 调谐器固定增益档位；省略时为自动 | 自动 |
| `-r rate` | 接收器采样率，225001 到 2400000 | 1024000 |
| `-G steps` | 调谐器有多少个增益档位 | 29（R820T、R828D） |
| `-c ppm` | 频率校正，启动时发送 | 0 |
| `-f hz` | 起始频率 | 98000000 |
| `-m hz`、`-M hz` | 可调谐的最低和最高频率 | 500000 和 1766000000 |

<a id="p2-7"></a>
## 2.7 状态

| 部分 | 状态 |
|---|---|
| 半带抽取器级联（1 到 8 级二分之一） | 已完成，已测量 |
| 软件调谐器（NCO） | 已完成 |
| 通过 localhost 读取 `rtl_tcp` | 已完成，用假的 `rtl_tcp` 测试过 |
| SpyServer 协议：hello、设备信息、sync、ping、设置、8 位和 16 位 IQ | 已完成，用测试客户端和 DX Pocket 测试过 |
| 增益档位，固定或自动，转发给 `rtl_tcp` | 已完成；使用 rtl_tcp 的 `set tuner gain by index` 命令（0x0d），已在 Blog 版 `rtl_tcp` 上看到有效（在 40 m 上，从档位 0 到 28，电平上升约 20 dB） |
| ppm（`-c`） | 启动时转发 |
| 偏置器 Bias tee、多个客户端、用于瀑布图的宽 FFT | 未完成 |
| 真实的 RTL-SDR Blog V4，从局域网内另一台机器（2026-12-22） | 可用：FM、40 m、WWV 10 MHz（载波在 +8 Hz）、20 m；256 kS/s 稳定，中断最长 90 ms |
| 在 ARM64 Linux 开发板上运行及其 CPU 占用 | 未测量 |

<a id="p2-8"></a>
## 2.8 测量结果

测试信号经过 2.048 MS/s 到 256 kS/s 的路径（3 级）：

| 项目 | 结果 |
|---|---|
| 通带内的单音（90 kHz） | 0.000 dB |
| 从 170 kHz 折入的混叠 | -84.5 dB |
| 从 600 kHz 折入的混叠 | -150 dB |
| 强 20 dB 的邻近信号，调谐之后 | 比目标信号低 65 dB（抑制 85 dB） |
| 任意块大小 | 输出相同 |
| CPU，整条路径，2.048 MS/s 输入 | 约为一个 Apple silicon 核心的 1 %；**未在 ARM 开发板上测量** |

连接了一个客户端时，整个服务器在那台 Mac 上约占一个核心的 1.5 % 和 1.6 MB 内存。
这些是合成单音，不是天线信号。

<a id="p2-9"></a>
## 2.9 编译与测试

```
make                 # build/rtl_tcp_plus
sudo make install    # /usr/local/bin/rtl_tcp_plus (用 PREFIX=... 修改)
make test            # 滤波器和调谐器的单元测试
make bench           # 信号路径的 CPU 开销
python3 tests/spy_test.py [接收器速率]   # 针对假 rtl_tcp 的整条链路测试（需要 python3 和 numpy）
```

`tests/fake_rtl_tcp.py` 是该测试用的假接收器。许可证：BSD 三条款。
