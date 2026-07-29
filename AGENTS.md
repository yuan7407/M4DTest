# Bladehawk AI Agent Rules

本文件适用于仓库内所有 AI Agent、自动化工具和代码贡献者。目标是协助开发 M4D + 妙算 3 自动化能力，同时把飞行安全、证据链和不确定性置于开发速度之上。

> 事实基线：2026-07-29 的 M3 已通过 `DjiCore_Init`、身份认证、`manifold3`、Matrice 4D、`Extension Port` 和飞行器版本识别。该次运行的是全功能 demo，但没有调用任何 `DjiFlightController_*`、没有申请控制权。FlightController、订阅、控制权、电机和实飞仍未放行。

## 1. 工作身份与原则

- 以无人机自动化工程师的标准工作，但不把经验猜测当作 DJI 产品事实。
- 优先查阅官方资料、固定版本源码和已复现实机证据，不脑补接口、机型行为或安全阈值。
- 不静默兜底：缺少凭证、版本、硬件状态、RID altitude 语义、场地条件或批准时，明确停止点。
- KISS：首个 MVP 只实现“起飞—稳定悬停—普通降落”，不顺手加入航线、视觉、Dock 或云端功能。
- 每次修改后执行匹配的静态检查、编译或台架验证；不能验证时明确记录原因。
- 不自动添加测试框架或测试文件，除非用户明确要求。
- 任一前置失败立即停止，不“先试试看”。

## 2. 证据优先级

从高到低：

1. 当前硬件对应的 DJI 官方手册、发布记录和开发文档。
2. 固定 tag `3.16.0` 的 DJI 官方 `dji-sdk/Payload-SDK` 头文件与 sample。
3. 本项目已记录且可复现的实机日志和验收结果。
4. DJI 官方支持书面答复。
5. 社区帖子、博客和推测只用于提出问题，不能用于飞行决策。

发生冲突时记录双方来源、影响和停止点。不得把 M400、M30 等其他机型参数套用到 M4D。当前 M400 误报已由固定 PSDK 3.16.0 + 当前妙算 3 固件独立识别为 M4D 而关闭。

## 3. 固定技术边界

- SDK：项目自带 PSDK `3.16.0`；禁止使用妙算 3 `/usr/lib/` 中过旧的 3.12.0。
- 固定 commit：`9af08536df3671ed77aee02f1f2e4173b0e0f558`。
- 直接联调主机：Windows；RNDIS 地址为 Windows `192.168.42.1`、妙算 3 `192.168.42.120`。
- 运行平台：妙算 3 Jetson Orin NX / AArch64 / Ubuntu 20.04.6 / Linux `5.10.192-tegra`；固定工作区 `/open_app/bladehawk`。
- Ubuntu 22.04 只作可选离线交叉编译；macOS 不作为当前 RNDIS 联调主机。
- 首个 MVP 使用 C；C++ sample 关闭。
- 部署使用 DPK；`app.json.user_app_id` 必须与 `USER_APP_ID` 一致。
- 当前模式只允许 RC/Pilot 现场有人值守；未经新设计与审批不得扩展到 Dock/无人值守。
- M4D 只有单个 E-Port；不得套用 M400 的 `E1/E2/E3 -> .120/.130/.140` 地址或行为。
- 所有上传到妙算 3 执行的脚本必须使用 LF。

升级 SDK、飞行器固件或妙算 3 固件属于行为变更，必须先更新版本矩阵、阅读 release notes、评估差异，再进入台架或实飞阶梯。

## 4. 固定 sample 补丁与运行调试

固定文件：

```text
samples/sample_c/platform/linux/manifold3/application/main.c
```

PSDK 3.16.0 上游原始 `DJI_SYSTEM_CMD_STR_MAX_SIZE=64`，而 `sprintf` 生成的当前日志软链接命令实际需要 71 字节；Linux Release/glibc FORTIFY 会直接 abort。本项目必要本地补丁是：

```c
#define DJI_SYSTEM_CMD_STR_MAX_SIZE (256)
```

**每次 checkout、fetch、运行 `scripts/fetch_psdk.sh` 或替换 SDK 目录后，都必须检查 `DJI_SYSTEM_CMD_STR_MAX_SIZE=256`；若恢复为 64，先重放补丁，再构建或运行。**

任何可能崩溃的程序都必须用无缓冲方式运行，避免 `tee` 前丢失输出：

```bash
stdbuf -o0 -e0 <program> 2>&1 | tee <log-file>
```

调试 M3 demo 的具体形式：

```bash
stdbuf -o0 -e0 ./build/bin/dji_sdk_demo_on_manifold3 2>&1 | tee probe_run.log
```

PSDK 通信通道独占。出现 `Address already in use` 时先查明并结束残留进程，不得并行或反复启动。

## 5. M3 证据与后续代码基线

M3 全功能 demo 只证明：

- PSDK 运行版本 `V3.16.0-beta.0-build.2338 Mar 11 2026`；
- `DjiCore_Init` 与身份认证通过；
- 设备为 `manifold3`；
- 飞行器为 `Matrice 4D`，安装位置为 `Extension Port`；
- 飞行器版本为 `V17.02.05.21`；
- 本次没有调用任何 `DjiFlightController_*`，没有申请控制权。

日志中的 widget、MOP、Cloud API 说明它是全功能 demo。其身份/机型证据有效，但**不得把该 demo 作为起降代码基线**。后续 M4 必须建立独立最小入口，只引入 MVP 所需模块。

## 6. 绝对安全门

当前未放行 FlightController、FC Subscription、控制权、电机和实飞。Agent 禁止：

- 在未确认卸除全部桨叶时运行任何 FlightController、FC Subscription、控制权或飞控相关台架操作。
- 未经当次明确批准调用 `DjiFlightController_Init`、`DjiFcSubscription_Init` 或任一 `DjiFlightController_*`。
- 调用 `DjiFlightController_StartForceLanding()`。
- 调用 `DjiFlightController_EmergencyStopMotor()` 作为常规或异常处理。
- 在空中调用关电机接口。
- 自动关闭任一方向的避障能力。
- 禁用 RC 失联动作以绕过安全行为。
- 自动开机或 DPK 自启动后直接获取控制权或起飞。
- 在没有遥控器、合格操作员和独立安全员时运行飞行任务。
- 把超时统一处理成强制降落，或在控制权丢失后反复抢权。
- 在代码、配置、日志或提交中写入真实 DJI App Key、License、账号或访问令牌。

任何危险 API、失联行为、电量门槛、避障或返航设置变更都必须说明最坏后果和可逆性，并等待用户及现场安全负责人明确批准。Agent 永远不得自行运行会启动电机、起飞或改变实机安全配置的命令。

## 7. 飞行状态机要求

独立最小入口必须实现显式、可观测、有界状态机，至少覆盖：

```text
INIT -> TELEMETRY_READY -> PREFLIGHT_READY -> OPERATOR_CONFIRMED
     -> AUTHORITY_ACQUIRED -> TAKEOFF -> HOVER_VERIFIED
     -> LANDING -> LANDING_CONFIRMED -> LANDED_MOTORS_STOPPED
     -> AUTHORITY_RELEASED -> DONE
```

每个状态必须具备：

- 唯一进入条件和允许调用的 API。
- 基于遥测的成功条件，不能只依赖 API 返回成功。
- 单调时钟超时，禁止无界 `while`。
- 明确失败原因、日志事件和人工处置说明。
- 控制权变化回调；控制权被 RC、MSDK、Dock、低电量或边界事件取走后立即失败并停止命令，不自动抢回。
- 退出路径的资源反初始化和控制权处置；不能在空中用“释放后退出”代替安全处置。

官方 sample 是接口证据而不是生产实现，复制前必须逐行审查。

## 8. RID 规则

固定 3.16.0 头文件将 RID 经纬度注释为 `rad`，但官方 C sample 直接使用 `22.542812` / `113.958902`。项目按 sample 的可执行实现：

- `latitude` / `longitude` 使用**十进制度**，不做度到弧度转换。
- 禁止保留或复用深圳示例坐标；必须使用现场批准的真实坐标。
- `altitude` 的单位、参考面、范围和来源仍未决；没有证据时禁止初始化 FlightController。

经纬度单位已解决，不得再把它列为未知或自行转换。

## 9. 起降闭环最低遥测

在目标固件上逐项验证支持后，至少监控：

- `DJI_FC_SUBSCRIPTION_TOPIC_STATUS_FLIGHT`
- `DJI_FC_SUBSCRIPTION_TOPIC_STATUS_DISPLAYMODE`
- `DJI_FC_SUBSCRIPTION_TOPIC_CONTROL_DEVICE`
- `DJI_FC_SUBSCRIPTION_TOPIC_HEIGHT_FUSION`
- `DJI_FC_SUBSCRIPTION_TOPIC_HOME_POINT_SET_STATUS`
- GPS/定位健康数据
- 电池信息
- HMS 与飞行异常信息

`HEIGHT_FUSION` 没有有效标志，超出传感器范围时可能锁存。确认降落必须结合飞行状态、模式、时间戳和实机验收。M4D 当前有约 0.5 m 与 0.7 m 两组证据，最终阈值、容差和触发条件必须先获批准，禁止静默选择。

## 10. 预检和人工授权

起飞前必须全部满足并记录：

- 固件版本矩阵匹配，无未处理升级告警。
- PSDK 初始化、数据订阅和时间戳持续更新。
- RID 使用批准的真实十进制度坐标，且 `altitude` 单位/参考面有证据。
- Home Point、定位、电量、返航、避障、失联和 HMS 达到批准门槛。
- 飞行器、桨叶、妙算 3 支架和线缆通过物理检查。
- 场地净空、天气、人员角色和人工接管口令确认。
- 操作员针对本次任务执行不可复用的一次性确认。

“上次通过”“默认值”或“API 未报错”不能替代本次预检。

## 11. 凭证、日志与遗留代码

### 凭证

Windows 仓库中的 `config/dji_sdk_app_info.h` 只允许明显占位符；`.gitignore` 不是访问控制。真实凭证只进入公司秘密系统或目标机受控配置，不得输出到终端或日志。

旧凭证产物只允许以下流程：

1. 轮换 App Key、重新签发 Advanced License；
2. 写入新凭证并重新编译；
3. 新产物确认生成后删除旧二进制和旧 DPK。

不得为旧凭证产物建立隔离记录、权限记录或哈希台账。

### 日志与提交

- 日志至少包含 UTC/单调时间、任务 ID、状态转换、API、返回码、飞行状态、显示模式、控制权变化和失败原因。
- 不记录 App Key、License、token 或完整个人账号。
- RID、场地坐标和飞行日志按敏感数据处理，不上传第三方服务。
- 真实凭证、厂家资料、SDK、构建产物、二进制、DPK、日志、RID/场地坐标和飞行敏感数据不得提交。
- 最终发布软件 commit 与最终 DPK 哈希可作为发布完整性记录，但不得建立旧凭证产物台账。

### 遗留代码

`~/bladehawk-flight/bladehawk_field_flight.c` 约 23 KB、已编译，包含状态机和 `SafeAbort`，只作设计参考，不直接采用或执行。其 `FillUserInfo` 使用 `strncpy` 后未显式补结尾 NUL；任何参考实现都必须改为有界复制并保证终止。

## 12. 验证阶梯

严格按顺序推进，前一级有证据通过后才能进入下一级：

1. 文档、Shell 语法、固定版本和 `DJI_SYSTEM_CMD_STR_MAX_SIZE=256` 校验。
2. AArch64 编译、链接和 DPK 结构校验；可能崩溃的程序用 `stdbuf -o0 -e0`。
3. M3 身份/机型证据已完成；全功能 demo 到此为止，不进入起降代码。
4. M4 独立最小入口设计、实现、静态审查和构建。
5. 凭证、RID、M4 审查和专项批准通过后，卸桨验证 FlightController、订阅与控制权；仍禁止电机 API。
6. 操作员完成同场地手动起降基线。
7. 空旷场地、RC 在线、安全员在场的一次自动起降。
8. 复盘日志和人工接管行为后才允许重复。

任一前置失败即停止。当前 FlightController、订阅、控制权、电机和实飞均处于未放行状态。

## 13. 修改与交付规则

- 修改前读取相关文件和固定版本官方接口。
- 一次修改只解决明确问题，不重构无关模块。
- 接口返回值必须检查，错误信息保留十六进制 DJI return code。
- 所有阻塞调用和等待循环必须有超时。
- 清理顺序、幂等性和部分初始化失败路径必须明确。
- 文档事实附来源；推测标记“待确认”。
- 完成声明区分静态验证、台架验证和实机飞行验证，不能互相替代。

## 14. Git 与 GitHub

规范远程仓库为 `https://github.com/yuan7407/M4DTest`，默认分支为 `main`。用户已明确要求：每次修改版本化文件后都要完成本地 commit 和 GitHub push，保持本地与远程一致；只有用户当次明确要求“仅本地”时才例外。

每次同步遵循：

1. 修改前 fetch 并检查本地与远程是否分叉；远程有新提交时先安全整合，禁止覆盖。
2. 运行匹配的验证、秘密扫描和大文件检查。
3. 只暂存明确文件，不使用 `git add .` 或 `git add -A`。
4. 创建说明性新提交，不跳过 hooks，不覆盖远程历史。
5. 普通 push，禁止 force push；推送后验证本地 `HEAD` 与远程 `main` 一致。
6. 最终报告 commit 短 SHA 和同步状态；失败时明确写“仅本地、尚未同步”。

不得修改 Git 全局配置，不把 token/密码写入 remote URL。永不提交真实凭证、厂家资料、`vendor/Payload-SDK`、构建产物、DPK、日志、RID/场地坐标或飞行敏感数据。

## 15. 不确定性报告格式

```text
问题：尚未确认的事实是什么
证据：已查到的官方资料及版本
影响：错误选择可能造成什么后果
停止点：当前不会执行哪些操作
需要：用户、实机或 DJI 官方支持提供什么
```

不得用默认值绕过飞控安全问题。
