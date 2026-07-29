# DJI 官方来源与证据记录

调研日期：2026-07-28。在线结论优先使用 DJI 官方开发站和 `dji-sdk` 官方 GitHub 组织；本地厂家资料保留文件名与页码，便于复核。

## 1. 核心结论矩阵

| 结论 | 官方证据 | 项目处理 |
|---|---|---|
| PSDK 当前固定版本为 3.16.0 | [PSDK 3.16.0 Release](https://github.com/dji-sdk/Payload-SDK/releases/tag/3.16.0) | 固定 tag 与 commit，不跟随 `master` |
| 3.15.0 增加 M4D/4TD Pilot 版本 + 妙算 3 支持 | [PSDK 3.15.0 Release](https://github.com/dji-sdk/Payload-SDK/releases/tag/3.15.0) | 首个 MVP 采用 RC/Pilot 形态 |
| 3.13.0 面向 M4D Dock 版本并暂不支持 Pilot | [PSDK 3.13.0 Release](https://github.com/dji-sdk/Payload-SDK/releases/tag/3.13.0) | 不把 Dock 与 Pilot 路线混为一谈 |
| M4D 飞控功能需搭配妙算 3 | [DJI 飞行控制教程](https://developer.dji.com/doc/payload-sdk-tutorial/cn/advanced-function/flight-control.html) | 选择妙算 3 本机 PSDK，而非 Cloud API/MSDK 作为首个 MVP |
| 妙算 3 使用 AArch64 PSDK 环境 | [妙算 3 开发](https://developer.dji.com/doc/payload-sdk-tutorial/cn/manifold-quick-start/manifold-devlopment.html) | macOS 不做目标链接；妙算 3 原生或 Ubuntu 交叉编译 |
| sample 需要五项应用凭证 | [运行 Sample](https://developer.dji.com/doc/payload-sdk-tutorial/cn/manifold-quick-start/run-sample-code.html) | 仅提供忽略模板，不提交真实值 |
| 妙算应用以 DPK 交付 | [打包 DPK](https://developer.dji.com/doc/payload-sdk-tutorial/cn/manifold-quick-start/build-dpk.html) | 校验 `platform`、应用 ID、版本和静态依赖 |

## 2. 固定源码证据

### 版本

- [Payload-SDK tag 3.16.0](https://github.com/dji-sdk/Payload-SDK/tree/3.16.0)
- Commit：[`9af08536df3671ed77aee02f1f2e4173b0e0f558`](https://github.com/dji-sdk/Payload-SDK/commit/9af08536df3671ed77aee02f1f2e4173b0e0f558)

### 飞控接口

[3.16.0 `dji_flight_controller.h`](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/psdk_lib/include/dji_flight_controller.h)确认：

- `DjiFlightController_Init(T_DjiFlightControllerRidInfo)`：控制前必须报告正确 RID 信息。
- `DjiFlightController_ObtainJoystickCtrlAuthority()` / `Release...()`：控制权管理。
- `DjiFlightController_StartTakeoff()`：地面请求自动起飞。
- `DjiFlightController_StartLanding()` / `CancelLanding()`：普通降落及取消。
- `DjiFlightController_StartConfirmLanding()`：通用注释描述约 0.7 m 的确认阶段。
- `DjiFlightController_StartForceLanding()`：忽略智能降落，官方明确提示可能导致坠机。
- `DjiFlightController_EmergencyStopMotor()`：空中使用会导致坠机风险。

本项目首阶段禁用后两项危险接口。

### 数据订阅

[3.16.0 `dji_fc_subscription.h`](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/psdk_lib/include/dji_fc_subscription.h)确认：

- `STATUS_FLIGHT` 区分电机静止、地面电机旋转和空中。
- `STATUS_DISPLAYMODE` 提供起飞、自动降落、返航、SDK 控制等细分状态。
- `CONTROL_DEVICE` 提供控制权及变更原因；对非 M300 机型使用控制权/原因字段。
- `HEIGHT_FUSION` 没有有效标志，传感器超出有效范围时数值可能锁存，必须谨慎使用。
- `HOME_POINT_SET_STATUS`、电池、定位和飞行异常 topic 可作为预检候选，但仍须在目标 M4D 固件上验证支持。

### 官方 C sample

[3.16.0 `test_flight_control.c`](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/samples/sample_c/module_sample/flight_control/test_flight_control.c)提供起飞/降落调用顺序和状态订阅参考，但不能原样用于实飞：

- 先初始化飞控和订阅模块，再订阅 flight status、display mode、height 等。
- 起飞样例检查电机启动、进入空中和起飞模式结束。
- 普通降落样例进入自动降落后在低高度调用确认降落。
- 控制权回调列出 RC、MSDK、Dock、低电量、边界和 PSDK 丢失等切换原因。
- 部分等待循环没有 deadline；若数据不变化可能永久阻塞。
- 个别布尔条件无法可靠验证预期模式，必须重写并审查。
- go-home 路径对 M4D 系列采用约 0.5 m 窗口，而通用头文件和普通 landing 路径出现约 0.7 m，需实机解决差异。
- sample 初始化会禁用“RC 丢失时执行动作”的行为，用于无 RC 场景；本项目有人值守 MVP 不复制该设置。

[C++ command flying sample](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/samples/sample_c%2B%2B/module_sample/flight_controller/test_flight_controller_command_flying.cpp)仅作为控制权、topic 和交互 API 的补充证据；它暴露 force landing 和 emergency stop 菜单，因此不作为 MVP 代码基线。

## 3. 本地厂家资料

所有文件位于 `妙算3-厂家工具包/`，该目录包含大文件和厂家材料，已从 Git 排除。

### `Manifold_3_Release_Notes_cn.pdf`

2026-03-31 记录的组合：

- 妙算 3 `V17.00.01.01`
- PSDK `V3.16.0`
- M4D `V17.00.00.09`
- Pilot 2 `V17.0.0.40`
- DJI Assistant 2（行业系列）`V2.1.20`

同时记录：Assistant 2 仅 Windows；升级妙算 3 前需升级其他设备；有线固定 IP 重启后可能失效；3.16 增加非 root 依赖安装与部分 USB Wi-Fi 适配。

### `Manifold_3_User_Manual_v1.2_zh-cn.pdf`

确认 M4D 专用支架/同轴线安装、Assistant 2 固件升级和 DPK 安装管理。Pilot 2 或司空 2 可管理应用，但同一时刻不能运行多个应用；E-Port 只连接适配飞行器；妙算 3 USB-C 可接 USB 3.0 外设但不能直接接电脑。

### `妙算白皮书.pdf`

OCR 复核的关键页：

- 第 13–16 页：AArch64 相关平台参数、Linux Kernel 5.10、JetPack 5.1.3、E-Port/USB-C 与 M4D 供电范围。
- 第 18–19 页：PSDK 是妙算应用与飞行平台的接口层，DPK 是标准分发形态。
- 第 37 页：M4D 开发拓扑、USB 虚拟网卡 `192.168.42.120`、先接线再开机和不支持热插拔。
- 第 42–43 页：M4D SSH 地址及初始 `dji/dji` 登录信息。
- 第 49–54 页：创建 Payload SDK-妙算3应用、五项凭证、sample 构建和 DPK 安装。
- 第 55–63 页：PSDK 目录、AArch64 静态库、Platform/Core/功能模块初始化顺序。
- 第 74、81–82 页：遥测订阅、基础飞行命令和虚拟摇杆入口。

该文件自述为 2026-02-12 V1.0 比赛专用白皮书；版本矩阵和最终 API 行为仍以正式 release、固定 tag 头文件及实机验证为准。

### `机载算力白皮书.pdf`

该资料主要描述模型训练、转换、分发和 AI 识别能力。它确认 Matrice 4D 系列属于机载算法支持机型，但不提供本 MVP 起降控制的具体入口，因此不将 AI 算力开放路线作为第一阶段飞控方案。

### `妙算开发文档.docx`

正文主要指向 DJI PSDK 教程：<https://developer.dji.com/doc/payload-sdk-tutorial/cn/>。

## 4. 尚无官方定论的项目问题

1. `T_DjiFlightControllerRidInfo.altitude` 在 3.16.0 头文件中没有单位/参考面说明。
2. M4D 在本项目固件组合下普通降落暂停与确认的精确高度、模式和容差。
3. 所有候选预检 topic 在 M4D + 妙算 3 目标固件上的支持情况。
4. 当前实机究竟是 Pilot 版本还是 Dock 版本，以及相应控制权行为。
5. 现场应采用的最低电量、定位质量、风况和 deadline；这些必须结合手册和现场负责人审批，不能从 sample 推导。

在上述问题解决前，文档和离线开发可以继续，但不得声称实机飞行就绪。

内容基于上述官方资料进行概括和改写，以遵守许可与转载限制；未复制长段原文。
