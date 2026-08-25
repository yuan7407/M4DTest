/**
 *******************************************************************************
 * @file    main.c
 * @brief   DC_M4D_Dev  -  M4D 最小起降验证程序
 *
 * 任务: 启动 -> 起飞 -> 悬停 -> 降落 -> 退出
 *
 * 运行环境: DJI Matrice 4D + 妙算 3 (Jetson Orin NX, Ubuntu 20.04, aarch64)
 * SDK 版本: Payload SDK 3.16.0
 *
 *******************************************************************************
 * 数据流: 回调式 (push), 不是轮询式 (pull)
 *******************************************************************************
 *
 *      飞控 --push--> SDK 线程 --> 各 topic 回调 --> g_snap (互斥锁保护)
 *                                                       |
 *      主线程 --GetSnapshot()--> 本地副本 --> 前置检查/起降判定
 *
 *   主线程只读内存副本, 对 SDK 数据接口零调用。
 *   这不是风格选择, 而是绕开一个必崩的路径, 原因见 §八 GetSnapshot()。
 *
 *******************************************************************************
 * 安全设计
 *******************************************************************************
 *   - 默认不飞: 真飞必须显式 --full, 模拟器必须显式 --sim
 *   - 前置检查 fail-closed: 任一采样不达标立即中止, 不做多数表决 (§十一)
 *   - 所有等待循环有超时, 无无界 while
 *   - 遥测新鲜度用本地单调时钟判断, 数据停止推送即中止
 *   - 控制权丢失只置中止标志, 绝不自动抢回 (§十三)
 *   - 用 CONTROL_DEVICE 独立验证控制权确实在 PSDK 手上, 不只信返回码
 *   - 清理顺序: 急停 -> 释放控制权 -> 反初始化, 不可颠倒 (§十四)
 *   - 降落过程不响应 Ctrl+C, 让飞机落完比半路撒手安全
 *
 *   安全阈值 (GPS_LEVEL_MIN / BATTERY_PCT_MIN / 各类超时) 集中在 §一。
 *   不要为了让某次运行通过而改它们。
 *
 *******************************************************************************
 * 关于平台缺陷注释的位置
 *******************************************************************************
 *   DJI 官方文档未记载的实测缺陷, 说明就写在受影响的代码旁边, 不堆在这里 ——
 *   看到那行代码的人才是需要知道的人。全量台账 (11 条) 见
 *   docs/SDK_PITFALLS.md。
 *******************************************************************************
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdarg.h>
#include <unistd.h>
#include <signal.h>
#include <math.h>
#include <getopt.h>
#include <time.h>
#include <pthread.h>

#include "dji_typedef.h"
#include "dji_core.h"
#include "dji_platform.h"
#include "dji_logger.h"
#include "dji_aircraft_info.h"
#include "dji_flight_controller.h"
#include "dji_fc_subscription.h"
#include "dji_widget.h"

#include "osal.h"
#include "osal_fs.h"
#include "osal_socket.h"
#include "hal_usb_bulk.h"
#include "dji_sdk_app_info.h"   /* 凭证: 复用官方 sample 中已安装的那一份 */

/* ===========================================================================
 * 一、可调参数
 * =========================================================================*/

#define APP_ALIAS                   "DC_M4D_Dev_M5"
#define APP_SERIAL                  "DCM4DDEV000001"

#define RAD_TO_DEG                  (180.0 / M_PI)

/* 前置检查: 采样 N 次。
 *   --full     : 任一次不达标立即中止, PASS_MIN 不参与判定 (见 §十一)
 *   其他模式   : 只要求在地面, N 次里 PASS_MIN 次通过即可 (抗单帧噪声)
 * 不要把 PASS_MIN 理解成"真飞也可以 3/5 通过" —— 那是已经修掉的安全缺陷。 */
#define PREFLIGHT_SAMPLES           5
#define PREFLIGHT_PASS_MIN          3
#define PREFLIGHT_INTERVAL_MS       500

/* 真飞门槛 (dry-run 只打印不拦截, 否则室内台架无法验证) */
#define GPS_LEVEL_MIN               4   /* 真飞门槛; --sim 会在运行时放宽 */
#define BATTERY_PCT_MIN             50
#define GPS_SATS_MIN                6

/* 遥测新鲜度: 超过这么久没收到任何回调即视为链路断了 */
#define DATA_FRESH_TIMEOUT_MS       3000
/* 订阅后等待首批数据的最长时间 */
#define FIRST_DATA_TIMEOUT_MS       10000

/* 各阶段超时 */
#define MOTOR_START_TIMEOUT_MS      10000
#define TAKEOFF_INAIR_TIMEOUT_MS    20000
#define LAND_FINISH_TIMEOUT_MS      60000
#define DEFAULT_HOVER_MS            5000

#define TAKEOFF_HEIGHT_MIN_M        0.5f
#define POLL_INTERVAL_MS            200
#define SNAPSHOT_PRINT_INTERVAL_MS  1000

/* Widget 服务模式 (Pilot 界面按钮触发, DPK 的默认形态)
 * 这些是流程参数, 不是安全阈值; 安全阈值仍由上面的 GPS/电量/超时宏把关。 */
#define WIDGET_MOTOR_RUN_MS         5000
#define WIDGET_POLL_INTERVAL_MS     200
#define WIDGET_IDLE_LOG_INTERVAL_MS 30000
#define WIDGET_AUTH_VERIFY_WAIT_MS  1500
#define WIDGET_DIR_PATH_MAX         256
/* 拼接后的路径必须比基准目录更宽, 否则 gcc 会报 -Wformat-truncation */
#define WIDGET_PATH_COMPOSE_MAX     512

/* Widget 控件编号, 必须与各语言目录下 widget_config.json 的 widget_index 一致 */
#define WIDGET_IDX_ARM              0   /* 开关: 武装 */
#define WIDGET_IDX_MOTOR_TEST       1   /* 按钮: 卸桨电机测试 */
#define WIDGET_IDX_STOP             2   /* 按钮: 立即停止 */
#define WIDGET_COUNT                3

/* 控制权释放的已知错误码 (实测)
 *   ..04 降落中不允许释放 -> 等待后重试有意义
 *   ..08 当前已无控制权   -> 重试无意义, 必须跳过 */
#define ERR_RELEASE_WHEN_LANDING    0x1C00000004UL
#define ERR_RELEASE_WITHOUT_AUTH    0x1C00000008UL

/* ===========================================================================
 * 二、共享遥测快照
 *
 * 所有字段由 SDK 回调线程写入, 主线程通过 GetSnapshot() 取一份一致副本。
 * 用普通 pthread 互斥锁, 不依赖 DJI 的 OSAL 封装, 少一层不确定性。
 * =========================================================================*/

typedef struct {
    /* 飞行状态 */
    uint8_t  flightStatus;      /* 0=STOPED 1=ON_GROUND(电机转) 2=IN_AIR */
    bool     flightStatusValid;

    uint8_t  displayMode;
    bool     displayModeValid;

    /* 相对起飞点, m。HEIGHT_FUSION 没有有效性标志, 超出传感器范围时数值可能
     * 保持不变; 地面电机停止时实测为 -1.00, 电机启动后约 0.10。
     * 因此起降判定一律以 flightStatus 为主, 高度只作辅助。 */
    float    heightFusion;
    bool     heightValid;

    /* 控制权 */
    uint8_t  controlAuthority;  /* 0=RC 1=MSDK 4=PSDK 5=DOCK */
    uint8_t  authChangeReason;
    bool     authValid;

    /* 定位 */
    double   latRad;            /* 注意: 弧度 */
    double   lonRad;            /* 注意: 弧度 */
    float    altM;              /* WGS-84 椭球高 */
    uint16_t satellites;
    bool     positionValid;

    uint8_t  gpsLevel;          /* 0-5 */
    bool     gpsLevelValid;

    uint8_t  batteryPct;
    bool     batteryValid;

    /* 元信息 */
    uint32_t lastUpdateMs;      /* 本地单调时钟, 最后一次收到任意回调的时刻 */
    uint32_t updateCount;       /* 累计收到的回调次数 */
} T_Snapshot;

static T_Snapshot      g_snap;
static pthread_mutex_t g_snapLock = PTHREAD_MUTEX_INITIALIZER;

/* ===========================================================================
 * 三、全局状态
 * =========================================================================*/

static volatile sig_atomic_t s_sigAbort = 0;
static volatile bool s_authorityLost = false;

static bool s_coreInited    = false;
static bool s_subInited     = false;
static bool s_fcInited      = false;
static bool s_authorityHeld = false;

static bool s_batterySubscribed     = false;
/* GPS 门槛的运行时值。默认取真飞标准, --sim 会放宽。
 * 做成运行时变量而非改宏, 是为了避免"改了忘记改回来"这类事故。 */
static uint8_t s_gpsLevelMin        = GPS_LEVEL_MIN;
static bool s_displayModeSubscribed = false;

static FILE *s_logFile = NULL;

typedef struct {
    bool     fullFlight;
    bool     motorTest;       /* 只开电机, 不起飞 */
    bool     widgetMode;      /* Pilot 界面按钮服务模式; 无参数启动时的默认值 */
    bool     dryRun;          /* 显式 dry-run: 走到获取控制权即停 */
    bool     simMode;         /* 模拟器环境: 放宽 GPS 门槛 */
    bool     hasManualRid;
    double   ridLatDeg;
    double   ridLonDeg;
    int      ridAltM;
    uint32_t hoverMs;
    const char *logPath;
} T_Options;

/* ===========================================================================
 * 三之二、Widget (Pilot 界面) 状态
 *
 * 架构约束与遥测快照一致: Widget 回调只在互斥锁内改标志, 绝不调用 SDK,
 * 也绝不阻塞。真正的动作全部由主线程在 WidgetServiceLoop() 里执行。
 * =========================================================================*/

typedef enum {
    WCMD_NONE = 0,
    WCMD_MOTOR_TEST,
    WCMD_STOP
} E_WidgetCmd;

static pthread_mutex_t g_wLock   = PTHREAD_MUTEX_INITIALIZER;
static bool            g_wArmed  = false;          /* 武装开关; 每次动作后自动复位 */
static bool            g_wBusy   = false;          /* 主线程正在执行动作 */
static E_WidgetCmd     g_wPending = WCMD_NONE;     /* 待执行命令 */
static int32_t         g_wValues[WIDGET_COUNT] = {0};
static volatile bool   g_wStopReq = false;         /* 立即停止请求 */
static char            g_widgetDir[WIDGET_DIR_PATH_MAX] = {0};

/* ===========================================================================
 * 四、工具: 时钟与日志
 *
 * 两条与本节格式串直接相关的平台事实:
 *
 *   1. T_DjiReturnCode 在 aarch64 上是 unsigned long, 打印必须用 %08lX 并
 *      显式强转 (unsigned long)。用 %08X 在这个架构上是未定义行为。
 *
 *   2. stdout 经管道时是全缓冲的, 崩溃时缓冲区内容全部丢失 —— 而崩溃前的
 *      最后几行往往正是关键。run.sh 因此用 stdbuf -o0 -e0 启动; 手工运行
 *      也要加。--full 时机身 USB 已拔除, 看不到屏幕, 必须同时用 --log 落盘。
 * =========================================================================*/

/* 单调时钟。不用累加 sleep 次数 —— 那样会漂移。 */
static uint32_t NowMs(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t) (ts.tv_sec * 1000UL + ts.tv_nsec / 1000000UL);
}

/* 统一日志出口: 同时写 stdout 和文件。
 * vsnprintf + sizeof(buf), 从设计上不可能缓冲区溢出。
 * __attribute__((format)) 让 gcc 继续检查格式串。 */
static void LogLine(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

static void LogLine(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    printf("%s\n", buf);
    fflush(stdout);

    if (s_logFile != NULL) {
        fprintf(s_logFile, "%s\n", buf);
        fflush(s_logFile);
    }
}

#define LOGK(...) LogLine(__VA_ARGS__)

/* SDK 内部日志回调。用 dataLen 精确输出, 不依赖字符串结尾符。 */
static T_DjiReturnCode DjiUser_PrintConsole(const uint8_t *data, uint16_t dataLen)
{
    if (data == NULL || dataLen == 0) {
        return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
    }

    fwrite(data, 1, dataLen, stdout);
    fflush(stdout);

    if (s_logFile != NULL) {
        fwrite(data, 1, dataLen, s_logFile);
        fflush(s_logFile);
    }
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

/* ===========================================================================
 * 五、枚举翻译
 * =========================================================================*/

static const char *AuthorityName(uint8_t a)
{
    switch (a) {
        case DJI_FC_SUBSCRIPTION_CONTROL_AUTHORITY_RC:   return "RC";
        case DJI_FC_SUBSCRIPTION_CONTROL_AUTHORITY_MSDK: return "MSDK";
        case DJI_FC_SUBSCRIPTION_CONTROL_AUTHORITY_PSDK: return "PSDK";
        case DJI_FC_SUBSCRIPTION_CONTROL_AUTHORITY_DOCK: return "DOCK";
        default:                                         return "UNKNOWN";
    }
}

static const char *AuthChangeReasonName(uint8_t r)
{
    switch (r) {
        case 0:  return "UNKNOWN";
        case 1:  return "MSDK_REQUEST";
        case 2:  return "USER_REQUEST";
        case 3:  return "PSDK_REQUEST";
        case 4:  return "RC_LOST";
        case 5:  return "RC_NOT_P_MODE";   /* 遥控器不在 P 档, 最常见 */
        case 6:  return "RC_SWITCH";
        default: return "OTHER";
    }
}

static const char *FlightStatusName(uint8_t s)
{
    switch (s) {
        case DJI_FC_SUBSCRIPTION_FLIGHT_STATUS_STOPED:    return "STOPED";
        case DJI_FC_SUBSCRIPTION_FLIGHT_STATUS_ON_GROUND: return "ON_GROUND";
        case DJI_FC_SUBSCRIPTION_FLIGHT_STATUS_IN_AIR:    return "IN_AIR";
        default:                                          return "UNKNOWN";
    }
}

/* ===========================================================================
 * 六、信号处理
 * =========================================================================*/

/* 信号处理函数里只置标志, 绝不调用 SDK 接口 (异步信号安全) */
static void SignalHandler(int signum)
{
    (void) signum;
    s_sigAbort = 1;
}

static bool ShouldAbort(void)
{
    return (s_sigAbort != 0) || s_authorityLost;
}

/* ===========================================================================
 * 七、遥测回调
 *
 * 这些函数由 SDK 的接收线程调用, 每个 topic 一个。
 * 原则: 只做最小工作 —— 校验长度、加锁、拷贝、解锁。不在回调里打日志或做判断,
 *       回调阻塞会影响 SDK 的接收流水线。
 *
 * 下面用 (void) x; 抑制未使用参数, 而不是官方 sample 的 USER_UTIL_UNUSED ——
 * 那个宏定义在 module_sample 里, 本工程不编译该目录 (见 CMakeLists.txt)。
 * =========================================================================*/

/* 回调统一的前置校验: 指针非空且长度足够 */
#define CB_GUARD(type)                                              \
    if (data == NULL || dataSize < sizeof(type)) {                  \
        return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;                \
    }

/* 每次收到任意数据都刷新新鲜度时间戳。调用方需已持锁。 */
static void MarkUpdatedLocked(void)
{
    g_snap.lastUpdateMs = NowMs();
    g_snap.updateCount++;
}

static T_DjiReturnCode CbFlightStatus(const uint8_t *data, uint16_t dataSize,
                                      const T_DjiDataTimestamp *timestamp)
{
    (void) timestamp;
    CB_GUARD(T_DjiFcSubscriptionFlightStatus);

    pthread_mutex_lock(&g_snapLock);
    g_snap.flightStatus = *(const uint8_t *) data;
    g_snap.flightStatusValid = true;
    MarkUpdatedLocked();
    pthread_mutex_unlock(&g_snapLock);

    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

static T_DjiReturnCode CbDisplayMode(const uint8_t *data, uint16_t dataSize,
                                     const T_DjiDataTimestamp *timestamp)
{
    (void) timestamp;
    CB_GUARD(T_DjiFcSubscriptionDisplaymode);

    pthread_mutex_lock(&g_snapLock);
    g_snap.displayMode = *(const uint8_t *) data;
    g_snap.displayModeValid = true;
    MarkUpdatedLocked();
    pthread_mutex_unlock(&g_snapLock);

    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

static T_DjiReturnCode CbHeightFusion(const uint8_t *data, uint16_t dataSize,
                                      const T_DjiDataTimestamp *timestamp)
{
    T_DjiFcSubscriptionHeightFusion h;

    (void) timestamp;
    CB_GUARD(T_DjiFcSubscriptionHeightFusion);

    memcpy(&h, data, sizeof(h));

    pthread_mutex_lock(&g_snapLock);
    g_snap.heightFusion = (float) h;
    g_snap.heightValid = true;
    MarkUpdatedLocked();
    pthread_mutex_unlock(&g_snapLock);

    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

static T_DjiReturnCode CbControlDevice(const uint8_t *data, uint16_t dataSize,
                                       const T_DjiDataTimestamp *timestamp)
{
    T_DjiFcSubscriptionControlDevice cd;

    (void) timestamp;
    CB_GUARD(T_DjiFcSubscriptionControlDevice);

    memcpy(&cd, data, sizeof(cd));

    pthread_mutex_lock(&g_snapLock);
    g_snap.controlAuthority = cd.controlAuthority;
    g_snap.authChangeReason = cd.controlAuthorityChangeReason;
    g_snap.authValid = true;
    MarkUpdatedLocked();
    pthread_mutex_unlock(&g_snapLock);

    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

static T_DjiReturnCode CbPositionFused(const uint8_t *data, uint16_t dataSize,
                                       const T_DjiDataTimestamp *timestamp)
{
    T_DjiFcSubscriptionPositionFused pos;

    (void) timestamp;
    CB_GUARD(T_DjiFcSubscriptionPositionFused);

    memcpy(&pos, data, sizeof(pos));

    pthread_mutex_lock(&g_snapLock);
    g_snap.latRad     = pos.latitude;      /* 弧度, 用时需转度 */
    g_snap.lonRad     = pos.longitude;
    g_snap.altM       = pos.altitude;
    g_snap.satellites = pos.visibleSatelliteNumber;
    g_snap.positionValid = true;
    MarkUpdatedLocked();
    pthread_mutex_unlock(&g_snapLock);

    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

static T_DjiReturnCode CbGpsSignalLevel(const uint8_t *data, uint16_t dataSize,
                                        const T_DjiDataTimestamp *timestamp)
{
    (void) timestamp;
    CB_GUARD(T_DjiFcSubscriptionGpsSignalLevel);

    pthread_mutex_lock(&g_snapLock);
    g_snap.gpsLevel = *(const uint8_t *) data;
    g_snap.gpsLevelValid = true;
    MarkUpdatedLocked();
    pthread_mutex_unlock(&g_snapLock);

    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

static T_DjiReturnCode CbBattery(const uint8_t *data, uint16_t dataSize,
                                 const T_DjiDataTimestamp *timestamp)
{
    T_DjiFcSubscriptionSingleBatteryInfo b;

    (void) timestamp;
    CB_GUARD(T_DjiFcSubscriptionSingleBatteryInfo);

    memcpy(&b, data, sizeof(b));

    pthread_mutex_lock(&g_snapLock);
    g_snap.batteryPct = b.batteryCapacityPercent;
    g_snap.batteryValid = true;
    MarkUpdatedLocked();
    pthread_mutex_unlock(&g_snapLock);

    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

/* ===========================================================================
 * 八、快照读取 (主线程侧)
 *
 * 【为什么整个程序不出现 DjiFcSubscription_GetLatestValueOfTopic】
 *
 *   2026-07-29 实测: 在 M4D + 妙算 3 + PSDK 3.16.0 上, 从 main() 线程调用
 *   GetLatestValueOfTopic 会让进程段错误。表现:
 *     - 订阅本身全部返回成功
 *     - 订阅后空转 20 秒完全正常
 *     - 一旦开始读取, 几次之内必崩
 *     - gdb 下不稳定复现, 说明破坏的是内存/线程状态
 *
 *   已逐个排除: 接收缓冲区大小 (换 1KiB 中转仍崩)、字符串结尾符、
 *   时间戳参数传 NULL、以及"某个特定 topic 有问题"(移除 DISPLAYMODE 后
 *   崩溃点只是顺移)。同事 2026-07-27 日志里的 munmap_chunk 是同一根因。
 *
 *   M4D 的订阅传输层是 dji_data_subscription_dds_v3, 与老机型不同。
 *   官方 test_fc_subscription.c 的用法是: 高频数据用回调, 轮询只在
 *   osalHandler->TaskCreate 建的专用任务里做。本程序采用前者, 从根上
 *   不走那条路径。
 *
 *   任何重构如果重新引入这个接口, 都是阻塞问题, 不是风格分歧。
 * =========================================================================*/

/* 取一份一致副本。绝不在主线程调用任何 SDK 数据接口。 */
static void GetSnapshot(T_Snapshot *out)
{
    pthread_mutex_lock(&g_snapLock);
    memcpy(out, &g_snap, sizeof(T_Snapshot));
    pthread_mutex_unlock(&g_snapLock);
}

/* 数据是否还在流动。
 * 飞控停推数据时, 旧值仍然留在快照里 —— 闭环控制读到过期数据
 * 比读不到危险得多, 所以每次判定前都要检查新鲜度。 */
static bool IsDataFresh(const T_Snapshot *s)
{
    if (s->updateCount == 0) {
        return false;
    }
    return (NowMs() - s->lastUpdateMs) < DATA_FRESH_TIMEOUT_MS;
}

/* 起降判定所必需的字段是否都收到过 */
static bool HasEssentialData(const T_Snapshot *s)
{
    return s->flightStatusValid && s->heightValid && s->authValid;
}

static void PrintSnapshot(const char *tag, const T_Snapshot *s)
{
    LOGK("SNAPSHOT tag=%s status=%u(%s) mode=%u height=%.2f gps=%u sats=%u "
         "batt=%u auth=%u(%s) updates=%u age_ms=%u",
         tag,
         s->flightStatus, FlightStatusName(s->flightStatus),
         s->displayMode, s->heightFusion,
         s->gpsLevel, s->satellites, s->batteryPct,
         s->controlAuthority, AuthorityName(s->controlAuthority),
         s->updateCount, NowMs() - s->lastUpdateMs);
}

/* ===========================================================================
 * 九、平台环境注册
 * =========================================================================*/

static T_DjiReturnCode PrepareSystemEnvironment(void)
{
    T_DjiReturnCode ret;

    T_DjiOsalHandler osalHandler = {
        .TaskCreate         = Osal_TaskCreate,
        .TaskDestroy        = Osal_TaskDestroy,
        .TaskSleepMs        = Osal_TaskSleepMs,
        .MutexCreate        = Osal_MutexCreate,
        .MutexDestroy       = Osal_MutexDestroy,
        .MutexLock          = Osal_MutexLock,
        .MutexUnlock        = Osal_MutexUnlock,
        .SemaphoreCreate    = Osal_SemaphoreCreate,
        .SemaphoreDestroy   = Osal_SemaphoreDestroy,
        .SemaphoreWait      = Osal_SemaphoreWait,
        .SemaphoreTimedWait = Osal_SemaphoreTimedWait,
        .SemaphorePost      = Osal_SemaphorePost,
        .Malloc             = Osal_Malloc,
        .Free               = Osal_Free,
        .GetRandomNum       = Osal_GetRandomNum,
        .GetTimeMs          = Osal_GetTimeMs,
        .GetTimeUs          = Osal_GetTimeUs,
    };

    T_DjiLoggerConsole printConsole = {
        .func           = DjiUser_PrintConsole,
        .consoleLevel   = DJI_LOGGER_CONSOLE_LOG_LEVEL_INFO,
        .isSupportColor = true,
    };

    T_DjiHalUsbBulkHandler usbBulkHandler = {
        .UsbBulkInit          = HalUsbBulk_Init,
        .UsbBulkDeInit        = HalUsbBulk_DeInit,
        .UsbBulkWriteData     = HalUsbBulk_WriteData,
        .UsbBulkReadData      = HalUsbBulk_ReadData,
        .UsbBulkGetDeviceInfo = HalUsbBulk_GetDeviceInfo,
    };

    T_DjiFileSystemHandler fileSystemHandler = {
        .FileOpen  = Osal_FileOpen,
        .FileClose = Osal_FileClose,
        .FileWrite = Osal_FileWrite,
        .FileRead  = Osal_FileRead,
        .FileSync  = Osal_FileSync,
        .FileSeek  = Osal_FileSeek,
        .DirOpen   = Osal_DirOpen,
        .DirClose  = Osal_DirClose,
        .DirRead   = Osal_DirRead,
        .Mkdir     = Osal_Mkdir,
        .Unlink    = Osal_Unlink,
        .Rename    = Osal_Rename,
        .Stat      = Osal_Stat,
    };

    T_DjiSocketHandler socketHandler = {
        .Socket      = Osal_Socket,
        .Bind        = Osal_Bind,
        .Close       = Osal_Close,
        .UdpSendData = Osal_UdpSendData,
        .UdpRecvData = Osal_UdpRecvData,
        .TcpListen   = Osal_TcpListen,
        .TcpAccept   = Osal_TcpAccept,
        .TcpConnect  = Osal_TcpConnect,
        .TcpSendData = Osal_TcpSendData,
        .TcpRecvData = Osal_TcpRecvData,
    };

    ret = DjiPlatform_RegOsalHandler(&osalHandler);
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("INIT_FAIL step=reg_osal code=0x%08lX", (unsigned long) ret);
        return ret;
    }

    /* 只注册 stdout console, 刻意不调用官方的 DjiUser_LocalWriteFsInit。
     *
     * 原因: manifold3 sample 的 application/main.c 在第 561 行附近用
     * sprintf 往 systemCmd[64] 拼日志软链接命令, 实际需要 71 字节。
     * Linux + Release 构建下 glibc FORTIFY 会直接 abort, 而且发生在业务日志
     * 之前 —— 现象是"启动即退出, 没有任何输出", 极容易被误判成认证失败或
     * FlightController 初始化失败。本文件不进入那条路径。
     *
     * 本程序自己的文件日志走 LogLine(), 用 vsnprintf + sizeof(buf), 从设计上
     * 不可能溢出。 */
    ret = DjiLogger_AddConsole(&printConsole);
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("INIT_FAIL step=add_console code=0x%08lX", (unsigned long) ret);
        return ret;
    }

    ret = DjiPlatform_RegHalUsbBulkHandler(&usbBulkHandler);
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("INIT_FAIL step=reg_usb_bulk code=0x%08lX", (unsigned long) ret);
        return ret;
    }

    ret = DjiPlatform_RegSocketHandler(&socketHandler);
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("INIT_FAIL step=reg_socket code=0x%08lX", (unsigned long) ret);
        return ret;
    }

    ret = DjiPlatform_RegFileSystemHandler(&fileSystemHandler);
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("INIT_FAIL step=reg_filesystem code=0x%08lX", (unsigned long) ret);
        return ret;
    }

    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

/* 填写凭证。先清零再 memcpy, 不用 strncpy (源串等长时不写结尾 NUL)。 */
static T_DjiReturnCode FillInUserInfo(T_DjiUserInfo *userInfo)
{
    memset(userInfo, 0, sizeof(T_DjiUserInfo));

    if (strcmp(USER_APP_NAME, "your_app_name") == 0 ||
        strcmp(USER_APP_ID, "your_app_id") == 0 ||
        strcmp(USER_APP_KEY, "your_app_key") == 0 ||
        strcmp(USER_APP_LICENSE, "your_app_license") == 0 ||
        strcmp(USER_DEVELOPER_ACCOUNT, "your_developer_account") == 0) {
        LOGK("INIT_FAIL step=user_info reason=placeholder_not_filled");
        return DJI_ERROR_SYSTEM_MODULE_CODE_INVALID_PARAMETER;
    }

    if (strlen(USER_APP_NAME) >= sizeof(userInfo->appName) ||
        strlen(USER_APP_ID) > sizeof(userInfo->appId) ||
        strlen(USER_APP_KEY) > sizeof(userInfo->appKey) ||
        strlen(USER_APP_LICENSE) > sizeof(userInfo->appLicense) ||
        strlen(USER_DEVELOPER_ACCOUNT) >= sizeof(userInfo->developerAccount) ||
        strlen(USER_BAUD_RATE) > sizeof(userInfo->baudRate)) {
        LOGK("INIT_FAIL step=user_info reason=field_too_long");
        return DJI_ERROR_SYSTEM_MODULE_CODE_INVALID_PARAMETER;
    }

    memcpy(userInfo->appName,          USER_APP_NAME,          strlen(USER_APP_NAME));
    memcpy(userInfo->appId,            USER_APP_ID,            strlen(USER_APP_ID));
    memcpy(userInfo->appKey,           USER_APP_KEY,           strlen(USER_APP_KEY));
    memcpy(userInfo->appLicense,       USER_APP_LICENSE,       strlen(USER_APP_LICENSE));
    memcpy(userInfo->developerAccount, USER_DEVELOPER_ACCOUNT, strlen(USER_DEVELOPER_ACCOUNT));
    memcpy(userInfo->baudRate,         USER_BAUD_RATE,         strlen(USER_BAUD_RATE));

    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

/* ===========================================================================
 * 十、订阅
 * =========================================================================*/

/* 订阅一个 topic 并报告结果。required=false 的失败只告警不中止 ——
 * 机型之间的 topic 差异是常态, 例如 M4D 不支持 BATTERY_INFO。 */
static bool SubscribeOne(E_DjiFcSubscriptionTopic topic,
                         E_DjiDataSubscriptionTopicFreq freq,
                         DjiReceiveDataOfTopicCallback cb,
                         const char *name,
                         bool required)
{
    T_DjiReturnCode ret = DjiFcSubscription_SubscribeTopic(topic, freq, cb);

    if (ret == DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("TOPIC name=%-18s required=%d result=OK", name, required ? 1 : 0);
        return true;
    }

    LOGK("TOPIC name=%-18s required=%d result=FAIL code=0x%08lX",
         name, required ? 1 : 0, (unsigned long) ret);
    return false;
}

static int SubscribeTopics(void)
{
    T_DjiReturnCode ret;
    int requiredFail = 0;

    ret = DjiFcSubscription_Init();
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("SUBSCRIBE_INIT_FAIL code=0x%08lX", (unsigned long) ret);
        return -1;
    }
    s_subInited = true;

    /* --- 起降闭环的最低必需集 --- */
    if (!SubscribeOne(DJI_FC_SUBSCRIPTION_TOPIC_STATUS_FLIGHT,
                      DJI_DATA_SUBSCRIPTION_TOPIC_10_HZ,
                      CbFlightStatus, "STATUS_FLIGHT", true)) requiredFail++;

    if (!SubscribeOne(DJI_FC_SUBSCRIPTION_TOPIC_HEIGHT_FUSION,
                      DJI_DATA_SUBSCRIPTION_TOPIC_10_HZ,
                      CbHeightFusion, "HEIGHT_FUSION", true)) requiredFail++;

    if (!SubscribeOne(DJI_FC_SUBSCRIPTION_TOPIC_CONTROL_DEVICE,
                      DJI_DATA_SUBSCRIPTION_TOPIC_10_HZ,
                      CbControlDevice, "CONTROL_DEVICE", true)) requiredFail++;

    if (!SubscribeOne(DJI_FC_SUBSCRIPTION_TOPIC_POSITION_FUSED,
                      DJI_DATA_SUBSCRIPTION_TOPIC_5_HZ,
                      CbPositionFused, "POSITION_FUSED", true)) requiredFail++;

    if (!SubscribeOne(DJI_FC_SUBSCRIPTION_TOPIC_GPS_SIGNAL_LEVEL,
                      DJI_DATA_SUBSCRIPTION_TOPIC_1_HZ,
                      CbGpsSignalLevel, "GPS_SIGNAL_LEVEL", true)) requiredFail++;

    /* --- 可选: 失败不影响主流程 --- */
    s_displayModeSubscribed =
        SubscribeOne(DJI_FC_SUBSCRIPTION_TOPIC_STATUS_DISPLAYMODE,
                     DJI_DATA_SUBSCRIPTION_TOPIC_10_HZ,
                     CbDisplayMode, "STATUS_DISPLAYMODE", false);

    /* M4D 不支持 DJI_FC_SUBSCRIPTION_TOPIC_BATTERY_INFO, 订阅返回
     * 0x00000100 NOT_FOUND。改用单块电池 topic, 字段是 batteryCapacityPercent。
     * 不要把 BATTERY_INFO 列为 M4D 的硬依赖。 */
    s_batterySubscribed =
        SubscribeOne(DJI_FC_SUBSCRIPTION_TOPIC_BATTERY_SINGLE_INFO_INDEX1,
                     DJI_DATA_SUBSCRIPTION_TOPIC_1_HZ,
                     CbBattery, "BATTERY_SINGLE_1", false);

    LOGK("SUBSCRIBE_SUMMARY required_fail=%d displaymode=%d battery=%d",
         requiredFail, s_displayModeSubscribed ? 1 : 0, s_batterySubscribed ? 1 : 0);

    if (!s_batterySubscribed) {
        LOGK("WARN battery_unavailable action=真飞前必须人工从Pilot2确认电量");
    }

    return (requiredFail == 0) ? 0 : -1;
}

/* 等待回调送来首批数据。订阅成功不代表数据已经在流动。 */
static bool WaitForFirstData(void)
{
    uint32_t start = NowMs();

    LOGK("WAIT_FIRST_DATA timeout_ms=%d", FIRST_DATA_TIMEOUT_MS);

    while ((NowMs() - start) < FIRST_DATA_TIMEOUT_MS) {
        T_Snapshot s;

        if (ShouldAbort()) {
            return false;
        }

        GetSnapshot(&s);
        if (HasEssentialData(&s)) {
            LOGK("FIRST_DATA_OK updates=%u elapsed_ms=%u", s.updateCount, NowMs() - start);
            return true;
        }
        Osal_TaskSleepMs(POLL_INTERVAL_MS);
    }

    {
        T_Snapshot s;
        GetSnapshot(&s);
        LOGK("FIRST_DATA_TIMEOUT updates=%u flight=%d height=%d auth=%d",
             s.updateCount, s.flightStatusValid, s.heightValid, s.authValid);
    }
    return false;
}

/* ===========================================================================
 * 十一、前置检查
 * =========================================================================*/

static int PreflightCheck(bool fullFlight)
{
    int good = 0;

    LOGK("PREFLIGHT_START samples=%d require_pass=%d mode=%s",
         PREFLIGHT_SAMPLES, PREFLIGHT_PASS_MIN, fullFlight ? "full" : "dry_run");

    for (int i = 0; i < PREFLIGHT_SAMPLES; ++i) {
        T_Snapshot s;

        if (ShouldAbort()) {
            LOGK("PREFLIGHT_ABORT reason=signal_or_authority_lost");
            return -1;
        }

        GetSnapshot(&s);

        if (!IsDataFresh(&s)) {
            LOGK("PREFLIGHT_ABORT reason=telemetry_stale age_ms=%u", NowMs() - s.lastUpdateMs);
            return -1;
        }

        {
            bool onGround = (s.flightStatus == DJI_FC_SUBSCRIPTION_FLIGHT_STATUS_STOPED);
            bool gpsOk    = (s.gpsLevel >= s_gpsLevelMin);
            bool battOk   = s_batterySubscribed ? (s.batteryPct >= BATTERY_PCT_MIN) : true;

            LOGK("PREFLIGHT sample=%d/%d on_ground=%d gps_ok=%d batt_ok=%d "
                 "status=%u(%s) gps=%u sats=%u batt=%u height=%.2f",
                 i + 1, PREFLIGHT_SAMPLES, onGround, gpsOk, battOk,
                 s.flightStatus, FlightStatusName(s.flightStatus),
                 s.gpsLevel, s.satellites, s.batteryPct, s.heightFusion);

            /* dry-run 只要求在地面; 真飞额外要求 GPS 和电量达标 */
            if (fullFlight ? (onGround && gpsOk && battOk) : onGround) {
                good++;
            }

            /* 安全门槛必须【每一次采样】都通过, 不接受多数表决。
             *
             * 原因: "5次中3次GPS达标"不等于"GPS达标", 它等于"GPS时好时坏",
             *       而定位不稳定恰恰是最该拒绝起飞的状态。
             *       风机塔筒附近多径干扰会让 gps_level 在 3/5 之间跳变,
             *       多数表决会在定位质量最差的时刻放行。
             * 多数表决只适用于抵抗单帧读数异常, 不适用于安全判定。 */
            if (fullFlight && !(onGround && gpsOk && battOk)) {
                LOGK("PREFLIGHT_HARD_FAIL sample=%d on_ground=%d gps_ok=%d batt_ok=%d "
                     "reason=safety_gate_requires_all_samples_pass",
                     i + 1, onGround, gpsOk, battOk);
                return -1;
            }
        }

        Osal_TaskSleepMs(PREFLIGHT_INTERVAL_MS);
    }

    LOGK("PREFLIGHT_RESULT good=%d/%d threshold=%d",
         good, PREFLIGHT_SAMPLES, PREFLIGHT_PASS_MIN);

    return (good >= PREFLIGHT_PASS_MIN) ? 0 : -1;
}

/* ===========================================================================
 * 十二、起降完成判定
 *
 * 核心原则: API 返回 SUCCESS 只代表【指令被接受】, 不代表【动作已完成】。
 * 判定逻辑对齐官方 test_flight_control.c 的
 * MotorStartedCheck / TakeOffInAirCheck / LandFinishedCheck。
 * =========================================================================*/

static bool WaitMotorStarted(void)
{
    uint32_t start = NowMs();

    LOGK("WAIT_MOTOR_START timeout_ms=%d", MOTOR_START_TIMEOUT_MS);

    while ((NowMs() - start) < MOTOR_START_TIMEOUT_MS) {
        T_Snapshot s;

        if (ShouldAbort()) {
            LOGK("MOTOR_START_ABORT reason=signal_or_authority_lost");
            return false;
        }

        GetSnapshot(&s);
        if (!IsDataFresh(&s)) {
            LOGK("MOTOR_START_ABORT reason=telemetry_stale");
            return false;
        }

        /* 电机转起来后状态从 STOPED 变为 ON_GROUND 或直接 IN_AIR */
        if (s.flightStatus == DJI_FC_SUBSCRIPTION_FLIGHT_STATUS_ON_GROUND ||
            s.flightStatus == DJI_FC_SUBSCRIPTION_FLIGHT_STATUS_IN_AIR) {
            LOGK("MOTOR_STARTED status=%u(%s) elapsed_ms=%u",
                 s.flightStatus, FlightStatusName(s.flightStatus), NowMs() - start);
            return true;
        }

        Osal_TaskSleepMs(POLL_INTERVAL_MS);
    }

    LOGK("MOTOR_START_TIMEOUT elapsed_ms=%u", NowMs() - start);
    return false;
}

static bool WaitInAir(void)
{
    uint32_t start = NowMs();

    LOGK("WAIT_IN_AIR timeout_ms=%d height_min=%.2f",
         TAKEOFF_INAIR_TIMEOUT_MS, TAKEOFF_HEIGHT_MIN_M);

    while ((NowMs() - start) < TAKEOFF_INAIR_TIMEOUT_MS) {
        T_Snapshot s;

        if (ShouldAbort()) {
            LOGK("IN_AIR_ABORT reason=signal_or_authority_lost");
            return false;
        }

        GetSnapshot(&s);
        if (!IsDataFresh(&s)) {
            LOGK("IN_AIR_ABORT reason=telemetry_stale");
            return false;
        }

        /* 以 flightStatus 为主, 高度为辅 (HEIGHT_FUSION 无有效性标志) */
        if (s.flightStatus == DJI_FC_SUBSCRIPTION_FLIGHT_STATUS_IN_AIR &&
            s.heightFusion > TAKEOFF_HEIGHT_MIN_M) {
            LOGK("IN_AIR_CONFIRMED height=%.2f mode=%u elapsed_ms=%u",
                 s.heightFusion, s.displayMode, NowMs() - start);
            return true;
        }

        Osal_TaskSleepMs(POLL_INTERVAL_MS);
    }

    LOGK("IN_AIR_TIMEOUT elapsed_ms=%u", NowMs() - start);
    return false;
}

static bool WaitLandFinished(void)
{
    uint32_t start = NowMs();
    uint32_t lastPrint = 0;
    bool confirmSent = false;

    LOGK("WAIT_LAND_FINISH timeout_ms=%d", LAND_FINISH_TIMEOUT_MS);

    while ((NowMs() - start) < LAND_FINISH_TIMEOUT_MS) {
        T_Snapshot s;
        uint32_t elapsed = NowMs() - start;

        /* 刻意不检查 ShouldAbort: 飞机正在下降时中断程序,
         * 比让它把降落做完更危险。 */
        GetSnapshot(&s);

        /* 以 flightStatus 回到 STOPED (电机已停) 为准。
         * 不用高度阈值 —— M4D 的确认降落高度存在 0.5m/0.7m 两组说法, 尚无定论。 */
        if (s.flightStatus == DJI_FC_SUBSCRIPTION_FLIGHT_STATUS_STOPED) {
            LOGK("LAND_FINISHED height=%.2f mode=%u elapsed_ms=%u",
                 s.heightFusion, s.displayMode, elapsed);
            return true;
        }

        /* M4D 降到约 0.50 m 时飞控停止下降, 请求"确认降落"(遥控器上有语音和
         * 弹窗提示)。不确认就一直悬停在该高度直到本函数超时 —— 官方文档没有
         * 说明这个行为, 也没给出对应的 displayMode 值。
         * 实测该等待状态的 displayMode = 12 (下面的字面量就是它)。
         * 这个机制是为了防止水面、高草等场景误判触地, 所以不能用
         * StartForceLanding 绕过, 只能确认。
         * 只发一次, 避免重复触发。 */
        if (!confirmSent && s.displayMode == 12) {
            T_DjiReturnCode cr = DjiFlightController_StartConfirmLanding();
            LOGK("CONFIRM_LANDING code=0x%08lX height=%.2f", (unsigned long) cr, s.heightFusion);
            confirmSent = true;
        }

        if (elapsed - lastPrint >= SNAPSHOT_PRINT_INTERVAL_MS) {
            PrintSnapshot("landing", &s);
            lastPrint = elapsed;
        }

        Osal_TaskSleepMs(POLL_INTERVAL_MS);
    }

    LOGK("LAND_FINISH_TIMEOUT elapsed_ms=%u", NowMs() - start);
    return false;
}

/* ===========================================================================
 * 十三、控制权丢失回调
 * =========================================================================*/

/* 遥控器接管 / 低电量 / 越界等导致控制权变化时由飞控回调。
 * 只置标志让主流程停手, 不做任何自动抢回 —— 人工接管的意图必须被尊重。 */
static T_DjiReturnCode JoystickAuthorityEventCb(
    T_DjiFlightControllerJoystickCtrlAuthorityEventInfo eventData)
{
    if (eventData.curJoystickCtrlAuthority != DJI_FC_SUBSCRIPTION_CONTROL_AUTHORITY_PSDK) { s_authorityLost = true; }
    LOGK("AUTHORITY_EVENT authority=%d(%s) reason=%d(%s)",
         (int) eventData.curJoystickCtrlAuthority,
         AuthorityName((uint8_t) eventData.curJoystickCtrlAuthority),
         (int) eventData.joystickCtrlAuthoritySwitchEvent,
         AuthChangeReasonName((uint8_t) eventData.joystickCtrlAuthoritySwitchEvent));
    LOGK("AUTHORITY_LOST=%d action=%s", s_authorityLost ? 1 : 0, s_authorityLost ? "abort_mission_no_auto_regain" : "none_authority_is_ours");
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

/* ===========================================================================
 * 十四、清理
 * =========================================================================*/

/* 释放控制权。
 *
 * 实测教训 (2026-08-04): 控制权被 RC 以 RC_LOST 收回后, 仍然去调释放会返回
 * 0x1C00000008 "drone has no joystick authority", 而旧代码不区分错误码,
 * 盲目 sleep 2 秒重试一次, 既无意义又把"控制权早已不在我们手上"这件事
 * 埋在了两条同样的报错里。
 *
 * 现在先用 CONTROL_DEVICE 遥测独立判断是否真的还持有, 再决定要不要调用;
 * 只有"降落中"这一种错误才值得重试。 */
static void ReleaseAuthorityIfHeld(const char *tag)
{
    T_DjiReturnCode r;
    T_Snapshot s;

    if (!s_fcInited || !s_authorityHeld) { return; }

    GetSnapshot(&s);
    if (s.authValid &&
        s.controlAuthority != DJI_FC_SUBSCRIPTION_CONTROL_AUTHORITY_PSDK) {
        LOGK("RELEASE_AUTHORITY_SKIP reason=authority_already_lost holder=%u(%s) tag=%s",
             s.controlAuthority, AuthorityName(s.controlAuthority), tag);
        s_authorityHeld = false;
        return;
    }

    r = DjiFlightController_ReleaseJoystickCtrlAuthority();
    if (r == (T_DjiReturnCode) ERR_RELEASE_WHEN_LANDING) {
        LOGK("RELEASE_AUTHORITY_RETRY first_code=0x%08lX reason=landing tag=%s",
             (unsigned long) r, tag);
        Osal_TaskSleepMs(2000);
        r = DjiFlightController_ReleaseJoystickCtrlAuthority();
    } else if (r == (T_DjiReturnCode) ERR_RELEASE_WITHOUT_AUTH) {
        LOGK("RELEASE_AUTHORITY_NO_RETRY code=0x%08lX reason=already_no_authority tag=%s",
             (unsigned long) r, tag);
    }

    LOGK("RELEASE_AUTHORITY code=0x%08lX tag=%s", (unsigned long) r, tag);
    s_authorityHeld = false;
}

/* inAir=true 表示电机可能仍在转, 需要先急停。
 * 顺序绝对不可颠倒: 先让飞机停住, 再交还控制权。
 * 反过来会出现"没人管但还带着惯性"的瞬间。 */
static void SafeCleanup(bool inAir)
{
    T_DjiReturnCode r;

    LOGK("CLEANUP_START in_air=%d authority_held=%d",
         inAir ? 1 : 0, s_authorityHeld ? 1 : 0);

    if (s_fcInited && s_authorityHeld && inAir) {
        r = DjiFlightController_ExecuteEmergencyBrakeAction();
        LOGK("EMERGENCY_BRAKE code=0x%08lX", (unsigned long) r);
        Osal_TaskSleepMs(500);
    }

    ReleaseAuthorityIfHeld("cleanup");

    if (s_fcInited) {
        DjiFlightController_DeInit();
        s_fcInited = false;
        LOGK("FLIGHT_CONTROLLER_DEINIT=OK");
    }

    if (s_subInited) {
        DjiFcSubscription_DeInit();
        s_subInited = false;
        LOGK("SUBSCRIPTION_DEINIT=OK");
    }

    if (s_coreInited) {
        DjiCore_DeInit();
        s_coreInited = false;
        LOGK("CORE_DEINIT=OK");
    }

    LOGK("CLEANUP_DONE");
}

/* ===========================================================================
 * 十四之二、卸桨电机台架测试 (命令行与 Widget 共用)
 * =========================================================================*/

/* 前置要求: 调用前已持有并验证控制权; 全部桨叶已卸除。
 * 返回 0 仅当电机确实转起来 (flightStatus 到过 ON_GROUND) 并被正常关闭。
 *
 * 旧实现的缺陷 (2026-08-04 实测): TurnOnMotors 返回 0x00000000 之后, 控制权
 * 立刻被 RC_LOST 收回, 电机实际没转 (flightStatus 全程停在 0), TurnOffMotors
 * 返回 0x1D00000002 "now motor is off", 但旧代码照样打印 RESULT=DONE 并 exit 0。
 * DPK 以 systemd service 运行且带 Restart=on-failure, 这种假成功会让重启保护
 * 和任何上层监督失效, 所以结论必须由遥测证据决定, 不能只看返回码。 */
static int RunMotorBenchTest(uint32_t runMs, const char *tag)
{
    T_DjiReturnCode ret;
    T_Snapshot s;
    uint32_t start, elapsed, lastPrint = 0;
    bool onGroundSeen = false;
    bool aborted = false;
    bool operatorStopped = false;   /* 操作员主动停止, 与故障区分开 */
    int rc = 0;

    LOGK("MOTOR_TEST_START warn=确认桨叶已全部卸除 tag=%s run_ms=%u", tag, runMs);

    GetSnapshot(&s);
    if (!IsDataFresh(&s)) {
        LOGK("MOTOR_TEST_REFUSE reason=telemetry_stale");
        LOGK("RESULT=FAIL mode=%s", tag);
        return 1;
    }
    if (!s.flightStatusValid) {
        LOGK("MOTOR_TEST_REFUSE reason=flight_status_invalid");
        LOGK("RESULT=FAIL mode=%s", tag);
        return 1;
    }
    if (s.flightStatus != DJI_FC_SUBSCRIPTION_FLIGHT_STATUS_STOPED) {
        LOGK("MOTOR_TEST_REFUSE reason=not_on_ground_stopped status=%u(%s)",
             s.flightStatus, FlightStatusName(s.flightStatus));
        LOGK("RESULT=FAIL mode=%s", tag);
        return 1;
    }

    /* 室内无 GPS 时飞控处于姿态(ATTI)模式, 需显式允许 PSDK 在该模式下控制 */
    ret = DjiFlightController_SetControlInAttitudeModeEnabled(true);
    LOGK("SET_ATTI_MODE_CONTROL code=0x%08lX", (unsigned long) ret);

    /* 官方注释: Turn on motors when the aircraft is on the ground
     *
     * 这里返回 0x1D000000C8 时不要重试: 那是 arrest-flying 全局锁, 由机身 USB
     * 连着电脑触发 (Pilot 2 同步报 0x16200101 "已连接USB")。PSDK 和遥控器同时
     * 被拦, 说明是整机锁而不是控制权问题。
     * 解除条件是【拔掉机身 USB 并重启飞行器】—— 只拔线不重启无效, 2026-07-29
     * 三次对照实验确认 (19:16 连接失败 / 19:19 拔线重启成功 / 19:22 插回失败)。
     * Assistant 2 模拟器是显式例外, 但仍必须卸桨。 */
    ret = DjiFlightController_TurnOnMotors();
    LOGK("TURN_ON_MOTORS code=0x%08lX", (unsigned long) ret);
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("RESULT=FAIL mode=%s reason=turn_on_motors_rejected", tag);
        return 1;
    }

    start = NowMs();
    for (;;) {
        elapsed = NowMs() - start;
        if (elapsed >= runMs) { break; }

        Osal_TaskSleepMs(POLL_INTERVAL_MS);
        GetSnapshot(&s);

        if (s.flightStatusValid &&
            s.flightStatus == DJI_FC_SUBSCRIPTION_FLIGHT_STATUS_ON_GROUND) {
            onGroundSeen = true;
        }

        if (lastPrint == 0 || (elapsed - lastPrint) >= SNAPSHOT_PRINT_INTERVAL_MS) {
            PrintSnapshot("motor_test", &s);
            lastPrint = elapsed;
        }

        if (s_authorityLost) {
            LOGK("MOTOR_TEST_ABORT reason=authority_lost");
            aborted = true; break;
        }
        if (s_sigAbort != 0) {
            LOGK("MOTOR_TEST_ABORT reason=signal");
            aborted = true; break;
        }
        if (g_wStopReq) {
            LOGK("MOTOR_TEST_ABORT reason=operator_stop_button");
            aborted = true; operatorStopped = true; break;
        }
        if (!IsDataFresh(&s)) {
            LOGK("MOTOR_TEST_ABORT reason=telemetry_stale");
            aborted = true; break;
        }
        if (s.flightStatusValid &&
            s.flightStatus == DJI_FC_SUBSCRIPTION_FLIGHT_STATUS_IN_AIR) {
            LOGK("MOTOR_TEST_ABORT reason=unexpected_in_air");
            aborted = true; break;
        }
    }

    /* 无论中途是否异常, 都必须尝试关电机 */
    ret = DjiFlightController_TurnOffMotors();
    LOGK("TURN_OFF_MOTORS code=0x%08lX", (unsigned long) ret);

    Osal_TaskSleepMs(500);
    GetSnapshot(&s);
    PrintSnapshot("motor_test_end", &s);

    if (onGroundSeen) {
        LOGK("MOTOR_TEST_VERIFY=PASS evidence=flight_status_reached_on_ground");
    } else {
        LOGK("MOTOR_TEST_VERIFY=FAIL reason=flight_status_never_reached_on_ground "
             "hint=确认遥控器已开机并与飞行器对频");
        rc = 1;
    }

    if (aborted) { rc = 1; }

    if (s.flightStatusValid &&
        s.flightStatus != DJI_FC_SUBSCRIPTION_FLIGHT_STATUS_STOPED) {
        LOGK("MOTOR_TEST_VERIFY=FAIL reason=motors_not_confirmed_stopped status=%u(%s)",
             s.flightStatus, FlightStatusName(s.flightStatus));
        rc = 1;
    }

    /* 操作员主动按停止不是故障, 必须与真正的失败区分, 否则日志会误导复盘。
     * 三者都用非零返回码, 因为本次测试确实没有跑完整个时长。 */
    if (rc == 0) {
        LOGK("RESULT=PASS mode=%s", tag);
    } else if (operatorStopped) {
        LOGK("RESULT=ABORTED mode=%s reason=operator_stop_button "
             "motors_reached_on_ground=%d", tag, onGroundSeen ? 1 : 0);
    } else {
        LOGK("RESULT=FAIL mode=%s", tag);
    }
    return rc;
}

/* ===========================================================================
 * 十四之三、Widget: Pilot 界面按钮
 *
 * 这是 DPK 形态唯一可行的操作员入口 —— systemd 生成的 ExecStart 不带任何参数,
 * 命令行开关在 Pilot 启动的场景下永远不会被传进来。
 *
 * 安全设计:
 *   - 回调只在锁内改标志, 不调用任何 SDK, 不阻塞; 动作全部在主线程执行。
 *   - 必须先拨"武装"开关, 再按"电机测试"; 单独按按钮不生效。
 *   - 每次动作结束后自动解除武装, 因此一次武装只能换来一次动作, 不可复用。
 *   - 空闲时不申请控制权; 只在动作期间取权, 结束立刻归还。
 *   - 服务模式下崩溃被 systemd 重启后, 武装状态为关, 不会自动重复动作。
 * =========================================================================*/

static const char *WidgetCmdName(E_WidgetCmd c)
{
    switch (c) {
        case WCMD_MOTOR_TEST: return "motor_test";
        case WCMD_STOP:       return "stop";
        default:              return "none";
    }
}

/* Pilot 下发控件值。必须快速返回, 严禁在此调用 SDK 或睡眠。 */
static T_DjiReturnCode WidgetSetValueCb(E_DjiWidgetType widgetType, uint32_t index,
                                        int32_t value, void *userData)
{
    bool accepted = false;
    const char *reject = NULL;

    (void) widgetType;
    (void) userData;

    if (index >= WIDGET_COUNT) { return DJI_ERROR_SYSTEM_MODULE_CODE_INVALID_PARAMETER; }

    pthread_mutex_lock(&g_wLock);
    g_wValues[index] = value;

    switch (index) {
        case WIDGET_IDX_ARM:
            g_wArmed = (value == DJI_WIDGET_SWITCH_STATE_ON);
            accepted = true;
            break;

        case WIDGET_IDX_MOTOR_TEST:
            if (value != DJI_WIDGET_BUTTON_STATE_PRESS_DOWN) { break; }
            if (!g_wArmed)                 { reject = "not_armed"; }
            else if (g_wBusy)              { reject = "busy"; }
            else if (g_wPending != WCMD_NONE) { reject = "command_already_queued"; }
            else { g_wPending = WCMD_MOTOR_TEST; accepted = true; }
            break;

        case WIDGET_IDX_STOP:
            if (value != DJI_WIDGET_BUTTON_STATE_PRESS_DOWN) { break; }
            g_wStopReq = true;
            g_wArmed = false;
            g_wValues[WIDGET_IDX_ARM] = DJI_WIDGET_SWITCH_STATE_OFF;
            accepted = true;
            break;

        default:
            break;
    }
    pthread_mutex_unlock(&g_wLock);

    /* 日志放在锁外, 避免持锁做文件 IO */
    if (reject != NULL) {
        LOGK("WIDGET_REJECT index=%u value=%d reason=%s", index, (int) value, reject);
    } else if (accepted) {
        LOGK("WIDGET_SET index=%u value=%d", index, (int) value);
    }
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

static T_DjiReturnCode WidgetGetValueCb(E_DjiWidgetType widgetType, uint32_t index,
                                        int32_t *value, void *userData)
{
    (void) widgetType;
    (void) userData;

    if (value == NULL || index >= WIDGET_COUNT) {
        return DJI_ERROR_SYSTEM_MODULE_CODE_INVALID_PARAMETER;
    }

    pthread_mutex_lock(&g_wLock);
    *value = g_wValues[index];
    pthread_mutex_unlock(&g_wLock);
    return DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS;
}

static const T_DjiWidgetHandlerListItem s_widgetHandlerList[] = {
    {WIDGET_IDX_ARM,         DJI_WIDGET_TYPE_SWITCH, WidgetSetValueCb, WidgetGetValueCb, NULL},
    {WIDGET_IDX_MOTOR_TEST,  DJI_WIDGET_TYPE_BUTTON, WidgetSetValueCb, WidgetGetValueCb, NULL},
    {WIDGET_IDX_STOP,        DJI_WIDGET_TYPE_BUTTON, WidgetSetValueCb, WidgetGetValueCb, NULL},
};

/* 在部署目录中定位附属文件, 两种形态的相对层级不同:
 *   DPK  : /open_app/<app>/bin/<exe>           -> ../<name>
 *   源码 : .../m5_takeoff_land/build/bin/<exe>  -> ../../<name> */
static bool ResolveAppFile(const char *name, char *out, size_t outLen)
{
    char exePath[WIDGET_DIR_PATH_MAX];
    char cand[WIDGET_PATH_COMPOSE_MAX];
    const char *up[] = {"..", "../.."};
    ssize_t n;
    char *slash;
    int i;

    n = readlink("/proc/self/exe", exePath, sizeof(exePath) - 1);
    if (n <= 0) { return false; }
    exePath[n] = '\0';

    slash = strrchr(exePath, '/');
    if (slash == NULL) { return false; }
    *slash = '\0';

    for (i = 0; i < (int) (sizeof(up) / sizeof(up[0])); ++i) {
        snprintf(cand, sizeof(cand), "%s/%s/%s", exePath, up[i], name);
        if (access(cand, R_OK) == 0) {
            snprintf(out, outLen, "%s", cand);
            return true;
        }
    }
    return false;
}

/* Widget 形态下的 RID 坐标来源。
 *
 * DPK 由 systemd 无参数启动, 拿不到 --lat/--lon; 而室内没有 GNSS 定位,
 * DjiFlightController_Init() 又要求先提供 RID, 否则连飞控都初始化不了。
 * 因此在部署目录提供一个坐标文件, 只在 Widget 模式且命令行未给坐标时读取。
 *
 * 该文件含现场坐标, 不得提交进仓库。格式(每行一项):
 *   lat=31.2304
 *   lon=121.4737
 *   alt=10  */
static bool LoadRidConfig(T_Options *opt)
{
    char path[WIDGET_PATH_COMPOSE_MAX];
    char line[128];
    FILE *fp;
    double lat = 0.0, lon = 0.0;
    bool hasLat = false, hasLon = false;
    const char *env = getenv("M5_RID_CONF");

    if (env != NULL && env[0] != '\0') {
        snprintf(path, sizeof(path), "%s", env);
        if (access(path, R_OK) != 0) {
            LOGK("RID_CONF_OPEN_FAIL source=env path=%s", path);
            return false;
        }
    } else if (!ResolveAppFile("rid.conf", path, sizeof(path))) {
        LOGK("RID_CONF_ABSENT hint=室内Widget模式需在部署目录放rid.conf或改用--lat/--lon");
        return false;
    }

    fp = fopen(path, "r");
    if (fp == NULL) {
        LOGK("RID_CONF_OPEN_FAIL path=%s", path);
        return false;
    }

    while (fgets(line, sizeof(line), fp) != NULL) {
        if (line[0] == '#') { continue; }
        if (sscanf(line, " lat = %lf", &lat) == 1) { hasLat = true; continue; }
        if (sscanf(line, " lon = %lf", &lon) == 1) { hasLon = true; continue; }
        if (sscanf(line, " alt = %d", &opt->ridAltM) == 1) { continue; }
    }
    fclose(fp);

    if (!hasLat || !hasLon) {
        LOGK("RID_CONF_INCOMPLETE path=%s has_lat=%d has_lon=%d", path, hasLat, hasLon);
        return false;
    }
    if (lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
        LOGK("RID_CONF_OUT_OF_RANGE lat=%.6f lon=%.6f", lat, lon);
        return false;
    }

    opt->ridLatDeg   = lat;
    opt->ridLonDeg   = lon;
    opt->hasManualRid = true;
    LOGK("RID_CONF_LOADED path=%s lat_deg=%.7f lon_deg=%.7f alt_m=%d",
         path, lat, lon, opt->ridAltM);
    return true;
}

/* 定位 widget 资源目录。
 * 两种部署形态的相对位置不同, 因此按候选顺序探测, 不做隐式猜测:
 *   DPK  : /open_app/<app>/bin/<exe>        -> ../widget_file
 *   源码 : .../m5_takeoff_land/build/bin/<exe> -> ../../widget_file
 * 也允许用环境变量 M5_WIDGET_DIR 显式覆盖。 */
static bool ResolveWidgetDir(void)
{
    char exePath[WIDGET_DIR_PATH_MAX];
    char cand[WIDGET_PATH_COMPOSE_MAX];
    const char *env;
    ssize_t n;
    char *slash;
    int i;
    const char *suffix[] = {"/../widget_file", "/../../widget_file"};

    env = getenv("M5_WIDGET_DIR");
    if (env != NULL && env[0] != '\0') {
        snprintf(g_widgetDir, sizeof(g_widgetDir), "%s", env);
        LOGK("WIDGET_DIR source=env path=%s", g_widgetDir);
        return true;
    }

    n = readlink("/proc/self/exe", exePath, sizeof(exePath) - 1);
    if (n <= 0) {
        LOGK("WIDGET_DIR_FAIL reason=readlink_proc_self_exe_failed");
        return false;
    }
    exePath[n] = '\0';

    slash = strrchr(exePath, '/');
    if (slash == NULL) {
        LOGK("WIDGET_DIR_FAIL reason=exe_path_has_no_slash");
        return false;
    }
    *slash = '\0';   /* 现在 exePath 是可执行文件所在目录 */

    for (i = 0; i < (int) (sizeof(suffix) / sizeof(suffix[0])); ++i) {
        char dirCand[WIDGET_DIR_PATH_MAX];

        if (snprintf(dirCand, sizeof(dirCand), "%s%s", exePath, suffix[i])
            >= (int) sizeof(dirCand)) {
            continue;   /* 路径过长, 换下一个候选 */
        }
        snprintf(cand, sizeof(cand), "%s/cn_big_screen/widget_config.json", dirCand);
        if (access(cand, R_OK) == 0) {
            snprintf(g_widgetDir, sizeof(g_widgetDir), "%s", dirCand);
            LOGK("WIDGET_DIR source=exe_relative path=%s", g_widgetDir);
            return true;
        }
    }

    LOGK("WIDGET_DIR_FAIL reason=widget_config_not_found exe_dir=%s", exePath);
    g_widgetDir[0] = '\0';
    return false;
}

/* 必须在 DjiCore_ApplicationStart() 之前调用 (与官方 sample 顺序一致)。 */
static int WidgetStartService(void)
{
    T_DjiReturnCode ret;
    char path[WIDGET_PATH_COMPOSE_MAX];

    if (!ResolveWidgetDir()) { return -1; }

    ret = DjiWidget_Init();
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("WIDGET_INIT_FAIL code=0x%08lX", (unsigned long) ret);
        return -1;
    }

    /* Pilot 实测上报 language=Chinese screen=Big Screen, 中文目录作为默认 */
    snprintf(path, sizeof(path), "%s/cn_big_screen", g_widgetDir);
    ret = DjiWidget_RegDefaultUiConfigByDirPath(path);
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("WIDGET_REG_DEFAULT_UI_FAIL code=0x%08lX path=%s", (unsigned long) ret, path);
        return -1;
    }

    ret = DjiWidget_RegUiConfigByDirPath(DJI_MOBILE_APP_LANGUAGE_CHINESE,
                                         DJI_MOBILE_APP_SCREEN_TYPE_BIG_SCREEN, path);
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("WIDGET_REG_UI_CN_FAIL code=0x%08lX", (unsigned long) ret);
        return -1;
    }

    snprintf(path, sizeof(path), "%s/en_big_screen", g_widgetDir);
    ret = DjiWidget_RegUiConfigByDirPath(DJI_MOBILE_APP_LANGUAGE_ENGLISH,
                                         DJI_MOBILE_APP_SCREEN_TYPE_BIG_SCREEN, path);
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("WIDGET_REG_UI_EN_FAIL code=0x%08lX", (unsigned long) ret);
        return -1;
    }

    ret = DjiWidget_RegHandlerList(s_widgetHandlerList,
                                   sizeof(s_widgetHandlerList) / sizeof(s_widgetHandlerList[0]));
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("WIDGET_REG_HANDLER_FAIL code=0x%08lX", (unsigned long) ret);
        return -1;
    }

    LOGK("WIDGET_SERVICE_READY controls=arm_switch,motor_test_button,stop_button");
    return 0;
}

/* 取权 -> 独立验证 -> 电机测试 -> 归还控制权。 */
static int WidgetRunMotorTest(void)
{
    T_DjiReturnCode ret;
    T_Snapshot s;
    int rc;

    /* 上一次动作可能留下丢权标志, 这里显式复位, 否则会立刻自我中止 */
    s_authorityLost = false;
    g_wStopReq = false;

    ret = DjiFlightController_ObtainJoystickCtrlAuthority();
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("OBTAIN_AUTHORITY_FAIL code=0x%08lX hint=遥控器需打N档P模式", (unsigned long) ret);
        return 1;
    }
    s_authorityHeld = true;
    LOGK("WIDGET_AUTHORITY_OBTAIN_CMD_OK");

    Osal_TaskSleepMs(WIDGET_AUTH_VERIFY_WAIT_MS);
    GetSnapshot(&s);
    PrintSnapshot("widget_after_obtain", &s);

    if (s.controlAuthority != DJI_FC_SUBSCRIPTION_CONTROL_AUTHORITY_PSDK) {
        LOGK("AUTHORITY_VERIFY=FAIL holder=%u(%s) action=abort",
             s.controlAuthority, AuthorityName(s.controlAuthority));
        ReleaseAuthorityIfHeld("widget_verify_fail");
        return 1;
    }
    LOGK("AUTHORITY_VERIFY=PASS holder=PSDK");

    rc = RunMotorBenchTest(WIDGET_MOTOR_RUN_MS, "widget_motor_test");

    ReleaseAuthorityIfHeld("widget_done");
    return rc;
}

/* Widget 服务主循环。空闲时不做任何飞控动作, 只等操作员下发命令。 */
static int WidgetServiceLoop(void)
{
    uint32_t lastIdleLog = 0;
    int lastRc = 0;

    LOGK("WIDGET_LOOP_START hint=在Pilot界面先拨武装开关再按电机测试");

    while (s_sigAbort == 0) {
        E_WidgetCmd cmd = WCMD_NONE;

        pthread_mutex_lock(&g_wLock);
        if (g_wPending != WCMD_NONE && !g_wBusy) {
            cmd = g_wPending;
            g_wPending = WCMD_NONE;
            g_wBusy = true;
        }
        pthread_mutex_unlock(&g_wLock);

        if (cmd == WCMD_MOTOR_TEST) {
            LOGK("WIDGET_CMD_EXEC cmd=%s", WidgetCmdName(cmd));
            lastRc = WidgetRunMotorTest();
            LOGK("WIDGET_CMD_DONE cmd=%s rc=%d", WidgetCmdName(cmd), lastRc);

            /* 一次武装只换一次动作: 动作结束立即解除武装 */
            pthread_mutex_lock(&g_wLock);
            g_wBusy = false;
            g_wArmed = false;
            g_wValues[WIDGET_IDX_ARM] = DJI_WIDGET_SWITCH_STATE_OFF;
            g_wValues[WIDGET_IDX_MOTOR_TEST] = DJI_WIDGET_BUTTON_STATE_RELEASE_UP;
            pthread_mutex_unlock(&g_wLock);
            LOGK("WIDGET_DISARMED reason=action_finished");
            g_wStopReq = false;
            lastIdleLog = 0;
            continue;
        }

        if (lastIdleLog == 0 || (NowMs() - lastIdleLog) >= WIDGET_IDLE_LOG_INTERVAL_MS) {
            T_Snapshot s;
            GetSnapshot(&s);
            PrintSnapshot("widget_idle", &s);
            lastIdleLog = NowMs();
        }

        Osal_TaskSleepMs(WIDGET_POLL_INTERVAL_MS);
    }

    LOGK("WIDGET_LOOP_EXIT reason=signal last_rc=%d", lastRc);
    return 0;
}

/* ===========================================================================
 * 十五、命令行
 * =========================================================================*/

static void PrintUsage(const char *prog)
{
    printf(
        "\nDC_M4D_Dev  M4D 最小起降验证\n"
        "\n"
        "用法: %s [选项]\n"
        "\n"
        "  (无模式参数)       等同 --widget; DPK 由 systemd 无参数启动走这里\n"
        "  --widget           Widget 服务模式: 常驻等待 Pilot 界面按钮触发\n"
        "                     空闲不取控制权; 需先拨武装开关再按电机测试\n"
        "  --dry-run          走到获取控制权为止, 绝不起飞\n"
        "  --motor-test       卸桨台架电机测试: 只开关电机, 不起飞\n"
        "  --full             真正执行起飞->悬停->降落 (必须显式指定)\n"
        "  --sim              模拟器环境: 放宽 GPS 门槛。真机严禁使用\n"
        "  --lat <度>         手动指定 RID 纬度 (十进制度, WGS-84)\n"
        "  --lon <度>         手动指定 RID 经度 (十进制度, WGS-84)\n"
        "  --alt <米>         手动指定 RID 高度 (整数米, 默认取 GPS 值)\n"
        "  --hover <毫秒>     悬停时长 (默认 %d)\n"
        "  --log <路径>       同时把日志写入文件 (--full 拔掉USB时必备)\n"
        "  --help             显示本帮助\n"
        "\n"
        "RID 坐标: 未指定 --lat/--lon 时自动取飞行器当前 GPS 位置,\n"
        "          程序内部已做弧度->度转换。室内无定位时必须手动指定。\n"
        "          Widget 模式拿不到命令行参数, 改从部署目录的 rid.conf 读取\n"
        "          (lat= / lon= / alt= 各一行), 可用 M5_RID_CONF 覆盖路径。\n"
        "          注意: 高德/百度地图读到的是 GCJ-02 偏移坐标, 不可直接用。\n"
        "\n"
        "运行前检查: 卸桨 / 遥控器打 N 档 / 无残留 PSDK 进程\n"
        "建议加 stdbuf -o0 -e0 前缀, 避免崩溃时丢失缓冲区里的输出\n"
        "\n",
        prog, DEFAULT_HOVER_MS);
}

static int ParseArgs(int argc, char **argv, T_Options *opt)
{
    static struct option longOpts[] = {
        {"full",  no_argument,       0, 'f'},
        {"motor-test", no_argument, 0, 'm'},
        {"widget", no_argument,      0, 'w'},
        {"dry-run", no_argument,     0, 'd'},
        {"sim",   no_argument,       0, 's'},
        {"lat",   required_argument, 0, 'a'},
        {"lon",   required_argument, 0, 'o'},
        {"alt",   required_argument, 0, 'z'},
        {"hover", required_argument, 0, 'v'},
        {"log",   required_argument, 0, 'l'},
        {"help",  no_argument,       0, 'h'},
        {0, 0, 0, 0}
    };

    bool hasLat = false, hasLon = false;
    int c, idx = 0;

    memset(opt, 0, sizeof(*opt));
    opt->ridAltM = -1;
    opt->hoverMs = DEFAULT_HOVER_MS;

    while ((c = getopt_long(argc, argv, "fhmswd", longOpts, &idx)) != -1) {
        switch (c) {
            case 'f': opt->fullFlight = true;                       break;
            case 's': opt->simMode = true;                          break;
            case 'm': opt->motorTest = true;                       break;
            case 'w': opt->widgetMode = true;                       break;
            case 'd': opt->dryRun = true;                           break;
            case 'a': opt->ridLatDeg = atof(optarg); hasLat = true;  break;
            case 'o': opt->ridLonDeg = atof(optarg); hasLon = true;  break;
            case 'z': opt->ridAltM   = atoi(optarg);                 break;
            case 'v': opt->hoverMs   = (uint32_t) atoi(optarg);      break;
            case 'l': opt->logPath   = optarg;                       break;
            case 'h': PrintUsage(argv[0]); return 1;
            default:  PrintUsage(argv[0]); return -1;
        }
    }

    if (hasLat != hasLon) {
        LOGK("ARG_FAIL reason=lat_and_lon_must_be_provided_together");
        return -1;
    }
    opt->hasManualRid = hasLat && hasLon;

    if (opt->hasManualRid &&
        (opt->ridLatDeg < -90.0  || opt->ridLatDeg > 90.0 ||
         opt->ridLonDeg < -180.0 || opt->ridLonDeg > 180.0)) {
        LOGK("ARG_FAIL reason=coordinate_out_of_range lat=%.6f lon=%.6f",
             opt->ridLatDeg, opt->ridLonDeg);
        return -1;
    }

    if (opt->hoverMs > 120000) {
        LOGK("ARG_FAIL reason=hover_too_long ms=%u max=120000", opt->hoverMs);
        return -1;
    }

    /* 模式互斥: 三种动作模式只能选一个, 避免"同时又要起飞又要台架"的歧义 */
    if ((opt->fullFlight ? 1 : 0) + (opt->motorTest ? 1 : 0) +
        (opt->widgetMode ? 1 : 0) + (opt->dryRun ? 1 : 0) > 1) {
        LOGK("ARG_FAIL reason=modes_are_mutually_exclusive "
             "full=%d motor_test=%d widget=%d dry_run=%d",
             opt->fullFlight, opt->motorTest, opt->widgetMode, opt->dryRun);
        return -1;
    }

    /* 无参数启动 = Widget 服务模式。
     * 这是 DPK 唯一能走到的路径: dji_app_ctl 生成的 systemd ExecStart 不带参数。
     * 该默认值是 fail-safe 的 —— 服务模式启动后不申请控制权、不动电机,
     * 一直等到操作员在 Pilot 上先武装再按按钮。
     * run.sh 会在未显式给出模式时补 --dry-run, 保持命令行侧的既有习惯不变。 */
    if (!opt->fullFlight && !opt->motorTest && !opt->widgetMode && !opt->dryRun) {
        opt->widgetMode = true;
        LOGK("MODE_DEFAULT=widget reason=no_mode_flag_given");
    }

    return 0;
}

/* ===========================================================================
 * 十六、主流程
 * =========================================================================*/

int main(int argc, char **argv)
{
    /* goto cleanup 会跨越声明, 变量统一在函数开头声明 */
    T_DjiReturnCode ret;
    T_DjiUserInfo userInfo;
    T_DjiAircraftInfoBaseInfo baseInfo;
    T_DjiAircraftVersion acVersion;
    T_DjiFlightControllerRidInfo ridInfo;
    T_DjiFirmwareVersion firmwareVersion;
    T_Options opt;
    T_Snapshot snap;
    double latDeg = 0.0, lonDeg = 0.0;
    uint32_t hoverStart = 0, lastPrint = 0;
    bool inAir = false;
    int exitCode = 1;
    int pr;

    memset(&g_snap, 0, sizeof(g_snap));
    memset(&ridInfo, 0, sizeof(ridInfo));
    memset(&firmwareVersion, 0, sizeof(firmwareVersion));
    /* 必须与 app_json/app.json 的 firmware_version 完全一致, 否则 DPK 装不上。
     * 每次改动 widget 图标或配置都要提版本: Pilot 会缓存界面配置,
     * 版本不变时不会重新拉取, 新图标不会生效。 */
    firmwareVersion.majorVersion = 1;
    firmwareVersion.minorVersion = 2;

    pr = ParseArgs(argc, argv, &opt);
    if (pr != 0) {
        return (pr == 1) ? 0 : 1;
    }

    if (opt.logPath != NULL) {
        s_logFile = fopen(opt.logPath, "a");
        if (s_logFile == NULL) {
            printf("LOG_FILE_OPEN_FAIL path=%s\n", opt.logPath);
            return 1;
        }
    }

    signal(SIGINT,  SignalHandler);
    signal(SIGTERM, SignalHandler);

    LOGK("========== DC_M4D_Dev  M5 起降验证 ==========");
    LOGK("MODE full_flight=%d motor_test=%d widget=%d dry_run=%d manual_rid=%d hover_ms=%u log=%s",
         opt.fullFlight ? 1 : 0, opt.motorTest ? 1 : 0,
         opt.widgetMode ? 1 : 0, opt.dryRun ? 1 : 0, opt.hasManualRid ? 1 : 0,
         opt.hoverMs, opt.logPath ? opt.logPath : "(none)");

    /* Widget 模式下命令行给不出坐标, 从部署目录的 rid.conf 补齐 */
    if (opt.widgetMode && !opt.hasManualRid) {
        (void) LoadRidConfig(&opt);
    }

    if (opt.simMode) {
        /* DJI Assistant 2 模拟器在飞机落地时不提供 gps_level (恒为 0),
         * 起飞后才变为 5。真机上该值由飞控实算, 必须作为起飞门槛。
         * 因此模拟环境需要显式声明, 不能靠自动判断。 */
        s_gpsLevelMin = 0;
        LOGK("=====================================================");
        LOGK("SIM_MODE=ON  gps_level_min: %d -> 0", GPS_LEVEL_MIN);
        LOGK("警告: GPS 门槛已放宽, 仅限 Assistant 2 模拟器环境");
        LOGK("      真机飞行严禁使用 --sim");
        LOGK("=====================================================");
    }

    /* "USB已拔除"不是形式要求: 机身 USB 接着电脑时飞控挂 arrest-flying 全局锁,
     * 电机根本不会转 (见 RunMotorBenchTest 里 TurnOnMotors 处的说明)。
     * 麻烦的是历史上 SSH 走的正是这条 USB —— 拔了就没有屏幕, 所以真飞必须靠
     * --log 落盘, 联网改用妙算 3 自己的网卡。 */
    if (opt.fullFlight) {
        LOGK("WARN 真飞模式。确认: 场地空旷 / 遥控器N档 / 安全员在场 / USB已拔除");
    }

    /* ---- 1. 平台环境 ---- */
    if (PrepareSystemEnvironment() != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        goto done;
    }
    LOGK("STEP=1 platform_ready");

    /* ---- 2. 凭证 ---- */
    if (FillInUserInfo(&userInfo) != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        goto done;
    }
    LOGK("STEP=2 user_info_ready app_id=%s", USER_APP_ID);

    /* ---- 3. Core 初始化与身份认证 ----
     * PSDK 通道独占: 同一时刻只能有一个 PSDK 应用连接飞控。这里失败或后面
     * 出现 Address already in use 时, 先确认没有残留进程 (包括 DPK 的
     * systemd service), 不要并行重试。 */
    ret = DjiCore_Init(&userInfo);
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("CORE_INIT_FAIL code=0x%08lX", (unsigned long) ret);
        goto done;
    }
    s_coreInited = true;
    LOGK("STEP=3 core_init_ok");

    /* ---- 4. 机型校验 ---- */
    ret = DjiAircraftInfo_GetBaseInfo(&baseInfo);
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("AIRCRAFT_INFO_FAIL code=0x%08lX", (unsigned long) ret);
        goto cleanup;
    }
    LOGK("AIRCRAFT type=%d mount_position=%d",
         (int) baseInfo.aircraftType, (int) baseInfo.mountPosition);

    /* 本程序的参数和判定都是针对 M4D 验证过的, 换机型必须重新验证 */
    if (baseInfo.aircraftType != DJI_AIRCRAFT_TYPE_M4D &&
        baseInfo.aircraftType != DJI_AIRCRAFT_TYPE_M4TD) {
        LOGK("AIRCRAFT_MISMATCH expected=M4D/M4TD actual=%d action=abort",
             (int) baseInfo.aircraftType);
        goto cleanup;
    }
    LOGK("STEP=4 aircraft_check_ok");

    if (DjiAircraftInfo_GetAircraftVersion(&acVersion) == DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("AIRCRAFT_VERSION v=%02d.%02d.%02d.%02d",
             acVersion.majorVersion, acVersion.minorVersion,
             acVersion.modifyVersion, acVersion.debugVersion);
    }

    DjiCore_SetAlias(APP_ALIAS);
    DjiCore_SetFirmwareVersion(firmwareVersion);
    DjiCore_SetSerialNumber(APP_SERIAL);

    /* Widget 必须在 ApplicationStart 之前注册, 顺序与官方 sample 一致。
     * 注册失败直接中止: Widget 模式下它是操作员唯一的入口, 没有它等于失控。 */
    if (opt.widgetMode) {
        if (WidgetStartService() != 0) {
            LOGK("ABORT reason=widget_service_start_failed");
            goto cleanup;
        }
    }

    ret = DjiCore_ApplicationStart();
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("APPLICATION_START_FAIL code=0x%08lX", (unsigned long) ret);
        goto cleanup;
    }
    LOGK("STEP=5 application_started");

    /* ---- 6. 订阅遥测 (回调式) ---- */
    if (SubscribeTopics() != 0) {
        LOGK("ABORT reason=required_topic_subscribe_failed");
        goto cleanup;
    }

    if (!WaitForFirstData()) {
        LOGK("ABORT reason=no_telemetry_received");
        goto cleanup;
    }

    GetSnapshot(&snap);
    PrintSnapshot("initial", &snap);
    LOGK("STEP=6 telemetry_ready");

    /* ---- 7. 确定 RID ---- */
    if (opt.hasManualRid) {
        ridInfo.latitude  = opt.ridLatDeg;
        ridInfo.longitude = opt.ridLonDeg;
        ridInfo.altitude  = (opt.ridAltM >= 0) ? (uint16_t) opt.ridAltM : 0;
        LOGK("RID source=manual lat_deg=%.7f lon_deg=%.7f alt_m=%u",
             ridInfo.latitude, ridInfo.longitude, ridInfo.altitude);
    } else {
        /* 关键转换: POSITION_FUSED 给的是【弧度】, T_DjiFlightControllerRidInfo
         * 要的是【度】。
         *
         * dji_flight_controller.h 对 RID 经纬度标注 "unit: rad", 但官方 sample
         * 直接填 22.542812 / 113.958902 这样的十进制度深圳坐标 —— 注释与可执行
         * 代码矛盾。本项目以 sample 的可执行语义为准, 做 rad * 180/PI 转换。
         * 少了这一步, RID 上报的位置会偏到地球另一侧。 */
        latDeg = snap.latRad * RAD_TO_DEG;
        lonDeg = snap.lonRad * RAD_TO_DEG;

        /* 注意: DJI Assistant 2 模拟器会提供 sats 和坐标, 但 gpsLevel 恒为 0。
         因此定位有效性以 positionValid + sats + 坐标非零为准,
         gpsLevel 仅作参考, 不作为 RID 的硬性门槛。
         真飞的 GPS 门槛在 PreflightCheck 中单独把关。 */
        if (!snap.positionValid ||
            snap.satellites < GPS_SATS_MIN ||
            (latDeg == 0.0 && lonDeg == 0.0)) {
            LOGK("RID_FAIL reason=no_valid_gps_fix pos_valid=%d gps_level=%u sats=%u "
                 "lat_deg=%.7f lon_deg=%.7f",
                 snap.positionValid, snap.gpsLevel, snap.satellites, latDeg, lonDeg);
            LOGK("HINT 室内无定位时请用 --lat/--lon 手动指定 WGS-84 坐标");
            goto cleanup;
        }

        ridInfo.latitude  = latDeg;
        ridInfo.longitude = lonDeg;
        ridInfo.altitude  = (opt.ridAltM >= 0)
                            ? (uint16_t) opt.ridAltM
                            : (uint16_t) ((snap.altM > 0.0f) ? snap.altM : 0.0f);

        LOGK("RID source=gps lat_rad=%.9f lon_rad=%.9f -> lat_deg=%.7f lon_deg=%.7f "
             "alt_m=%u sats=%u",
             snap.latRad, snap.lonRad, latDeg, lonDeg, ridInfo.altitude, snap.satellites);
    }
    LOGK("STEP=7 rid_ready");

    /* ---- 8. 飞控初始化 ---- */
    ret = DjiFlightController_Init(ridInfo);
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("FLIGHT_CONTROLLER_INIT_FAIL code=0x%08lX", (unsigned long) ret);
        goto cleanup;
    }
    s_fcInited = true;
    LOGK("STEP=8 flight_controller_init_ok");

    /* 控制权丢失回调必须在申请控制权之前注册, 否则中间的夺权事件会漏掉。
     * 注册失败直接中止 —— 没有它就等于失去了对人工接管的感知能力。 */
    ret = DjiFlightController_RegJoystickCtrlAuthorityEventCallback(JoystickAuthorityEventCb);
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("REG_AUTHORITY_CALLBACK_FAIL code=0x%08lX action=abort", (unsigned long) ret);
        goto cleanup;
    }
    LOGK("STEP=9 authority_callback_registered");

    /* ---- Widget 服务模式: 交给操作员, 本线程只做调度 ----
     * 刻意放在预检和取权之前: 空闲时不占用控制权, 也不做任何飞控动作。
     * 每次按钮触发的动作内部自行取权、验证、执行、归还。 */
    if (opt.widgetMode) {
        LOGK("STEP=10 widget_service_mode note=空闲不取控制权,等待Pilot界面操作");
        exitCode = WidgetServiceLoop();
        goto cleanup;
    }

    /* ---- 10. 前置检查 ---- */
    if (PreflightCheck(opt.fullFlight) != 0) {
        LOGK("ABORT reason=preflight_failed");
        goto cleanup;
    }
    LOGK("STEP=10 preflight_pass");

    /* ---- 11. 获取控制权 ---- */
    /* 遥控器必须打 N 档 (P 模式) 才可能拿到控制权。其他档位下这里必失败,
     * 且返回码不会告诉你原因, 所以 hint 直接写进日志。 */
    ret = DjiFlightController_ObtainJoystickCtrlAuthority();
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("OBTAIN_AUTHORITY_FAIL code=0x%08lX hint=遥控器需打N档P模式",
             (unsigned long) ret);
        goto cleanup;
    }
    s_authorityHeld = true;
    LOGK("STEP=11 authority_obtain_cmd_ok");

    /* 用 CONTROL_DEVICE 独立确认, 不只信返回码。
     * "返回成功但实际没拿到"在嵌入式里并不罕见。 */
    Osal_TaskSleepMs(1500);
    GetSnapshot(&snap);
    PrintSnapshot("after_obtain", &snap);

    if (snap.controlAuthority == DJI_FC_SUBSCRIPTION_CONTROL_AUTHORITY_PSDK) {
        LOGK("AUTHORITY_VERIFY=PASS holder=PSDK");
    } else {
        LOGK("AUTHORITY_VERIFY=FAIL holder=%u(%s) reason=%u(%s) action=abort",
             snap.controlAuthority, AuthorityName(snap.controlAuthority),
             snap.authChangeReason, AuthChangeReasonName(snap.authChangeReason));
        goto cleanup;
    }

    /* ---- 电机台架测试: 只开电机, 不起飞, 不需要 GPS ---- */
    if (opt.motorTest) {
        exitCode = RunMotorBenchTest(WIDGET_MOTOR_RUN_MS, "motor_test");
        goto cleanup;
    }

    /* ---- dry-run 停止点 ---- */
    if (!opt.fullFlight) {
        LOGK("DRY_RUN_STOP=here reason=full_flag_not_set");
        LOGK("RESULT=PASS mode=dry_run");
        exitCode = 0;
        goto cleanup;
    }

    if (ShouldAbort()) {
        LOGK("ABORT reason=signal_or_authority_lost_before_takeoff");
        goto cleanup;
    }

    /* ---- 12. 起飞 ---- */
    LOGK("TAKEOFF_REQUEST");
    ret = DjiFlightController_StartTakeoff();
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("TAKEOFF_CMD_FAIL code=0x%08lX", (unsigned long) ret);
        goto cleanup;
    }
    LOGK("TAKEOFF_CMD_ACCEPTED note=指令被接受不等于已起飞");

    if (!WaitMotorStarted()) {
        LOGK("ABORT reason=motor_not_started");
        goto cleanup;
    }
    inAir = true;   /* 电机已转, 之后的清理必须走急停路径 */

    if (!WaitInAir()) {
        LOGK("ABORT reason=takeoff_not_confirmed");
        goto cleanup;
    }
    LOGK("STEP=12 takeoff_confirmed");

    /* ---- 13. 悬停 ----
     * 不做任何控制, 只是等待并观察。
     * StartTakeoff 完成后飞控自己保持悬停, 不需要我们发指令。 */
    LOGK("HOVER_START duration_ms=%u", opt.hoverMs);
    hoverStart = NowMs();
    lastPrint = 0;

    while ((NowMs() - hoverStart) < opt.hoverMs) {
        T_Snapshot s;
        uint32_t elapsed = NowMs() - hoverStart;

        if (ShouldAbort()) {
            LOGK("HOVER_ABORT reason=signal_or_authority_lost");
            goto cleanup;
        }

        GetSnapshot(&s);
        if (!IsDataFresh(&s)) {
            LOGK("HOVER_ABORT reason=telemetry_stale");
            goto cleanup;
        }

        if (elapsed - lastPrint >= SNAPSHOT_PRINT_INTERVAL_MS || lastPrint == 0) {
            PrintSnapshot("hover", &s);
            lastPrint = elapsed;
        }

        Osal_TaskSleepMs(POLL_INTERVAL_MS);
    }
    LOGK("STEP=13 hover_done");

    /* ---- 14. 降落 ---- */
    LOGK("LANDING_REQUEST");
    ret = DjiFlightController_StartLanding();
    if (ret != DJI_ERROR_SYSTEM_MODULE_CODE_SUCCESS) {
        LOGK("LANDING_CMD_FAIL code=0x%08lX", (unsigned long) ret);
        goto cleanup;
    }
    LOGK("LANDING_CMD_ACCEPTED");

    if (!WaitLandFinished()) {
        LOGK("ABORT reason=landing_not_confirmed");
        goto cleanup;
    }

    inAir = false;   /* 已落定电机已停, 清理不需要急停 */
    LOGK("STEP=14 landing_confirmed");
    LOGK("RESULT=PASS mode=full_takeoff_land");
    exitCode = 0;

cleanup:
    SafeCleanup(inAir);

done:
    LOGK("EXIT code=%d", exitCode);
    if (s_logFile != NULL) {
        fclose(s_logFile);
        s_logFile = NULL;
    }
    return exitCode;
}
