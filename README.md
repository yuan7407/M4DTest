# Bladehawk

Bladehawk 是 DJI Matrice 4D（M4D）+ 妙算 3 的机载自动化项目。第一阶段只实现一个最小、可中止、有人值守的闭环：程序请求自动起飞，确认稳定悬停，再执行普通自动降落并确认落地。

> 当前状态（2026-07-29）：M0 应用创建/审批、M1 固件与 SSH、M2 妙算 3 原生编译、M3 `DjiCore_Init`/身份认证/设备与机型识别均已取得实测证据。M3 运行版本为 `V3.16.0-beta.0-build.2338 Mar 11 2026`，识别设备 `manifold3`、飞行器 `Matrice 4D`、安装位置 `Extension Port`、飞行器版本 `V17.02.05.21`。本次运行的是包含 widget、MOP、Cloud API 等模块的 DJI 全功能 demo，但没有调用任何 `DjiFlightController_*`、没有申请控制权，因此上述 M3 身份和机型证据有效。FlightController、订阅、控制权、电机和实飞仍全部未放行；下一软件阶段是 M4 独立最小入口，后续起降代码不得复用全功能 demo。

## MVP 边界

### 目标

- 在妙算 3 上运行固定版本 DJI Payload SDK（PSDK）C 应用。
- 由现场操作员显式授权一次起降任务，禁止上电自启动飞行。
- 以飞行状态、显示模式、控制权和高度遥测驱动状态机，不使用纯 `sleep` 开环判断成功。
- 任务结束时确认电机停止并释放 PSDK 控制权；任一异常进入明确失败状态。

### 首阶段不做

- 风机叶片航线、视觉定位、贴近飞行、自动绕塔或相机任务。
- Dock 3 / 司空 2 无人值守运行。
- 强制降落、空中停桨、关闭避障、禁用 RC 失联保护。
- 无遥控器、无安全员或自动开机即起飞。

## 已确认技术路线

```text
Windows 开发主机（192.168.42.1，RNDIS）
  └─ USB 调参链路
      └─ Matrice 4D
          └─ 单个 E-Port（不支持热插拔）
              └─ 妙算 3（192.168.42.120）
                  └─ AArch64 / Ubuntu 20.04.6 / JetPack 5.1.x
                      └─ PSDK 3.16.0 sample_c + DPK
```

M4D 只有单个 E-Port。`E1/E2/E3 -> .120/.130/.140` 是 M400 专属映射，不得套用；M4D 当前实测地址为 `192.168.42.120`。

选择 **PSDK 3.16.0 + 妙算 3 本机 AArch64 C 应用 + DPK**。DJI 的 [PSDK 3.15.0 发布说明](https://github.com/dji-sdk/Payload-SDK/releases/tag/3.15.0)明确增加 M4D/4TD Pilot 版本与妙算 3 支持；本项目固定到 [PSDK 3.16.0 tag](https://github.com/dji-sdk/Payload-SDK/tree/3.16.0)，不跟随 `master` 漂移。

```text
Tag:    3.16.0
Commit: 9af08536df3671ed77aee02f1f2e4173b0e0f558
```

妙算 3 的 `/usr/lib/` 预装 PSDK 3.12.0，版本过旧，禁止用于本项目。

## 当前设备与软件

本地厂家发布记录（2026-03-31）仅作为兼容性参考；当前实测版本更高且均显示“最新”，不得为了匹配旧记录而降级：

| 组件 | 2026-07-29 当前状态 |
|---|---|
| 妙算 3 | `17.00.0101`，最新 |
| Payload SDK | 固定 3.16.0；运行时 `V3.16.0-beta.0-build.2338 Mar 11 2026` |
| Matrice 4D | `17.02.0521`；运行时 `V17.02.05.21`，最新 |
| 遥控器 | `01.64.0820`，最新；型号待补录 |
| 飞行电池 | `37.03.01.42` |
| DJI Cellular Dongle | `00.02.0023`，最新 |
| DJI Pilot 2 | App 版本待抄录 |
| DJI Assistant 2（行业系列） | 已在 Windows 连接，用于飞行器调参；版本待抄录 |

## 阶段状态

| 阶段 | 状态 | 当前证据/停止点 |
|---|---|---|
| M0 应用创建、审批与脚手架 | 已完成 | APP ID `191489`；高级 License 状态 `accepted` |
| M1 固件、网络与环境 | 主要实测完成 | 固件最新；Windows RNDIS、TCP/22 与 SSH 已通过；Pilot 版本和遥控器型号待补录 |
| M2 原生编译 | 已完成首次编译 | 已生成约 2.1 MB AArch64 ELF 与 DPK；凭证轮换后仍须重编译 |
| M3 Core 身份与机型验证 | **已通过** | `DjiCore_Init`、认证、`manifold3`、Matrice 4D、`Extension Port`、`V17.02.05.21` 均有实测日志 |
| M4 独立最小入口 | 下一软件阶段 | 重新实现最小起降入口，不复用全功能 demo；当前只允许设计、实现、静态审查和构建 |
| FlightController/订阅/控制权 | 未放行 | 须另行完成 RID、topic、安全审查及卸桨批准 |
| 电机与实飞 | 未放行 | 场地、人员、人工基线和全部安全门尚未通过 |

“已编译”或“M3 已通过”都不等于 FlightController 已验证，更不等于可以实飞。

## M3 无桨运行结果（已通过）

2026-07-29 晚间在妙算 3 上运行 `build/bin/dji_sdk_demo_on_manifold3`，关键输出为：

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

- `DjiCore_Init` 成功，应用身份认证通过。
- 设备识别为 `manifold3`，飞行器识别为 `Matrice 4D`，安装位置为 `Extension Port`。
- 飞行器运行版本为 `V17.02.05.21`。
- 本次没有调用任何 `DjiFlightController_*`，也没有申请控制权。

本次执行的是 DJI 官方全功能 demo，日志显示 widget、MOP、Cloud API 等模块也被启动，因此它不是 Core-only 产物，也不是后续起降代码基线。由于本次未进入任何 FlightController 接口、未申请控制权，其 `DjiCore_Init`、认证、设备、机型和安装位置证据仍然有效。后续必须创建独立最小入口。

## M400 误报（已关闭）

2026-07-27 日志中的 `Matrice 400 RTK` 来自妙算 3 旧固件 `V01.00.0002` 与 PSDK `3.13.0-beta` 的旧组合。当前妙算 3 `17.00.0101` + 固定 PSDK 3.16.0 已独立识别为 `Matrice 4D`，因此误报已关闭，不再列为待验证项，也不得套用 M400 的地址、端口或行为。

## 固定 SDK、必要补丁与崩溃调试

妙算 3 唯一工作区为：

```text
/open_app/bladehawk/Payload-SDK
```

固定源码 `samples/sample_c/platform/linux/manifold3/application/main.c` 原先定义：

```c
#define DJI_SYSTEM_CMD_STR_MAX_SIZE (64)
```

同文件使用 `sprintf` 生成日志软链接命令；当前实际命令需要 71 字节。Linux Release 构建下，glibc FORTIFY 会因 64 字节缓冲区溢出而立即 abort，并可能在 SDK 日志建立前只显示：

```text
*** buffer overflow detected ***: terminated
```

本项目已经验证的本地必要补丁是：

```c
#define DJI_SYSTEM_CMD_STR_MAX_SIZE (256)
```

该修改不是上游 3.16.0 原始状态。**每次 checkout、运行 `fetch_psdk.sh` 或替换 SDK 目录后，都必须检查并重新应用 64 → 256 修改，再构建和运行。**

管道到 `tee` 会改变 stdout 缓冲；调试任何可能崩溃的程序必须禁用 stdout/stderr 缓冲：

```bash
stdbuf -o0 -e0 ./build/bin/dji_sdk_demo_on_manifold3 2>&1 | tee probe_run.log
```

PSDK 通信通道独占。同一时刻只能有一个应用连接飞控；出现 `Address already in use` 时先结束残留 PSDK 进程，不得并行反复启动。`osal_socket.c` 写 `/proc/sys/net/core/rmem_*` 在当前受限 sudo 环境可能静默失败，高带宽丢包时应优先检查 socket receive buffer。

## RID 约定与未决项

固定 PSDK 3.16.0 的 `dji_flight_controller.h` 把 RID 经纬度注释为 `rad`，但官方 C sample 直接写入 `22.542812` / `113.958902`。前者若作为弧度没有物理意义，因此本项目按官方 sample 的可执行实现：

- RID `latitude` / `longitude` 使用**十进制度**，不做度到弧度转换。
- 禁止复用官方 sample 的深圳示例坐标；必须使用现场提供并批准的真实坐标。
- `altitude` 的单位、参考面、范围和数据来源仍未确定；缺少书面证据时不得初始化 FlightController。

RID 经纬度问题已经解决，不再列为未知；真实坐标和 `altitude` 语义仍是 FlightController 前置门禁。

## 凭证处置

App Key 与 Advanced License 曾在外部对话中暴露。旧凭证产物只允许以下流程：

1. 轮换 App Key、重新签发 Advanced License；
2. 写入新凭证并重新编译；
3. 确认新产物生成后，删除旧二进制和旧 DPK。

不得为旧凭证产物建立隔离记录、权限记录或哈希台账。真实凭证只进入目标机受控配置或公司秘密系统；Windows 仓库中的 `config/dji_sdk_app_info.h` 只允许明显占位符，`.gitignore` 不是访问控制。

## 同事遗留代码

目标机存在：

```text
~/bladehawk-flight/bladehawk_field_flight.c
```

该文件约 23 KB、已编译，包含起飞、爬升、悬停、平移、降落状态机和 `SafeAbort`。它仅作设计参考，不得直接采用或执行；平移能力也超出首个 MVP。已知风险是 `FillUserInfo` 使用 `strncpy` 后没有显式写入结尾 NUL，任何参考实现都必须改为有界复制并保证终止。

## 开发环境与网络

- **Windows**：当前且必须的直接联调主机；负责 RNDIS、网络诊断、SSH、编辑和 Git。
- **妙算 3**：Jetson Orin NX、AArch64、Ubuntu 20.04.6、Linux `5.10.192-tegra`、JetPack 5.1.x、GCC 9.4.0、CMake 3.16.3；固定工作区 `/open_app/bladehawk`。
- **Ubuntu 22.04**：仅可选离线交叉编译环境，不替代妙算 3 实测。
- **macOS**：实测无法激活当前 RNDIS 链路，不再作为直接联调主机。

每次冷启动都重新检查 TCP/22 并实际 SSH 登录；ICMP 不响应不能用于判定失败：

```powershell
Test-NetConnection 192.168.42.120 -Port 22
ssh dji@192.168.42.120
```

所有上传到妙算 3 执行的脚本必须使用 LF。不要在文档、聊天或日志中记录密码。

## 下一阶段：M4 独立最小入口

按顺序推进，任一失败即停止：

1. 轮换凭证、重新签发 License、重编译并删除旧二进制/DPK。
2. 每次 checkout/fetch 后确认 `DJI_SYSTEM_CMD_STR_MAX_SIZE=256`。
3. 从固定接口重新实现独立最小入口；全功能 demo 和遗留代码都只作证据/设计参考。
4. 完成状态机、deadline、安全退出和危险 API 静态审查。
5. 填入现场批准的真实 RID 十进制度坐标，取得 `altitude` 单位和参考面证据。
6. 只有另行批准且确认卸桨后，才可分阶段验证 FlightController 初始化、订阅和控制权；该阶段仍禁止电机 API。
7. 只有人工飞行基线、场地、人员和参数均批准后，才讨论电机与自动起降实测。

当前明确未放行：

- `DjiFlightController_Init` 和任何 `DjiFlightController_*` 调用；
- `DjiFcSubscription_Init` 和 topic 实机验证；
- 获取或释放控制权；
- 任何电机、起飞、降落、返航或参数修改 API；
- 任何自动实飞。

设计基线始终是 RC/Pilot 有人值守；飞控相关台架操作必须先卸桨，任何前置失败都立即停止。

## 项目结构与不可提交内容

```text
.
├── AGENTS.md
├── README.md
├── config/
│   ├── dji_sdk_app_info.h.example
│   └── dji_sdk_app_info.h
├── docs/
│   ├── HARDWARE_ACCEPTANCE.md
│   ├── MVP_PLAN.md
│   ├── OFFICIAL_SOURCES.md
│   └── SAFETY_CHECKLIST.md
├── scripts/
└── vendor/Payload-SDK/
```

真实凭证、厂家工具包、下载的 SDK、构建产物、二进制、DPK、日志、RID/场地坐标和飞行敏感数据均不得提交到 Git。最终发布软件 commit 与最终 DPK 哈希可作为发布完整性记录，但不能包含旧凭证值或恢复成旧凭证产物台账。

## 文档入口

- [MVP 开发计划](docs/MVP_PLAN.md)
- [硬件与账号验收](docs/HARDWARE_ACCEPTANCE.md)
- [现场安全清单](docs/SAFETY_CHECKLIST.md)
- [DJI 官方来源与证据](docs/OFFICIAL_SOURCES.md)
- [AI Agent 协作规则](AGENTS.md)

## GitHub 同步

规范远程仓库为 <https://github.com/yuan7407/M4DTest>，默认分支为 `main`。版本化文件修改完成并通过验证后应提交并推送；只有用户明确要求“仅本地”时例外。

同步时先 fetch 并确认没有远程分叉，只暂存明确文件，不使用 force push；推送后核对本地 `HEAD` 与远程 `main`。真实凭证、厂家资料、固定 SDK、构建产物、DPK、日志、RID/场地坐标和飞行敏感数据永不上传。

本项目文档仅提供工程实施与风险控制信息，不替代 DJI 产品手册、适用法规、空域许可或现场安全负责人的判断。
