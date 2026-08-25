# 运行手册与现场安全

三种运行模式的操作步骤、前置检查和停止条件。所有命令只在妙算 3 `192.168.8.8` 上执行。

本文不替代 DJI 手册、法规、空域审批或现场制度。Agent 不得自行运行电机或飞行命令；本文供获批后由合格操作员执行。

| 模式 | 机身 USB | 桨 | 操作入口 | 已验证到哪 |
|---|---|---|---|---|
| A Assistant 2 模拟器 | 连 Windows | 卸 | 妙算 3 shell（`eth0`） | 完整起降闭环 |
| B 真机卸桨电机 | 拔除并重启 | 卸 | 妙算 3 shell，或 Pilot Widget | 两条路径均已实测 |
| C 真机户外飞行 | 拔除并重启 | 门禁通过后装 | **必须是 Pilot Widget** | **未执行**，只验证了拒绝路径 |

飞行时妙算 3 不需要联网：它与 Pilot 走 DJI 图传链路，不是 IP 网络（见 [HARDWARE](HARDWARE.md#飞行时妙算-3-不需要联网)）。地面的 `eth0` 网线飞前拔掉，也拿不到 shell —— 所以模式 C 的操作入口只能是遥控器。

启动器参数见 `run.sh --help`。日志双份落盘：`*.clean.log` 复盘用，`*.full.log` 排查 SDK 问题用，两份都要保留，都不进 Git。

---

## 每次运行前（三种模式通用）

- [ ] 已明确选择 A/B/C，命令、机身 USB、桨叶、网络四项与模式一致。
- [ ] 操作员持 RC 全程在手；安全员按当前模式要求在场并批准。
- [ ] 只运行一个 PSDK 应用，无残留进程或端口占用（PSDK 通道独占）。
- [ ] 运行的是妙算 3 真源，不是 Windows 历史副本。
- [ ] `GPS_LEVEL_MIN` / `BATTERY_PCT_MIN` / `PREFLIGHT_PASS_MIN` / 各类超时均未被擅自修改。
- [ ] 日志目录可写、空间充足。
- [ ] 第 1 节 autostart 核验已通过（物理电机与 M7 必须；模式 A 建议）。

任一命中即停止：

- [ ] 桨叶未全部卸除（除完整门禁通过的 M7）。
- [ ] 操作员或安全员要求停止，或 RC、图传、人工接管不可用。
- [ ] 必需 topic 未初始化、过期或相互矛盾。
- [ ] 主线程仍调用 `DjiFcSubscription_GetLatestValueOfTopic`。
- [ ] `--full` 仍在用 3/5 多数表决，而不是任一样本失败即 hard fail。
- [ ] 控制权回调没按 `curJoystickCtrlAuthority` 区分获得与丢失。
- [ ] 把 `HEIGHT_FUSION` 单值当起降主判据。
- [ ] 用 force landing、空中停桨、关避障、禁用 RC 失联或自动抢权作常规兜底。
- [ ] App/Pilot/HMS 有未解释的飞控、动力、电池、定位或避障告警。
- [ ] 真实凭证、受控坐标或飞行敏感数据将进入 Git 或公开日志。

## 1. Autostart 门禁

```
自启动执行程序已删除
```
---

## 2. 模式 A：Assistant 2 模拟器

用于反复验证飞行逻辑、航线规划、状态机、超时与中止分支。模拟器只提供飞行动力学和 GPS，**不模拟相机、云台、视觉传感器**。

前置：

- [ ] **全部桨叶已卸除。**
- [ ] Windows 只跑 DJI Assistant 2，没有编辑代码。
- [ ] 机身 USB 已连 Windows，模拟器已启动。
- [ ] `--lat/--lon/--alt` 与本次模拟器配置一致，且是十进制度。
- [ ] 命令包含 `--sim`，终端会打印醒目的模拟器警告。
- [ ] RC 在手，按"卸桨电机可能动作"的标准清场。

```bash
run.sh --full --sim --lat X --lon Y --alt Z --hover 5000
```

`X/Y/Z` 由本次模拟器配置提供，不要把示例值当真实场地坐标提交。期望证据：

```text
PREFLIGHT good=5/5
RESULT=PASS mode=full_takeoff_land
```

模拟器落地时 `gps_level=0`、起飞后 `5`、再落地归零，这正是必须显式 `--sim` 的原因，详见 [ISSUES 第 10 条](ISSUES.md)。

额外停止条件：命令缺少 `--sim`，或有人试图手改安全常量替代该参数。

## 3. 模式 B：真机卸桨电机

用于电机，以及相机、云台等需要真实硬件但不离地的验证。`--motor-test` 不检查 GPS，**不能外推为 `--full` 起飞许可**。

前置：

- [ ] **全部桨叶已卸除。**
- [ ] 机身 USB 已物理拔除。
- [ ] 拔线后飞行器**已经重启**，不是只拔线继续运行。
- [ ] Pilot 2 不再显示 `0x16200101` USB 告警。
- [ ] 妙算 3 走普通 USB-C/Realtek 扩展坞的 `eth0=192.168.8.8`，不依赖机身 RNDIS。
- [ ] RC 打 N 档并在手；操作员、安全员、禁入区、中止口令就绪。
- [ ] `--lat/--lon` 来自 Pilot 2 当前真实 WGS-84 十进制度，不是 sample、GCJ-02 或 BD-09。
- [ ] 相机/云台测试与电机动作的边界已单独批准。

```bash
run.sh --motor-test --lat X --lon Y --alt Z
```

已验证结果：

```text
TURN_ON_MOTORS code=0x00000000
flightStatus: 0(STOPED) -> 1(ON_GROUND)
```

结论必须由遥测证据决定。2026-08-04 曾出现过假成功：`TurnOnMotors` 返回 `0x00000000` 之后控制权立刻被 `RC_LOST` 收回，电机实际没转（`flightStatus` 全程停在 `0`），旧代码照样打印成功。现在以 `flightStatus` 到过 `ON_GROUND` 为唯一通过依据。

额外停止条件：

- [ ] 出现 `0x1D000000C8` / arrest-flying `(200)` —— **不要重试电机命令**，回到拔线并重启流程。
- [ ] 状态未按期进入 `ON_GROUND`、遥测陈旧、控制权异常、有人进入禁入区。
- [ ] 退出后电机未停止或控制权状态不明确。

## 4. 模式 C：真机户外飞行（M7，未执行）

**真实起飞、悬停、降落尚未执行。** 2026-07-30 16:04 只验证了室内无 GNSS 的 fail-closed 拒绝路径，不得写成 M7 通过。

```bash
run.sh --full --lat <现场Pilot_2_WGS84纬度> --lon <现场Pilot_2_WGS84经度> --alt Z
```

**严禁加 `--sim`。** 不要在仓库、日志样例或聊天里记录真实受控场地坐标。

### 4.1 Widget

代码现状（`main.c`）：

- Widget 只注册了 3 个控件：`WIDGET_IDX_ARM`（解锁开关）、`WIDGET_IDX_MOTOR_TEST`、`WIDGET_IDX_STOP`。
- `WidgetServiceLoop()` 只 dispatch `WCMD_MOTOR_TEST` 一种命令。
- `DjiFlightController_StartTakeoff()` / `StartLanding()` 只出现在 `main()` 的 `--full` 命令行分支里，Widget 路径在进入预检之前就 `return` 了。
- `app_json/app.json` 的应用说明也如实写着"本版本不会自动起飞：起飞动作尚未接入操作员确认入口"。

**所以 M7 之前必须先给 Widget 加起飞/降落触发路径**，并且要带上与电机测试同级的保护：先解锁开关再按动作、一次解锁只换一次动作、动作结束自动解除武装、空闲不占控制权、随时可按立即停止。这条路径本身也要先在模拟器和卸桨条件下验证。

在这条做完之前，M7 门禁下面的其他项都还谈不上。

### 4.1 真实程序控制起飞 - M7步骤

待补充。
