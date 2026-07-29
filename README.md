# Bladehawk

Bladehawk 是 DJI Matrice 4D（M4D）+ 妙算 3 的机载自动化项目。第一阶段只验证一个最小、可中止、有人值守的闭环：程序请求自动起飞，确认稳定悬停，再执行普通自动降落并确认落地。

> 当前状态（2026-07-29）：M0 应用创建/审批、M1 固件与 SSH、M2 妙算 3 原生编译均已取得实测证据。Payload SDK-妙算3应用 APP ID 为 `191489`，高级 License 状态 `accepted`；M4D `17.02.0521`、妙算 3 `17.00.0101`、遥控器 `01.64.0820` 均为最新；Windows 已通过 RNDIS 登录 `dji@192.168.42.120`；PSDK 3.16.0 C sample 已生成 AArch64 ELF 和 DPK。App Key、Advanced License 及开发者账号标识曾在外部对话中暴露；当前产物使用旧凭证，只能作为敏感的编译证据。下一步先审计或裁剪出能在 `DjiCore_Init` 和机型输出后立即停止的 Core-only 执行路径，再卸桨运行 M3a；**不初始化 FlightController、不申请控制权、不调用任何电机或起降 API**。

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

本地厂家发布记录（2026-03-31）仅作为兼容性参考基线；当前实测版本更高且均显示“最新”，不得为了匹配旧记录而降级：

| 组件 | 2026-03-31 参考基线 | 2026-07-29 当前状态 |
|---|---:|---:|
| 妙算 3 | V17.00.01.01 | `17.00.0101`，最新 |
| Payload SDK | V3.16.0 | 项目自带 3.16.0，固定 commit 已校验并完成原生编译 |
| Matrice 4D | V17.00.00.09 | `17.02.0521`，最新 |
| 遥控器 | 未记录 | `01.64.0820`，最新；型号待补录 |
| 飞行电池 | 未记录 | `37.03.01.42`，截图已记录 |
| DJI Cellular Dongle | 未记录 | `00.02.0023`，最新 |
| DJI Pilot 2 | V17.0.0.40 | App 版本仍待抄录 |
| DJI Assistant 2（行业系列） | V2.1.20 | 已在 Windows 连接；版本待抄录 |

## 阶段状态

| 阶段 | 状态 | 当前证据/停止点 |
|---|---|---|
| M0 应用创建、审批与脚手架 | 已完成 | APP ID `191489`；高级 License 状态 `accepted`；凭证与账号安全门另行处理 |
| M1 固件、网络与环境 | 主要实测完成 | 固件最新；Windows RNDIS 与 SSH 已通过；Pilot/Assistant 版本、遥控器型号仍待补录 |
| M2 原生编译 | 编译通过，安全重编译待完成 | AArch64 ELF 与 DPK 已生成；旧凭证产物隔离状态未确认，不能作为有效运行包 |
| M3a Core-only | 下一步 | 先静态审计/裁剪执行路径；卸桨后仅验证 Platform/Core、`DjiCore_Init` 和机型识别 |
| 应用生命周期 | M3b 前必须通过 | 安装、单实例、启动、停止/强制终止、卸载和日志导出均待验证 |
| M3b 飞控初始化/订阅/控制权 | 未放行 | M3a、生命周期、RID 和专项批准未通过 |
| M4–M7 源码、人工基线与实飞 | 未开始/未放行 | 不得跳级 |

“已编译”不等于“Core 已运行”，更不等于“可实飞”。

## 项目结构

```text
.
├── AGENTS.md                              # 本项目 AI Agent 规则与飞控安全门
├── README.md
├── config/
│   ├── dji_sdk_app_info.h.example        # 可提交模板；不含秘密
│   └── dji_sdk_app_info.h                # Windows 仓库只放占位符；Git 忽略不是访问控制
├── docs/
│   ├── HARDWARE_ACCEPTANCE.md             # 实机、账号、RID、网络与 M3 验收表
│   ├── MVP_PLAN.md                        # 状态机和分阶段开发计划
│   ├── OFFICIAL_SOURCES.md                # 官方证据与不确定项
│   └── SAFETY_CHECKLIST.md                # 首飞前/中/后安全清单
├── scripts/
│   ├── bootstrap_ubuntu.sh                # 可选 Ubuntu 22.04 交叉编译检查/安装
│   ├── check_environment.sh               # host/build/package 分层检查
│   ├── fetch_psdk.sh                      # 获取并校验固定 PSDK tag/commit
│   └── install_psdk_credentials.sh        # 安全校验并安装本地凭证头
└── vendor/
    └── Payload-SDK/                       # Windows 仓库侧固定 SDK；Git 忽略
```

厂家工具包、下载的 SDK、构建产物、DPK、日志和真实凭证均不提交到 Git。

## 开发环境分工

- **Windows（当前且必须的直接联调主机）**：M4D + 妙算 3 的 USB 虚拟网卡使用 RNDIS。Windows 识别为 `Remote NDIS based Internet Sharing Device`，实测链路 426 Mbps；负责 Assistant 2、PowerShell 网络诊断、SSH、编辑和 Git。
- **妙算 3（目标构建/运行平台）**：Jetson Orin NX、AArch64、Ubuntu 20.04.6、Linux `5.10.192-tegra`、JetPack 5.1.x。JetPack 补丁版本尚未从目标机精确抄录；厂家资料的 5.1.3 仅作参考。当前已验证原生构建。
- **Ubuntu 22.04（可选离线交叉编译环境）**：可以使用 AArch64 交叉编译器，但不是当前 M4D USB/RNDIS 直连主机，也不能替代妙算 3 实测。
- **macOS（已退出当前链路）**：实测 `en3`/`en4` 始终为 `status: inactive`，不能建立该 RNDIS 网络；此前“Mac 为当前开发主机”的表述作废。

## Windows 与妙算 3 网络

妙算 3 通过 DHCP 给 Windows 分配 `192.168.42.1`，自身地址为 `192.168.42.120`。这是 2026-07-29 当前 M4D USB/RNDIS 拓扑的固定地址实测；鉴于旧 release note 记录过有线固定 IP 重启后可能失效，每次冷启动仍必须重新执行端口和 SSH 检查。ICMP 不响应是当前已知行为，不能用 `ping` 判断链路；必须检查 TCP/22 并实际 SSH 登录：

```powershell
Test-NetConnection 192.168.42.120 -Port 22
ssh dji@192.168.42.120
```

SSH 已于 2026-07-29 实测成功。不要在聊天、文档或日志中发送密码。M4D 与妙算 3 必须先接线再启动飞行器；E-Port 不支持热插拔。

## 妙算 3 实测环境

| 项目 | 实测值 |
|---|---|
| SoC/模块 | NVIDIA Jetson Orin NX |
| OS / 内核 / 架构 | Ubuntu 20.04.6 / `5.10.192-tegra` / AArch64 |
| CUDA / cuDNN / TensorRT | 11.4 / 8.6.0 / 8.5.2 |
| GCC / CMake / Python | 9.4.0 / 3.16.3 / 3.8.10 |
| Git | 2.25.1 |
| 下载工具 | 有 `wget`，无 `curl` |
| sudo | 只允许 `/system/bin/netctl.sh`，不能 `apt install` |
| 免 root 依赖 | 必须使用 DJI 官方 `install.py` |
| `/home` | 约 8.7 GiB 可用 |
| `/open_app` | 约 94 GiB 可用 |
| 固定工作区 | `/open_app/bladehawk`，所有大件放这里 |

所有要在妙算 3 执行的脚本必须保存为 **LF**。目标机已出现 `'.ssh'$'\r'` 等 CRLF 污染文件，上传后应先检查行尾。

PSDK 通信通道独占，同一时刻只能有一个应用连接飞控。出现 `Address already in use` 时，先检查并结束残留 PSDK 进程，不得并行或反复启动 sample。

PSDK 的 `osal_socket.c` 会通过 `system()` 写 `/proc/sys/net/core/rmem_*`；当前受限 sudo 环境下该操作会静默失败。以后高带宽场景出现丢包时，应优先检查 socket receive buffer。

## 固定 SDK 与 M2 构建证据

妙算 3 工作区：

```text
/open_app/bladehawk/Payload-SDK
```

2026-07-29 已完成：

- 使用项目自带 PSDK 3.16.0（commit `9af08536df3671ed77aee02f1f2e4173b0e0f558`），未使用 `/usr/lib/` 的 3.12.0。
- 编译前将 `CMakeLists.txt` 的目标从 `manifold2` 改为 `manifold3`。
- 注释关闭 C++ sample，只构建 `sample_c`。
- 在妙算 3 上使用 GCC 9.4.0、CMake 3.16.3 原生编译成功。
- 生成约 2.1 MB 的 AArch64 ELF：

```text
/open_app/bladehawk/Payload-SDK/build/bin/dji_sdk_demo_on_manifold3
```

- 自动生成 DPK：

```text
/open_app/bladehawk/Payload-SDK/build/dpk/psdk-demo_v01.00.00.00.dpk
```

仍需记录轮换凭证重编译后的 ELF/DPK SHA-256，并验证 DPK 安装、启动、停止、强制终止、卸载及日志导出。旧凭证 ELF/DPK 及其归档按秘密处理，当前隔离状态未确认：继续前必须立即移入妙算 3 的受控位置并记录权限/哈希，不得复制到 Windows 仓库、上传或提交；新构建通过后销毁旧产物，只保留去敏构建日志和哈希。

## DJI 应用与凭证

当前非秘密信息：

| 项目 | 值 |
|---|---|
| 类型 | Payload SDK-妙算3 |
| APP ID | `191489` |
| 高级 License 状态 | `accepted` |

App Key 与 Advanced License 已在外部对话中暴露，必须轮换并重新签发。开发者账号标识也曾暴露；不在仓库复述其值，继续使用前必须完成密码、会话/token、2FA 等账号安全处置确认。当前 M2 ELF/DPK 使用旧凭证编译，只能证明构建链路成立，并按秘密处理；不得作为有效 M3 包。

轮换后必须：

1. 将 `/open_app/bladehawk/Payload-SDK` 设为唯一目标构建 checkout，并先核对 commit；Windows 的 `vendor/Payload-SDK` 仅作仓库侧固定源码参考，不写入真实凭证。
2. 真实凭证优先只写入妙算 3 的受控目标文件或公司秘密系统，目标 Linux 文件使用最小权限。`.gitignore` 不是访问控制；如例外需要在 Windows 落盘，必须验证 NTFS ACL、权限继承、备份和同步范围。
3. 复核 C sample 的 `app.json.user_app_id` 为 `191489`，`platform` 为 `manifold3`。
4. 先隔离并审查同事遗留的 `~/write_app_info.sh`，确认不含旧秘密或非预期输出，再将硬编码的 `$HOME/psdk-build/...` 改为 `/open_app/bladehawk/Payload-SDK/...`。
5. 用新凭证重新编译 ELF 和 DPK，并记录去敏日志与哈希。

仓库的 `config/dji_sdk_app_info.h` 在 Windows 工作副本中只允许明显占位符；不得把已暴露值或轮换后的真实值写回并依赖 Git 忽略来保护。

## 下一步：M3a Core-only 无桨验证

严格按顺序执行，任一前置检查失败即停止，不“先试试看”：

1. 对将要执行的 sample 入口和调用路径做静态审查，证明它在 `DjiCore_Init` 与机型输出后立即停止，且不会进入 FlightController、FC Subscription、控制权或其他功能模块；当前完整 sample 未审清前不得直接运行，必要时先裁剪独立 Core-only 入口。
2. 轮换 App Key、重新签发 Advanced License，完成开发者账号安全处置，修正并审查唯一目标 checkout 的凭证写入路径。
3. 使用新凭证重新编译，复核 ELF 为 AArch64、DPK 元数据和哈希。
4. 确认飞行器断电后完成必要接线，并卸除全部桨叶。
5. 检查没有残留 PSDK 进程；若出现 `Address already in use`，先处理残留进程。
6. 运行经审计的 Core-only 路径，只执行 Platform/Core 和 `DjiCore_Init`，打印实际机型后退出。
7. 保存去敏日志，记录 DJI 返回码、机型、启动与退出结果。

Assistant Payload SDK 端点不作为本轮 `DjiCore_Init`/机型验收条件。只有 Assistant 已识别开发者账号并开启数据授权后，才按“账号识别 → 数据授权 → Core 启动 → 端点复测”的顺序单独诊断；此前的未发现结果不能用于提交端点故障结论。

M3b 前还必须完成应用生命周期验收：安装、单实例启动、显式停止/强制终止、卸载和日志导出。

本轮明确禁止：

- `DjiFlightController_Init`；
- `DjiFcSubscription_Init`；
- 获取或释放飞控控制权；
- 任何电机、起飞、降落、返航或参数修改 API。

### 机型误报假说

2026-07-27 的外部、未版本化 `probe_run.log` 曾打印 `Identify AircraftType = Matrice 400 RTK`，受控位置和哈希尚待补录。当前把它视为待验证的疑似误报。假说依据是当时妙算 3 固件为 `V01.00.0002`、据现有记录仅支持 M400，且 PSDK `3.13.0-beta` 早于 M4D 正式支持；这条因果判断仍需当前组合实测或 DJI 支持确认。

M3a 必须在妙算 3 `17.00.0101` + 固定 PSDK 3.16.0 下重新打印机型。若仍识别为 M400，立即停止后续模块初始化，保留日志并联系 DJI；不得手工覆盖机型或套用 M400 的 E1/E2/E3 地址和行为。

## 当前硬阻塞

### M3a Core-only 运行前

- 已暴露的 App Key 和 Advanced License 尚未轮换/重新签发，开发者账号安全处置尚未确认。
- `~/write_app_info.sh` 仍需隔离审查并修正硬编码路径。
- 当前 ELF/DPK 使用旧凭证，尚未重新编译，旧产物需按秘密隔离。
- 当前完整 sample 的执行路径尚未证明会在 `DjiCore_Init` 与机型输出后停止。
- 必须现场确认卸桨、冷启动后的 TCP/22/SSH 和 PSDK 单实例。

### FlightController、控制权和任何实飞前

- M3a `DjiCore_Init` 和机型识别尚未验证。
- 应用安装、单实例、启动、停止/强制终止、卸载和日志导出尚未验证。
- Assistant 开发者账号识别与数据授权尚未通过，端点状态只能在二者通过后复测。
- `DjiFlightController_Init` 所需 RID 经纬度主体/来源及 `altitude` 单位、参考面尚无 DJI 官方结论。
- M4D 候选 topic、控制权回调和行为尚未在目标固件上验证。
- 遥控器型号、Pilot 2 与 Assistant 2 的准确版本仍待补录。
- 合法场地、净空、GNSS/RTK、最低电量、风速、定位质量、deadline、操作员、安全员和人工接管流程尚未批准。
- M4D 确认降落约 0.5 m 与约 0.7 m 的证据冲突尚未通过人工基线解决。

设计基线始终是 RC/Pilot 有人值守，不得转为 Dock/无人值守。

## 文档入口

- [MVP 开发计划](docs/MVP_PLAN.md)
- [硬件与账号验收](docs/HARDWARE_ACCEPTANCE.md)
- [现场安全清单](docs/SAFETY_CHECKLIST.md)
- [DJI 官方来源与证据](docs/OFFICIAL_SOURCES.md)
- [AI Agent 协作规则](AGENTS.md)

## GitHub 同步与 Windows 开发主机

本项目的规范远程仓库为：<https://github.com/yuan7407/M4DTest>，默认分支为 `main`。旧内部 GitLab 不再作为同步目标。

### 版本同步规则

任何对版本化文件的修改都必须在完成验证后同步到 GitHub，除非用户明确要求仅保留本地或远程暂时不可用：

1. 修改前 fetch 规范远程，确认本地分支没有落后或分叉。
2. 执行与改动匹配的静态检查、秘密扫描和大文件检查。
3. 只暂存明确文件，使用说明性 commit message 提交。
4. 推送当前 `main`，禁止 force push。
5. 比较本地 `HEAD` 与远程 `main`；两者一致后才能声明“已同步”。
6. 最终回复记录 commit 短 SHA；若未能推送，明确标记“仅本地、尚未同步”。

以下内容永远不上传：真实 DJI 凭证、`config/dji_sdk_app_info.h`、`vendor/Payload-SDK`、厂家工具包、构建产物、DPK、日志、RID/场地坐标及飞行敏感数据。

### Windows 仓库准备

在 Windows PowerShell 或 Git Bash 中克隆：

```powershell
git clone https://github.com/yuan7407/M4DTest.git
cd M4DTest
git status
```

随后在 Git Bash 或 WSL 中恢复固定 SDK：

```bash
bash scripts/fetch_psdk.sh
bash scripts/check_environment.sh host
```

所有传到妙算 3 的脚本都必须保持 LF。Windows 负责 RNDIS、Assistant 2、SSH、编辑和 Git；AArch64 构建在妙算 3 上完成。真实凭证和厂家资料通过受控渠道单独恢复，不随 GitHub 迁移。

本项目文档仅提供工程实施与风险控制信息，不替代 DJI 产品手册、适用法规、空域许可或现场安全负责人的判断。
