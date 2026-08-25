# Bladehawk AI Agent Rules

本文件适用于仓库内所有 AI Agent、自动化工具和贡献者。目标是在保护实机验证资产和安全门槛的前提下，开发 DJI Matrice 4D（M4D）+ 妙算 3 自动化能力。

> **最高优先级基线（2026-07-30 16:10）**：本文件及同批文档覆盖 commit `588fa19` 和此前全部记录。M6 Assistant 2 模拟器完整起飞—悬停—降落闭环已完成；M7 真机户外起降未执行。

## 0. 四端角色与唯一同步方向

| 端 | 唯一职责 | 禁止事项 |
|---|---|---|
| 妙算 3 `192.168.8.8` | **唯一实现真源**；编译、运行、实机验证 | 不做 Git commit/push |
| Mac | 编辑代码；从妙算 3 拉取真源；Git commit/push | 不编译或声称完成 AArch64/实机验证 |
| Windows | DJI Assistant 2、固件升级、模拟器 | 不修改代码，不把本地副本作为实现证据 |
| GitHub | 版本归档 | 不作为未经妙算 3 验证代码的真源 |

唯一允许的同步方向：

```text
妙算 3 --pull--> Mac --push--> GitHub
```

- 任何一端与妙算 3 不一致时，以妙算 3 为准。
- Mac 提交 `m5_takeoff_land/main.c` 或 `CMakeLists.txt` 前，必须先从妙算 3 `/open_app/DC_M4D_Dev/m5_takeoff_land/` 拉取最新版；禁止使用 Windows 历史副本。
- 本次 16:10 文档迁移提交完成后，后续编辑和 Git 操作严格在 Mac 进行。
- 历史教训：2026-07-29 Windows 侧 `m5_takeoff_land/` 曾被 Agent 误删两次，根因是三端各持副本且没有明确主从关系。

## 1. Agent 工作原则

- 不把经验猜测写成 DJI 官方事实；明确区分官方资料、固定源码、项目实测和推测。
- 最新带时间的项目实测状态优先于旧计划；SDK 语义争议仍须官方资料或受控实验解决。
- 发现安全问题时必须给出具体函数、行为、后果和建议，由人决定处置；不得擅自改动安全行为。
- 任一前置条件失败立即停止，不“先试试看”。
- Agent 可在用户明确授权的当次任务中执行卸桨电机测试命令；执行前必须逐条确认桨叶已卸除、RC 在手、机身 USB 已拔除并重启、现场无人靠近，任一条不满足即停止。
- Agent 仍不得自行执行起飞、降落、改变实机安全阈值或批准 M7。
- 不自动添加测试框架或测试文件，除非用户明确要求。

## 2. 实机源码绝对保护

妙算 3 真源位置：

```text
/open_app/DC_M4D_Dev/m5_takeoff_land/main.c
/open_app/DC_M4D_Dev/m5_takeoff_land/CMakeLists.txt
/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh
```

`m5_takeoff_land/` 是自包含应用包：源码、构建定义、启动器、DPK 清单、Widget 资源和凭证模板都在其内。`docs/` 与 `scripts/` 留在仓库根，它们服务整个项目而不是单个应用，后续相机、云台、AI 模块同样复用。

仓库只有一份 README（根目录）。不要在子目录另建 README —— 之前两份 README 把同一张 topic 矩阵在仓库里复制到六处。新增说明先判断该进 `docs/` 哪一份既有文档。

验证存档：

```text
main.c.M5_PASSED
main.c.M6_PASSED
```

规则：

- **不得删除 `m5_takeoff_land/` 下任何文件。**该目录是实机验证资产，不是误生成产物。
- 未经用户明确要求，不得修改、移动、覆盖或暂存该目录的文件。
- Windows 工作区副本是受保护的历史副本，但不是实现事实来源，也不得提交。
- 不得因未跟踪、缺少本地构建文件、审查发现问题或清理工作区而删除任何副本。
- 不得修改源码安全阈值：`GPS_LEVEL_MIN`、`BATTERY_PCT_MIN`、`PREFLIGHT_PASS_MIN` 及各类超时。认为需要调整时，先说明理由、风险和验证计划，等待人决定。

## 3. 当前里程碑

| 阶段 | 16:10 状态 | 核心证据/停止点 |
|---|---|---|
| M0 账号、应用、高级 License | 已完成 | 应用与许可流程已跑通 |
| M1 固件对齐、SSH | 已完成 | 固件和目标机访问已验证 |
| M2 AArch64 原生编译 | 已完成 | 只在妙算 3 编译 |
| M3 `DjiCore_Init`、认证、机型识别 | 已完成 | M4D=`1000`，挂载位置 Extension Port=`8` |
| M5 遥测、控制权、电机启停 | 已完成 | 2026-07-29 实机卸桨验证 |
| M6 模拟器完整起降闭环 | **已完成** | 2026-07-30 `RESULT=PASS mode=full_takeoff_land` |
| M7 真机户外起降 | **未执行** | 缺 USB WiFi 网卡与户外场地，不得声称已放行 |

M6 通过证明飞行逻辑和状态机闭环可运行，不等于 M7 物理飞行许可。

## 4. 固定平台与网络边界

- PSDK：`3.16.0`，commit `9af08536df3671ed77aee02f1f2e4173b0e0f558`；禁止使用 `/usr/lib/` 中旧 PSDK 3.12.0。
- 妙算 3：Jetson Orin NX / AArch64 / Ubuntu 20.04.6 / `5.10.192-tegra`。
- 工作区：`/open_app/DC_M4D_Dev`；旧 `/open_app/bladehawk` 作废。
- M4D 只有单 E-Port；禁止套用 M400 E1/E2/E3 地址。
- 目标机脚本必须使用 LF。

当前地面开发链路：

```text
妙算 3 USB-C -> 普通 USB-C 扩展坞（Realtek 网卡）
              -> 网线 -> 路由器 -> Mac/电脑
妙算 3 eth0 = 192.168.8.8（DHCP，主用）
M4D 机身 USB 口空置
```

三张网卡并存：`eth0=192.168.8.8`、`rndis0=192.168.42.2`（E-Port 内部，不是文档示例 `.120`）、`l4tbr0=192.168.55.1`。

- 旧“电脑 USB 直连 M4D 机身口 → RNDIS → 妙算 3”方案已作废；物理电机/飞行时会触发 arrest-flying。
- macOS 不支持该 RNDIS 链路，`en3/en4` 始终 inactive。
- 雷电 5 扩展坞无法与妙算 3 的 USB 3.0 主机完成协商；必须使用普通 USB-C 扩展坞。Realtek 网卡已实测可用。
- 扩展坞可独立给妙算 3 供电，飞机不开机时仍可 SSH、编译和传文件。
- M7 飞行不能拖网线，须使用芯片明确为 `RTL8852BU` 或 `RTL88X2BU` 的 USB WiFi 网卡。

## 5. 三种运行模式

完整操作手册见 [`docs/RUN_MODES.md`](docs/RUN_MODES.md)。

### A. Assistant 2 模拟器

```bash
/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh --full --sim --lat X --lon Y --alt Z --hover 5000
```

机身 USB 连接 Windows，全部卸桨。`--sim` 显式把运行时 GPS 门槛降为 `0`；不得手工修改默认安全阈值。实测：`PREFLIGHT good=5/5`、`RESULT=PASS mode=full_takeoff_land`。

### B. 真机卸桨电机

```bash
/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh --motor-test --lat X --lon Y --alt Z
```

机身 USB 必须拔除且飞行器重启，全部卸桨。`X/Y` 使用 Pilot 2 读取的当前真实 WGS-84 十进制度坐标，禁止 sample、GCJ-02 或 BD-09。实测：`TURN_ON_MOTORS code=0x00000000`，`flightStatus` 从 `0(STOPED)` 变为 `1(ON_GROUND)`。

### C. 真机户外飞行（M7，未执行）

```bash
/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh --full --lat <Pilot_2_WGS84纬度> --lon <Pilot_2_WGS84经度> --alt Z
```

机身 USB 拔除且重启，联网使用 USB WiFi，装桨只可在完整 M7 门禁通过后进行。**严禁添加 `--sim`。**坐标只能使用 Pilot 2 读取的飞行器当前 WGS-84 坐标，禁止使用高德/百度 GCJ-02 坐标。

2026-07-30 16:04 室内无 `--sim` 拒绝路径已验证：首个预检样本 `gps=0 sats=0` 后立即 `HARD_FAIL`，未申请控制权、未发起起飞，清理状态为 `in_air=0 authority_held=0`。这只验证安全拒绝，不表示 M7 已执行。

## 6. 程序架构硬规则

启动入口：`/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh`。启动器执行 `ulimit -n 8192`，生成过滤后的 `*.clean.log` 和完整 `*.full.log`。

启动器不再硬编码 `/open_app/DC_M4D_Dev`：按自身位置探测 `<脚本目录>/build/bin/m5_takeoff_land` 与 `<脚本目录>/m5_takeoff_land/build/bin/m5_takeoff_land`，因此放在应用目录内或其上一级都能工作，妙算 3 上的历史部署位置 `/open_app/DC_M4D_Dev/run.sh` 仍然有效。日志默认落在应用目录的上一级，`M5_BIN` / `M5_LOG_DIR` 可覆盖。日志目录不可写时拒绝启动 —— 真飞拔了 USB，日志是唯一记录。

唯一批准的数据流：

```text
飞控 push -> SDK 线程 -> 7 个 topic 回调 -> g_snap（pthread mutex）
主线程 -> GetSnapshot() -> 本地副本 -> 状态机/预检
```

- 主线程对 SDK 数据接口零调用；禁止 `DjiFcSubscription_GetLatestValueOfTopic()`。
- 回调只更新互斥锁保护的快照；主线程不得持锁调用 SDK。
- 必需 topic 必须检查初始化、新鲜度和相互一致性。
- `--full` 的前置安全检查不使用多数表决：任一采样不达标即 `PREFLIGHT_HARD_FAIL` 并立即中止。
- dry-run 与 `--motor-test` 不检查 GPS/电量；不得把该例外扩展到 `--full`。
- `--sim` 只在运行时令 `s_gpsLevelMin=0`；默认仍为 `GPS_LEVEL_MIN=4`。禁止自动识别模拟器或手工往返修改阈值。

## 7. 关键实测语义

Topic 支持：

- 支持：`STATUS_FLIGHT`、`STATUS_DISPLAYMODE`、`HEIGHT_FUSION`、`CONTROL_DEVICE`、`POSITION_FUSED`、`GPS_SIGNAL_LEVEL`、`BATTERY_SINGLE_INFO_INDEX1`。
- 不支持：`BATTERY_INFO`，返回 `0x00000100 NOT_FOUND`。
- 电量使用 `BATTERY_SINGLE_INFO_INDEX1.batteryCapacityPercent`。

实测枚举：

- 控制权：RC=`0`、MSDK=`1`、PSDK=`4`、DOCK=`5`。
- 飞行状态：STOPED=`0`、ON_GROUND=`1`、IN_AIR=`2`。
- 显示模式：ATTI=`1`、P_GPS=`6`、AUTO_TAKEOFF=`11`、等待确认降落=`12`。

`HEIGHT_FUSION` 在地面电机停止时可为 `-1.00`，启动后约 `0.10`；无有效性标志，只能辅助 `flightStatus`。

控制权事件回调在正常获得 PSDK 控制权时也会触发：`curJoystickCtrlAuthority=4`、event=`3(PSDK_REQUEST)`。必须按当前控制权分支，不能“回调触发即判定丢权”。

## 8. USB、降落与清理硬规则

- 物理电机/飞行时，飞行器 USB 连接电脑会触发 arrest-flying：PSDK `0x1D000000C8`，Pilot 2 `0x16200101`。
- 解除条件是**拔 USB 并重启飞行器**；只拔线不足。Assistant 2 模拟器是显式例外，但必须卸桨。
- 普通降落约 `0.50 m` 时可能进入 `displayMode=12`，必须调用 `DjiFlightController_StartConfirmLanding()`；否则悬停到超时。
- 降落阶段释放控制权可能返回 `0x1C00000004`；确认已经落地或退出 landing 状态并稳定后，等待 2 秒再有限次重试，绝不为释放控制权调用 `EmergencyStopMotor`。
- 禁止用 `StartForceLanding`、`EmergencyStopMotor`、空中关电机、关闭避障或禁用 RC 失联动作作为常规兜底。
- SDK 反初始化的 `NOT_FOUND` 噪音若出现在 `CLEANUP_DONE` 前且功能结果已确定，应完整记录，不能误报成功或失败。

完整 11 条缺陷见 [`docs/SDK_PITFALLS.md`](docs/SDK_PITFALLS.md)。

## 9. RID 与坐标

- `POSITION_FUSED` 经纬度单位为弧度；填入 RID 前必须做 `rad * 180 / PI`。
- `T_DjiFlightControllerRidInfo` 按官方 sample 的可执行语义接收十进制度。
- `--lat/--lon` 接收十进制度；M7 仅用 Pilot 2 的现场 WGS-84 坐标。
- 禁止 sample 深圳坐标以及未经转换的 GCJ-02/BD-09。
- RID `altitude` 单位和参考面仍无 DJI 官方定论；当前按整数米传入，不得据此声称 M7 已放行。

## 10. M7 绝对门禁

M7 前至少确认：

- USB WiFi 实际芯片为 `RTL8852BU` 或 `RTL88X2BU` 并完成目标机验证；
- 户外授权场地、GNSS/Home Point、现场 WGS-84 坐标；
- 电池建议不低于 80%，电量/返航门槛获批；
- 飞行器 USB 已拔除并重启，`--sim` 未出现；
- 桨叶、避障、失联动作、RC、操作员、安全员和现场批准全部就绪；
- `~/.config/autostart/dc-m4d-motor-test.desktop` 当前是否存在尚未知；必须在妙算 3 实机核验不存在，并在卸桨、RC 在手条件下冷启动超过 30 秒确认无自动获权/电机动作。

不得把 M6、卸桨电机测试或 16:04 安全拒绝当作 M7 通过证据。

## 11. 后续开发分层

- 航线规划、状态机、安全逻辑：优先在模拟器反复验证。
- AI 缺陷识别模型训练与量化：妙算 3 独立供电运行，无需开飞机。
- 相机取流、云台控制：真机地面验证，模拟器不提供相机/云台/视觉传感器。
- 感知与控制联动：最后进入真机户外阶段。

感知层与飞行层必须解耦：感知模块输入图片/视频帧，输出缺陷坐标、类型和置信度；飞行决策输入感知结果与遥测快照，输出航点、拍照指令或告警。

## 12. 凭证与提交边界

- App Key 与 Advanced License 仍需轮换/重新签发，并在妙算 3 重新编译。
- 真实凭证、厂家资料、SDK、构建产物、二进制、DPK、日志、RID/场地坐标和飞行敏感数据不得提交。
- 只暂存任务明确要求的文件；不得顺带提交脚本模式变化或 Windows 历史源码。
- GitHub 归档前，Mac 必须确认待提交源码来自妙算 3 最新真源。
