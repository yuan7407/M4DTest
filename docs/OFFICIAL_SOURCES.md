# DJI 官方来源与证据记录

调研日期：2026-07-29。在线结论优先使用 DJI 官方开发站和 `dji-sdk` 官方 GitHub 组织；本地厂家资料保留文件名与页码，便于复核。

## 1. 核心结论矩阵

| 结论 | 官方/固定版本证据 | 项目处理 |
|---|---|---|
| PSDK 固定版本为 3.16.0 | [PSDK 3.16.0 Release](https://github.com/dji-sdk/Payload-SDK/releases/tag/3.16.0) | 固定 tag 与 commit，不跟随 `master` |
| 3.15.0 增加 M4D/4TD Pilot 版本 + 妙算 3 支持 | [PSDK 3.15.0 Release](https://github.com/dji-sdk/Payload-SDK/releases/tag/3.15.0) | 首个 MVP 采用 RC/Pilot 形态 |
| 3.13.0 面向 M4D Dock 版本并暂不支持 Pilot | [PSDK 3.13.0 Release](https://github.com/dji-sdk/Payload-SDK/releases/tag/3.13.0) | 不混用 Dock 与 Pilot 路线；旧组合的 M400 误报已关闭 |
| M4D 飞控功能需搭配妙算 3 | [DJI 飞行控制教程](https://developer.dji.com/doc/payload-sdk-tutorial/cn/advanced-function/flight-control.html) | 选择妙算 3 本机 PSDK；当前 FlightController 尚未放行 |
| 妙算 3 使用 AArch64 PSDK 环境 | [妙算 3 开发](https://developer.dji.com/doc/payload-sdk-tutorial/cn/manifold-quick-start/manifold-devlopment.html) | 妙算 3 原生或 Ubuntu 交叉编译；Windows 负责当前 RNDIS 联调 |
| sample 需要应用凭证 | [运行 Sample](https://developer.dji.com/doc/payload-sdk-tutorial/cn/manifold-quick-start/run-sample-code.html) | 只保留占位模板，不提交真实值 |
| 妙算应用以 DPK 交付 | [打包 DPK](https://developer.dji.com/doc/payload-sdk-tutorial/cn/manifold-quick-start/build-dpk.html) | 校验 `platform`、应用 ID、版本和静态依赖 |
| M3 Core 身份/机型证据已通过 | 2026-07-29 固定版本实机日志 | `DjiCore_Init`/认证、`manifold3`、Matrice 4D、`Extension Port`、`V17.02.05.21`；没有调用 FlightController 或申请控制权 |

## 2. 固定源码与运行证据

### 2.1 版本

- [Payload-SDK tag 3.16.0](https://github.com/dji-sdk/Payload-SDK/tree/3.16.0)
- Commit：[`9af08536df3671ed77aee02f1f2e4173b0e0f558`](https://github.com/dji-sdk/Payload-SDK/commit/9af08536df3671ed77aee02f1f2e4173b0e0f558)
- 实机运行版本：`V3.16.0-beta.0-build.2338 Mar 11 2026`

### 2.2 飞控接口

[3.16.0 `dji_flight_controller.h`](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/psdk_lib/include/dji_flight_controller.h)确认：

- `DjiFlightController_Init(T_DjiFlightControllerRidInfo)`：控制前必须报告正确 RID 信息。
- `DjiFlightController_ObtainJoystickCtrlAuthority()` / `Release...()`：控制权管理。
- `DjiFlightController_StartTakeoff()`：地面请求自动起飞。
- `DjiFlightController_StartLanding()` / `CancelLanding()`：普通降落及取消。
- `DjiFlightController_StartConfirmLanding()`：通用注释描述约 0.7 m 的确认阶段。
- `DjiFlightController_StartForceLanding()`：忽略智能降落，官方提示可能导致坠机。
- `DjiFlightController_EmergencyStopMotor()`：空中使用有坠机风险。

后两项在首个 MVP 禁用。当前所有 FlightController、订阅、控制权、电机和实飞接口均未放行。

### 2.3 数据订阅

[3.16.0 `dji_fc_subscription.h`](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/psdk_lib/include/dji_fc_subscription.h)确认：

- `STATUS_FLIGHT` 区分电机静止、地面电机旋转和空中。
- `STATUS_DISPLAYMODE` 提供起飞、自动降落、返航、SDK 控制等模式。
- `CONTROL_DEVICE` 提供控制权及变更原因。
- `HEIGHT_FUSION` 没有有效标志，超出传感器有效范围时数值可能锁存。
- `HOME_POINT_SET_STATUS`、电池、定位和飞行异常 topic 可作预检候选，但须在目标 M4D 固件上验证支持。

### 2.4 官方 C sample 的飞控参考

[3.16.0 `test_flight_control.c`](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/samples/sample_c/module_sample/flight_control/test_flight_control.c)提供起飞/降落顺序和状态订阅参考，但不能原样实飞：

- 起飞样例检查电机启动、进入空中和起飞模式结束。
- 普通降落样例在低高度调用确认降落。
- 控制权回调列出 RC、MSDK、Dock、低电量、边界和 PSDK 丢失等原因。
- 部分等待循环没有 deadline，数据不变化时可能永久阻塞。
- 个别布尔条件不能可靠验证预期模式，必须重写。
- go-home 路径对 M4D 系列使用约 0.5 m 窗口，而通用头文件和普通 landing 路径出现约 0.7 m，须实机解决。
- sample 会禁用“RC 丢失时执行动作”的行为；有人值守 MVP 不复制该设置。

[C++ command flying sample](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/samples/sample_c%2B%2B/module_sample/flight_controller/test_flight_controller_command_flying.cpp)只作补充接口证据。它暴露 force landing 和 emergency stop 菜单，不作为代码基线。

### 2.5 manifold3 `main.c` 的 64 字节缺陷

固定文件：

```text
samples/sample_c/platform/linux/manifold3/application/main.c
```

上游 3.16.0 将缓冲区定义为：

```c
#define DJI_SYSTEM_CMD_STR_MAX_SIZE (64)
```

同文件约第 561 行使用：

```c
sprintf(systemCmd, "ln -sfrv %s " DJI_LOG_FOLDER_NAME "/latest.log", filePath);
```

本机实际命令需要 **71 字节**：固定前缀 9 + `filePath` 40 + 空格 1 + `data/logs` 9 + `/latest.log` 11 + NUL 1。Linux Release 构建下，glibc FORTIFY 检测到 64 字节缓冲区溢出并立即 abort：

```text
*** buffer overflow detected ***: terminated
```

abort 发生在 SDK 日志建立前，可能表现为没有 SDK 日志。本项目已验证的本地必要修复：

```c
#define DJI_SYSTEM_CMD_STR_MAX_SIZE (256)
```

该修改不是上游 tag 原始状态。每次 checkout、fetch、运行 `fetch_psdk.sh` 或替换 SDK 目录后，必须复核并重放 64 → 256 补丁。调试可能崩溃的程序必须使用：

```bash
stdbuf -o0 -e0 <program> 2>&1 | tee <log-file>
```

### 2.6 RID 经纬度证据冲突与项目决策

固定 3.16.0 有两份相互冲突的官方证据：

- `dji_flight_controller.h` 将 `T_DjiFlightControllerRidInfo.latitude/longitude` 注释为 `unit: rad`；
- 官方 C sample `test_flight_control.c` 直接赋值：

```c
T_DjiFlightControllerRidInfo ridInfo = {0};
ridInfo.latitude = 22.542812;
ridInfo.longitude = 113.958902;
ridInfo.altitude = 10;
```

`22.542812` 若解释为弧度没有物理意义。项目按官方 sample 的可执行实现，将 RID 经纬度作为**十进制度**直接传入，不做度到弧度转换。`22.542812 / 113.958902` 是深圳示例坐标，禁止在任何现场复用；必须使用现场提供并批准的真实坐标。

该决定解决了经纬度单位问题。`altitude` 的单位、参考面、范围和来源在头文件与 sample 中仍无定义，继续作为 FlightController 前置未决项。

### 2.7 M3 实机证据及全功能 demo 偏差

2026-07-29 固定组合输出：

```text
Payload SDK Version : V3.16.0-beta.0-build.2338 Mar 11 2026
Identify device : manifold3
Identify AircraftType = Matrice 4D, MountPosition = Extension Port
Aircraft version is V17.02.05.21
```

`DjiCore_Init` 和身份认证通过。本次全功能 demo 还启动了 widget、MOP、Cloud API 等模块，但没有调用任何 `DjiFlightController_*`、没有申请控制权，因此身份、设备、机型、安装位置和版本证据有效。后续起降程序必须使用独立最小入口，不复用该 demo。

旧日志中的 `Matrice 400 RTK` 来自妙算 3 `V01.00.0002` + PSDK `3.13.0-beta` 旧组合；当前妙算 3 `17.00.0101` + PSDK 3.16.0 已独立识别 M4D，误报结论关闭。

## 3. 本地厂家资料

所有文件位于 `妙算3-厂家工具包/`，该目录包含大文件和厂家材料，不提交到 Git。

### `Manifold_3_Release_Notes_cn.pdf`

2026-03-31 记录的参考组合：妙算 3 `V17.00.01.01`、PSDK `V3.16.0`、M4D `V17.00.00.09`、Pilot 2 `V17.0.0.40`、DJI Assistant 2（行业系列）`V2.1.20`。同时记录 Windows 工具、升级顺序、有线固定 IP 重启后可能失效，以及 3.16 的非 root 依赖安装能力。

### `Manifold_3_User_Manual_v1.2_zh-cn.pdf`

确认 M4D 专用支架/同轴线安装、固件升级和 DPK 安装管理。Pilot 2 或司空 2 可管理应用，但同一时刻不能运行多个应用；E-Port 只连接适配飞行器；妙算 3 USB-C 可接 USB 3.0 外设但不能直接接电脑。

### `妙算白皮书.pdf`

OCR 复核的关键页：

- 第 13–16 页：AArch64、Linux Kernel 5.10、JetPack 5.1.3、E-Port/USB-C 与 M4D 供电范围。
- 第 18–19 页：PSDK 是接口层，DPK 是标准分发形态。
- 第 37 页：M4D 开发拓扑、USB 虚拟网卡 `192.168.42.120`、先接线再开机、不支持热插拔。
- 第 42–43 页：M4D SSH 地址及初始登录信息。
- 第 49–54 页：应用创建、凭证、sample 构建和 DPK 安装。
- 第 55–63 页：PSDK 目录、AArch64 静态库、Platform/Core/功能模块初始化顺序。
- 第 74、81–82 页：遥测订阅、基础飞行命令和虚拟摇杆入口。

该文件自述为 2026-02-12 V1.0 比赛专用白皮书；最终行为以正式 release、固定 tag 和实机验证为准。

### `机载算力白皮书.pdf`

主要描述模型训练、转换、分发和 AI 识别；不提供本 MVP 起降控制的具体入口，因此不作为首阶段飞控方案。

### `妙算开发文档.docx`

正文主要指向 DJI PSDK 教程：<https://developer.dji.com/doc/payload-sdk-tutorial/cn/>。

## 4. 尚无定论的项目问题

1. `T_DjiFlightControllerRidInfo.altitude` 的单位、参考面、范围和数据来源。
2. M4D 当前固件组合下普通降落暂停与确认的精确高度、模式和容差。
3. 候选预检 topic、控制权获取/释放与 RC 接管回调在目标固件上的支持和行为。
4. 现场最低电量、定位质量、风况、deadline、场地和人员阈值；这些必须由现场负责人批准，不能从 sample 推导。

RID 经纬度单位和当前 Pilot/RC 使用形态已经解决，不再列为未知。在上述剩余问题解决前可以继续文档、独立最小入口设计和离线构建，但不得声称 FlightController、控制权或实飞就绪。

内容基于上述官方资料进行概括和改写，以遵守许可与转载限制；未复制长段原文。
