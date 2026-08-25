# 硬件、网络与目标机

实测记录。未知项写"未知"，不得用相近机型、sample 默认值或 Windows 历史副本补空白。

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

## 目标机环境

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

### 已作废：机身 USB / RNDIS 主链路

```text
电脑 USB -> M4D 机身 USB -> RNDIS -> 妙算 3
```

不再用于物理电机或飞行：连接会触发整机 arrest-flying（PSDK `0x1D000000C8`、Pilot 2 `0x16200101`），解除必须拔线**并重启飞行器**。macOS 也不支持这条链路，`en3/en4` 恒为 `status: inactive`。Assistant 2 模拟器是显式例外，但必须卸桨并用 `--sim`。

### 当前地面开发方案

```text
妙算 3 USB-C
  -> 普通 USB-C 扩展坞（Realtek 以太网）
  -> 网线 -> 路由器 -> Mac/电脑

妙算 3 eth0 = 192.168.8.8（DHCP，UP，主用）
M4D 机身 USB = 空置
```

验收结论：

- [x] `eth0` UP，`192.168.8.8` 可 ICMP/SSH。
- [x] 机身 USB 空置时不触发 arrest-flying。
- [x] SSH 与物理飞控链路可同时工作 —— 这是旧方案做不到的。
- [x] 扩展坞可独立给妙算 3 供电，飞机不开机也能 SSH、编译、传文件。
- [x] 普通 USB-C 扩展坞的 Realtek 网卡实测可用。
- [x] **雷电 5 扩展坞不可用**：妙算 3 是 USB 3.0 主机，协商失败时妙算 3 不亮、网口 inactive。

### 三张网卡

| 接口 | 地址 | 来源 | 用途 |
|---|---|---|---|
| `eth0` | `192.168.8.8` | USB-C 扩展坞，UP | 地面开发主链路 |
| `rndis0` | `192.168.42.2` | E-Port 内部 | 注意**不是**官方示例的 `.120` |
| `l4tbr0` | `192.168.55.1` | L4T USB 网桥 | 系统桥接，非主链路 |

不要套用 M400 的 E1/E2/E3 地址。

### M7 飞行联网（待实施）

飞行时拖不了网线，妙算 3 必须改用 USB WiFi。DJI V17 更新说明指定适配 `RTL8852BU` 和 `RTL88X2BU`。

**采购时必须让卖家确认实际芯片** —— 同一外观/型号可能换芯。未在妙算 3 验证驱动、连接稳定性和供电前不得进入 M7。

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
