# M4D + 妙算 3 自动起降 MVP 开发计划

> 进度基线：2026-07-29 实测结果优先于此前计划性记录。M0 应用创建/审批、M1 固件/SSH/环境、M2 首次原生编译和 M3 Core 身份/机型验证均已完成。M3 使用全功能 demo 取得了有效的 `DjiCore_Init`、认证、`manifold3`、Matrice 4D 和 `Extension Port` 证据，但没有调用任何 `DjiFlightController_*`、没有申请控制权。下一软件阶段是 M4 独立最小入口；FlightController、订阅、控制权、电机和实飞仍全部未放行。

## 1. 完成定义

MVP 仅在 RC/Pilot 现场有人值守模式下完成一次受控闭环：

1. 妙算 3 上的独立最小 PSDK C 应用初始化成功并持续收到新鲜遥测。
2. 所有预检通过，操作员针对本次任务显式确认。
3. 应用获取控制权，调用普通自动起飞。
4. 遥测确认飞行器进入空中并稳定悬停。
5. 应用调用普通自动降落，在经 M4D 实机确认的条件下调用确认降落。
6. 遥测确认落地且电机停止，应用释放控制权并输出完整任务日志。
7. 任一异常进入可解释失败状态，不调用强制降落或空中停桨。

“API 返回成功”不等于任务成功；“M3 已通过”也不等于 FlightController 或实飞已经验证。

## 2. 已确认事实

- 设计基线是 RC/Pilot 现场有人值守，不使用 Dock 3 / 司空 2 无人值守模式。
- 项目固定 PSDK 3.16.0 / commit `9af08536df3671ed77aee02f1f2e4173b0e0f558`。
- Payload SDK-妙算3应用 APP ID 为 `191489`，高级 License 状态为 `accepted`。
- M4D `17.02.0521`、妙算 3 `17.00.0101`、遥控器 `01.64.0820` 均显示最新。
- M4D 使用单 E-Port；M400 的 `E1/E2/E3 -> .120/.130/.140` 映射不适用。
- Windows RNDIS 地址为 `192.168.42.1`，妙算 3 为 `192.168.42.120`；TCP/22 与 SSH 已实测通过，ICMP 不响应不能作为失败依据。
- 妙算 3 是 Jetson Orin NX / AArch64 / Ubuntu 20.04.6 / Linux `5.10.192-tegra` / JetPack 5.1.x，固定工作区 `/open_app/bladehawk`。
- 项目自带 PSDK 3.16.0 已在妙算 3 原生编译，生成约 2.1 MB AArch64 ELF 与 DPK；`/usr/lib/` 预装 3.12.0 过旧，禁止使用。
- M3 运行时版本为 `V3.16.0-beta.0-build.2338 Mar 11 2026`，设备为 `manifold3`，飞行器为 `Matrice 4D`，安装位置为 `Extension Port`，飞行器版本为 `V17.02.05.21`；`DjiCore_Init` 和身份认证通过。
- M3 执行的是含 widget、MOP、Cloud API 等模块的全功能 demo，但没有调用任何 `DjiFlightController_*`、没有申请控制权，因此身份和机型证据有效；该 demo 不作为起降代码基线。
- 旧组合产生的 M400 RTK 误报已由妙算 3 `17.00.0101` + PSDK 3.16.0 独立识别为 M4D 而关闭。
- PSDK 通信通道独占；同一时刻只能有一个应用连接飞控。

## 3. 当前未放行与未决项

### 3.1 明确未放行

在另行批准前，禁止执行：

- `DjiFlightController_Init` 或其他任何 `DjiFlightController_*`；
- `DjiFcSubscription_Init` 或 topic 实机订阅；
- 获取或释放飞控控制权；
- 任何电机、起飞、降落、返航或参数修改 API；
- 任何自动实飞。

飞控相关台架操作必须先确认卸除全部桨叶。任一前置失败立即停止，不“先试试看”。

### 3.2 仍需解决

- App Key 与 Advanced License 已暴露，必须完成“轮换/重新签发 → 重编译 → 删除旧二进制和旧 DPK”。
- RID 经纬度必须使用现场批准的真实十进制度坐标；`altitude` 的单位、参考面、范围和来源仍无定论。
- M4D 确认降落存在约 0.5 m 与约 0.7 m 的证据差异，必须通过人工基线和现场批准解决。
- 候选 topic、控制权获取/释放和 RC 暂停/模式切换回调尚未在当前固件上验证。
- 电量、定位质量、风速、deadline、场地、操作员、安全员和人工接管口令尚未批准。
- 遥控器具体型号和 Pilot 2 当前 App 版本待补录。

## 4. 设计与环境约束

- 后续起降程序必须是**独立最小入口**，只引入必要 Platform/Core、FlightController 和订阅能力；不得复用全功能 demo。
- 官方 sample 是接口证据，不是生产实现；固定版本 sample 中的无界循环、布尔条件和危险设置必须逐项审查。
- Windows 是当前 RNDIS 直接联调主机；macOS 已实测不适用。Ubuntu 22.04 只可作为离线交叉编译环境。
- 妙算 3 上不能 `apt install`；免 root 依赖必须使用 DJI 官方 `install.py`。
- 大型 SDK、构建目录和包放 `/open_app`，不占用空间有限的 `/home`。
- 所有目标机脚本必须使用 LF；出现 `Address already in use` 时先结束残留 PSDK 进程，不得并行反复启动。
- `osal_socket.c` 写 `/proc/sys/net/core/rmem_*` 在当前权限下可能静默失败；高带宽丢包时优先检查 socket buffer。
- 使用事件驱动的显式状态机，每个等待都有单调时钟 deadline。
- 不在控制权丢失后自动反复获取控制权。
- 不修改 Pilot 中的避障、失联或返航参数，只读取、校验和记录。
- 首次任务只在原地起降，不发送横向位置或速度命令。
- 确认降落阈值、容差和数据新鲜度未批准前不设置默认值。
- 不支持的 topic 或 API 作为能力不满足，不以其他机型行为兜底。

## 5. 固定 sample 必要补丁与崩溃调试

固定 PSDK 3.16.0 文件：

```text
samples/sample_c/platform/linux/manifold3/application/main.c
```

上游原始代码将 `DJI_SYSTEM_CMD_STR_MAX_SIZE` 定义为 64，并用 `sprintf` 生成日志软链接命令。本机实际命令需要 71 字节，Linux Release 构建下会触发 glibc FORTIFY abort：

```text
*** buffer overflow detected ***: terminated
```

本项目已验证的必要本地补丁：

```c
#define DJI_SYSTEM_CMD_STR_MAX_SIZE (256)
```

每次 checkout、运行 `fetch_psdk.sh` 或替换 SDK 目录后，必须检查并重放 64 → 256 修改，再构建运行。

调试任何可能崩溃的程序必须关闭 stdout/stderr 缓冲，避免 `tee` 前丢失输出：

```bash
stdbuf -o0 -e0 ./build/bin/dji_sdk_demo_on_manifold3 2>&1 | tee probe_run.log
```

## 6. RID 决策

PSDK 3.16.0 固定源码有冲突：`dji_flight_controller.h` 注释 RID 经纬度单位为 `rad`，而官方 C sample 直接赋值 `22.542812` / `113.958902`。这些数值若解释为弧度没有物理意义，因此项目采用 sample 的可执行语义：

- `latitude` / `longitude` 使用十进制度，不做度到弧度转换。
- 深圳示例坐标仅用于说明冲突，禁止复用；必须由现场提供并批准真实坐标。
- `altitude` 的单位、参考面、范围和数据来源仍待 DJI 官方资料/答复或受控技术验证确认；现场只能批准语义明确后的实际值和来源。
- 无有效真实坐标或 `altitude` 证据时，拒绝初始化 FlightController。

经纬度单位已经解决，不再列为未知项。

## 7. 凭证与不可提交内容

旧凭证产物只执行：

1. 轮换 App Key、重新签发 Advanced License；
2. 写入新凭证并重新编译；
3. 新产物确认生成后删除旧二进制和旧 DPK。

不得为旧凭证产物建立隔离记录、权限记录或哈希台账。真实凭证只进入目标机受控配置或公司秘密系统；Windows 仓库只保留明显占位符，`.gitignore` 不是访问控制。

真实凭证、厂家资料、SDK、构建产物、二进制、DPK、日志、RID/场地坐标和飞行敏感数据均不得提交。最终发布软件 commit 与最终 DPK 哈希只用于发布完整性，不得演变为旧凭证产物台账。

## 8. 遗留代码参考

目标机存在：

```text
~/bladehawk-flight/bladehawk_field_flight.c
```

当前事实：约 23 KB、已编译，包含起飞、爬升、悬停、平移、降落状态机和 `SafeAbort`。处理规则：

- 只作设计参考，不直接采用或执行；其平移能力超出首个 MVP。
- M4 从固定官方接口和项目安全状态机重新实现独立最小入口。
- `FillUserInfo` 使用 `strncpy` 后没有显式写入结尾 NUL；任何参考实现都必须改为有界复制并保证终止。

## 9. 目标状态机

该状态机属于后续实现目标，不代表当前已放行任何飞控动作。

| 状态 | 允许动作 | 成功条件 | 失败/超时处理 |
|---|---|---|---|
| `INIT` | 初始化经批准的模块 | 所有模块返回成功 | 反初始化已成功模块；禁止继续 |
| `TELEMETRY_READY` | 订阅状态、模式、控制权、定位、电量、HMS | 连续收到时间戳递增数据 | 标记具体 topic；停止任务 |
| `PREFLIGHT_READY` | 只读校验版本、RID、Home Point、定位、电量、避障、返航、HMS | 所有批准门槛通过 | 保持地面，输出阻塞原因 |
| `OPERATOR_CONFIRMED` | 接受一次性人工确认 | 与任务 ID、时间和预检快照绑定 | 超时作废 |
| `AUTHORITY_ACQUIRED` | 注册回调并请求控制权 | API 成功且遥测为 PSDK | 释放资源，任务失败 |
| `TAKEOFF_REQUESTED` | 调用普通自动起飞一次 | 模式进入起飞或飞行状态变化 | 不重发；人工处置 |
| `TAKEOFF_ASCENT` | 只监控 | `STATUS_FLIGHT=IN_AIR` 且数据新鲜 | 操作员接管 |
| `HOVER_VERIFIED` | 不发送位移命令 | 模式、状态、高度/姿态在批准窗口持续指定时长 | 操作员接管 |
| `LANDING_REQUESTED` | 调用普通降落一次 | 模式进入自动降落 | 不强降；人工处置 |
| `LANDING_DESCENT` | 监控模式、状态、高度和数据新鲜度 | 到达批准确认条件 | 操作员取消或接管 |
| `LANDING_CONFIRMED` | 调用确认降落一次 | 飞行器继续受控下降 | 进入失败状态并告警；依据当前模式和新鲜遥测由操作员接管，不重复调用 |
| `LANDED_MOTORS_STOPPED` | 只监控 | `STATUS_FLIGHT=STOPED` 且目视确认 | 保持地面，记录异常 |
| `AUTHORITY_RELEASED` | 释放控制权 | API 成功或遥测表明已转移 | 记录，不再次抢权 |
| `DONE` | 写入任务摘要 | 状态轨迹完整 | 无 |
| `FAILED` | 停止新控制命令、记录原因、提示人工流程 | 操作员确认现场安全 | 禁止通用自动强降 |

所有超时值在首次实飞评审前写入受版本控制的配置和验收记录，不填写未经验证的默认秒数。

## 10. 遥测与预检候选

起降闭环最低集合：

- `DJI_FC_SUBSCRIPTION_TOPIC_STATUS_FLIGHT`
- `DJI_FC_SUBSCRIPTION_TOPIC_STATUS_DISPLAYMODE`
- `DJI_FC_SUBSCRIPTION_TOPIC_CONTROL_DEVICE`
- `DJI_FC_SUBSCRIPTION_TOPIC_HEIGHT_FUSION`

预检候选集合（须在 M4D 上逐项验证支持）：

- `DJI_FC_SUBSCRIPTION_TOPIC_HOME_POINT_SET_STATUS`
- `DJI_FC_SUBSCRIPTION_TOPIC_POSITION_FUSED`
- `DJI_FC_SUBSCRIPTION_TOPIC_GPS_CONTROL_LEVEL` 或目标机型支持的定位健康 topic
- `DJI_FC_SUBSCRIPTION_TOPIC_BATTERY_INFO` / 单电池信息
- `DJI_FC_SUBSCRIPTION_TOPIC_FLIGHT_ANOMALY`
- HMS 管理模块

`HEIGHT_FUSION` 没有有效标志，传感器失效后数值可能锁存。必须结合时间戳和状态上下文，不能以单一高度值确认降落。

## 11. 分阶段任务

### M0：应用审批与脚手架（已完成）

- 固定 PSDK tag/commit，确认 M4D + 妙算 3 支持路径。
- 创建并获批 Payload SDK-妙算3应用；APP ID `191489`，高级 License 状态 `accepted`。
- 建立版本、RID、网络和安全门文档。

### M1：实机信息与环境（主要完成）

- 固件升级并记录为最新。
- 确认 RC/Pilot 有人值守、M4D 单 E-Port、Windows RNDIS、TCP/22 与 SSH。
- 记录妙算 3 系统、工具链、权限、磁盘和工作区。
- 仍需补录遥控器型号、Pilot 2 App 版本以及场地/人员阈值。

### M2：固定 SDK 与原生编译（已完成首次编译）

- 固定 PSDK 3.16.0 / commit。
- 将目标改为 `manifold3`，关闭 C++ sample，只构建 `sample_c`。
- 原生生成 AArch64 ELF 与 DPK。
- 发现并修复 manifold3 `main.c` 64 字节缓冲区崩溃；每次 checkout/fetch 后必须重放为 256。
- 仍需完成凭证轮换、重编译和删除旧二进制/DPK。

### M3：Core 身份与机型验证（已完成）

实测证据：

- PSDK `V3.16.0-beta.0-build.2338 Mar 11 2026`。
- `DjiCore_Init` 和应用身份认证通过。
- 设备 `manifold3`、飞行器 Matrice 4D、安装位置 `Extension Port`、飞行器 `V17.02.05.21`。
- 没有调用任何 `DjiFlightController_*`，没有申请控制权。
- 全功能 demo 启动了 widget、MOP、Cloud API 等模块；该偏差不影响上述证据，但该 demo 不得成为起降实现基线。
- M400 误报已关闭。

### M4：独立最小入口（下一软件阶段）

- 从固定官方接口重新建立最小 `main`，不复用全功能 demo。
- 只引入 MVP 必需模块，删除 widget、MOP、Cloud API、位移、返航、强制降落和急停桨路径。
- 实现显式状态机、deadline、一次性操作员确认、结构化日志和幂等清理。
- 将 RID、阈值和 topic 支持保持为“缺失即拒绝启动”，不设默认值。
- 对遗留代码只参考设计，修复 `FillUserInfo` 的 NUL 终止风险。
- 完成 AArch64 构建、代码审查和危险 API 静态扫描。

M4 当前仅允许设计、编码、静态审查和构建。任何 FlightController、订阅或控制权实机调用必须另行批准并先卸桨。

### M5：卸桨飞控台架（未放行）

仅在凭证、RID、M4 审查和专项批准全部通过后：

- 初始化 FlightController 和 FC Subscription。
- 逐项验证 topic 支持、返回码和时间戳新鲜度。
- 验证控制权获取/释放以及 RC 接管/控制权丢失回调。
- 控制权丢失后立即失败，不自动抢权。

本阶段仍禁止所有电机、起飞和降落 API。

### M6：人工飞行基线（未放行）

- 操作员在同一飞行器、场地和配置下先完成手动起降。
- 验证 GNSS/RTK、Home Point、避障、返航高度、失联动作和接管方式。
- 记录普通自动降落暂停高度和 Pilot 提示，解决 0.5/0.7 m 差异。

### M7：首次自动起降与复验（未放行）

- 空旷场地划定禁入区，操作员持 RC，安全员独立观察。
- 现场一次性授权后，只执行原地起飞、稳定悬停、普通降落。
- 任一异常立即按人工接管流程处理，不让程序自行选择强制动作。
- 首次复盘通过后才能安排重复；每次都重新预检和授权。

## 12. 失败策略

- 任一前置检查失败：停止当前阶段，不“先试试看”。
- PSDK 端口占用：不并行重试，先查明并结束残留进程。
- 起飞前失败：不获取控制权，保持地面。
- 控制权丢失：停止发送命令并记录，由操作员处置。
- 起飞阶段超时：不假定飞行器状态，不盲目发送降落；操作员接管。
- 悬停不稳定：操作员接管；程序不发送横向修正。
- 着陆区不合适：操作员取消降落或手动接管；程序不强制穿越避障。
- 遥测陈旧或矛盾：停止新控制命令，进入失败并请求人工处置。
- 低电量、边界或飞控接管：服从飞控安全行为，不抢回控制权。

## 13. 当前仍需确认的问题

1. 凭证轮换/重新签发、重编译和旧二进制/DPK 删除是否完成？只记录状态，不发送秘密值。
2. RID 真实十进制度坐标是否由现场批准，`altitude` 单位和参考面是否有证据？
3. 候选 topic 和控制权行为在当前 M4D 固件上是否支持？
4. 遥控器具体型号和 Pilot 2 当前版本是什么？
5. 谁批准电量、风速、定位质量、deadline 和降落确认参数？
6. 测试场地、操作员、安全员和人工接管口令何时完成审批？
