# 三种运行模式操作手册

状态基线：**2026-07-30 16:10**。所有命令只在妙算 3 `192.168.8.8` 上执行。Agent 不得自行运行电机或飞行命令；本文用于获批后由合格操作员执行。

## 1. 真源与通用边界

唯一运行真源：

```text
工作区    /open_app/DC_M4D_Dev
源码      /open_app/DC_M4D_Dev/m5_takeoff_land/main.c
构建文件  /open_app/DC_M4D_Dev/m5_takeoff_land/CMakeLists.txt
启动器    /open_app/DC_M4D_Dev/m5_takeoff_land/run.sh
M5 存档   main.c.M5_PASSED
M6 存档   main.c.M6_PASSED
```

Mac 只从妙算 3 拉取并提交；Windows 只运行 Assistant 2。Windows 历史 `m5_takeoff_land/` 不得用于执行、修改或提交。

### 1.1 模式选择

| 模式 | 用途 | 机身 USB | 桨 | 网络 | 16:10 状态 |
|---|---|---|---|---|---|
| A 模拟器飞行 | 飞行逻辑、航线、状态机、超时/中止 | 连接 Windows | 必须卸除 | Assistant 2 + 妙算 3 地面网络 | 完整闭环通过 |
| B 真机电机 | 电机/相机/云台等地面硬件验证 | 拔除并重启 | 必须卸除 | 地面 `eth0` | 电机启停通过 |
| C 真机户外 | M7 物理起降 | 拔除并重启 | 门禁通过后安装 | USB WiFi | 未执行；仅拒绝路径通过 |

### 1.2 启动器与参数

```text
（默认）        dry-run：走到获取控制权，不起飞
--motor-test    只开关电机，不起飞，不检查 GPS
--full          完整起飞 -> 悬停 -> 降落
--sim           模拟器显式声明，运行时将 GPS 门槛降为 0
--lat/--lon     RID 十进制度坐标
--alt           RID altitude（当前按整数米；单位/参考面未决）
--hover         悬停时长
--log           日志落盘路径
```

`run.sh` 自动执行 `ulimit -n 8192`，生成：

- `*.clean.log`：过滤已知 SDK teardown/USB 噪音；
- `*.full.log`：完整日志，必须保留用于复盘。

### 1.3 每次运行前的通用检查

- [ ] 已明确选择 A、B 或 C，命令和物理连接一致。
- [ ] 操作员持有 RC；安全员/现场负责人按当前模式要求在场并批准。
- [ ] 只运行一个 PSDK 应用，无残留进程和端口占用。
- [ ] 运行文件来自妙算 3 真源，未用 Windows 历史副本覆盖。
- [ ] `main.c.M5_PASSED`、`main.c.M6_PASSED` 和当前运行版本的关系已记录。
- [ ] App Key/License、固件、机型和挂载位置符合当次发布记录；真实凭证不写入日志或 Git。
- [ ] 日志目录可写、空间充足，`*.full.log` 与 `*.clean.log` 均会生成。
- [ ] 没有擅自修改 `GPS_LEVEL_MIN`、`BATTERY_PCT_MIN`、`PREFLIGHT_PASS_MIN` 或超时。
- [ ] `~/.config/autostart/dc-m4d-motor-test.desktop` 当前状态已在妙算 3 核验；若存在或无法确认，停止所有装桨/电机/飞行步骤。

## 2. 模式 A：Assistant 2 模拟器飞行

### 2.1 用途与边界

用于反复验证飞行逻辑、航线规划、状态机、超时和中止分支。模拟器只提供飞行动力学和 GPS，不模拟相机、云台或视觉传感器。M6 已完成，不代表 M7 放行。

### 2.2 前置条件

- [ ] **全部桨叶已卸除。**
- [ ] Windows 只运行 DJI Assistant 2，不编辑代码。
- [ ] M4D 机身 USB 已连接 Windows，Assistant 2 模拟器已启动。
- [ ] 模拟器位置/高度已记录；`--lat/--lon` 与模拟器设置一致且为十进制度。
- [ ] 命令包含 `--sim`；终端将显示醒目的模拟器警告。
- [ ] RC 在手，周围按卸桨电机可能动作的标准清场。

### 2.3 命令

在妙算 3 上：

```bash
/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh --full --sim --lat X --lon Y --alt Z --hover 5000
```

`X/Y/Z` 必须由当次模拟器配置提供，禁止把示例值当真实场地坐标提交。

### 2.4 期望证据

```text
PREFLIGHT good=5/5
RESULT=PASS mode=full_takeoff_land
```

Assistant 2 已知行为：落地时 `gps_level=0`，起飞后变为 `5`，落地后再次归零；`sats=15` 且坐标正常。这是使用显式 `--sim` 的原因。

### 2.5 立即停止条件

- [ ] 桨叶未全部卸除。
- [ ] Assistant 2 与实际命令状态不一致。
- [ ] 命令缺少 `--sim`，或有人试图手改安全常量替代该参数。
- [ ] 必需 topic 未初始化/过期/矛盾，或控制权离开 PSDK。
- [ ] 起降状态机超时、出现未解释的飞控/Pilot 告警或操作员要求停止。

## 3. 模式 B：真机卸桨电机验证

### 3.1 用途与边界

用于电机以及需要真实硬件但不离地的相机、云台等验证。`--motor-test` 不检查 GPS，不能外推为 `--full` 起飞许可。

### 3.2 前置条件

- [ ] **全部桨叶已卸除。**
- [ ] M4D 机身 USB 已物理拔除。
- [ ] 拔线后飞行器已经重启；不是只拔线继续运行。
- [ ] Pilot 2 不再显示 USB `0x16200101` 告警。
- [ ] 妙算 3 通过普通 USB-C/Realtek 扩展坞 `eth0=192.168.8.8` 连接；不依赖机身 RNDIS。
- [ ] RC N 档在手，操作员、安全员、禁入区和中止口令就绪。
- [ ] `--lat/--lon` 来自 Pilot 2 当前真实 WGS-84 十进制度坐标，不是 sample、GCJ-02 或 BD-09。
- [ ] 相机/云台测试与电机动作的边界已经单独批准。

### 3.3 命令

```bash
/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh --motor-test --lat X --lon Y --alt Z
```

### 3.4 已验证结果

```text
TURN_ON_MOTORS code=0x00000000
flightStatus: 0(STOPED) -> 1(ON_GROUND)
```

运行结束必须确认电机停止、状态回到安全值、控制权释放或明确转移，并保存双份日志。

### 3.5 立即停止条件

- [ ] 任一桨叶仍安装。
- [ ] 机身 USB 仍连接，或拔线后未重启。
- [ ] 出现 `0x1D000000C8` / arrest-flying `(200)`：不得重试电机命令，回到拔线并重启流程。
- [ ] 状态未按期进入 `ON_GROUND`、遥测陈旧、控制权异常、现场有人进入禁入区。
- [ ] 退出后电机未停止或控制权状态不明确。

## 4. 模式 C：真机户外飞行（M7，未执行）

### 4.1 当前状态

模式 C 的真实起飞、悬停和降落**尚未执行**。2026-07-30 16:04 只验证了室内无 GNSS 的 fail-closed 拒绝路径；不得把它写成 M7 通过。

### 4.2 M7 前置条件

网络与发布：

- [ ] USB WiFi 实际芯片为 `RTL8852BU` 或 `RTL88X2BU`，已在妙算 3 验证驱动、供电和稳定性。
- [ ] 当前可用连接不依赖拖行网线或 M4D 机身 USB。
- [ ] App Key 已轮换、Advanced License 已重新签发，并在妙算 3 重编译。
- [ ] Mac 已从妙算 3 拉取对应真源并归档 GitHub；Windows 历史副本未参与发布。

飞行器与软件：

- [ ] M4D 机身 USB 已拔除并重启；Pilot 2 无 USB arrest-flying 告警。
- [ ] 命令行中**不存在 `--sim`**，默认 `GPS_LEVEL_MIN=4` 未被改动。
- [ ] GNSS/Home Point 持续满足安全门槛；必需 topic 新鲜且一致。
- [ ] 坐标由 Pilot 2 读取，为飞行器当前 WGS-84 十进制度；不是高德/百度 GCJ-02 或 BD-09。
- [ ] RID `altitude` 单位和参考面已经由现场负责人接受；当前未决状态不得静默略过。
- [ ] `~/.config/autostart/dc-m4d-motor-test.desktop` 已确认不存在；卸桨、RC 在手冷启动观察超过 30 秒无自动获权/电机动作。

场地与人员：

- [ ] 户外场地/空域批准、禁入区、天气和风况符合要求。
- [ ] 电池建议不低于 80%，返航和最低电量门槛已批准。
- [ ] RC、图传、避障、返航、失联动作和人工接管已检查。
- [ ] 操作员、安全员、软件观察员和现场负责人到位。
- [ ] 在所有无桨检查完成后才安装正确型号/方向的桨叶。
- [ ] 现场负责人给出与任务 ID 和预检快照绑定的一次性起飞许可。

### 4.3 命令

```bash
/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh --full --lat <现场Pilot_2_WGS84纬度> --lon <现场Pilot_2_WGS84经度> --alt Z
```

**严禁加 `--sim`。**不得在仓库、日志样例或聊天中记录真实受控场地坐标。

### 4.4 已验证的拒绝路径

2026-07-30 16:04 室内真机、无 `--sim`：

```text
PREFLIGHT sample=1 gps=0 sats=0
HARD_FAIL
cleanup: in_air=0 authority_held=0
```

程序立即中止，未申请控制权，未发出起飞指令。`--full` 任何一次预检采样失败都必须立即 `PREFLIGHT_HARD_FAIL`，不能恢复旧 3/5 多数表决。

### 4.5 飞行中停止/接管条件

人员进入、姿态异常、漂移、GNSS/电量恶化、遥测陈旧、控制权离开 PSDK、HMS/Pilot 告警或任一现场人员提出停止时，立即按现场程序人工接管/中止。应用不得以 force landing、空中停桨或自动抢权代替判断。

普通降落到约 `0.50 m`、`displayMode=12` 时，在确认着陆区安全后调用 `DjiFlightController_StartConfirmLanding()`。降落期间释放控制权若返回 `0x1C00000004`，等待停止后 2 秒再有限次重试。

## 5. 运行后检查

所有模式结束后：

- [ ] 最终 `RESULT`、状态迁移和错误码已记录。
- [ ] `in_air=0`；物理模式目视确认电机完全停止。
- [ ] 控制权已释放或当前持有者明确；不自动反复抢权。
- [ ] `*.clean.log` 和 `*.full.log` 均已保存到受控位置，不提交 Git。
- [ ] 已区分功能结果与 `hal_usb_bulk.c:217`/SDK 反初始化 `NOT_FOUND` 噪音。
- [ ] 所有偏差和人工接管已复盘；未经重新批准不重复运行。

详细停止条件见 [`SAFETY_CHECKLIST.md`](SAFETY_CHECKLIST.md)，已知 SDK 行为见 [`SDK_PITFALLS.md`](SDK_PITFALLS.md)。
