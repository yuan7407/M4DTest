## 设备与版本
| 设备/软件 | 实测 | 说明 |
|---|---|---|
| Matrice 4D | `V17.02.05.21` | 机型枚举 `1000` |
| 妙算 3 | `17.00.0101` | Jetson Orin NX / AArch64 |
| 挂载位置 | Extension Port | 枚举 `8`；M4D 只有单 E-Port |
| PSDK | tag `3.16.0` / commit `9af0853…` | 固定版本 |
| PSDK 运行时 | `V3.16.0-beta.0-build.2338 Mar 11 2026` | |
| 遥控器 | 固件 `01.64.0820` | **型号待补录** |
| Pilot 2 | **App 版本待补录** | 坐标只从 Pilot 2 读 |
| 飞行电池 | `37.03.01.42` | |
| 系统预装 PSDK | `3.12.0`，`/usr/lib/` | 过旧，**禁止使用** |
## 目标机环境（妙算3）
| 项 | 实测 |
|---|---|
| 平台 | NVIDIA Jetson Orin NX / AArch64 |
| 系统 | Ubuntu 20.04.6 LTS / `5.10.192-tegra` |
| CUDA / cuDNN / TensorRT | 11.4 / 8.6.0 / 8.5.2（JetPack 5.1.x） |
| GCC / CMake / Python | 9.4.0 / 3.16.3 / 3.8.10 |
| 内存 | 14 Gi + 28 Gi swap |
| 工作区 | `/open_app/DC_M4D_Dev`（旧 `/open_app/bladehawk` 已作废） |

镜像是精简版，很多常用包不在，编译时缺依赖属预期。四条会卡人的约束见 [根 README](../README.md#妙算-3-上会卡人的四件事)：无 sudo、无 curl、`/home` 只有 8.7 G、脚本必须 LF。

TensorRT engine 绑死硬件和版本，别处编译的搬不过来 —— 后续 AI 缺陷识别必须在这台机器上开发。好消息是 MVP 和 AI 阶段共用同一环境，不用中途搬家。

## 网络
### 当前地面开发方案
```
妙算 3 USB-C -> 普通 USB-C 扩展坞（Realtek 以太网）-> 网线 -> 路由器 -> 电脑

妙算 3 eth0 = 192.168.8.8（DHCP，UP，主用）
M4D 机身 USB = 空置
```

验收结论：

- [x] `eth0` UP，`192.168.8.8` 可 ICMP/SSH。
- [x] 机身 USB 空置时不触发 arrest-flying。
- [x] SSH 与物理飞控链路可同时工作 —— 这是旧方案做不到的。
- [x] 扩展坞可独立给妙算 3 供电，飞机不开机也能 SSH、编译、传文件。
- [x] 普通 USB-C 扩展坞的 Realtek 网卡实测可用。
- [x] **雷电扩展坞不可用**：妙算 3 是 USB 3.0 主机，协商失败时妙算 3 不亮、网口 inactive。
### 三张网卡

| 接口 | 地址 | 来源 | 用途 |
|---|---|---|---|
| `eth0` | `192.168.8.8` | USB-C 扩展坞，UP | 地面开发主链路 |
| `rndis0` | `192.168.42.2` | E-Port 内部 | 注意**不是**官方示例的 `.120` |
| `l4tbr0` | `192.168.55.1` | L4T USB 网桥 | 系统桥接，非主链路 |

不要套用 M400 的 E1/E2/E3 地址。

### 飞行时妙算 3 不需要联网

之前记录写成"M7 必须先有 USB WiFi 网卡"，这是错的，已纠正。

妙算 3 与遥控器 Pilot 之间走的是 **DJI SDR / 4G 增强图传链路**，不是 IP 网络（[官方产品概述](https://developer.dji.com/doc/payload-sdk-tutorial/en/manifold-quick-start/manifold-development-introduction/manifold-product-overview.html)）。应用打成 DPK 装进妙算 3 之后，可以在 Pilot 或 FlightHub 2 上启动、停止、查看运行状态（[应用管理](https://developer.dji.com/doc/payload-sdk-tutorial/en/manifold-quick-start/manifold-platform-capabilities/application-management.html)），Widget 控件也在 Pilot 界面上渲染，操作员在遥控器上直接按（[自定义控件](https://developer.dji.com/doc/payload-sdk-tutorial/en/function-overview/basic-function/custom-widget.html)）。

所以飞行时的操作入口是**遥控器**，不是 SSH。`eth0` 那条扩展坞网线只服务地面开发：SSH、编译、传文件、装 DPK。飞前拔掉即可，本来也不可能一边飞一边开发。

妙算 3 上还有官方 CLI 工具 `dji_app_ctl`，可以安装、更新、卸载、启停应用和查状态（[系统工具](https://developer.dji.com/doc/payload-sdk-tutorial/en/manifold-quick-start/manifold-platform-capabilities/system-tools.html)），地面部署用它比手工摆文件可靠。

> 上述官方内容为转述，非原文引用。

### USB WiFi：可选增强，不是 M7 门禁

`RTL8852BU` / `RTL88X2BU` 这两个芯片型号来自 DJI V17 更新说明，兼容性信息本身有效，采购时仍要让卖家确认**实际芯片**（同一外观可能换芯）。

但它解决的是另一类需求，不是放飞前提：

- 飞行中想交互式 SSH 上妙算 3 看实时日志
- 应用自身要访问外网（云端上传、NTP、OTA）

这两件当前都不需要。日志由 `--log` 落盘，飞后取。

### 官方推荐的 USB hub

官方[快速上手文档](https://developer.dji.com/doc/payload-sdk-tutorial/en/manifold-quick-start/quick-demo.html)点名 UGREEN CM512 Type-C Hub 和 Anker A8380 553 PowerExpand 8-in-1，并说明妙算 3 的 USB-C 口**不支持显示输出**。我们实测可用的普通 Realtek 扩展坞与这个方向一致；雷电扩展坞的失败也说明"能插上"不等于"能协商"。

## 妙算 3 真源

```text
工作区    /open_app/DC_M4D_Dev
应用      /open_app/DC_M4D_Dev/m5_takeoff_land/
            main.c  CMakeLists.txt  run.sh  app_json/  widget_file/  config/
验证存档  main.c.M5_PASSED  main.c.M6_PASSED
PSDK      /open_app/DC_M4D_Dev/Payload-SDK
日志      /open_app/DC_M4D_Dev/run_*.{clean,full}.log
```

妙算 3 是唯一真源。Mac 提交源码前必须从这里拉取；Windows 历史副本不得用于提交或实现判断。

## 厂家资料

位于 `妙算3-厂家工具包/`，DJI 的一手资料，gitignored，不对外分享：

- `Manifold_3_Release_Notes_cn.pdf` —— 参考组合、升级说明、USB WiFi 芯片范围
- `Manifold_3_User_Manual_v1.2_zh-cn.pdf` —— M4D 支架/接线、固件升级、DPK 管理、单应用运行与热插拔限制
- `妙算白皮书.pdf` —— AArch64、JetPack、SSH、应用凭证、DPK、PSDK 初始化
- `机载算力白皮书.pdf` —— AI 算力路线，不作为飞控入口
- `妙算开发文档.docx` —— 开发资料入口
- 5 段培训视频（安装方法、基本功能、AI 编码助手、自动探索建模、违停检测部署）
