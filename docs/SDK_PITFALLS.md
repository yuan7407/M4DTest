# DJI SDK 实测缺陷台账

记录基线：**2026-07-30 16:10**。以下 11 条均为 M4D + 妙算 3 + PSDK 3.16.0 项目实测；DJI 官方文档未明确记录这些具体现象。不得把项目观察写成所有机型/固件的官方保证。

每条按“症状 / 错误码或日志 / 排查过程 / 规避方案”记录。编号固定为 1–11，不得重排或用其他问题替换。

## 1. Manifold 3 sample 的 `sprintf` 缓冲区溢出

**症状**

`samples/.../manifold3/application/main.c` 在 Linux Release 构建中启动即 abort，程序业务日志尚未输出，表现为“无日志直接退出”。

**错误码或日志**

- 无 DJI SDK 错误码。
- 触发点：`main.c` 第 561 行附近的 `sprintf`。
- `systemCmd[64]` 实际需要写入 71 字节，触发 Release/glibc FORTIFY 终止。

**排查过程**

从启动即退出且没有应用日志的现象向初始化前路径回溯，定位到 manifold3 sample 的文件日志软链接命令拼接。计算实际命令长度后确认 64 字节缓冲区不足。

**规避方案**

独立最小入口不注册该文件日志 console，不调用 `DjiUser_LocalWriteFsInit`，避免进入该 sample 路径。不得把无日志 abort 误判为认证或 FlightController 失败。

## 2. M4D 不支持 `BATTERY_INFO`

**症状**

订阅 `DJI_FC_SUBSCRIPTION_TOPIC_BATTERY_INFO` 失败，若把它列为必需 topic，会导致初始化或预检无法继续。

**错误码或日志**

```text
0x00000100 NOT_FOUND
```

**排查过程**

逐项订阅 M4D topic 并记录返回码；其他核心状态 topic 正常，`BATTERY_INFO` 单独返回 `NOT_FOUND`。随后验证 `BATTERY_SINGLE_INFO_INDEX1` 可正常回调并提供电量百分比。

**规避方案**

使用 `DJI_FC_SUBSCRIPTION_TOPIC_BATTERY_SINGLE_INFO_INDEX1`，读取 `batteryCapacityPercent`；不得把 `BATTERY_INFO` 作为 M4D 硬依赖。

## 3. 主线程调用 `GetLatestValueOfTopic` 段错误

**症状**

订阅成功后，主线程一调用 `DjiFcSubscription_GetLatestValueOfTopic()` 就发生段错误；仅订阅不读取时程序稳定。

**错误码或日志**

- 典型结果：segmentation fault，无稳定 DJI 返回码。
- M4D 订阅传输层日志：`dji_data_subscription_dds_v3`。
- 2026-07-27 日志中的 `munmap_chunk(): invalid pointer` 判断为同一根因。

**排查过程**

已依次排除：

1. 接收缓冲区大小；改用 1 KiB 中转缓冲区仍崩溃。
2. 字符串结尾符。
3. 时间戳参数传 `NULL`。
4. 某个特定 topic；移除 `DISPLAYMODE` 后崩溃点只会顺移。
5. 订阅本身；订阅后空转 20 秒完全正常，一读取即崩。

结论是 M4D 的 DDS v3 数据路径不适合本项目从主线程使用该拉取接口。

**规避方案**

所有 topic 统一使用：

```text
SubscribeTopic(topic, frequency, callback)
  -> SDK 回调线程写入 mutex 保护的 g_snap
  -> 主线程 GetSnapshot() 复制本地快照
```

主线程对 SDK 数据接口零调用。任何重构重新引入 `DjiFcSubscription_GetLatestValueOfTopic` 都是阻塞问题。

## 4. 获得控制权时也触发控制权事件回调

**症状**

`RegJoystickCtrlAuthorityEventCallback` 不只在丢失控制权时触发；正常获得 PSDK 控制权时同样回调。若“回调触发即置丢权”，任务会在起飞前被误中止。

**错误码或日志**

```text
curJoystickCtrlAuthority=4 (PSDK)
event=3 (PSDK_REQUEST)
```

无 SDK 失败码；这是成功获权时的事件语义。

**排查过程**

对比 Obtain 返回码、`CONTROL_DEVICE` topic 和回调内容：Obtain 成功且当前权威已经是 PSDK=`4`，但回调仍报告 event=`3`。由此确认回调表示“控制权事件”，不能等价为“控制权丢失”。

**规避方案**

按 `curJoystickCtrlAuthority` 分支：

- 等于 PSDK=`4`：记录获得/保持，不置丢权标志。
- 不等于 PSDK：停止发送新命令、通知操作员，不自动抢回。

## 5. 机身 USB 连接触发 arrest-flying 全局锁

**症状**

飞行器机身 USB 连接电脑时，PSDK 与遥控器都无法启动电机或起飞。仅拔线后不重启，锁仍可能保留。

**错误码或日志**

```text
PSDK TurnOnMotors: 0x1D000000C8
arrest-flying state ... (200)
Pilot 2: 无法起飞：已连接USB（0x16200101）
```

**排查过程**

2026-07-29 三次对照：

- 19:16：USB 连接，失败。
- 19:19：拔线并重启，成功。
- 19:22：插回 USB，再次失败。

由 PSDK 与遥控器同时受阻确认这是整机锁，而非单个 API 或 PSDK 控制权问题。

**规避方案**

物理电机和真机飞行前必须：

1. 拔除 M4D 机身 USB；
2. 重启飞行器。

地面 SSH 使用妙算 3 USB-C 扩展坞的 `eth0`，保持机身 USB 空置。Assistant 2 模拟器是显式例外：保持卸桨并使用 `--sim`。

## 6. `hal_usb_bulk.c:217` 拆卸阶段文件描述符泄漏

**症状**

程序拆卸/退出阶段持续刷 USB bulk 读取错误，文件描述符耗尽；单次完整日志可增长到约 7.6 MB。

**错误码或日志**

```text
hal_usb_bulk.c:217
read ret -1 24 Too many open files
```

其中 `24` 是 `EMFILE`。

**排查过程**

确认错误集中于拆卸阶段且重复打开/读取失败，观察文件描述符上限耗尽和日志快速膨胀；功能结果在噪音出现前已经确定。

**规避方案**

`/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh` 启动时执行：

```bash
ulimit -n 8192
```

同时保存 `*.full.log`，屏幕和 `*.clean.log` 过滤已知噪音。过滤不得删除关键返回码、状态迁移或最终结果。

## 7. SDK 反初始化顺序缺陷

**症状**

清理阶段底层 command handler 先于上层模块销毁，上层注销时收到 `NOT_FOUND`，形成多条错误日志。

**错误码或日志**

```text
dji_command.c:769
dji_sdk_state_push.c
dji_core.c:374
dji_core.c:402
NOT_FOUND
```

数字错误码未单独记录；不得擅自补值。

**排查过程**

按时间顺序检查日志，确认错误位于业务结果已经确定后的反初始化过程，并出现在 `CLEANUP_DONE` 之前；官方 demo 也出现同类顺序。未观察到它改变当次飞行状态机的功能结果。

**规避方案**

保留完整日志并将其标记为已知 teardown 噪音，不能因过滤而伪造清理成功。判断当次功能结果时同时检查最终状态、控制权、`in_air` 和 `CLEANUP_DONE`；后续 SDK 升级需重新验证。

## 8. 普通降落约 0.50 m 等待确认

**症状**

普通降落到约 0.50 m 后不再下降，高度稳定；遥控器出现语音和弹窗。若不确认，飞行器悬停到任务超时。

**错误码或日志**

```text
displayMode=12
```

无 SDK 失败码；这是等待确认降落状态。

**排查过程**

观察高度、`STATUS_FLIGHT`、`STATUS_DISPLAYMODE` 与 Pilot 2 提示，确认下降停止并非遥测卡死。调用确认降落 API 后闭环继续完成。该保护用于避免水面、高草等场景误判触地。

**规避方案**

状态机检测到批准的等待确认条件时调用：

```c
DjiFlightController_StartConfirmLanding();
```

调用前仍须检查着陆区、状态新鲜度和人工继续许可；不得用 force landing 替代。

## 9. 降落期间释放控制权被拒绝

**症状**

飞行器处于降落流程时调用 `ReleaseJoystickCtrlAuthority` 失败，立即重试仍可能被拒绝。

**错误码或日志**

```text
0x1C00000004
Not allowed to obtain/release joystick control authority when drone is landing
```

**排查过程**

将失败与飞行状态和降落时间线对齐，确认只在 landing 状态发生；停止/落地后等待，释放可继续处理。

**规避方案**

不要在降落中反复申请/释放控制权。确认已经落地或退出 landing 状态并稳定后，等待 2 秒再有限次重试释放；每次重试必须有上限和日志，不自动抢权，绝不为释放控制权调用 `EmergencyStopMotor`。

## 10. Assistant 2 模拟器落地时 `gps_level=0`

**症状**

Assistant 2 模拟器中，飞行器落地时 `gps_level` 恒为 `0`，起飞后变为 `5`，落地后又回到 `0`；若按真机门槛预检，模拟器无法起飞。

**错误码或日志**

```text
ground: gps_level=0
after takeoff: gps_level=5
after landing: gps_level=0
sats=15
coordinates=<simulator configured value>
```

无 SDK 错误码。

**排查过程**

对比起飞前、空中和落地后的 GPS topic：卫星数和坐标始终正常，只有 `gps_level` 随模拟器飞行状态变化且不保持历史值。因此不能用数据自动猜测“当前是模拟器”。

**规避方案**

模拟器命令必须显式加 `--sim`。该参数只在运行时把 `s_gpsLevelMin` 降为 `0` 并输出醒目警告；真机默认仍是 `GPS_LEVEL_MIN=4`。严禁在模式 C 使用 `--sim`，也不得手工往返修改常量。

## 11. `--full` 预检多数表决不安全（项目缺陷，已修复）

**症状**

旧实现允许“5 次采样中 3 次通过即放行”。GPS/电量门槛时好时坏时仍可能凑够 3 次，尤其风机塔筒附近多径会使 `gps_level` 在 `3/5` 间跳变，可能在定位最差时放行。

**错误码或日志**

旧逻辑没有 SDK 错误码。修复后的拒绝标记：

```text
PREFLIGHT_HARD_FAIL
HARD_FAIL
```

2026-07-30 16:04 室内真机无 `--sim` 证据：

```text
PREFLIGHT sample=1 gps=0 sats=0
cleanup: in_air=0 authority_held=0
```

**排查过程**

模拟器中故意不加 `--sim`，理论上应被地面 `gps_level=0` 拦截；旧逻辑却因采样期间 GPS 从 `0` 变 `5` 而累计到 3/5 通过。这证明多数表决适合抵抗个别读数异常，却不适合 GPS/电量这种安全门槛。

**规避方案**

`--full` 采用 fail-closed：任何一次预检采样不达标即立即 `PREFLIGHT_HARD_FAIL`，不等待剩余采样，不申请控制权，不发送起飞指令。dry-run 与 `--motor-test` 原本不检查 GPS/电量，保持不变。

## 使用规则

- 新现象不得覆盖或重编号上述 11 条；另开记录并经人确认后再纳入。
- 规避方案不是修改安全阈值的授权。`GPS_LEVEL_MIN`、`BATTERY_PCT_MIN`、`PREFLIGHT_PASS_MIN` 和各类超时不得由 Agent 擅自调整。
- 缺陷台账只描述项目实测，不替代 DJI 修复公告或官方支持答复。
