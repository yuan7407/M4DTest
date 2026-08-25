# DJI 官方来源与项目实测证据

调研与实测截止：**2026-07-30 16:10**。本文件严格区分 DJI 官方资料、固定 PSDK 源码、厂家本地资料和本项目实测；项目行为不得写成 DJI 对所有机型/固件的保证。

## 1. 证据优先级

1. 当前 M4D/妙算 3 对应的 DJI 官方手册、发布记录和开发文档。
2. 固定 PSDK 3.16.0 头文件与 sample。
3. 本项目带时间、版本、返回码和现场边界的可复现实测。
4. DJI 官方支持书面答复。
5. 社区材料只用于提出问题，不用于放行。

出现冲突时记录冲突和停止点，不静默套用相近机型。任何端的源码与妙算 3 不一致时，以妙算 3 真源为准。

## 2. 官方来源矩阵

| 结论 | 证据类型 | 来源 | 项目处理 |
|---|---|---|---|
| 固定 PSDK 3.16.0 | 官方 release/tag | [3.16.0 Release](https://github.com/dji-sdk/Payload-SDK/releases/tag/3.16.0) | 固定 tag/commit，不跟随 `master` |
| 3.15.0 增加 M4D/4TD Pilot + 妙算 3 支持 | 官方 release | [3.15.0 Release](https://github.com/dji-sdk/Payload-SDK/releases/tag/3.15.0) | RC/Pilot 有人值守路线 |
| M4D 飞控搭配妙算 3 | 官方教程 | [飞行控制](https://developer.dji.com/doc/payload-sdk-tutorial/cn/advanced-function/flight-control.html) | 妙算 3 本机 PSDK |
| 妙算 3 为 AArch64 开发环境 | 官方教程 | [妙算 3 开发](https://developer.dji.com/doc/payload-sdk-tutorial/cn/manifold-quick-start/manifold-devlopment.html) | 只在妙算 3 编译/运行 |
| 妙算应用使用 DPK | 官方教程 | [打包 DPK](https://developer.dji.com/doc/payload-sdk-tutorial/cn/manifold-quick-start/build-dpk.html) | 校验平台、应用 ID、版本和依赖 |
| FlightController 接口 | 固定官方头文件 | [3.16.0 `dji_flight_controller.h`](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/psdk_lib/include/dji_flight_controller.h) | 普通起飞/降落/确认降落；高风险接口不作常规兜底 |
| 飞控订阅 topic | 固定官方头文件 | [3.16.0 `dji_fc_subscription.h`](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/psdk_lib/include/dji_fc_subscription.h) | 支持状态/控制源定义；具体 M4D 支持需实测 |
| 起降 sample 顺序 | 固定官方 sample | [3.16.0 `test_flight_control.c`](https://github.com/dji-sdk/Payload-SDK/blob/3.16.0/samples/sample_c/module_sample/flight_control/test_flight_control.c) | 仅作接口参考，不直接作为生产状态机 |
| V17 USB WiFi 芯片范围 | 本地 DJI 厂家发布说明 | `妙算3-厂家工具包/Manifold_3_Release_Notes_cn.pdf` | 采购前确认实际芯片为 `RTL8852BU` / `RTL88X2BU` |

固定版本：

```text
Tag:     3.16.0
Commit:  9af08536df3671ed77aee02f1f2e4173b0e0f558
Runtime: V3.16.0-beta.0-build.2338 Mar 11 2026
```

## 3. 官方源码与项目选择

### 3.1 FlightController

固定头文件提供初始化、获取/释放控制权、普通自动起飞、普通降落、取消/确认降落，以及 force landing、emergency stop 等高风险接口。

本项目：

- 正常闭环只用普通起飞、普通降落和确认降落。
- 不用 force landing、空中停桨或自动抢权作常规失败兜底。
- M6 项目实测约 `0.50 m`、`displayMode=12` 时需要确认降落；这是项目证据，不是官方对所有版本的常量承诺。

### 3.2 数据订阅

官方头文件给出 `STATUS_FLIGHT`、`STATUS_DISPLAYMODE`、`CONTROL_DEVICE`、`HEIGHT_FUSION` 等定义，但没有记录本项目在 M4D DDS v3 路径发现的主线程读取崩溃。

项目强制使用 callback + mutex 快照，禁止 `DjiFcSubscription_GetLatestValueOfTopic()`。M4D topic 支持矩阵来自实测，不外推到其他机型。

### 3.3 RID 注释与 sample 冲突

`dji_flight_controller.h` 对 RID 经纬度的 `rad` 注释与官方 sample 直接填写 `22.542812 / 113.958902` 十进制度不一致。项目采用可执行 sample 语义：`T_DjiFlightControllerRidInfo` 填十进制度。

`POSITION_FUSED` 的经纬度源仍是弧度，自动填入 RID 前做 `rad * 180 / PI`。`altitude` 单位和参考面仍无官方定论；当前整数米传入是未解决实现假设。

## 4. 2026-07-30 项目实测证据

本节不是 DJI 官方承诺。

### 4.1 妙算 3 唯一真源

```text
/open_app/DC_M4D_Dev/m5_takeoff_land/main.c
/open_app/DC_M4D_Dev/m5_takeoff_land/CMakeLists.txt
main.c.M5_PASSED
main.c.M6_PASSED
/open_app/DC_M4D_Dev/m5_takeoff_land/run.sh
```

数据流为飞控 push → SDK 线程 → 7 个 topic 回调 → `g_snap` mutex 快照 → 主线程 `GetSnapshot()`。启动器设置 `ulimit -n 8192` 并保存 clean/full 双日志。

Mac 只从妙算 3 拉取后提交 GitHub；Windows 历史副本不是实现证据。

### 4.2 当前网络

地面主链路是普通 USB-C/Realtek 扩展坞：`eth0=192.168.8.8`。同时存在 `rndis0=192.168.42.2`（E-Port 内部）和 `l4tbr0=192.168.55.1`。

旧机身 USB/RNDIS 主链路因 arrest-flying 作废；雷电 5 扩展坞协商失败。上述均为项目硬件实测，不是 DJI 对所有扩展坞的兼容承诺。

### 4.3 M5 与 M6

M5（2026-07-29，实机卸桨）：

```text
TURN_ON_MOTORS code=0x00000000
flightStatus: 0(STOPED) -> 1(ON_GROUND)
```

M6（2026-07-30，Assistant 2 模拟器，卸桨）：

```text
PREFLIGHT good=5/5
RESULT=PASS mode=full_takeoff_land
```

M6 证明模拟器完整闭环，不等于物理 M7 放行。

### 4.4 模式 C 安全拒绝

2026-07-30 16:04 室内真机、无 `--sim`：

```text
PREFLIGHT sample=1 gps=0 sats=0
HARD_FAIL
cleanup: in_air=0 authority_held=0
```

未申请控制权、未发起起飞。该证据只证明 fail-closed 拒绝有效，M7 户外起降未执行。

## 5. 11 条项目缺陷索引

完整“症状 / 错误码或日志 / 排查过程 / 规避方案”见 [`SDK_PITFALLS.md`](SDK_PITFALLS.md)。编号固定：

1. manifold3 sample `sprintf` 写入 64 字节缓冲区溢出。
2. M4D `BATTERY_INFO` 返回 `0x00000100 NOT_FOUND`。
3. 主线程 `GetLatestValueOfTopic` 段错误。
4. 获得 PSDK 控制权时也触发 authority callback。
5. 机身 USB 触发 arrest-flying，解除需拔线并重启。
6. `hal_usb_bulk.c:217` 拆卸阶段文件描述符泄漏。
7. SDK 反初始化顺序产生 `NOT_FOUND` 噪音。
8. 降落约 0.50 m、`displayMode=12` 等待确认。
9. 降落期间释放控制权返回 `0x1C00000004`。
10. Assistant 2 落地时 `gps_level=0`，须显式 `--sim`。
11. 旧 3/5 预检多数表决不安全，已改为任一样本失败即 hard fail。

这些行为在当前官方资料中没有明确完整描述，必须保留为项目实测边界。

## 6. 本地厂家资料

资料位于 `妙算3-厂家工具包/`，不提交 Git：

- `Manifold_3_Release_Notes_cn.pdf`：参考组合、升级说明和 USB WiFi 芯片范围。
- `Manifold_3_User_Manual_v1.2_zh-cn.pdf`：M4D 支架/接线、固件升级、DPK 管理、单应用运行和热插拔限制。
- `妙算白皮书.pdf`：AArch64、JetPack、SSH、应用凭证、DPK 和 PSDK 初始化。
- `机载算力白皮书.pdf`：AI 算力路线，不作为飞控入口。
- `妙算开发文档.docx`：开发资料入口。

## 7. 当前未决项

1. App Key 轮换、Advanced License 重新签发及妙算 3 重编译。
2. RID `altitude` 单位和参考面。
3. 遥控器型号和 Pilot 2 App 版本。
4. `RTL8852BU` / `RTL88X2BU` USB WiFi 的采购与妙算 3 实测。
5. M7 户外场地、GNSS、建议 ≥80% 电量、拔 USB 并重启、装桨、安全员和现场批准。
6. `~/.config/autostart/dc-m4d-motor-test.desktop` 的当前状态；16:10 记录未证明存在或已删除，M7 前须在妙算 3 核验并冷启动复查。

不得把上述未决项静默改成“已完成”，也不得把 M6 重新写成“未执行”。
