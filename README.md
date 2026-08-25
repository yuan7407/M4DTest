# Bladehawk

DJI Matrice 4D + 妙算 3 的机载自动化项目。首个 MVP 是可中止、RC 有人值守的起飞—悬停—降落闭环。

**状态**：模拟器完整起降闭环已通过（2026-07-30）；真机卸桨电机已通过（2026-07-29）；**真机户外起飞从未执行**。模拟器跑通不是放飞许可。

## 结构

```text
m5_takeoff_land/     应用包: 源码、构建、启动器、DPK 清单、Widget 资源、凭证模板
docs/                项目级文档, 见下方索引
scripts/             共享工具: 拉 PSDK、装凭证、环境自检、生成图标
vendor/Payload-SDK/  PSDK 3.16.0 (gitignored, scripts/fetch_psdk.sh 重建)
```

## 跑起来

只在妙算 3 上编译和运行。macOS 和 x86 都不能链接 DJI 的 AArch64 静态库。

**1. PSDK 3.16.0**，固定 commit `9af08536df3671ed77aee02f1f2e4173b0e0f558`，不要用 `/usr/lib/` 里预装的 3.12.0：

```bash
bash scripts/fetch_psdk.sh /open_app/DC_M4D_Dev/Payload-SDK
```

**2. 凭证**。绑定 DJI 开发者账号，不能共用；飞行控制需要 Advanced License：

```bash
cp m5_takeoff_land/config/dji_sdk_app_info.h.example \
   m5_takeoff_land/config/dji_sdk_app_info.h
chmod 600 m5_takeoff_land/config/dji_sdk_app_info.h
# 填好凭证, 再把 m5_takeoff_land/app_json/app.json 的 user_app_id 改成同一个 App ID
bash scripts/install_psdk_credentials.sh
```

**3. 编译**：

```bash
mkdir -p m5_takeoff_land/build && cd m5_takeoff_land/build
cmake ..        # PSDK 不在默认位置就加 -DPSDK_ROOT=/path/to/Payload-SDK
make -j4
```

**4. 运行**。`run.sh` 是唯一入口，自动 `ulimit -n 8192`、过滤 SDK 噪音、双份日志落盘：

```bash
cd /open_app/DC_M4D_Dev/m5_takeoff_land
./run.sh --help
```

卡住了先跑 `bash scripts/check_environment.sh build`。

## 三种运行模式

| 模式 | 命令 | 机身 USB | 桨 |
|---|---|---|---|
| Assistant 2 模拟器 | `run.sh --full --sim --lat X --lon Y --alt Z` | 连 Windows | 卸 |
| 真机卸桨电机 | `run.sh --motor-test --lat X --lon Y --alt Z` | 拔除并重启 | 卸 |
| 真机户外飞行（未执行） | `run.sh --full --lat X --lon Y --alt Z` | 拔除并重启 | 装 |

完整前置条件检查表见 [docs/RUN_MODES.md](docs/RUN_MODES.md)。

## 三条铁律

- 除完整门禁通过的户外飞行，**一律卸桨**。遥控器打 N 档，全程在手 —— 人工接管是最后一道保障。
- 机身 USB 接电脑会触发 arrest-flying（PSDK `0x1D000000C8`）。**解除必须拔线并重启飞行器**，只拔线不够。Assistant 2 模拟器是唯一例外。
- 真机**严禁加 `--sim`**。坐标只用 Pilot 2 读到的 WGS-84 十进制度，高德/百度是 GCJ-02，偏移可达数百米。

## 妙算 3 上会卡人的四件事

- 几乎没有 sudo（只允许 `/system/bin/netctl.sh`），`apt install` 跑不了。好消息是本项目不需要装任何额外包，cmake 3.16.3 和 gcc 9.4.0 出厂即有。
- 没有 `curl`，只有 `wget`。
- `/home` 只有 8.7G，`/open_app` 有 94G。源码和产物放 `/open_app`。
- 脚本必须是 LF。CRLF 的报错是 `bash: $'\r': command not found`，完全不提示真因。

## 文档

| | |
|---|---|
| [SDK_PITFALLS](docs/SDK_PITFALLS.md) | 11 条实测缺陷，官方文档一条都没有。**改代码前必读** |
| [RUN_MODES](docs/RUN_MODES.md) | 三种模式的操作手册与前置检查表 |
| [SAFETY_CHECKLIST](docs/SAFETY_CHECKLIST.md) | 现场安全清单 |
| [HARDWARE_ACCEPTANCE](docs/HARDWARE_ACCEPTANCE.md) | 硬件、网络、topic 支持矩阵、实测枚举值 |
| [MVP_PLAN](docs/MVP_PLAN.md) | 里程碑与开发计划 |
| [OFFICIAL_SOURCES](docs/OFFICIAL_SOURCES.md) | 官方来源与项目证据台账 |
| [AGENTS](AGENTS.md) | 四端真源规则与 Agent 约束 |

## 四端真源

```text
妙算 3 --pull--> Mac --push--> GitHub
```

妙算 3 `192.168.8.8` 是唯一实现真源，编译和实机验证都在它上面，不做 Git。Mac 只编辑和提交，不编译。Windows 只跑 Assistant 2 和固件。任何副本与妙算 3 不一致时以妙算 3 为准。

## 待办

- 轮换 App Key 与 Advanced License，在妙算 3 重新编译。
- 采购并验证芯片为 `RTL8852BU` / `RTL88X2BU` 的 USB WiFi 网卡 —— 飞行时拖不了网线。
- 户外授权场地、GNSS 锁定、建议 80% 以上电量、安全员在场、现场批准。
- 核验妙算 3 上 `~/.config/autostart/dc-m4d-motor-test.desktop` 不存在，并冷启动复查无自动获权。

真实凭证、厂家资料、SDK、构建产物、DPK、日志和场地坐标不入库。
