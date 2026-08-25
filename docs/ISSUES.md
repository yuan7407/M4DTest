# DJI SDK 实测缺陷与 M4D 语义

M4D + 妙算 3 + PSDK 3.16.0 上的项目实测。DJI 官方文档没有记录这些现象，也不要反过来把项目观察写成 DJI 对所有机型/固件的保证。

编号 1–11 固定，不重排、不替换。新现象另开条目，经人确认后纳入。

---

## 1. manifold3 sample 的 `sprintf` 缓冲区溢出

Linux Release 构建下**启动即 abort，没有任何业务日志**，极易误判成认证失败或 FlightController 初始化失败。

触发点是 `samples/.../manifold3/application/main.c` 第 561 行附近拼日志软链接命令：`systemCmd[64]` 实际要写 71 字节，glibc FORTIFY 直接终止。没有 DJI 错误码。

从"启动即退出且无日志"往初始化前的路径回溯定位，算出实际命令长度后确认缓冲区不足。

**规避**：不注册官方文件日志 console，不调用 `DjiUser_LocalWriteFsInit`。本项目自己的文件日志用 `vsnprintf + sizeof`，设计上不可能溢出。

## 2. M4D 不支持 `BATTERY_INFO`

```text
DJI_FC_SUBSCRIPTION_TOPIC_BATTERY_INFO -> 0x00000100 NOT_FOUND
```

逐项订阅并记录返回码时发现的：其他核心状态 topic 正常，只有这一个 `NOT_FOUND`。

**规避**：用 `BATTERY_SINGLE_INFO_INDEX1`，字段 `batteryCapacityPercent`。不要把 `BATTERY_INFO` 当 M4D 的硬依赖。

## 3. 主线程调用 `GetLatestValueOfTopic` 段错误

这是本清单里最重要的一条。订阅全部返回成功，程序空转 20 秒完全正常，**一开始读取几次之内必崩**。gdb 下不稳定复现，说明破坏的是内存/线程状态，没有稳定的 DJI 返回码。同事 2026-07-27 日志里的 `munmap_chunk(): invalid pointer` 是同一根因。

已逐个排除：

1. 接收缓冲区大小 —— 换 1 KiB 中转缓冲仍崩
2. 字符串结尾符
3. 时间戳参数传 `NULL`
4. 某个特定 topic —— 移除 `DISPLAYMODE` 后崩溃点只是顺移
5. 订阅本身 —— 订阅后不读取则完全稳定

M4D 的订阅传输层是 `dji_data_subscription_dds_v3`，与老机型不同。官方 `test_fc_subscription.c` 的用法是高频数据走回调，轮询只在 `osalHandler->TaskCreate` 建的专用任务里做。

**规避**：全部 topic 走回调，主线程对 SDK 数据接口零调用。

```text
SubscribeTopic(topic, freq, callback)
  -> SDK 回调线程写入 mutex 保护的 g_snap
  -> 主线程 GetSnapshot() 复制本地副本
```

任何重构重新引入 `DjiFcSubscription_GetLatestValueOfTopic` 都是阻塞问题，不是风格分歧。

## 4. 获得控制权时也触发控制权事件回调

`RegJoystickCtrlAuthorityEventCallback` 不只在丢权时触发，**正常拿到 PSDK 控制权时同样回调**：

```text
curJoystickCtrlAuthority=4 (PSDK)
event=3 (PSDK_REQUEST)
```

这不是失败码，是成功获权的事件语义。对比 Obtain 返回码、`CONTROL_DEVICE` topic 和回调内容后确认：Obtain 成功、当前权威已经是 PSDK=`4`，回调仍报 event=`3`。

**规避**：按 `curJoystickCtrlAuthority` 分支 —— 等于 `4` 就记录获得/保持，不置丢权标志；不等于 `4` 才停止发新命令并通知操作员，且不自动抢回。"回调触发即判定丢权"会让任务在起飞前被误中止。

## 5. 机身 USB 连接触发 arrest-flying 全局锁

```text
PSDK TurnOnMotors: 0x1D000000C8
arrest-flying state ... (200)
Pilot 2: 无法起飞：已连接USB（0x16200101）
```

PSDK 和遥控器同时被拦，说明是整机锁而不是 PSDK 控制权问题。2026-07-29 三次对照：19:16 USB 连接失败 / 19:19 拔线并重启成功 / 19:22 插回再次失败。

**规避**：物理电机和真机飞行前必须拔除机身 USB **并重启飞行器**，只拔线不够。地面 SSH 走妙算 3 扩展坞的 `eth0`，机身 USB 全程空置。Assistant 2 模拟器是显式例外，但仍必须卸桨。

## 6. `hal_usb_bulk.c:217` 拆卸阶段文件描述符泄漏

退出阶段持续刷 USB bulk 读取错误直到 fd 耗尽，单次完整日志能长到约 7.6 MB：

```text
hal_usb_bulk.c:217
read ret -1 24 Too many open files      # 24 = EMFILE
```

错误集中在拆卸阶段，功能结果在噪音出现之前就已经确定。

**规避**：`run.sh` 启动时 `ulimit -n 8192`，同时保存 `*.full.log`，屏幕和 `*.clean.log` 过滤已知噪音。过滤不得删掉关键返回码、状态迁移或最终结果。

## 7. SDK 反初始化顺序缺陷

清理阶段底层 command handler 先于上层模块销毁，上层注销时收到 `NOT_FOUND`：

```text
dji_command.c:769
dji_sdk_state_push.c
dji_core.c:374 / dji_core.c:402
```

数字错误码未单独记录，不要擅自补值。按时间顺序看日志，这些错误位于业务结果已定之后、`CLEANUP_DONE` 之前；官方 demo 同样出现。未观察到它改变当次状态机的功能结果。

**规避**：完整记录并标记为已知 teardown 噪音，不能因为过滤就伪造清理成功。判断功能结果要同时看最终状态、控制权、`in_air` 和 `CLEANUP_DONE`。SDK 升级后重新验证。

## 8. 普通降落约 0.50 m 进入等待确认

降到约 0.50 m 后不再下降，高度稳定，遥控器出现语音和弹窗。不确认就悬停到任务超时。官方文档既没说明这个行为，也没给出对应的 displayMode 值。

```text
displayMode=12
```

观察高度、`STATUS_FLIGHT`、`STATUS_DISPLAYMODE` 和 Pilot 2 提示，确认下降停止不是遥测卡死；调用确认降落 API 后闭环继续完成。该保护用于避免水面、高草等误判触地场景。

**规避**：调用 `DjiFlightController_StartConfirmLanding()`。调用前仍要检查着陆区、状态新鲜度和人工继续许可。**不得用 force landing 绕过**。

## 9. 降落期间释放控制权被拒绝

```text
0x1C00000004
Not allowed to obtain/release joystick control authority when drone is landing
```

只在 landing 状态发生；落地或退出 landing 后释放可正常处理。

另一个容易混淆的码是 `0x1C00000008`（当前已无控制权），2026-08-04 实测：控制权被 RC 以 `RC_LOST` 收回后仍去释放就会返回它，**重试无意义**。

**规避**：先用 `CONTROL_DEVICE` 遥测独立判断是否真的还持有，再决定要不要调用。只有 `..04`（降落中）值得等 2 秒后有限次重试；`..08` 直接跳过。不自动抢权，绝不为了释放控制权去调 `EmergencyStopMotor`。

## 10. Assistant 2 模拟器落地时 `gps_level=0`

```text
落地:    gps_level=0
起飞后:  gps_level=5
再落地:  gps_level=0
sats=15, 坐标 = 模拟器设定值
```

卫星数和坐标始终正常，只有 `gps_level` 随模拟器飞行状态变化且不保留历史值。**所以不能靠数据自动判断"当前是模拟器"。**

**规避**：模拟器命令必须显式加 `--sim`，它只在运行时把 `s_gpsLevelMin` 降为 `0` 并打印醒目警告；真机默认仍是 `GPS_LEVEL_MIN=4`。真机严禁 `--sim`，也不得手工往返改常量。

## 11. `--full` 预检多数表决不安全（本项目设计缺陷，已修复）

旧实现是"5 次采样中 3 次通过即放行"。多数表决适合抵抗单帧读数异常，**不适合 GPS/电量这类安全门槛** —— "5 次中 3 次 GPS 达标"不等于"GPS 达标"，等于"GPS 时好时坏"，而这恰恰是最该拒绝起飞的状态。风机塔筒附近多径干扰会让 `gps_level` 在 `3/5` 之间跳变，多数表决会在定位质量最差的时刻放行。

暴露过程有点偶然：模拟器里故意不加 `--sim`，理论上应被地面 `gps_level=0` 拦住，实际因为采样期间 GPS 从 `0` 变 `5` 而凑够 3/5 通过。

**修复后**：`--full` 任一采样不达标立即 `PREFLIGHT_HARD_FAIL`，不等剩余采样、不申请控制权、不发起飞指令。2026-07-30 16:04 室内真机验证：

```text
PREFLIGHT sample=1 gps=0 sats=0
PREFLIGHT_HARD_FAIL reason=safety_gate_requires_all_samples_pass
cleanup: in_air=0 authority_held=0
```

dry-run 与 `--motor-test` 本来就不检查 GPS/电量，行为不变。**这个例外不得扩散到 `--full`。**

---

## M4D 实测语义

### Topic 支持矩阵

| Topic | M4D | 项目用法 |
|---|---|---|
| `STATUS_FLIGHT` | 支持 | 起降/电机的主判据 |
| `STATUS_DISPLAYMODE` | 支持 | 飞行模式辅助判据 |
| `HEIGHT_FUSION` | 支持 | 无有效性标志，仅辅助 |
| `CONTROL_DEVICE` | 支持 | 独立确认控制权，不只信返回码 |
| `POSITION_FUSED` | 支持 | 经纬度是弧度，写 RID 前转度 |
| `GPS_SIGNAL_LEVEL` | 支持 | 真机 `--full` 安全门槛 |
| `BATTERY_SINGLE_INFO_INDEX1` | 支持 | `batteryCapacityPercent` |
| `BATTERY_INFO` | **不支持** | `0x00000100 NOT_FOUND`，见第 2 条 |

`HEIGHT_FUSION` 地面电机停止时实测 `-1.00`，电机启动后约 `0.10`。超出传感器范围时数值可能保持不变，且没有有效性标志，所以起降判定一律以 `flightStatus` 为主。

### 枚举值

| 类别 | 实测 |
|---|---|
| 控制权 | RC=`0`、MSDK=`1`、PSDK=`4`、DOCK=`5` |
| 飞行状态 | STOPED=`0`、ON_GROUND=`1`（电机转）、IN_AIR=`2` |
| 显示模式 | ATTI=`1`、P_GPS=`6`、AUTO_TAKEOFF=`11`、等待确认降落=`12` |
| 机型 | M4D=`1000` |
| 挂载位置 | Extension Port=`8`（M4D 只有单 E-Port，不要套用 M400 的 E1/E2/E3） |

### 坐标与 RID

`dji_flight_controller.h` 给 RID 经纬度标注 `unit: rad`，但官方 sample 直接填 `22.542812 / 113.958902` 这样的十进制度深圳坐标 —— 注释和可执行代码矛盾。本项目以 sample 的可执行语义为准：`T_DjiFlightControllerRidInfo` 收十进制度。

`POSITION_FUSED` 仍是弧度源，填 RID 前做 `rad * 180 / PI`。少这一步位置会偏到地球另一侧。

`--lat/--lon` 直接收十进制度。禁止 sample 深圳坐标，禁止高德/百度的 GCJ-02、BD-09（偏移可达数百米）。

RID `altitude` 的单位和参考面**仍无 DJI 官方定论**，当前按整数米传入，这是未解决的实现假设，不能据此声称 M7 已放行。

---

## 证据边界

结论优先级：当前 M4D/妙算 3 对应的 DJI 官方资料 > 固定 PSDK 3.16.0 头文件与 sample > 本项目带时间/版本/返回码的可复现实测 > DJI 官方书面答复。社区材料只用于提出问题，不用于放行。冲突时记录冲突和停止点，不静默套用相近机型。

| 结论 | 来源 |
|---|---|
| 固定 PSDK 3.16.0 | [3.16.0 Release](https://github.com/dji-sdk/Payload-SDK/releases/tag/3.16.0) |
| 3.15.0 起支持 M4D/4TD Pilot + 妙算 3 | [3.15.0 Release](https://github.com/dji-sdk/Payload-SDK/releases/tag/3.15.0) |
| M4D 飞控搭配妙算 3 | [飞行控制教程](https://developer.dji.com/doc/payload-sdk-tutorial/cn/advanced-function/flight-control.html) |
| 妙算 3 为 AArch64 开发环境 | [妙算 3 开发](https://developer.dji.com/doc/payload-sdk-tutorial/cn/manifold-quick-start/manifold-devlopment.html) |
| 妙算应用用 DPK 分发 | [打包 DPK](https://developer.dji.com/doc/payload-sdk-tutorial/cn/manifold-quick-start/build-dpk.html) |
| 妙算 3 与 Pilot 走 DJI SDR / 4G 图传链路，非 IP 网络 | [产品概述](https://developer.dji.com/doc/payload-sdk-tutorial/en/manifold-quick-start/manifold-development-introduction/manifold-product-overview.html) |
| DPK 装好后可在 Pilot 与 FlightHub 2 启停、查状态 | [应用管理](https://developer.dji.com/doc/payload-sdk-tutorial/en/manifold-quick-start/manifold-platform-capabilities/application-management.html) |
| Widget UI 在 Pilot 上渲染，操作员据此控制动作 | [自定义控件](https://developer.dji.com/doc/payload-sdk-tutorial/en/function-overview/basic-function/custom-widget.html) |
| 妙算 3 自带 `dji_app_ctl` 管理应用 | [系统工具](https://developer.dji.com/doc/payload-sdk-tutorial/en/manifold-quick-start/manifold-platform-capabilities/system-tools.html) |
| USB-C 口不支持显示输出；推荐 hub 型号 | [快速上手](https://developer.dji.com/doc/payload-sdk-tutorial/en/manifold-quick-start/quick-demo.html) |
| FlightController 接口定义 | [`dji_flight_controller.h`](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/psdk_lib/include/dji_flight_controller.h) |
| 订阅 topic 定义 | [`dji_fc_subscription.h`](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/psdk_lib/include/dji_fc_subscription.h) |
| 起降调用顺序参考 | [`test_flight_control.c`](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/samples/sample_c/module_sample/flight_control/test_flight_control.c) |
| USB WiFi 芯片范围 | 本地 `妙算3-厂家工具包/Manifold_3_Release_Notes_cn.pdf` |

固定版本：

```text
Tag      3.16.0
Commit   9af08536df3671ed77aee02f1f2e4173b0e0f558
Runtime  V3.16.0-beta.0-build.2338 Mar 11 2026
```

官方头文件提供了 force landing、emergency stop 等高风险接口。本项目正常闭环只用普通起飞、普通降落、确认降落，**不把它们当失败兜底**。上面第 8 条的 0.50 m 确认降落是项目证据，不是官方对所有版本的常量承诺。

规避方案不构成修改安全阈值的授权。`GPS_LEVEL_MIN`、`BATTERY_PCT_MIN`、`PREFLIGHT_PASS_MIN` 和各类超时不得由 Agent 擅自调整。
