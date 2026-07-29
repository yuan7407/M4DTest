# Bladehawk

Bladehawk 是 DJI Matrice 4D（M4D）+ 妙算 3 的机载自动化项目。第一阶段只验证一个最小、可中止、有人值守的闭环：程序请求自动起飞，确认稳定悬停，再执行普通自动降落并确认落地。

> 当前状态（2026-07-28）：官方 PSDK 3.16.0 已固定下载到 `vendor/Payload-SDK`；Pilot 截图显示 M4D `17.02.0521`、妙算 3 `17.00.0101` 等组件均为最新，固件升级已完成。Assistant 2 已连到飞行器，且本机到妙算 3 `192.168.42.120:22` 可达；当前尚未部署有效 PSDK 应用，Assistant 的 Payload SDK 页未发现端点，并提示登录账号未被识别为开发者账号。聊天中曾出现的 Key、Advanced License 和开发者账号均视为已暴露，**必须轮换/重新签发后才能写入本地配置**。尚未实现或实机执行飞行代码，不可用于飞行；门禁见 [硬件验收](docs/HARDWARE_ACCEPTANCE.md)。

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
Matrice 4D
  └─ E-Port（M4D 专用线材，不支持热插拔）
      └─ 妙算 3（AArch64 / Linux / JetPack 5.1.3）
          └─ PSDK 3.16.0 C 应用
              ├─ Flight Controller API
              ├─ FC Subscription API
              └─ DPK 打包与 Pilot 2 部署
```

选择 **PSDK 3.16.0 + 妙算 3 本机 AArch64 C 应用 + DPK**。DJI 的 [PSDK 3.15.0 发布说明](https://github.com/dji-sdk/Payload-SDK/releases/tag/3.15.0)已明确增加 M4D/4TD Pilot 版本与妙算 3 的基础和高级能力；本项目固定到 [PSDK 3.16.0 tag](https://github.com/dji-sdk/Payload-SDK/tree/3.16.0)，不跟随 `master` 漂移。

固定 SDK 标识：

```text
Tag:    3.16.0
Commit: 9af08536df3671ed77aee02f1f2e4173b0e0f558
```

本地厂家发布记录（2026-03-31）仅作为兼容性参考基线；当前截图版本更高且均显示“最新”，不得为了匹配旧记录而降级：

| 组件 | 2026-03-31 参考基线 | 当前实机版本/状态 |
|---|---:|---:|
| 妙算 3 | V17.00.01.01 | `17.00.0101`，最新 |
| Payload SDK | V3.16.0 | 固定依赖；本地 checkout 已校验 |
| Matrice 4D | V17.00.00.09 | `17.02.0521`，最新 |
| 遥控器 | 未记录 | `01.64.0820`，最新 |
| 飞行电池 | 未记录 | `37.03.01.42`，截图已记录 |
| DJI Cellular Dongle | 未记录 | `00.02.0023`，最新 |
| DJI Pilot 2 | V17.0.0.40 | App 版本仍待抄录 |
| DJI Assistant 2（行业系列） | V2.1.20 | 已在当前 macOS 运行；版本待抄录 |

## 项目结构

```text
.
├── AGENTS.md                              # 本项目 AI Agent 规则与飞控安全门
├── README.md
├── config/
│   ├── dji_sdk_app_info.h.example        # 可提交模板；不含秘密
│   └── dji_sdk_app_info.h                # 本地轮换占位配置；0600、Git 忽略
├── docs/
│   ├── HARDWARE_ACCEPTANCE.md             # 实机、账号、RID、网络验收表
│   ├── MVP_PLAN.md                        # 状态机和分阶段开发计划
│   ├── OFFICIAL_SOURCES.md                # 官方证据与不确定项
│   └── SAFETY_CHECKLIST.md                # 首飞前/中/后安全清单
├── scripts/
│   ├── bootstrap_ubuntu.sh                # Ubuntu 22.04 交叉编译主机检查/安装
│   ├── check_environment.sh               # host/build/package 分层检查
│   ├── fetch_psdk.sh                      # 获取并校验固定 PSDK tag/commit
│   └── install_psdk_credentials.sh        # 安全校验并安装本地凭证头
└── vendor/
    └── Payload-SDK/                       # 已固定到 3.16.0；Git 忽略
```

厂家工具包和下载的 SDK 均不提交到 Git。

## 开发主机分工

- **macOS（当前机器）**：编辑、文档、Shell 静态检查、Git 和 Assistant 2 连接诊断；不能链接 DJI 提供的 AArch64 PSDK 静态库。当前截图已证明 Assistant 2（行业系列）可在这台 Mac 上连接 M4D。
- **妙算 3**：首选原生构建/运行环境。厂家白皮书说明其已内置 PSDK 所需软件环境。
- **Ubuntu 22.04**：可安装 `gcc-aarch64-linux-gnu` / `g++-aarch64-linux-gnu` 做交叉编译。
- **Assistant 2 平台**：以当前实际安装包为准；旧版厂家发布记录中的平台说明不再用于否定当前 macOS 实测，但仍需抄录 Assistant 2 的准确版本。

## 环境准备

### 1. 当前 macOS 做仓库检查

```bash
bash scripts/check_environment.sh host
```

该模式允许 macOS 通过，但会明确提示它不是 PSDK 构建目标。

### 2. 固定版本 PSDK（已完成）

SDK 已下载并校验：

```text
vendor/Payload-SDK
Tag: 3.16.0
Commit: 9af08536df3671ed77aee02f1f2e4173b0e0f558
```

需要重新核验或在另一台主机获取时运行：

```bash
bash scripts/fetch_psdk.sh
```

脚本会核对完整 commit SHA；`vendor/Payload-SDK` 被根 `.gitignore` 排除。

### 3. 准备 DJI 应用凭证

当前非秘密应用信息：

| 项目 | 值 |
|---|---|
| 类型 | Payload SDK-妙算3 |
| 名称 | Envision Design |
| APP ID | `191489` |
| 申请状态 | `accepted` |

`config/dji_sdk_app_info.h` 已创建为权限 `0600` 的本地忽略文件，其中名称、APP ID 和波特率已填写，Key、Advanced License、开发者账号仍是明显占位符。**聊天中出现过的旧值不得复制到该文件；必须先在 DJI 后台轮换/重新签发。**

拿到新凭证后，只编辑本地忽略文件，并保持：

```c
#define USER_APP_NAME              "Envision Design"
#define USER_APP_ID                "191489"
#define USER_BAUD_RATE             "460800"
```

Key、License 和开发者账号只填入该本地文件，不得粘贴到聊天、Issue、日志或版本化文档。然后显式修改官方 C sample 的非秘密 DPK 字段：

```text
vendor/Payload-SDK/samples/sample_c/platform/linux/manifold3/app_json/app.json
  user_app_id = "191489"
```

不要由脚本静默改写该字段。官方原始样例仍使用另一个示例 ID，因此在明确修改前，下面的安全检查会按设计拒绝安装：

```bash
chmod 600 config/dji_sdk_app_info.h
bash scripts/install_psdk_credentials.sh --check-only
bash scripts/install_psdk_credentials.sh
```

默认只安装到 MVP 采用的 C sample：

```text
vendor/Payload-SDK/samples/sample_c/platform/linux/manifold3/application/dji_sdk_app_info.h
```

如果以后明确改用 C++，其凭证头是独立文件，需显式加参数：

```bash
bash scripts/install_psdk_credentials.sh --with-cpp
```

对应路径为 `vendor/Payload-SDK/samples/sample_c++/platform/linux/manifold3/application/dji_sdk_app_info.h`。C++ sample 不自动生成 DPK；其代码默认版本 `01.00.00.01` 也与 C sample `app.json` 的 `01.00.00.00` 不同，采用前必须单独统一版本和打包流程。

### 4. Ubuntu 22.04 交叉编译主机

先检查，再显式安装：

```bash
bash scripts/bootstrap_ubuntu.sh --check-only
bash scripts/bootstrap_ubuntu.sh --install
bash scripts/check_environment.sh build
```

安装模式会从当前 Ubuntu 22.04 软件源解析候选版本，并以 `package=exact-version` 形式安装，避免一次安装中出现开放版本范围。DPK 打包还需要 Linux 上的 GNU Bash 4+（官方脚本使用 `mapfile`）、`python3` 和 `dpkg-deb`；可用 `bash scripts/check_environment.sh package` 统一检查。

### 5. 构建方向（凭证轮换和实机门禁通过后）

妙算 3 原生构建使用其系统编译器；Ubuntu x86_64 交叉编译使用：

```bash
cmake -S vendor/Payload-SDK -B build/psdk \
  -DCMAKE_C_COMPILER=aarch64-linux-gnu-gcc \
  -DCMAKE_CXX_COMPILER=aarch64-linux-gnu-g++
cmake --build build/psdk --parallel
```

SDK checkout 已存在，但官方 sample 仍保持原始内容；含秘密的头文件尚未安装。实现阶段必须以 tag `3.16.0` 下的官方 C 飞控 sample 为基线，修复其无界等待和不适合本项目的危险分支后再接入；不得从零猜测接口。

## 妙算 3 访问（待实机复核）

本地《妙算 3 开发白皮书》对 M4D 拓扑给出：

```text
USB 调参链路 IP: 192.168.42.120
SSH 用户名:      dji
初始密码:        dji
```

M4D 与妙算 3 必须先完成接线再启动飞行器，不支持热插拔。首次登录后应按现场 IT 要求更换默认密码；不要将该接口暴露到不受信任网络。外接网卡时 IP 由路由器分配，不能继续假设为上述固定地址。

### 当前连接诊断（2026-07-28）

用户截图与本机无侵入检查已经确认：

- Pilot 2 能识别妙算 3 并显示其固件为最新，说明飞行器侧至少已经发现妙算 3。
- Assistant 2 左侧 `MC 输出` 为绿色，说明电脑已经连接飞行器。
- 本机连接 `192.168.42.120:22` 成功，证明“Mac → 飞行器调参口 → 妙算 3 SSH 服务”链路可达；ICMP ping 无响应不能推翻该结果。
- Assistant 的 Payload SDK 页仍显示未发现设备，并提示当前登录账号未被识别为开发者账号。
- 当前尚未部署带有效轮换凭证并运行到 PSDK Core 初始化阶段的应用，因此“未发现 Payload SDK 设备”此时不能作为 E-Port、妙算 3 或固件故障证据。

下一步只做无桨、无飞行 API 的联调：

1. 保持现有接线，不热插拔；若必须重接 E-Port，先关闭飞行器电源。
2. 在终端登录妙算 3：`ssh dji@192.168.42.120`，不要在聊天中发送密码。
3. 采集 `uname -m`、`uname -a`、`cat /etc/os-release`、`cmake --version` 和 `gcc --version` 的去敏输出。
4. 在 DJI 开发者中心确认当前会话能看到已审核应用；Assistant 2 退出后使用同一开发者账号重新登录，不在聊天中复述账号。
5. 按 [DJI Assistant 应用绑定说明](https://developer.dji.com/doc/payload-sdk-tutorial/en/payload-quick-start/bind-application.html)在软件配置中开启数据授权，再进行绑定或调试。
6. 轮换/重新签发已暴露的凭证并完成本地安全检查后，才构建并启动一个仅做 Platform/Core 初始化的程序；此阶段不初始化飞控、不获取控制权、不调用电机、起飞或降落接口。
7. 仅在应用日志到达 Core 初始化阶段后重新查看 Payload SDK 页面。若仍未发现端点，同时保存去敏后的 PSDK 日志和 Assistant 日志，再提交 DJI 支持工单。

## 开始实机前的硬阻塞

以下任一项未确认时，不进入飞行代码执行：

1. M4D、妙算 3、遥控器、电池和蜂窝模块固件已由截图记录为最新；仍需补录遥控器型号、Pilot 2 与 Assistant 2 的准确版本。
2. 已在 DJI 后台轮换/重新签发聊天中暴露的 Key、Advanced License 和开发者账号信息，新值只进入权限 `0600` 的本地忽略文件，并通过安装脚本检查。
3. `DjiFlightController_Init` 所需 RID 经纬度真实来源，以及 `altitude` 字段单位得到 DJI 官方确认。3.16.0 头文件要求 RID 必须正确，但未注明该字段单位。
4. 当前是 RC/Pilot 现场形态还是 Dock 3/司空 2 形态；本计划只批准前者。
5. 合法测试场地、净空、GNSS/RTK 条件、遥控器、安全员和人工接管流程。
6. M4D 确认降落高度完成实机验证：官方通用接口注释约 0.7 m，但 3.16.0 M4D sample 的另一条路径使用约 0.5 m 窗口。

## 文档入口

- [MVP 开发计划](docs/MVP_PLAN.md)
- [硬件与账号验收](docs/HARDWARE_ACCEPTANCE.md)
- [现场安全清单](docs/SAFETY_CHECKLIST.md)
- [DJI 官方来源与证据](docs/OFFICIAL_SOURCES.md)
- [AI Agent 协作规则](AGENTS.md)

## GitHub 同步与 Windows 迁移

本项目的规范远程仓库为：<https://github.com/yuan7407/M4DTest>，默认分支为 `main`。旧内部 GitLab 当前不再作为同步目标。

### 版本同步规则

任何对版本化文件的修改都必须在完成验证后同步到 GitHub，除非用户明确要求仅保留本地或远程暂时不可用：

1. 修改前执行 `git fetch origin`，确认本地分支没有落后或分叉。
2. 执行与改动匹配的静态检查、秘密扫描和大文件检查。
3. 只暂存明确文件，使用说明性 commit message 提交。
4. 推送当前 `main` 到 `origin`，禁止 force push。
5. 比较本地 `HEAD` 与 `origin/main`；两者一致且工作区干净后，才能声明“已同步”。
6. 最终回复记录 commit 短 SHA；若未能推送，明确标记“仅本地、尚未同步”，不得把本地 commit 误报为远程已更新。

以下内容永远不上传：真实 DJI 凭证、`config/dji_sdk_app_info.h`、`vendor/Payload-SDK`、厂家工具包、`.kiro/pet` 本机状态、构建产物、DPK、日志及飞行敏感数据。固定 PSDK 由脚本在每台开发机重新获取。

### Windows 迁移

在 Windows PowerShell 或 Git Bash 中克隆：

```powershell
git clone https://github.com/yuan7407/M4DTest.git
cd M4DTest
git status
```

随后在 **Git Bash 或 WSL** 中恢复固定 SDK：

```bash
bash scripts/fetch_psdk.sh
bash scripts/check_environment.sh host
```

Windows 主要用于 DJI Assistant 2、编辑和 Git；PSDK AArch64 构建仍在妙算 3 或 Ubuntu 22.04 进行。真实凭证不会随 GitHub 迁移：必须从模板新建本地忽略文件，并且只使用轮换/重新签发后的值。厂家 PDF/视频也不在仓库中，如 Windows 端需要，应通过受控文件传输单独迁移。

本项目文档仅提供工程实施与风险控制信息，不替代 DJI 产品手册、适用法规、空域许可或现场安全负责人的判断。
