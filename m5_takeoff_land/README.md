# m5_takeoff_land — M4D 最小起降验证程序

DJI Matrice 4D + 妙算 3 上的可中止、RC/Pilot 有人值守的起飞—悬停—降落闭环。本目录是自包含的应用包：编译、运行、打包所需的全部自研文件都在这里。

**当前状态**：Assistant 2 模拟器完整起降闭环已通过（2026-07-30，`RESULT=PASS mode=full_takeoff_land`）；真机卸桨电机验证已通过（2026-07-29）。**真机户外起飞从未执行**，不要把模拟器结果当作放飞许可。

> 唯一实现真源在妙算 3 的 `/open_app/DC_M4D_Dev/m5_takeoff_land/`。本仓库副本用于编辑和归档，任何不一致以妙算 3 为准。

---

## 1. 目录内容

| 文件 | 作用 |
|---|---|
| `main.c` | 全部业务逻辑（2086 行）：回调式遥测、快照、预检状态机、起降、Widget 服务。文件头注释记录了 10 条实测事实，动手前先读 |
| `CMakeLists.txt` | 构建定义。`PSDK_ROOT` 是 cache 变量，可用 `-DPSDK_ROOT=` 覆盖，不必改文件 |
| `run.sh` | 唯一启动入口。自动 `ulimit -n 8192`、过滤 SDK 噪音、双份日志落盘 |
| `app_json/app.json` | DPK 打包清单。`user_app_id` 必须与凭证头里的 `USER_APP_ID` 一致 |
| `widget_file/{cn,en}_big_screen/` | Pilot 浮窗控件定义与图标。Pilot 只渲染图标不显示文字，所以含义画在图标里 |
| `config/dji_sdk_app_info.h.example` | 凭证头模板。真实凭证复制成 `dji_sdk_app_info.h` 并 `chmod 600`，该文件名在任意层级都被 gitignore |

上一级仓库提供配套工具：`../scripts/`（拉 PSDK、装凭证、环境自检）和 `../docs/`（缺陷台账、运行手册、安全清单）。

## 2. 目标机与系统依赖

只在妙算 3 上编译和运行。x86 机器和 macOS 都不能链接 DJI 的 AArch64 静态库。

| 项 | 妙算 3 实测值 | 说明 |
|---|---|---|
| 平台 | Jetson Orin NX / aarch64 | JetPack 5.1.x |
| 系统 | Ubuntu 20.04.6 LTS / `5.10.192-tegra` | 精简镜像，很多常用包不在 |
| cmake | 3.16.3 | 本工程要求 ≥ 3.5，出厂已满足 |
| gcc | 9.4.0 | 原生编译，不需要交叉工具链 |
| python3 | 3.8.10 | 只有打 DPK 时才用到 |

**本项目不需要 apt 安装任何额外包。** 这一点很重要，因为：

- **妙算 3 几乎没有 sudo**，`sudo -l` 只允许 `/system/bin/netctl.sh` 一条，`apt install` 跑不了。真要装依赖只能走 DJI 的免 root `install.py`。
- **没有 `curl`**，只有 `wget`。写脚本别用 curl。
- **`/home` 只有 8.7G**，`/open_app` 有 94G。源码和编译产物放 `/open_app`，别堆家目录。
- 4G Dongle 联网延迟 200–1200ms 且抖动大，`git clone` 大仓库很痛苦，建议在办公机上拉好再 rsync 过去。
- **脚本必须用 LF 换行**。CRLF 在这台机器上的报错是 `bash: $'\r': command not found`，完全不提示真因，历史上已经踩过（家目录里留下过一个名字带回车符的 `.ssh` 目录）。

## 3. 外部依赖：Payload SDK 3.16.0

固定版本，不要用别的：

```
tag    3.16.0
commit 9af08536df3671ed77aee02f1f2e4173b0e0f558
```

不得使用 `/usr/lib/` 里预装的 PSDK 3.12.0。

```bash
# 在仓库根目录执行, 落到 vendor/Payload-SDK
bash ../scripts/fetch_psdk.sh
# 或指定目标位置
bash ../scripts/fetch_psdk.sh /open_app/DC_M4D_Dev/Payload-SDK
```

本工程只用到 PSDK 的四个部分，其余不参与构建：

```
psdk_lib/include/                                    头文件
psdk_lib/lib/aarch64-linux-gnu-gcc/libpayloadsdk.a   3.5 MB 静态库
samples/sample_c/platform/linux/common/osal/*.c      osal.c osal_fs.c osal_socket.c
samples/sample_c/platform/linux/manifold3/hal/*.c    hal_usb_bulk.c
```

`module_sample` 只作为 include 路径出现，不编译。官方 sample 的 `application/main.c` 也不参与构建 —— 它第 561 行有 `sprintf` 缓冲区溢出（`systemCmd[64]` 要写 71 字节），Release 构建下启动即 abort 且没有任何日志。本工程自己写 `main()`，从根上避开。

## 4. 凭证

凭证绑定 DJI 开发者账号，**不能共用**。用自己的账号在 DJI 开发者中心申请 App ID / App Key / Advanced License（M4D 的飞行控制需要 Advanced License），然后：

```bash
cp config/dji_sdk_app_info.h.example config/dji_sdk_app_info.h
chmod 600 config/dji_sdk_app_info.h
# 填入 USER_APP_NAME / USER_APP_ID / USER_APP_KEY / USER_APP_LICENSE /
#      USER_DEVELOPER_ACCOUNT, USER_BAUD_RATE 保持 460800

# 把 app_json/app.json 的 user_app_id 改成自己的 App ID, 两处必须一致

# 校验并安装到 PSDK sample 树
bash ../scripts/install_psdk_credentials.sh --check-only
bash ../scripts/install_psdk_credentials.sh
```

安装脚本会校验凭证头完整性、PSDK commit、以及 `app_json/app.json` 的 `user_app_id` 与 `USER_APP_ID` 一致，全程不打印任何密钥值。

凭证头的引用路径有点绕：`main.c` 写的是 `#include "dji_sdk_app_info.h"`，靠 `CMakeLists.txt` 里 `include_directories(${MANIFOLD3}/application)` 解析到 PSDK sample 树里那一份。所以装凭证这一步不能跳过，否则编译直接找不到头文件。

## 5. 编译

```bash
# 目标机上的推荐布局
/open_app/DC_M4D_Dev/
├── Payload-SDK/          # PSDK 3.16.0
├── m5_takeoff_land/      # 本目录
└── run_*.log             # 运行日志落在这里

cd /open_app/DC_M4D_Dev/m5_takeoff_land
mkdir -p build && cd build
cmake ..                  # PSDK 不在默认位置就加 -DPSDK_ROOT=/your/path/Payload-SDK
make -j4
# 产物: build/bin/m5_takeoff_land
```

`CMakeLists.txt` 的 `PSDK_ROOT` 默认是 `/open_app/DC_M4D_Dev/Payload-SDK`，找不到 `libpayloadsdk.a` 会直接 `FATAL_ERROR` 而不是编到一半才失败。

Widget 目录按可执行文件相对位置探测，源码构建走 `build/bin/../../widget_file`，也就是本目录下的 `widget_file/`，不需要额外配置。DPK 部署走 `bin/../widget_file`。都不合适时用 `M5_WIDGET_DIR` 显式指定。

编译前想先自检环境：

```bash
bash ../scripts/check_environment.sh build     # 编译器 + PSDK commit + 静态库
bash ../scripts/check_environment.sh package   # 再加 DPK 打包依赖
```

## 6. 打 DPK（可选）

只有需要让程序以 Pilot 应用形态常驻时才用。额外依赖：`python3`、`dpkg-deb`、GNU Bash 4+（打包工具用了 `mapfile`），工具在 `../vendor/Payload-SDK/tools/build_dpk/build_dpk.sh`。

DPK 由 systemd 无参数启动，此时程序进入 Widget 服务模式：空闲不取控制权，等 Pilot 界面按钮触发。Widget 模式拿不到命令行参数，RID 坐标改从部署目录的 `rid.conf` 读（`lat=` / `lon=` / `alt=` 各一行，可用 `M5_RID_CONF` 覆盖路径）。`rid.conf` 含场地坐标，已被 gitignore，不要提交。

## 7. 运行

启动器会自己找二进制，放在本目录或上一级都能工作：

```bash
./run.sh [选项]
```

主要选项（完整列表 `./run.sh --help`）：

| 选项 | 含义 |
|---|---|
| 无模式参数 | `run.sh` 补 `--dry-run`；二进制被 systemd 直接无参启动时是 Widget 模式 |
| `--dry-run` | 走到获取控制权为止，绝不起飞 |
| `--motor-test` | 卸桨台架电机测试，只开关电机，不检查 GPS/电量 |
| `--full` | 真正起飞—悬停—降落，必须显式指定 |
| `--sim` | 模拟器环境，运行时把 GPS 门槛降为 0。**真机严禁使用** |
| `--lat/--lon/--alt` | RID 坐标，十进制度 WGS-84 |
| `--hover <毫秒>` | 悬停时长 |

日志默认落在应用目录的上一级（`/open_app/DC_M4D_Dev/run_<时间戳>.{clean,full}.log`）。`clean` 用于复盘，`full` 用于排查 SDK 问题。`--full` 时机身 USB 已拔除、看不到 stdout，日志是唯一记录 —— 所以启动器发现日志目录不可写会直接拒绝启动。可用 `M5_LOG_DIR` 改落点。

三种模式的完整前置条件检查表见 [`../docs/RUN_MODES.md`](../docs/RUN_MODES.md)。摘要：

**A. Assistant 2 模拟器** — 机身 USB 连 Windows，全部卸桨
```bash
./run.sh --full --sim --lat X --lon Y --alt Z --hover 5000
```

**B. 真机卸桨电机** — 机身 USB 必须拔除**并重启飞行器**，全部卸桨
```bash
./run.sh --motor-test --lat X --lon Y --alt Z
```

**C. 真机户外飞行（尚未执行）** — USB 拔除并重启，妙算 3 走 USB WiFi，门禁全过后才装桨
```bash
./run.sh --full --lat <Pilot_2_WGS84纬度> --lon <Pilot_2_WGS84经度> --alt Z
```

## 8. 安全前提

跑任何模式之前：

- **卸桨。** 除了完整门禁通过的 M7 户外飞行，其余全部模式都必须卸桨。
- **遥控器打 N 档（P 模式）**，否则拿不到控制权；RC 全程在手，人工接管是最后一道保障。
- **机身 USB 接电脑会触发 arrest-flying 全局锁**（PSDK `0x1D000000C8`，Pilot 2 `0x16200101`）。解除必须**拔线并重启飞行器**，只拔线不够。Assistant 2 模拟器是显式例外。
- **PSDK 通道独占**，同一时刻只能一个 PSDK 应用连飞控。先确认没有残留进程，也别和别人同时连同一台机。
- 坐标只用 Pilot 2 读到的飞行器当前 WGS-84 十进制度。高德/百度是 GCJ-02，偏移可达数百米。
- 真机户外飞行需要授权场地、GNSS 锁定、建议 80% 以上电量、安全员在场和现场批准。完整清单见 [`../docs/SAFETY_CHECKLIST.md`](../docs/SAFETY_CHECKLIST.md)。

## 9. 改代码前必读

DJI 官方文档没有记载的 11 条实测缺陷在 [`../docs/SDK_PITFALLS.md`](../docs/SDK_PITFALLS.md)。不看它最容易自己撞上的两条：

**不要在主线程调用 `DjiFcSubscription_GetLatestValueOfTopic()`。** 在 M4D + 妙算 3 + PSDK 3.16.0 上必定段错误。订阅全部返回成功，空转 20 秒完全正常，一开始读取几次之内必崩，gdb 下不稳定复现。已排除缓冲区大小、字符串结尾符、时间戳传 NULL、以及某个特定 topic。根因指向 M4D 的 `dji_data_subscription_dds_v3` 传输层。本程序全部走回调式，唯一批准的数据流是：

```
飞控 push -> SDK 线程 -> 7 个 topic 回调 -> g_snap（pthread mutex）
主线程 -> GetSnapshot() -> 本地副本 -> 状态机/预检
```

主线程对 SDK 数据接口零调用。回调只更新加锁的快照，主线程不持锁调用 SDK。

**控制权事件回调在成功获得控制权时也会触发**（`curJoystickCtrlAuthority=4`、event=`3(PSDK_REQUEST)`）。必须按当前控制权分支判断，"回调触发即判定丢权"会让任务在起飞前被误判中止。

其他约束：

- 不要改安全阈值 `GPS_LEVEL_MIN`（4）、`BATTERY_PCT_MIN`（50）、各类超时。认为需要调整先说明理由、风险和验证计划。
- `--sim` 只在运行时把 `s_gpsLevelMin` 降为 0，默认值仍是 4。不要做"自动识别模拟器"，也不要手工来回改阈值 —— 忘记加 `--sim` 最多是模拟器跑不起来，忘记把阈值改回去会造成真机误放行。
- `--full` 的预检是 fail-closed：任一采样不达标立即 `PREFLIGHT_HARD_FAIL` 中止，不用"5 次中 3 次"的多数表决。多数表决在风机塔筒附近会正好在 GPS 最差的时刻放行。这个例外不得扩散到 `--full`：dry-run 和 `--motor-test` 不检查 GPS/电量。
- 不要用 `StartForceLanding`、`EmergencyStopMotor`、空中关电机、关避障或禁用 RC 失联动作作为常规兜底。
- 普通降落到约 0.5 m 时飞控进入 `displayMode=12` 等待确认，必须调 `DjiFlightController_StartConfirmLanding()`，否则悬停到超时。

## 10. M4D 实测语义速查

- Topic 支持：`STATUS_FLIGHT`、`STATUS_DISPLAYMODE`、`HEIGHT_FUSION`、`CONTROL_DEVICE`、`POSITION_FUSED`、`GPS_SIGNAL_LEVEL`、`BATTERY_SINGLE_INFO_INDEX1`。
- `BATTERY_INFO` **不支持**，返回 `0x00000100 NOT_FOUND`。电量用 `BATTERY_SINGLE_INFO_INDEX1.batteryCapacityPercent`。
- 控制权：RC=`0`、MSDK=`1`、PSDK=`4`、DOCK=`5`。
- 飞行状态：STOPED=`0`、ON_GROUND=`1`（电机转）、IN_AIR=`2`。
- 显示模式：ATTI=`1`、P_GPS=`6`、AUTO_TAKEOFF=`11`、等待确认降落=`12`。
- 机型 M4D=`1000`，挂载位置 Extension Port=`8`。M4D 只有单 E-Port，不要套用 M400 的 E1/E2/E3 地址。
- `HEIGHT_FUSION` 地面电机停止时可为 `-1.00`，启动后约 `0.10`；无有效性标志，只能辅助 `flightStatus`。
- `POSITION_FUSED` 的经纬度单位是**弧度**，填 RID 前必须 `rad * 180 / PI`。`dji_flight_controller.h` 的 `unit: rad` 注释与官方 sample 实现矛盾，以 sample 为准。
