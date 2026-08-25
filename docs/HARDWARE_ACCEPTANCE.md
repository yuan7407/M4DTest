# 硬件、网络与实机验收

本文件记录进入各运行模式前的实测事实、连接边界和停止条件。未知项必须写“未知”，不得用相近机型、sample 默认值或 Windows 历史副本补空白。

> **状态基线（2026-07-30 16:10）**：本记录覆盖 commit `588fa19` 及此前文档。M5 实机卸桨电机启停已完成；M6 Assistant 2 模拟器完整起飞—悬停—降落已完成；M7 真机户外起降未执行。

## 1. 角色、设备与里程碑

### 1.1 四端角色

| 端 | 允许职责 | 禁止事项 |
|---|---|---|
| 妙算 3 `192.168.8.8` | 唯一真源；编译、运行、实机验证 | Git commit/push |
| Mac | 编辑；从妙算 3 拉取；Git commit/push | 编译或替代实机验证 |
| Windows | DJI Assistant 2、固件升级、模拟器 | 修改代码、提供源码真相 |
| GitHub | 版本归档 | 接收未从妙算 3 拉取的历史源码 |

同步方向只有：`妙算 3 --pull--> Mac --push--> GitHub`。

### 1.2 设备与版本

| 设备/软件 | 当前实测 | 结论 |
|---|---|---|
| Matrice 4D | `V17.02.05.21` | 机型枚举 `1000` |
| 妙算 3 | `17.00.0101` | Jetson Orin NX / AArch64 |
| 挂载位置 | Extension Port | 枚举 `8` |
| PSDK | tag `3.16.0`；commit `9af08536df3671ed77aee02f1f2e4173b0e0f558` | 固定版本 |
| PSDK 运行版本 | `V3.16.0-beta.0-build.2338 Mar 11 2026` | 项目实测 |
| 遥控器 | 固件 `01.64.0820`；型号待补录 | 运行时操作员持有 |
| Pilot 2 | App 版本待补录 | 坐标只从 Pilot 2 读取 |
| 飞行电池 | `37.03.01.42` | 已记录 |
| 系统预装 PSDK | 3.12.0，`/usr/lib/` | 过旧，禁止使用 |

### 1.3 里程碑结论

| 阶段 | 状态 | 验收边界 |
|---|---|---|
| M0 账号/应用/高级 License | 已完成 | App Key/License 后续仍须轮换 |
| M1 固件对齐 + SSH | 已完成 | 目标机可达 |
| M2 AArch64 原生编译 | 已完成 | 只在妙算 3 编译 |
| M3 Core、认证、机型识别 | 已完成 | M4D + Extension Port |
| M5 遥测、控制权、电机启停 | 已完成 | 2026-07-29 实机卸桨，未离地 |
| M6 模拟器完整起降闭环 | **已完成** | 2026-07-30 Assistant 2，卸桨 |
| M7 真机户外起降 | **未执行** | USB WiFi、场地和完整门禁待完成 |

## 2. 硬件连接方案

### 2.1 已作废：机身 USB/RNDIS 主链路

```text
电脑 USB -> M4D 机身 USB -> RNDIS -> 妙算 3
```

该方案不再用于物理电机或飞行：

- 连接会触发整机 arrest-flying；PSDK 返回 `0x1D000000C8`，Pilot 2 返回 `0x16200101`。
- 解除必须拔掉机身 USB **并重启飞行器**；只拔线不足。
- macOS 不支持该 RNDIS 链路，`en3/en4` 始终 `status: inactive`；Windows 只能在 Assistant 2 场景使用机身 USB。
- Assistant 2 模拟器是显式例外，但必须卸桨并使用 `--sim`。

### 2.2 当前地面开发方案

```text
妙算 3 USB-C
  -> 普通 USB-C 扩展坞（Realtek 以太网）
  -> 网线 -> 路由器 -> Mac/电脑

妙算 3 eth0 = 192.168.8.8（DHCP，UP，主用）
M4D 机身 USB = 空置
```

验收结论：

- [x] `eth0` 为 UP，`192.168.8.8` 可 ICMP/SSH。
- [x] M4D 机身 USB 空置时不触发 arrest-flying。
- [x] SSH 与物理飞控链路可同时工作。
- [x] 扩展坞可独立给妙算 3 供电；飞机不开机时可 SSH、编译和传文件。
- [x] 普通 USB-C 扩展坞的 Realtek 网卡实测可用。
- [x] 雷电 5 扩展坞不可用：妙算 3 是 USB 3.0 主机，协商失败时妙算 3 不亮且网卡 inactive。

### 2.3 妙算 3 三张网卡

| 接口 | 地址 | 来源/状态 | 用途 |
|---|---|---|---|
| `eth0` | `192.168.8.8` | 普通 USB-C 扩展坞，UP | 当前地面开发主链路 |
| `rndis0` | `192.168.42.2` | E-Port 内部 | 非官方示例 `.120`，不得当作电脑直连地址猜测 |
| `l4tbr0` | `192.168.55.1` | L4T USB 网桥 | 系统桥接，不是地面主链路 |

M4D 只有单 E-Port，禁止套用 M400 E1/E2/E3 地址。

### 2.4 M7 飞行联网方案（待实施）

飞行时不能拖网线，妙算 3 必须改用 USB WiFi。DJI V17 更新说明指定适配：

- `RTL8852BU`
- `RTL88X2BU`

采购时必须让卖家确认**实际芯片**；同一外观/型号可能换芯。未在妙算 3 验证驱动、连接稳定性和供电前，不得进入 M7。

## 3. 三种运行模式

三种接口路径均有实测证据，但证据边界不同：模式 A 完成完整模拟闭环；模式 B 完成卸桨电机；模式 C 只完成安全拒绝路径，户外起降本体未执行。

| 模式 | 机身 USB | 桨 | 妙算 3 网络 | 状态 |
|---|---|---|---|---|
| A Assistant 2 模拟器 | 连接 Windows | 必须卸除 | `eth0` 可保留 | 完整起降闭环已通过 |
| B 真机电机 | 拔除并重启飞行器 | 必须卸除 | 地面 `eth0` | 电机启停已通过 |
| C 真机户外 M7 | 拔除并重启飞行器 | 门禁通过后安装 | USB WiFi | 未执行；仅拒绝路径通过 |

### 3.1 模式 A：模拟器

```bash
/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh --full --sim --lat X --lon Y --alt Z --hover 5000
```

前置条件：Assistant 2 已连接、全部卸桨、RC/操作员在场、明确使用模拟器坐标。实测结果：

```text
PREFLIGHT good=5/5
RESULT=PASS mode=full_takeoff_land
```

Assistant 2 落地时 `gps_level=0`，起飞后为 `5`，落地后再次归零；卫星数和坐标仍有效。必须显式 `--sim`，不能自动推断环境。

### 3.2 模式 B：真机卸桨电机

```bash
/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh --motor-test --lat X --lon Y --alt Z
```

前置条件：全部卸桨；机身 USB 已拔除；飞行器已重启；RC N 档在手；现场已批准；`X/Y` 使用 Pilot 2 当前真实 WGS-84 十进制度坐标，禁止 sample、GCJ-02 或 BD-09。实测：

```text
TURN_ON_MOTORS code=0x00000000
flightStatus: 0(STOPED) -> 1(ON_GROUND)
```

### 3.3 模式 C：真机户外飞行（M7）

```bash
/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh --full --lat <Pilot_2_WGS84纬度> --lon <Pilot_2_WGS84经度> --alt Z
```

- **严禁添加 `--sim`。**
- 使用 Pilot 2 读取的飞行器当前 WGS-84 坐标；禁止高德/百度 GCJ-02 坐标。
- 机身 USB 拔除并重启；妙算 3 使用已验证 USB WiFi；完整门禁通过后才装桨。

2026-07-30 16:04 室内拒绝验证：

```text
PREFLIGHT sample=1 gps=0 sats=0
HARD_FAIL
cleanup: in_air=0 authority_held=0
```

程序未申请控制权、未发出起飞指令。该证据证明 fail-closed 路径有效，不是 M7 起飞证据。

完整步骤见 [`RUN_MODES.md`](RUN_MODES.md)。

## 4. 真源、运行环境与程序架构

### 4.1 妙算 3 真源

```text
工作区    /open_app/DC_M4D_Dev
源码      /open_app/DC_M4D_Dev/m5_takeoff_land/main.c
构建文件  /open_app/DC_M4D_Dev/m5_takeoff_land/CMakeLists.txt
M5 存档   main.c.M5_PASSED
M6 存档   main.c.M6_PASSED
启动器    /open_app/DC_M4D_Dev/m5_takeoff_land/run.sh
```

妙算 3 是唯一真源。Mac 提交源码前必须从这里拉取；Windows 历史副本不得用于提交或实现判断。

### 4.2 目标机环境

| 项目 | 实测值 |
|---|---|
| 平台 | NVIDIA Jetson Orin NX / AArch64 |
| 系统 | Ubuntu 20.04.6 LTS / `5.10.192-tegra` |
| CUDA / cuDNN / TensorRT | 11.4 / 8.6.0 / 8.5.2 |
| GCC / CMake / Python | 9.4.0 / 3.16.3 / 3.8.10 |
| 工作区 | `/open_app/DC_M4D_Dev` |
| 旧路径 | `/open_app/bladehawk`，已作废 |

脚本必须使用 LF；PSDK 通道独占，出现 `Address already in use` 时先清理残留进程，不并行重试。

### 4.3 启动、日志与数据流

`run.sh` 自动执行 `ulimit -n 8192`，输出两类日志：

- `*.clean.log`：过滤 SDK 已知噪音；
- `*.full.log`：完整原始日志。

```text
飞控 push -> SDK 线程 -> 7 个 topic 回调 -> g_snap（pthread mutex）
主线程 -> GetSnapshot() -> 本地副本 -> 判定逻辑
```

主线程对 SDK 数据接口零调用。禁止 `DjiFcSubscription_GetLatestValueOfTopic()`；M4D 的 `dji_data_subscription_dds_v3` 路径实测一读即崩。

参数：默认 dry-run；`--motor-test` 只开关电机；`--full` 完整起降；`--sim` 运行时放宽模拟器 GPS 门槛；`--lat/--lon/--alt` 传 RID；`--hover` 设悬停；`--log` 指定日志。

`--full` 预检采用 fail-closed：任一采样失败即 `PREFLIGHT_HARD_FAIL`。禁止恢复旧“5 次中 3 次通过”的多数表决。

## 5. Topic 支持矩阵与实测枚举

### 5.1 Topic 矩阵

| Topic | M4D 结果 | 项目处理 |
|---|---|---|
| `STATUS_FLIGHT` | 支持 | 起降/电机主判据 |
| `STATUS_DISPLAYMODE` | 支持 | 飞行模式辅助判据 |
| `HEIGHT_FUSION` | 支持 | 无有效性标志，仅辅助 |
| `CONTROL_DEVICE` | 支持 | 独立确认控制权 |
| `POSITION_FUSED` | 支持 | 经纬度为弧度，写 RID 前转为度 |
| `GPS_SIGNAL_LEVEL` | 支持 | 真机 `--full` 安全门槛 |
| `BATTERY_SINGLE_INFO_INDEX1` | 支持 | 使用 `batteryCapacityPercent` |
| `BATTERY_INFO` | **不支持** | `0x00000100 NOT_FOUND`，不得依赖 |

`HEIGHT_FUSION` 地面电机停止时实测 `-1.00`，启动后约 `0.10`。起降判定以 `flightStatus` 为主，高度只作辅助。

### 5.2 枚举

| 类别 | 实测值 |
|---|---|
| 控制权 | RC=`0`、MSDK=`1`、PSDK=`4`、DOCK=`5` |
| 飞行状态 | STOPED=`0`、ON_GROUND=`1`、IN_AIR=`2` |
| 显示模式 | ATTI=`1`、P_GPS=`6`、AUTO_TAKEOFF=`11`、等待确认降落=`12` |
| 飞行器 | M4D=`1000` |
| 挂载位置 | Extension Port=`8` |

控制权回调在获得 PSDK 控制权时也会触发：`curJoystickCtrlAuthority=4`、event=`3(PSDK_REQUEST)`。必须按当前权威分支，不能把每次回调都当作丢权。

## 6. M6 验收与 M7 门禁

### 6.1 M6 通过边界

- [x] Assistant 2 模拟器连接，全部卸桨。
- [x] `--full --sim` 明确启用模拟器模式。
- [x] 预检 `good=5/5`。
- [x] 自动起飞、悬停、普通降落、确认降落完成。
- [x] 结果 `RESULT=PASS mode=full_takeoff_land`。
- [x] 状态机、超时和清理路径取得实测证据。

### 6.2 M7 前必须完成

- [ ] `RTL8852BU` 或 `RTL88X2BU` USB WiFi 已采购并在妙算 3 验证。
- [ ] 户外场地/空域批准、禁入区和天气条件满足要求。
- [ ] GNSS/Home Point 持续满足安全门槛；坐标来自 Pilot 2 WGS-84。
- [ ] 电池建议不低于 80%，返航和电量门槛获批。
- [ ] 机身 USB 已拔除，飞行器已重启，命令中没有 `--sim`。
- [ ] 桨叶、RC、避障、失联动作、操作员、安全员和现场批准全部就绪。
- [ ] App Key/Advanced License 已轮换/重签，并在妙算 3 重编译。
- [ ] RID `altitude` 单位/参考面已有可接受结论。
- [ ] 遥控器型号与 Pilot 2 App 版本已补录。
- [ ] `~/.config/autostart/dc-m4d-motor-test.desktop` 当前状态已在妙算 3 核验；必须确认不存在，并在卸桨、RC 在手条件下冷启动超过 30 秒复核无自动获权/电机动作。

最新 16:10 状态没有证明 autostart 当前存在或已删除，因此只允许写“未知，M7 前核验”。

## 7. RID、降落与已知缺陷边界

- `POSITION_FUSED` 是弧度源；填 RID 前做 `rad * 180 / PI`。
- RID 经纬度按官方 sample 的可执行语义使用十进制度。
- `--lat/--lon` 直接接收十进制度；M7 禁止 sample 深圳坐标、GCJ-02 和 BD-09。
- RID `altitude` 单位/参考面仍无官方定论；当前按整数米传入。
- 约 `0.50 m`、`displayMode=12` 时必须 `StartConfirmLanding()`，否则悬停至超时。
- 降落中释放控制权返回 `0x1C00000004` 时，等待停止后 2 秒再重试。
- `hal_usb_bulk.c:217` 拆卸可能泄漏 FD；`run.sh` 用 `ulimit -n 8192` 和日志过滤缓解。
- SDK 反初始化顺序可能在 `CLEANUP_DONE` 前产生 `NOT_FOUND`，需结合功能结果判断。

11 条完整项目缺陷见 [`SDK_PITFALLS.md`](SDK_PITFALLS.md)。

## 8. 验收结论

- [x] M0–M3 已完成。
- [x] M5 回调遥测、控制权、卸桨电机启停已完成。
- [x] 新 `eth0=192.168.8.8` 地面链路已验证，机身 USB 可空置。
- [x] M6 Assistant 2 模拟器完整起降闭环已完成。
- [x] 模式 C 的室内 fail-closed 拒绝路径已验证。
- [ ] M7 USB WiFi 和户外条件：未完成。
- [ ] M7 真机户外起降：未执行。

现场负责人：`________________`　日期：`________________`
