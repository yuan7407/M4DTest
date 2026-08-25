# Bladehawk

Bladehawk 是 DJI Matrice 4D（M4D）+ 妙算 3 的机载自动化项目。首个飞行 MVP 是一个可中止、RC/Pilot 有人值守的原地起飞—悬停—普通降落闭环。

> **状态基线（2026-07-30 16:10）**：本页覆盖 commit `588fa19` 和此前全部文档。M5 实机卸桨电机验证已于 2026-07-29 完成；M6 DJI Assistant 2 模拟器完整起飞—悬停—降落已于 2026-07-30 完成；M7 真机户外起降尚未执行，当前缺 USB WiFi 网卡和户外场地。

## 四端真源流程

| 端 | 职责 |
|---|---|
| 妙算 3 `192.168.8.8` | **唯一真源**；编译、运行、实机验证；不做 Git |
| Mac | 编辑代码、从妙算 3 拉取真源、commit/push；不编译 |
| Windows | DJI Assistant 2、固件升级、模拟器；不改代码 |
| GitHub | 版本归档 |

```text
妙算 3 --pull--> Mac --push--> GitHub
```

任何副本与妙算 3 不一致时，以妙算 3 为准。Windows 的 `m5_takeoff_land/` 只是受保护历史副本，不得修改、删除、暂存或用于提交；Mac 必须从妙算 3 拉取最新 `main.c` 与 `CMakeLists.txt` 后再单独提交源码。

## 仓库结构

```text
m5_takeoff_land/          自包含应用包 —— 编译、运行、打包所需的全部自研文件
├── README.md             依赖安装、编译、运行、改代码前必读（分享给同事看这份）
├── main.c                全部业务逻辑
├── CMakeLists.txt        构建定义，PSDK_ROOT 可用 -D 覆盖
├── run.sh                唯一启动入口
├── app_json/app.json     DPK 打包清单
├── widget_file/          Pilot 浮窗控件定义与图标
└── config/               凭证头模板；真实凭证同目录，gitignored

docs/                     缺陷台账、运行手册、安全清单、验收记录、计划
scripts/                  拉固定版 PSDK、装凭证、环境自检、生成图标
vendor/Payload-SDK/       PSDK 3.16.0（gitignored，用 scripts/fetch_psdk.sh 重建）
妙算3-厂家工具包/          DJI 一手资料（gitignored，不对外分享）
```

分享 MVP 给同事时给 `m5_takeoff_land/` 加 `docs/` 与 `scripts/`，依赖安装说明在 [`m5_takeoff_land/README.md`](m5_takeoff_land/README.md)。凭证绑定开发者账号，不能共用。

## 当前里程碑

| 阶段 | 状态 | 证据/停止点 |
|---|---|---|
| M0 账号、应用、高级 License | 已完成 | 应用和许可流程已跑通 |
| M1 固件对齐、SSH | 已完成 | 固件和目标机访问已验证 |
| M2 AArch64 原生编译 | 已完成 | 仅在妙算 3 编译 |
| M3 Core、认证、机型识别 | 已完成 | `DjiCore_Init`、M4D=`1000`、Extension Port=`8` |
| M5 遥测、控制权、电机启停 | 已完成 | 2026-07-29 实机卸桨；`TURN_ON_MOTORS code=0x00000000` |
| M6 模拟器完整起降闭环 | **已完成** | 2026-07-30；`PREFLIGHT good=5/5`、`RESULT=PASS mode=full_takeoff_land` |
| M7 真机户外起降 | **未执行** | USB WiFi、户外场地和完整安全门禁待完成 |

M6 通过不等于 M7 放行。

## 当前连接方案

旧“电脑 USB 直连 M4D 机身口 → RNDIS → 妙算 3”方案已作废：物理电机/飞行时会触发 arrest-flying，macOS 也不能使用该 RNDIS 链路。

地面开发改为：

```text
妙算 3 USB-C -> 普通 USB-C 扩展坞（Realtek）
              -> 网线 -> 路由器 -> Mac/电脑
妙算 3 eth0 = 192.168.8.8（DHCP，主用）
M4D 机身 USB 口保持空置
```

- 妙算 3 可由扩展坞独立供电，飞机不开机时仍可 SSH、编译和传文件。
- 雷电 5 扩展坞协商失败；必须使用普通 USB-C 扩展坞，Realtek 网卡实测可用。
- 三张网卡并存：`eth0=192.168.8.8`、`rndis0=192.168.42.2`（E-Port 内部）、`l4tbr0=192.168.55.1`。
- M7 不能拖网线，须采购并验证芯片明确为 `RTL8852BU` 或 `RTL88X2BU` 的 USB WiFi 网卡。

## 三种运行模式

所有命令在妙算 3 上由 `/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh` 启动。详细前置检查见 [运行模式手册](docs/RUN_MODES.md)。

### A. Assistant 2 模拟器（已完成闭环）

```bash
run.sh --full --sim --lat X --lon Y --alt Z --hover 5000
```

机身 USB 连接 Windows，必须卸桨。`--sim` 是显式模拟器声明，只在运行时放宽 GPS 门槛。

### B. 真机卸桨电机（已完成）

```bash
run.sh --motor-test --lat X --lon Y --alt Z
```

机身 USB 拔除后必须重启飞行器，必须卸桨。`X/Y` 使用 Pilot 2 读取的当前真实 WGS-84 十进制度坐标，禁止 sample、GCJ-02 或 BD-09。实测 `flightStatus` 从 `0(STOPED)` 变为 `1(ON_GROUND)`。

### C. 真机户外飞行（M7，未执行）

```bash
run.sh --full --lat <Pilot_2_WGS84纬度> --lon <Pilot_2_WGS84经度> --alt Z
```

机身 USB 拔除并重启，妙算 3 使用 USB WiFi；完整门禁通过后才可装桨。**严禁加 `--sim`。**坐标必须来自 Pilot 2 当前 WGS-84 位置，禁止使用高德/百度 GCJ-02 坐标。

2026-07-30 16:04 的室内无 `--sim` 验证在首个样本 `gps=0 sats=0` 后立即 `HARD_FAIL`；未申请控制权、未发起起飞，清理时 `in_air=0 authority_held=0`。这证明拒绝路径有效，不代表 M7 已执行。

## 真源程序与架构

```text
源码      /open_app/DC_M4D_Dev/m5_takeoff_land/main.c
M5 存档   main.c.M5_PASSED
M6 存档   main.c.M6_PASSED
启动器    /open_app/DC_M4D_Dev/m5_takeoff_land/run.sh
日志      *.clean.log / *.full.log
```

启动器按自身位置探测二进制，放在应用目录内或其上一级都能工作，所以妙算 3 上的历史位置 `/open_app/DC_M4D_Dev/run.sh` 仍然有效。日志默认落在应用目录的上一级；`M5_BIN` / `M5_LOG_DIR` 可覆盖。

启动器自动执行 `ulimit -n 8192` 并过滤已知 SDK 噪音。数据流固定为：

```text
飞控 push -> SDK 线程 -> 7 个 topic 回调 -> g_snap（pthread mutex）
主线程 -> GetSnapshot() -> 本地副本 -> 预检/状态机
```

主线程不调用 SDK 数据接口；禁止重新引入 `DjiFcSubscription_GetLatestValueOfTopic()`。

`--full` 预检采用 fail-closed：任一采样不达标即 `PREFLIGHT_HARD_FAIL`，不使用“5 次中 3 次”的多数表决。`--sim` 只把运行时变量 `s_gpsLevelMin` 从默认 `GPS_LEVEL_MIN=4` 降为 `0`；不得手工修改安全阈值。

## 关键实测事实

- Topic 支持：`STATUS_FLIGHT`、`STATUS_DISPLAYMODE`、`HEIGHT_FUSION`、`CONTROL_DEVICE`、`POSITION_FUSED`、`GPS_SIGNAL_LEVEL`、`BATTERY_SINGLE_INFO_INDEX1`。
- `BATTERY_INFO` 不支持，返回 `0x00000100 NOT_FOUND`；电量使用 `batteryCapacityPercent`。
- 控制权：RC=`0`、MSDK=`1`、PSDK=`4`、DOCK=`5`。
- 飞行状态：STOPED=`0`、ON_GROUND=`1`、IN_AIR=`2`。
- 显示模式：ATTI=`1`、P_GPS=`6`、AUTO_TAKEOFF=`11`、等待确认降落=`12`。
- `HEIGHT_FUSION` 地面电机停止时可为 `-1.00`，电机启动后约 `0.10`；只作辅助。
- 降落约 `0.50 m`、`displayMode=12` 时须调用 `StartConfirmLanding()`，否则会等待到超时。
- 物理模式下机身 USB 会触发 arrest-flying：PSDK `0x1D000000C8`、Pilot 2 `0x16200101`；解除必须拔线并重启。模拟器是显式例外。

完整项目缺陷见 [DJI SDK 实测缺陷](docs/SDK_PITFALLS.md)。

## M7 前仍需处理

- 轮换 App Key、重新签发 Advanced License，并在妙算 3 重新编译。
- 确认 RID `altitude` 单位和参考面；当前按整数米传入仍无 DJI 官方定论。
- 补录遥控器型号与 Pilot 2 App 版本。
- 采购并验证 `RTL8852BU` / `RTL88X2BU` USB WiFi。
- 准备授权场地、持续 GNSS、建议不低于 80% 电量、拔 USB 并重启、装桨检查、安全员和现场批准。
- 妙算 3 上 `~/.config/autostart/dc-m4d-motor-test.desktop` 的当前状态未知；M7 前必须确认不存在，并在卸桨、RC 在手条件下冷启动超过 30 秒复核无自动获权/电机动作。

## 后续开发顺序

- 航线规划、状态机、安全逻辑：模拟器。
- AI 缺陷识别训练/量化：妙算 3 独立供电。
- 相机取流、云台控制：真机地面；模拟器不模拟相机、云台和视觉传感器。
- 感知与控制联动：真机户外。

感知层应与飞行层解耦：感知模块输出缺陷坐标、类型和置信度；飞行决策结合遥测快照输出航点、拍照指令或告警。

## 文档入口

- [应用包导引：依赖、编译、运行](m5_takeoff_land/README.md)
- [硬件、网络与验收](docs/HARDWARE_ACCEPTANCE.md)
- [三模式运行手册](docs/RUN_MODES.md)
- [SDK 实测缺陷台账](docs/SDK_PITFALLS.md)
- [MVP 开发计划](docs/MVP_PLAN.md)
- [现场安全清单](docs/SAFETY_CHECKLIST.md)
- [官方来源与项目证据](docs/OFFICIAL_SOURCES.md)
- [Agent 协作与真源规则](AGENTS.md)

本仓库不得提交真实凭证、厂家资料、SDK、构建产物、二进制、DPK、日志、RID/场地坐标或飞行敏感数据。文档只提供工程和风险控制信息，不替代 DJI 手册、法规、空域许可或现场负责人判断。
