# bladehawk

无人机全自动巡检控制研发。

DJI Matrice 4D + 妙算 3 的机载自动化项目。首个 MVP 是可中止、RC 有人值守的起飞—悬停—降落闭环。

**状态**：模拟器完整起降闭环已通过（2026-07-30）；真机卸桨电机已通过（2026-07-29）；**真机户外起飞从未执行**。模拟器跑通不是放飞许可。

## 结构

```text
m5_takeoff_land/     应用包: 源码、构建、启动器、DPK 清单、Widget 资源、凭证模板（M5就是未真机起飞测试前的MVP版本）
docs/                项目级文档, 见下方索引
scripts/             共享工具: 拉 PSDK、装凭证、环境自检、生成图标
vendor/Payload-SDK/  PSDK 3.16.0 (gitignored, scripts/fetch_psdk.sh 重建)
```

## 里程碑

M0–M7 是本项目自定的阶段标签，与任何软件版本号无关。

| 阶段 | 状态 | 证据 / 停止点 |
|---|---|---|
| M0 账号、应用、高级 License | 已完成 | App Key 与 License 后续仍须轮换 |
| M1 固件对齐、SSH | 已完成 | 妙算 3 可达 |
| M2 AArch64 原生编译 | 已完成 | 只在妙算 3 编译 |
| M3 Core、认证、机型识别 | 已完成 | `DjiCore_Init`、M4D=`1000`、Extension Port=`8` |
| M5 遥测、控制权、电机启停 | 已完成 | 2026-07-29 实机卸桨，未离地；`TURN_ON_MOTORS code=0x00000000` |
| M6 模拟器完整起降闭环 | 已完成 | 2026-07-30 Assistant 2，卸桨；`PREFLIGHT good=5/5`、`RESULT=PASS mode=full_takeoff_land` |
| M6.5 DPK + Pilot Widget 操作入口 | 部分完成 | 2026-08-05 实机从 Pilot 触发卸桨电机测试成功 |
| M7 真机户外起降 | **未执行** | 

**M6 通过不等于 M7 放行。** 

## 直接测试（妙算3直连）

只在妙算 3 上编译和运行。macOS 和 x86 都不能链接 DJI 的 AArch64 静态库。

**0. 登录妙算 3**：

```bash
ssh dji@192.168.8.8
```

`192.168.8.8` 是妙算 3 经 USB-C 扩展坞的 `eth0`，唯一稳定的开发链路：机身 USB 全程空置所以不触发 arrest-flying，扩展坞还能独立给妙算 3 供电，飞机不开机也能连。另两张网卡和已作废的机身 RNDIS 路径见 [HARDWARE](docs/HARDWARE.md)。

想省掉每次敲 IP，在 `~/.ssh/config` 里加别名，之后 `ssh m3` 就行：

```text
Host m3
    HostName 192.168.8.8
    User dji
    IdentityFile ~/.ssh/id_ed25519_manifold3
    IdentitiesOnly yes
    ServerAliveInterval 30
    ServerAliveCountMax 3
```

那两个 `ServerAlive*` 别省：编译或长时间运行时链路会静默中断，没有心跳的话会话会挂住，而你以为还连着。

首次登录用设备口令，随后 `ssh-copy-id -i ~/.ssh/id_ed25519_manifold3 dji@192.168.8.8` 换成密钥。**口令不要写进仓库。**

取回妙算 3 上的源码：

```bash
scp dji@192.168.8.8:/open_app/DC_M4D_Dev/m5_takeoff_land/main.c m5_takeoff_land/
```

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
| 真机户外飞行（未执行） | 需从 Pilot Widget 触发，见下 | 拔除并重启 | 装 |

完整前置条件检查表见 [docs/OPERATIONS.md](docs/OPERATIONS.md)。

前两种模式在妙算 3 的 shell 里跑（妙算3直连模式）。见 [OPERATIONS 4.1](docs/OPERATIONS.md)。

## 三条铁律

- 除完整门禁通过的户外飞行，**一律卸桨**。遥控器打 N 档，全程在手 —— 人工接管是最后一道保障。
- 机身 USB 接电脑会触发 arrest-flying（PSDK `0x1D000000C8`）。**解除必须拔线并重启飞行器**，只拔线不够。Assistant 2 模拟器是唯一例外。
- 真机**严禁加 `--sim`**。坐标只用 Pilot 2 读到的 WGS-84 十进制度，高德/百度是 GCJ-02，偏移可达数百米。

## 妙算 3 已踩的坑

- 几乎没有 sudo（只允许 `/system/bin/netctl.sh`），`apt install` 跑不了。好消息是本项目不需要装任何额外包，cmake 3.16.3 和 gcc 9.4.0 出厂即有。
- 没有 `curl`，只有 `wget`。
- `/home` 只有 8.7G，`/open_app` 有 94G。源码和产物放 `/open_app`。
- 脚本必须是 LF。CRLF 的报错是 `bash: $'\r': command not found`，完全不提示真因。
- （更多官方的坑见： [docs/ISSUES.md](docs/ISSUES.md)）

## 文档

| 什么时候看 | 文档 |
|---|---|
| **大疆的坑**：11 条实测缺陷、M4D topic/枚举/坐标语义、官方来源边界 | [ISSUES](docs/ISSUES.md) |
| **要跑一次前**：三种模式操作、前置检查、现场安全 | [OPERATIONS](docs/OPERATIONS.md) |
| **接硬件/换网络时**：设备版本、网络方案、目标机环境、厂家资料 | [HARDWARE](docs/HARDWARE.md) |
| **看进展时**：里程碑证据、物理飞行 MVP 的完成定义 | [ROADMAP](docs/ROADMAP.md) |

