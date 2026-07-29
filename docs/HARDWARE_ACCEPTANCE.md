# 硬件、账号与实机验收

此文档是进入飞控实现和实飞前的事实收集表。请填写事实或写“未知”；禁止用相近机型、记忆或默认值补空白。

> 状态基线：以下 2026-07-29 晚间实测结果优先于此前记录。M3 设备识别与身份认证已经通过，但没有初始化 FlightController、申请控制权或调用飞控 API；这不代表允许实飞。

## 1. 使用形态（必须二选一）

- [x] **RC/Pilot 现场有人值守形态**：本 MVP 唯一设计基线。
- [ ] Dock 3 / 司空 2 形态：当前计划不适用，必须另做控制权、部署、网络和无人值守安全设计。

当前实测拓扑：

```text
Windows 开发主机（192.168.42.1）
  └─ USB 调参链路 / RNDIS
      └─ Matrice 4D
          └─ 单个 E-Port
              └─ 妙算 3（192.168.42.120）
```

M4D 只有单个 E-Port。`E1/E2/E3 -> .120/.130/.140` 是 M400 专属映射，禁止套用到 M4D；本机型实测地址为 `192.168.42.120`。

首轮必须保留 RC、合格操作员和独立安全员；具体人员及现场批准仍见第 11 节。

## 2. 设备清单与版本矩阵

本地 `Manifold_3_Release_Notes_cn.pdf`（2026-03-31）给出当时的兼容组合，仅作为参考基线。当前实测版本更高且均显示“最新”，不得为匹配旧记录而降级。

| 设备/软件 | 序列号或资产号（受控记录） | 当前版本 | 2026-03-31 参考基线 | 证据方式 | 结论 |
|---|---|---:|---:|---|---|
| Matrice 4D | 待填 | `17.02.0521`；运行时输出 `V17.02.05.21` | V17.00.00.09 | Pilot 截图 + M3 日志 | 最新且已被 PSDK 识别 |
| 妙算 3 | 待填 | `17.00.0101` | V17.00.01.01 | Pilot 截图/2026-07-29 实测 | 最新 |
| DJI Pilot 2 | 不适用 | App 版本待抄录 | V17.0.0.40 | About 截图 | 待补录 |
| 遥控器型号 | 待填 | 型号待确认；固件 `01.64.0820` | 待 DJI 矩阵确认 | Pilot 截图/2026-07-29 实测 | 固件最新/型号待填 |
| 飞行电池 | 待填 | `37.03.01.42` | 未记录 | Pilot 截图 | 已记录 |
| DJI Cellular Dongle | 待填 | `00.02.0023` | 未记录 | Pilot 截图 | 最新 |
| DJI Assistant 2 行业系列 | 不适用 | 已在 Windows 连接；版本待抄录 | V2.1.20 | Assistant 截图/About | 用于飞行器调参，不作为妙算 3 M3 端点验收 |
| Payload SDK（项目自带） | 不适用 | tag 3.16.0；运行时 `V3.16.0-beta.0-build.2338 Mar 11 2026` | 3.16.0 | commit `9af08536df3671ed77aee02f1f2e4173b0e0f558` + M3 日志 | 已固定、编译并完成身份认证 |
| Payload SDK（系统预装） | 不适用 | 3.12.0，位于 `/usr/lib/` | 不适用 | 妙算 3 实测 | 版本过旧，禁止用于本项目 |
| Dock 3 | 不适用 | 不适用 | 不适用于当前 MVP | 设计基线 | 不使用 |

升级状态（2026-07-29）：M4D、妙算 3 和遥控器均已升级并显示“最新”；M3 日志独立确认飞行器版本 `V17.02.05.21`。仍需补录 Pilot 2、Assistant 2 的 App 版本及遥控器型号。

## 3. 物理安装

- [ ] 使用 Matrice 4D 系列专用妙算 3 配件包、支架和连接线。
- [x] 当前链路按 M4D 单 E-Port 拓扑识别，未使用 M400 的 E1/E2/E3 地址映射。
- [x] M3 日志识别安装位置为 `Extension Port`。
- [ ] 妙算 3 的 E-Port 只连接适配飞行器。
- [ ] 飞行器关机时接线；M4D/4TD/4E/4T 路径不支持热插拔。
- [ ] 支架、线缆、接口和防水/防尘状态合格。
- [ ] 妙算 3 未遮挡飞行器传感器，未引入松动物或异常重心。
- [ ] USB-C 不直接接电脑；按厂家拓扑通过飞行器调参口访问。
- [ ] 任何飞控相关台架操作前已卸除桨叶。

验收人/日期：`________________________________________________`

## 4. Windows、RNDIS、网络与登录

### 4.1 开发主机与链路

2026-07-29 实测确认：当前 M4D + 妙算 3 USB 虚拟网卡使用 RNDIS，直接联调开发主机必须使用 Windows。此前“macOS 为当前开发主机”的记录作废。

| 项目 | 2026-07-29 实测 | 结论 |
|---|---|---|
| Windows 网卡 | `Remote NDIS based Internet Sharing Device`，链路速率 426 Mbps | Windows 可建立调参网络 |
| Windows 地址 | `192.168.42.1`，由妙算 3 DHCP 分配 | 不手工套用其他机型地址 |
| 妙算 3 地址 | `192.168.42.120` | M4D 单 E-Port 当前实测固定地址；每次冷启动仍复测 |
| SSH | `dji@192.168.42.120` 已成功登录 | 已通过 |
| ICMP | 不响应 | 不得以 `ping` 判定链路失败 |
| TCP/22 | `Test-NetConnection 192.168.42.120 -Port 22` 成功 | 以端口测试和实际 SSH 登录作为连通证据 |
| macOS | `en3` / `en4` 始终为 `status: inactive` | macOS 不支持该实测 RNDIS 链路，不再作为当前开发主机 |

Windows 侧连通性检查：

```powershell
Test-NetConnection 192.168.42.120 -Port 22
ssh dji@192.168.42.120
```

不要在文档、聊天或日志中记录密码。旧 release note 曾提示有线固定 IP 重启后可能失效，因此每次冷启动仍重新执行端口和 SSH 检查。

### 4.2 妙算 3 系统环境

| 项目 | 实测值 |
|---|---|
| 硬件平台 | NVIDIA Jetson Orin NX |
| 架构 | AArch64（`aarch64`） |
| 操作系统 | Ubuntu 20.04.6 LTS |
| 内核 | `5.10.192-tegra` |
| JetPack | 5.1.x；补丁版本尚未从目标机精确抄录，厂家资料 5.1.3 仅作参考 |
| CUDA | 11.4 |
| cuDNN | 8.6.0 |
| TensorRT | 8.5.2 |
| GCC | 9.4.0 |
| CMake | 3.16.3 |
| Python | 3.8.10 |
| Git | 2.25.1 |
| 下载工具 | 有 `wget`，无 `curl` |
| sudo 白名单 | 仅 `/system/bin/netctl.sh`；不能 `apt install` |
| 依赖安装 | 免 root 依赖必须使用 DJI 官方 `install.py` |
| `/home` 可用空间 | 约 8.7 GiB，不放大型 SDK、构建目录或包 |
| `/open_app` 可用空间 | 约 94 GiB |
| 固定工作区 | `/open_app/bladehawk`；所有大件放在此处 |

### 4.3 目标机文件、运行与调试约束

- 妙算 3 上已发现 `'.ssh'$'\r'` 等 CRLF 污染文件。所有需要在妙算 3 执行的脚本必须保存为 LF；上传后应先检查行尾。
- PSDK 通信通道独占：同一时刻只能有一个 PSDK 应用连接飞控。出现 `Address already in use` 时，先检查并结束残留 PSDK 进程，不得并行反复启动 sample。
- `osal_socket.c` 通过 `system()` 写 `/proc/sys/net/core/rmem_*`，在当前受限 sudo 环境会静默失败。以后高带宽场景出现丢包时，优先检查 socket receive buffer。
- 使用管道 `| tee` 会让 stdout 变为全缓冲；若进程在 flush 前 abort，输出可能全部丢失。调试可能崩溃的程序必须使用 `stdbuf -o0 -e0`：

```bash
stdbuf -o0 -e0 ./build/bin/dji_sdk_demo_on_manifold3 2>&1 | tee probe_run.log
```

- [ ] 首次登录后的默认密码处置符合公司 IT 要求。
- [ ] 妙算 3 未暴露在不受信任网络。

### 4.4 妙算 3 有效连接证据

Assistant 2 的 Payload SDK 页面主要面向 E-Port/SkyPort 第三方自研负载激活与账号绑定。当前没有官方文档证明 DJI 自有妙算 3 必须出现在该页面，因此已从 M3 验收项中移除，也不以该页面状态提交 DJI 工单。

本项目采用以下更强的等效证据：

- [x] Pilot 2 可显示妙算 3 实时 CPU、温度和功耗遥测。
- [x] Windows RNDIS、TCP/22 和实际 SSH 登录通过。
- [x] `DjiCore_Init` 与身份认证通过。
- [x] PSDK 识别设备为 `manifold3`。
- [x] PSDK 识别飞行器为 Matrice 4D，安装位置为 `Extension Port`。

## 5. DJI 开发者账号与凭证

只记录状态，**不要在本文填写真实值**。

| 项目 | 状态 | 保管位置/负责人（不写秘密） |
|---|---|---|
| Payload SDK-妙算3 应用已创建 | 是 | APP ID `191489` |
| 高级 License 申请状态 | `accepted` | DJI 开发者中心 |
| `USER_APP_ID` | 有（非秘密） | `191489` |
| `USER_APP_KEY` | 已签发但在外部对话暴露；必须轮换 | 新值仅进入目标机受控配置/公司秘密系统 |
| `USER_APP_LICENSE` | 高级 License 状态 accepted，但已签发值在外部对话暴露；必须重新签发 | 新值仅进入目标机受控配置/公司秘密系统 |
| 当前二进制/DPK | 使用旧凭证编译；已完成本次 M3 认证验证 | 轮换凭证后重新编译，再删除旧二进制和旧 DPK |
| Windows 仓库凭证文件 | 只允许明显占位符 | `.gitignore` 不是访问控制；真实值不得依赖 Git 忽略保护 |
| 目标机凭证文件 | 待轮换后部署 | 妙算 3 受控路径使用最小权限 |
| `app.json.user_app_id` 一致 | 待在重编译前复核 | 必须为 `191489` |

旧凭证产物只采用以下处置流程，不建立隔离记录或哈希台账：

1. 轮换 App Key、重新签发 Advanced License；
2. 写入新凭证并重新编译；
3. 新产物确认生成后删除旧二进制和旧 DPK。

## 6. RID 可控项

PSDK 3.16.0 固定源码存在两份相互矛盾的官方证据：

- `dji_flight_controller.h` 将 `T_DjiFlightControllerRidInfo.latitude/longitude` 注释为 `unit: rad`；
- 官方 C sample `test_flight_control.c` 实际直接赋值：

```c
T_DjiFlightControllerRidInfo ridInfo = {0};
ridInfo.latitude = 22.542812;
ridInfo.longitude = 113.958902;
ridInfo.altitude = 10;
```

`22.542812` 若解释为弧度没有物理意义；本项目按官方 sample 的可执行实现，将 RID 经纬度填写为**十进制度值，不做度到弧度转换**。该结论解决经纬度单位问题，但不允许复用 sample 的深圳示例坐标。

进入 FlightController 初始化前仍须：

- [ ] 由现场提供并批准真实 RID 经纬度（十进制度）。
- [ ] 明确坐标代表的主体、来源、更新频率和失效处理。
- [ ] 确认 `altitude` 的单位、参考面、范围和数据来源；该项在头文件和 sample 中仍无定义。
- [ ] 无有效真实 RID 时拒绝进入飞控初始化或 `PREFLIGHT_READY`。

RID 不再阻塞已完成的 M3 Core 身份认证，但真实坐标和 altitude 仍是后续 FlightController/实飞前置项。

## 7. PSDK、DPK 与官方 sample 缺陷

### 7.1 2026-07-29 已完成的 M2/M3 证据

- [x] 项目 SDK tag 为 `3.16.0`。
- [x] SDK commit 为 `9af08536df3671ed77aee02f1f2e4173b0e0f558`。
- [x] 使用项目自带 3.16.0，而非 `/usr/lib/` 中预装的过旧 PSDK 3.12.0。
- [x] 工作区位于 `/open_app/bladehawk/Payload-SDK`。
- [x] `CMakeLists.txt` 的目标由 `manifold2` 改为 `manifold3`。
- [x] C++ sample 已注释关闭；本项目只构建 `sample_c`。
- [x] C sample 已在妙算 3 上原生编译、链接成功。
- [x] 生成 AArch64 ELF：`/open_app/bladehawk/Payload-SDK/build/bin/dji_sdk_demo_on_manifold3`，约 2.1 MB。
- [x] 自动生成 DPK：`/open_app/bladehawk/Payload-SDK/build/dpk/psdk-demo_v01.00.00.00.dpk`。
- [x] 修复下述启动崩溃后，demo 已启动并通过 `DjiCore_Init` 与身份认证。

### 7.2 官方 manifold3 sample 的启动崩溃缺陷

固定 PSDK 3.16.0 源码：

```text
samples/sample_c/platform/linux/manifold3/application/main.c
```

原始代码把 `DJI_SYSTEM_CMD_STR_MAX_SIZE` 定义为 64，并在约第 561 行执行：

```c
sprintf(systemCmd, "ln -sfrv %s " DJI_LOG_FOLDER_NAME "/latest.log", filePath);
```

本次实际命令需要 71 字节：固定前缀 9 + `filePath` 40 + 空格 1 + `data/logs` 9 + `/latest.log` 11 + NUL 1。Linux Release 构建下 glibc FORTIFY 检测到溢出并立即 abort，症状为：

```text
*** buffer overflow detected ***: terminated
```

abort 发生在 SDK 日志建立前，因此可能表现为“无任何 SDK 日志”。本次采用并验证的修复：

```c
#define DJI_SYSTEM_CMD_STR_MAX_SIZE (256)
```

这是固定官方 sample 的本地必要补丁，不是上游 3.16.0 原始状态。每次重新 checkout、重新运行 `fetch_psdk.sh` 或替换 SDK 目录后，都必须检查并重新应用 64 → 256 修改，再构建运行。

### 7.3 仍需完成

- [ ] 轮换 App Key 并重新签发 Advanced License；通过新的受控输入路径部署，不执行或复用未审计的遗留凭证脚本。
- [ ] 用新凭证重新编译，确认新二进制生成后删除旧二进制和旧 DPK。
- [ ] 复核 `app.json.platform=manifold3`、`app.json.user_app_id=191489` 和版本一致性。
- [ ] 每次 SDK checkout 后复核 `DJI_SYSTEM_CMD_STR_MAX_SIZE=256`。
- [ ] 后续起降程序采用独立最小入口，不复用全功能 demo。
- [ ] 如需补充依赖，使用 DJI 官方 `install.py`，不得尝试绕过 sudo 白名单或假定可 `apt install`。

## 8. M3 无桨运行结果（已通过）

2026-07-29 晚间在妙算 3 上运行：

```text
build/bin/dji_sdk_demo_on_manifold3
```

关键实测输出：

```text
Payload SDK Version : V3.16.0-beta.0-build.2338 Mar 11 2026
Identify device : manifold3
Identify AircraftType = Matrice 4D, MountPosition = Extension Port
Updating dji sdk policy file...
Update dji sdk policy file successfully
Aircraft version is V17.02.05.21
Start dji sdk application
```

验收结论：

| 验收项 | 结果 | 结论 |
|---|---|---|
| `DjiCore_Init` | 成功 | 通过 |
| 应用身份认证 | 成功 | 通过 |
| 设备识别 | `manifold3` | 通过 |
| 飞行器识别 | Matrice 4D | 通过 |
| 安装位置 | `Extension Port` | 通过 |
| SDK policy 更新 | 成功 | 通过 |
| 飞行器版本 | `V17.02.05.21` | 与 M4D `17.02.0521` 一致 |
| FlightController API | 本次未调用任何 `DjiFlightController_*` 接口 | 符合本次安全边界 |
| 控制权 | 本次未申请 | 符合本次安全边界 |

### 8.1 已接受的验证偏差

本次运行的是 DJI 官方全功能 demo。日志显示 widget、MOP、Cloud API 等模块也被启动，因此它**不满足 Core-only 产物定义**。此前“Core-only 未落实到产物”的审查发现成立。

该偏差不推翻本次取得的 `DjiCore_Init`、身份认证、设备/机型/安装位置证据，因为本次没有调用任何 `DjiFlightController_*` 接口，也没有申请控制权。后续起降程序必须采用独立最小入口，不复用全功能 demo。

### 8.2 M400 误报结论（已关闭）

2026-07-27 `probe_run.log` 中的 `Identify AircraftType = Matrice 400 RTK` 已确认是旧组合导致的误报：

- 当时妙算 3 固件为 `V01.00.0002`，对应发布记录中的配套机型仅 Matrice 400；
- 当时使用 PSDK `3.13.0-beta`，早于 M4D 正式支持；
- 当前妙算 3 `17.00.0101` + 固定 PSDK 3.16.0 独立识别结果为 `Matrice 4D`。

因此不得再把 M400 地址、端口或行为套用到本项目，也不再把机型识别列为待验证项。

## 9. 同事遗留代码审查记录

目标机存在：

```text
~/bladehawk-flight/bladehawk_field_flight.c
```

当前事实：约 23 KB，已编译通过，包含完整起飞、爬升、悬停、平移、降落状态机与 `SafeAbort`。处理原则：

- 仅作设计参考，不直接采用或执行；其平移能力也超出首个 MVP 的原地起降范围。
- 后续独立最小入口应从固定官方接口和本项目安全状态机重新实现，不把该文件直接升级为飞行版本。
- 已知隐患：`FillUserInfo` 使用 `strncpy` 后未显式写入结尾 NUL；任何参考实现都必须改为有界复制并保证终止。

## 10. M4D 降落确认专项

当前证据冲突：

- 通用 `StartConfirmLanding` API 注释：离地约 0.7 m 暂停等待确认。
- 3.16.0 C sample 的 go-home 路径：M4D/4TD/4E/4T 在 `0.45 < height < 0.55` m 时跳出等待并确认。
- 同一 sample 的普通 landing 路径使用 `HEIGHT_FUSION <= 0.7` m。

因此不得预先硬编码。实机人工基线需记录：

| 项目 | 实测 |
|---|---|
| 固件组合 | 待填 |
| Pilot 显示的降落阶段/提示 | 待填 |
| 暂停时 `HEIGHT_FUSION` | 待填 |
| `STATUS_DISPLAYMODE` | 待填 |
| 数据时间戳与波动范围 | 待填 |
| 地面材质/光照 | 待填 |
| 批准触发窗口和容差 | 待填 |
| 批准人 | 待填 |

## 11. 场地与人员批准

| 问题 | 答案 |
|---|---|
| 室内/室外 | 待填 |
| 空域/场地授权 | 待填 |
| 起降区和禁入区尺寸 | 待填 |
| GNSS/RTK 方案 | 待填 |
| 批准天气/风速范围 | 待填 |
| 最低起飞电量 | 待填 |
| 定位健康门槛 | 待填 |
| 操作员及资质/授权 | 待填 |
| 独立安全员 | 待填 |
| 软件观察员 | 待填 |
| 人工接管与中止口令 | 待填 |
| 事故/异常报告流程 | 待填 |

## 12. 放行结论

- [x] M0 应用创建/审批、M1 固件/SSH、M2 原生编译已有实测证据。
- [x] M3 `DjiCore_Init`、身份认证、设备识别和 M4D 机型识别通过。
- [x] M400 RTK 误报已由当前组合独立复核并关闭。
- [x] 本次 M3 未调用 FlightController API、未申请控制权。
- [ ] 暴露的 App Key/Advanced License 已轮换并重新签发：**未完成**。
- [ ] 新凭证二进制已生成且旧二进制/DPK已删除：**未完成**。
- [ ] 独立最小起降入口已实现并审查：**未完成**；禁止复用全功能 demo。
- [ ] 允许初始化 FlightController、订阅或申请控制权：**未放行**。
- [ ] 允许调用任何电机、起飞或降落 API：**未放行**。
- [ ] 允许在指定场地执行一次有人值守自动起降：**未放行**。

当前后续门禁：轮换凭证并重编译、删除旧产物、每次 checkout 重放 sample 缓冲区补丁、实现独立最小入口、填入真实 RID 十进制度坐标并解决 altitude 单位、完成 topic/控制权验证以及场地和人员批准。

现场负责人：`________________`  日期：`________________`
