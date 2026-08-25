# M4D + 妙算 3 自动起降 MVP 开发计划

> **进度基线（2026-07-30 16:10）**：本记录覆盖 commit `588fa19` 及此前文档。M6 Assistant 2 模拟器完整起飞—悬停—降落闭环已通过；M7 真机户外起降未执行。

## 1. MVP 完成定义

首个物理飞行 MVP 必须同时满足：

1. 独立最小 PSDK C 应用在妙算 3 真源上构建运行。
2. 必需 topic 通过回调写入互斥锁快照，主线程只读本地副本。
3. `--full` 任一预检样本失败即 fail-closed，不采用多数表决。
4. 操作员完成当次检查并给出一次性现场授权。
5. 应用获取并独立确认 PSDK 控制权。
6. 普通自动起飞后以新鲜遥测和现场观察确认稳定悬停。
7. 普通自动降落并在需要时确认降落，随后确认电机停止、释放控制权。
8. 任一异常进入明确失败状态，不用强制降落、空中停桨或自动抢权兜底。
9. 全程 RC/Pilot 有人值守，安全员可以随时停止任务。

M6 已证明模拟器闭环；只有 M7 在授权户外场景完成后，才能声称物理飞行 MVP 完成。

## 2. 阶段总览

| 阶段 | 16:10 状态 | 核心证据/下一门槛 |
|---|---|---|
| M0 账号、应用、高级 License | 已完成 | App Key/License 后续仍须轮换 |
| M1 固件对齐 + SSH | 已完成 | 妙算 3 可达 |
| M2 AArch64 原生编译 | 已完成 | 编译只在妙算 3 进行 |
| M3 Core、认证、机型识别 | 已完成 | `DjiCore_Init`、M4D=`1000`、Extension Port=`8` |
| M5 遥测、控制权、电机启停 | 已完成 | 2026-07-29 实机卸桨通过 |
| M6 模拟器完整起降闭环 | **已完成** | 2026-07-30 `RESULT=PASS mode=full_takeoff_land` |
| M7 真机户外起降 | **未执行** | 缺 USB WiFi、户外场地及完整门禁 |

## 3. 四端开发与归档流程

```text
妙算 3（192.168.8.8，唯一真源，编译/运行/验证，不做 Git）
    --pull-->
Mac（编辑、commit/push，不编译）
    --push-->
GitHub（版本归档）

Windows：仅 DJI Assistant 2、固件升级、模拟器；不改代码
```

- 任何副本与妙算 3 不一致时，以妙算 3 为准。
- Mac 提交 `m5_takeoff_land/main.c` 或 `CMakeLists.txt` 前，必须从妙算 3 拉取最新版。
- Windows 的 `m5_takeoff_land/` 是受保护历史副本，不得修改、删除、暂存或提交。
- 2026-07-29 曾两次误删 Windows 副本；后续不得恢复多端平级真源模式。

## 4. 当前真源与程序架构

### 4.1 真源资产

```text
/open_app/DC_M4D_Dev/m5_takeoff_land/main.c
/open_app/DC_M4D_Dev/m5_takeoff_land/CMakeLists.txt
/open_app/DC_M4D_Dev/m5_takeoff_land/main.c.M5_PASSED
/open_app/DC_M4D_Dev/m5_takeoff_land/main.c.M6_PASSED
/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh
```

`run.sh` 自动设置 `ulimit -n 8192`，生成 `*.clean.log` 与 `*.full.log`。

### 4.2 回调快照架构

```text
飞控 push -> SDK 线程 -> 7 个 topic callback -> g_snap（pthread mutex）
主线程 -> GetSnapshot() -> 本地副本 -> 预检/状态机
```

主线程对 SDK 数据接口零调用。禁止 `DjiFcSubscription_GetLatestValueOfTopic()`；M4D 的 `dji_data_subscription_dds_v3` 路径实测在主线程一读即崩。

### 4.3 参数与安全默认值

- 默认：dry-run，走到获取控制权，不起飞。
- `--motor-test`：只开关电机，不起飞，不检查 GPS。
- `--full`：完整起飞、悬停、降落；任何预检样本失败立即 `PREFLIGHT_HARD_FAIL`。
- `--sim`：显式模拟器模式，只在运行时把 `s_gpsLevelMin` 从默认 `GPS_LEVEL_MIN=4` 降为 `0`。
- `--lat/--lon/--alt`：手动 RID 数据。
- `--hover`：悬停时间。
- `--log`：日志路径。

不得修改 `GPS_LEVEL_MIN`、`BATTERY_PCT_MIN`、`PREFLIGHT_PASS_MIN` 或各类超时；需要调整时先提出具体理由并等待人决定。

## 5. 三种模式与证据边界

### 5.1 模式 A：Assistant 2 模拟器

```bash
run.sh --full --sim --lat X --lon Y --alt Z --hover 5000
```

机身 USB 连接 Windows，全部卸桨。用途是飞行逻辑、航线规划、状态机、超时和中止分支。2026-07-30 已通过：

```text
PREFLIGHT good=5/5
RESULT=PASS mode=full_takeoff_land
```

模拟器落地时 `gps_level=0`，起飞后为 `5`，落地后重新归零；必须显式 `--sim`，不能自动判断模拟环境。

### 5.2 模式 B：真机卸桨电机

```bash
run.sh --motor-test --lat X --lon Y --alt Z
```

机身 USB 拔除并重启，全部卸桨；`X/Y` 使用 Pilot 2 当前真实 WGS-84 十进制度坐标，禁止 sample、GCJ-02 或 BD-09。2026-07-29 已通过：

```text
TURN_ON_MOTORS code=0x00000000
flightStatus: 0(STOPED) -> 1(ON_GROUND)
```

### 5.3 模式 C：真机户外飞行（M7）

```bash
run.sh --full --lat <Pilot_2_WGS84纬度> --lon <Pilot_2_WGS84经度> --alt Z
```

机身 USB 拔除并重启；妙算 3 使用 USB WiFi；完整门禁通过后装桨。**严禁加 `--sim`。**坐标必须来自 Pilot 2 当前 WGS-84 位置，禁止高德/百度 GCJ-02。

2026-07-30 16:04 室内无 `--sim` 验证在第一个样本 `gps=0 sats=0` 后立即 `HARD_FAIL`，未申请控制权、未发送起飞指令，清理时 `in_air=0 authority_held=0`。只证明安全拒绝路径，M7 仍未执行。

## 6. 已完成的技术闭环

### 6.1 Topic 与快照

| Topic | 状态 | 用途 |
|---|---|---|
| `STATUS_FLIGHT` | 支持 | 起降主判据 |
| `STATUS_DISPLAYMODE` | 支持 | 模式辅助 |
| `HEIGHT_FUSION` | 支持 | 仅辅助；地面可为 `-1.00` |
| `CONTROL_DEVICE` | 支持 | 独立确认控制权 |
| `POSITION_FUSED` | 支持 | 弧度源，写 RID 前转度 |
| `GPS_SIGNAL_LEVEL` | 支持 | 真机 `--full` 预检 |
| `BATTERY_SINGLE_INFO_INDEX1` | 支持 | `batteryCapacityPercent` |
| `BATTERY_INFO` | 不支持 | `0x00000100 NOT_FOUND` |

实测枚举：控制权 RC=`0`、MSDK=`1`、PSDK=`4`、DOCK=`5`；飞行状态 STOPED=`0`、ON_GROUND=`1`、IN_AIR=`2`；显示模式 ATTI=`1`、P_GPS=`6`、AUTO_TAKEOFF=`11`、等待确认降落=`12`。

### 6.2 控制权与降落

- 控制权回调在正常获得 PSDK 时也触发：`curJoystickCtrlAuthority=4`、event=`3(PSDK_REQUEST)`；实现按当前权威分支。
- 普通降落约 `0.50 m` 进入 `displayMode=12` 时调用 `DjiFlightController_StartConfirmLanding()`。
- 降落期间释放控制权可能返回 `0x1C00000004`；停止后延迟 2 秒重试。
- 不把 `HEIGHT_FUSION` 单值当作起降结论；`flightStatus` 为主判据。

### 6.3 预检 fail-closed 修复

旧实现允许“5 次中 3 次通过”。该策略可能在 GPS 多径导致 `gps_level` 于 `3/5` 间跳变时放行，已判定为安全设计缺陷。

当前 `--full`：任何一次采样未达 GPS/电量门槛即立即 `PREFLIGHT_HARD_FAIL`，不再等待剩余采样。dry-run 和 `--motor-test` 原本不检查 GPS/电量，行为不变。

11 条完整缺陷与规避方案见 [`SDK_PITFALLS.md`](SDK_PITFALLS.md)。

## 7. M7 实施计划

### 7.1 网络与场地准备

- 采购实际芯片为 `RTL8852BU` 或 `RTL88X2BU` 的 USB WiFi，并在妙算 3 验证驱动、供电和连接稳定性。
- 取得户外授权场地/空域许可，建立禁入区和天气/风况限制。
- Pilot 2 获取现场 WGS-84 坐标，不使用 GCJ-02/BD-09。

### 7.2 发布与硬件检查

- App Key 轮换、Advanced License 重新签发，在妙算 3 重编译。
- Mac 从妙算 3 拉取真源并归档 GitHub；不得使用 Windows 历史源码。
- 补录遥控器型号、Pilot 2 App 版本。
- 确认 GNSS/Home Point 持续稳定，电池建议不低于 80%。
- 飞行器机身 USB 拔除并重启；确认命令无 `--sim`。
- 检查桨叶、避障、返航、失联动作和人工接管。

### 7.3 人员与授权

RC 操作员、安全员、软件观察员和现场负责人全部到位；首次任务只做原地起降，不横移。任何人对继续有异议即停止。

### 7.4 Autostart 核验

最新 16:10 状态未说明 `~/.config/autostart/dc-m4d-motor-test.desktop` 仍存在或已删除。M7 前必须在妙算 3：

1. 确认该文件不存在；
2. 在卸桨、RC 在手条件下冷启动；
3. 观察超过 30 秒，确认无自动获权或电机动作。

不得在无实机证据时写成“已清除”或“当前仍存在”。

## 8. 后续产品开发顺序

模拟器不模拟相机、云台或视觉传感器，仅模拟飞行动力学与 GPS：

1. 航线规划、状态机和安全逻辑：模拟器反复迭代。
2. AI 缺陷识别模型训练/量化：妙算 3 独立供电，无需开飞机。
3. 相机取流与云台控制：真机地面。
4. 感知与控制联动：M7 之后的真机户外阶段。

感知层与飞行层解耦：

```text
感知模块：图片/视频帧 -> 缺陷坐标 + 类型 + 置信度
飞行决策：感知结果 + 遥测快照 -> 航点 / 拍照指令 / 告警
```

## 9. 仍未处理

- App Key 与 Advanced License 轮换、重新签发、重新编译。
- RID `altitude` 单位与参考面无 DJI 官方定论；当前按整数米传入。
- 遥控器型号、Pilot 2 App 版本补录。
- `RTL8852BU` / `RTL88X2BU` USB WiFi 采购和验证。
- M7 户外场地、GNSS、建议 ≥80% 电量、拔 USB 并重启、装桨、安全员和现场批准。

## 10. 不可提交内容

真实凭证、厂家资料、SDK、构建产物、二进制、DPK、日志、RID/场地坐标和飞行敏感数据不得提交。GitHub 只归档经过妙算 3 真源流程确认的代码和允许公开的文档。
