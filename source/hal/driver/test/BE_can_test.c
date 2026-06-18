/******************************************************************************
**
** Filename:     BE_can_test.c
** Copyright:
** Description:  CAN 驱动测试代码
**
*******************************************************************************
**             Revision history
**-----------------------------------------------------------------------------
**| 2026/06/18 | 刘俊 |  创建文件
*******************************************************************************/
#include <stdio.h>
#include <string.h>
#include "hal_include.h"
#include "BE_can_drv.h"
#include "bmcu_cru.h"

/*
********************************************************************************
* 测试用例定义
********************************************************************************
*/
typedef enum {
    TEST_CASE_LOOPBACK = 0,     /* 回环模式测试 */
    TEST_CASE_FILTER,           /* 过滤器测试 */
    TEST_CASE_CANFD,            /* CAN FD 测试 */
    TEST_CASE_BUSOFF,           /* BusOff 恢复测试 */
    TEST_CASE_QUEUE,            /* 队列压力测试 */
    TEST_CASE_DIAG,             /* 诊断队列测试 */
    TEST_CASE_SEND_POLICY,      /* 发送策略测试 */
    TEST_CASE_MAX
} TEST_CASE_E;

/*
********************************************************************************
* 测试统计
********************************************************************************
*/
typedef struct {
    INT32U tx_count;
    INT32U rx_count;
    INT32U err_count;
    INT32U pass_count;
    INT32U fail_count;
} TEST_STAT_T;

static TEST_STAT_T s_stat;

/*
********************************************************************************
* 测试辅助函数
********************************************************************************
*/

static void _test_print_header(const char *name)
{
    printf("\n");
    printf("========================================\n");
    printf("  %s\n", name);
    printf("========================================\n");
}

static void _test_print_result(BOOLEAN pass)
{
    if (pass) {
        printf("[PASS]\n");
        s_stat.pass_count++;
    } else {
        printf("[FAIL]\n");
        s_stat.fail_count++;
    }
}

static void _test_print_stat(void)
{
    printf("\n");
    printf("========================================\n");
    printf("  测试统计\n");
    printf("========================================\n");
    printf("TX 帧数: %u\n", s_stat.tx_count);
    printf("RX 帧数: %u\n", s_stat.rx_count);
    printf("错误数:  %u\n", s_stat.err_count);
    printf("通过:    %u\n", s_stat.pass_count);
    printf("失败:    %u\n", s_stat.fail_count);
    printf("========================================\n");
}

static BOOLEAN _test_compare_data(CAN_DATA_T *tx, CAN_DATA_T *rx)
{
    INT8U i;

    if (tx->id != rx->id) return FALSE;
    if (tx->idtype != rx->idtype) return FALSE;
    if (tx->datatype != rx->datatype) return FALSE;
    if (tx->dlc != rx->dlc) return FALSE;
    if (tx->encanfd != rx->encanfd) return FALSE;
    if (tx->brs != rx->brs) return FALSE;

    for (i = 0; i < tx->dlc; i++) {
        if (tx->data[i] != rx->data[i]) return FALSE;
    }

    return TRUE;
}

static void _test_delay_ms(INT32U ms)
{
    volatile INT32U i, j;
    for (i = 0; i < ms; i++) {
        for (j = 0; j < 10000; j++) {
            __asm("nop");
        }
    }
}

/*
********************************************************************************
* 测试用例 1: 回环模式基础收发测试
********************************************************************************
*/
static BOOLEAN _test_case_loopback(void)
{
    CAN_CFG_T cfg;
    CAN_DATA_T tx_data, rx_data;
    INT8U i;
    BOOLEAN ret = TRUE;

    _test_print_header("测试用例 1: 回环模式收发测试");

    /* 1. 初始化 CAN */
    printf("1. 初始化 CAN (回环模式, 500K)...\n");
    memset(&cfg, 0, sizeof(cfg));
    cfg.com = CAN_COM_0;
    cfg.baud = CAN_BAUD_500K;
    cfg.fd_baud = CANFD_BAUD_2M;
    cfg.mode = CAN_MODE_LOOPBACK;
    cfg.en_canfd = FALSE;
    cfg.en_abr = TRUE;

    if (!BE_CAN_OpenCan(&cfg)) {
        printf("   CAN 打开失败\n");
        _test_print_result(FALSE);
        return FALSE;
    }
    printf("   CAN 打开成功\n");

    /* 2. 发送标准帧 */
    printf("2. 发送标准帧 (ID=0x123, DLC=8)...\n");
    memset(&tx_data, 0, sizeof(tx_data));
    tx_data.id = 0x123;
    tx_data.idtype = 0;  /* 标准帧 */
    tx_data.datatype = 0; /* 数据帧 */
    tx_data.dlc = 8;
    for (i = 0; i < 8; i++) {
        tx_data.data[i] = i + 0x10;
    }

    if (!BE_CAN_SendData(CAN_COM_0, &tx_data)) {
        printf("   发送失败\n");
        ret = FALSE;
        goto exit;
    }
    s_stat.tx_count++;
    printf("   发送成功\n");

    /* 3. 等待接收 */
    printf("3. 等待接收数据...\n");
    _test_delay_ms(10);

    if (!BE_CAN_ReadData(CAN_COM_0, &rx_data)) {
        printf("   接收失败 (队列空)\n");
        ret = FALSE;
        goto exit;
    }
    s_stat.rx_count++;
    printf("   接收成功\n");

    /* 4. 比较数据 */
    printf("4. 校验数据...\n");
    printf("   TX ID=0x%03X, DLC=%d\n", tx_data.id, tx_data.dlc);
    printf("   RX ID=0x%03X, DLC=%d\n", rx_data.id, rx_data.dlc);

    if (!_test_compare_data(&tx_data, &rx_data)) {
        printf("   数据不匹配\n");
        ret = FALSE;
        goto exit;
    }
    printf("   数据匹配成功\n");

exit:
    BE_CAN_CloseCan(CAN_COM_0);
    _test_print_result(ret);
    return ret;
}

/*
********************************************************************************
* 测试用例 2: 过滤器测试
********************************************************************************
*/
static BOOLEAN _test_case_filter(void)
{
    CAN_CFG_T cfg;
    CAN_DATA_T tx_data, rx_data;
    INT32U filter_ids[3] = {0x100, 0x200, 0x300};
    BOOLEAN ret = TRUE;
    INT8U i;

    _test_print_header("测试用例 2: 过滤器测试");

    /* 1. 初始化 CAN */
    printf("1. 初始化 CAN (回环模式)...\n");
    memset(&cfg, 0, sizeof(cfg));
    cfg.com = CAN_COM_0;
    cfg.baud = CAN_BAUD_500K;
    cfg.fd_baud = CANFD_BAUD_2M;
    cfg.mode = CAN_MODE_LOOPBACK;
    cfg.en_canfd = FALSE;
    cfg.en_abr = TRUE;

    if (!BE_CAN_OpenCan(&cfg)) {
        printf("   打开失败\n");
        _test_print_result(FALSE);
        return FALSE;
    }

    /* 2. 配置过滤器 (只接受 0x100, 0x200, 0x300) */
    printf("2. 配置过滤器 (0x100, 0x200, 0x300)...\n");
    BE_CAN_SetFilterList(CAN_COM_0, 0, 3, filter_ids);

    /* 3. 发送匹配的 ID */
    printf("3. 发送匹配 ID (0x100)...\n");
    memset(&tx_data, 0, sizeof(tx_data));
    tx_data.id = 0x100;
    tx_data.idtype = 0;
    tx_data.dlc = 8;
    for (i = 0; i < 8; i++) tx_data.data[i] = 0xAA;

    BE_CAN_SendData(CAN_COM_0, &tx_data);
    s_stat.tx_count++;
    _test_delay_ms(10);

    if (BE_CAN_ReadData(CAN_COM_0, &rx_data)) {
        printf("   接收成功 (ID=0x%03X)\n", rx_data.id);
        s_stat.rx_count++;
    } else {
        printf("   接收失败 (应该接收)\n");
        ret = FALSE;
    }

    /* 4. 发送不匹配的 ID */
    printf("4. 发送不匹配 ID (0x400)...\n");
    tx_data.id = 0x400;
    BE_CAN_SendData(CAN_COM_0, &tx_data);
    s_stat.tx_count++;
    _test_delay_ms(10);

    if (BE_CAN_ReadData(CAN_COM_0, &rx_data)) {
        printf("   接收成功 (ID=0x%03X) - 错误：不应接收\n", rx_data.id);
        ret = FALSE;
    } else {
        printf("   未接收 (正确)\n");
    }

    BE_CAN_CloseCan(CAN_COM_0);
    _test_print_result(ret);
    return ret;
}

/*
********************************************************************************
* 测试用例 3: CAN FD 测试
********************************************************************************
*/
static BOOLEAN _test_case_canfd(void)
{
    CAN_CFG_T cfg;
    CAN_DATA_T tx_data, rx_data;
    INT8U i;
    BOOLEAN ret = TRUE;

    _test_print_header("测试用例 3: CAN FD 测试");

    /* 1. 初始化 CAN FD */
    printf("1. 初始化 CAN FD (回环模式, AP=500K, DP=2M)...\n");
    memset(&cfg, 0, sizeof(cfg));
    cfg.com = CAN_COM_0;
    cfg.baud = CAN_BAUD_500K;
    cfg.fd_baud = CANFD_BAUD_2M;
    cfg.mode = CAN_MODE_LOOPBACK;
    cfg.en_canfd = TRUE;
    cfg.en_abr = TRUE;

    if (!BE_CAN_OpenCan(&cfg)) {
        printf("   打开失败\n");
        _test_print_result(FALSE);
        return FALSE;
    }

    /* 2. 发送 CAN FD 64字节帧 */
    printf("2. 发送 CAN FD 帧 (DLC=64, BRS=1)...\n");
    memset(&tx_data, 0, sizeof(tx_data));
    tx_data.id = 0x200;
    tx_data.idtype = 0;
    tx_data.dlc = 64;
    tx_data.encanfd = 1;
    tx_data.brs = 1;
    for (i = 0; i < 64; i++) {
        tx_data.data[i] = i;
    }

    if (!BE_CAN_SendData(CAN_COM_0, &tx_data)) {
        printf("   发送失败\n");
        ret = FALSE;
        goto exit;
    }
    s_stat.tx_count++;

    /* 3. 接收数据 */
    _test_delay_ms(20);
    if (!BE_CAN_ReadData(CAN_COM_0, &rx_data)) {
        printf("   接收失败\n");
        ret = FALSE;
        goto exit;
    }
    s_stat.rx_count++;

    /* 4. 校验 */
    printf("3. 校验数据...\n");
    printf("   RX: ID=0x%03X, DLC=%d, FDF=%d, BRS=%d\n",
           rx_data.id, rx_data.dlc, rx_data.encanfd, rx_data.brs);

    if (!_test_compare_data(&tx_data, &rx_data)) {
        printf("   数据不匹配\n");
        ret = FALSE;
    }

exit:
    BE_CAN_CloseCan(CAN_COM_0);
    _test_print_result(ret);
    return ret;
}

/*
********************************************************************************
* 测试用例 4: 诊断队列分离测试
********************************************************************************
*/
static BOOLEAN _test_case_diag(void)
{
    CAN_CFG_T cfg;
    CAN_DATA_T tx_data, rx_data;
    INT32U diag_ids[2] = {0x74C, 0x7DF};
    BOOLEAN ret = TRUE;

    _test_print_header("测试用例 4: 诊断队列分离测试");

    /* 1. 初始化 */
    printf("1. 初始化 CAN...\n");
    memset(&cfg, 0, sizeof(cfg));
    cfg.com = CAN_COM_0;
    cfg.baud = CAN_BAUD_500K;
    cfg.mode = CAN_MODE_LOOPBACK;
    cfg.en_canfd = FALSE;
    cfg.en_abr = TRUE;

    if (!BE_CAN_OpenCan(&cfg)) {
        _test_print_result(FALSE);
        return FALSE;
    }

    /* 2. 配置诊断 ID */
    printf("2. 配置诊断 ID (0x74C, 0x7DF)...\n");
    BE_CAN_SetDiagIds(CAN_COM_0, 2, diag_ids);

    /* 3. 发送普通帧 */
    printf("3. 发送普通帧 (ID=0x100)...\n");
    memset(&tx_data, 0, sizeof(tx_data));
    tx_data.id = 0x100;
    tx_data.dlc = 8;
    BE_CAN_SendData(CAN_COM_0, &tx_data);
    s_stat.tx_count++;
    _test_delay_ms(10);

    if (BE_CAN_ReadData(CAN_COM_0, &rx_data)) {
        printf("   普通队列接收成功 (ID=0x%03X)\n", rx_data.id);
        s_stat.rx_count++;
    } else {
        printf("   普通队列接收失败\n");
        ret = FALSE;
    }

    /* 4. 发送诊断帧 */
    printf("4. 发送诊断帧 (ID=0x74C)...\n");
    tx_data.id = 0x74C;
    BE_CAN_SendData(CAN_COM_0, &tx_data);
    s_stat.tx_count++;
    _test_delay_ms(10);

    if (BE_CAN_ReadDataDiag(CAN_COM_0, &rx_data)) {
        printf("   诊断队列接收成功 (ID=0x%03X)\n", rx_data.id);
        s_stat.rx_count++;
    } else {
        printf("   诊断队列接收失败\n");
        ret = FALSE;
    }

    /* 5. 检查普通队列应该为空 */
    if (BE_CAN_ReadData(CAN_COM_0, &rx_data)) {
        printf("   错误：诊断帧进入了普通队列\n");
        ret = FALSE;
    } else {
        printf("   普通队列为空 (正确)\n");
    }

    BE_CAN_CloseCan(CAN_COM_0);
    _test_print_result(ret);
    return ret;
}

/*
********************************************************************************
* 测试用例 5: 发送策略测试
********************************************************************************
*/
static BOOLEAN _test_case_send_policy(void)
{
    CAN_CFG_T cfg;
    CAN_DATA_T tx_data;
    CAN_SEND_CFG_T send_cfg;
    BOOLEAN ret = TRUE;

    _test_print_header("测试用例 5: 发送策略测试");

    /* 1. 初始化 */
    printf("1. 初始化 CAN...\n");
    memset(&cfg, 0, sizeof(cfg));
    cfg.com = CAN_COM_0;
    cfg.baud = CAN_BAUD_500K;
    cfg.mode = CAN_MODE_LOOPBACK;
    cfg.en_canfd = FALSE;
    cfg.en_abr = TRUE;

    if (!BE_CAN_OpenCan(&cfg)) {
        _test_print_result(FALSE);
        return FALSE;
    }

    /* 2. 配置策略：仅允许 UDS (0x74C) */
    printf("2. 配置发送策略 (仅 UDS: 0x74C)...\n");
    memset(&send_cfg, 0, sizeof(send_cfg));
    send_cfg.policy = CAN_SEND_UDS;
    send_cfg.uds_id = 0x74C;
    send_cfg.nm_id = 0x600;
    BE_CAN_SetSendPolicy(CAN_COM_0, &send_cfg);

    /* 3. 尝试发送 UDS 帧 */
    printf("3. 发送 UDS 帧 (0x74C)...\n");
    memset(&tx_data, 0, sizeof(tx_data));
    tx_data.id = 0x74C;
    tx_data.dlc = 8;

    if (BE_CAN_SendData(CAN_COM_0, &tx_data)) {
        printf("   发送成功 (正确)\n");
        s_stat.tx_count++;
    } else {
        printf("   发送失败 (错误)\n");
        ret = FALSE;
    }

    /* 4. 尝试发送普通帧 */
    printf("4. 发送普通帧 (0x100)...\n");
    tx_data.id = 0x100;

    if (BE_CAN_SendData(CAN_COM_0, &tx_data)) {
        printf("   发送成功 (错误：应被拒绝)\n");
        ret = FALSE;
    } else {
        printf("   发送被拒绝 (正确)\n");
    }

    BE_CAN_CloseCan(CAN_COM_0);
    _test_print_result(ret);
    return ret;
}

/*
********************************************************************************
* 测试用例 6: 队列压力测试
********************************************************************************
*/
static BOOLEAN _test_case_queue(void)
{
    CAN_CFG_T cfg;
    CAN_DATA_T tx_data, rx_data;
    INT16U i, rx_count;
    BOOLEAN ret = TRUE;
    const INT16U TEST_COUNT = 50;

    _test_print_header("测试用例 6: 队列压力测试");

    /* 1. 初始化 */
    printf("1. 初始化 CAN...\n");
    memset(&cfg, 0, sizeof(cfg));
    cfg.com = CAN_COM_0;
    cfg.baud = CAN_BAUD_500K;
    cfg.mode = CAN_MODE_LOOPBACK;
    cfg.en_canfd = FALSE;
    cfg.en_abr = TRUE;

    if (!BE_CAN_OpenCan(&cfg)) {
        _test_print_result(FALSE);
        return FALSE;
    }

    /* 2. 连续发送 50 帧 */
    printf("2. 连续发送 %d 帧...\n", TEST_COUNT);
    memset(&tx_data, 0, sizeof(tx_data));
    tx_data.id = 0x300;
    tx_data.dlc = 8;

    for (i = 0; i < TEST_COUNT; i++) {
        tx_data.data[0] = (INT8U)i;
        tx_data.data[1] = (INT8U)(i >> 8);
        if (!BE_CAN_SendData(CAN_COM_0, &tx_data)) {
            printf("   第 %d 帧发送失败\n", i);
            s_stat.err_count++;
        } else {
            s_stat.tx_count++;
        }
    }

    /* 3. 等待接收完成 */
    printf("3. 等待接收...\n");
    _test_delay_ms(100);

    /* 4. 读取所有接收数据 */
    printf("4. 读取接收队列...\n");
    rx_count = 0;
    while (BE_CAN_ReadData(CAN_COM_0, &rx_data)) {
        rx_count++;
        s_stat.rx_count++;

        if (rx_data.data[0] != (INT8U)(rx_count - 1)) {
            printf("   顺序错误：期望 %d，实际 %d\n",
                   rx_count - 1, rx_data.data[0]);
            ret = FALSE;
        }
    }

    printf("   接收帧数: %d / %d\n", rx_count, TEST_COUNT);

    if (rx_count != TEST_COUNT) {
        printf("   接收数量不匹配\n");
        ret = FALSE;
    }

    BE_CAN_CloseCan(CAN_COM_0);
    _test_print_result(ret);
    return ret;
}

/*
********************************************************************************
* 测试用例 7: 状态获取测试
********************************************************************************
*/
static BOOLEAN _test_case_status(void)
{
    CAN_CFG_T cfg;
    CAN_STATUS_T status;
    BOOLEAN ret = TRUE;

    _test_print_header("测试用例 7: 状态获取测试");

    /* 1. 初始化 */
    printf("1. 初始化 CAN...\n");
    memset(&cfg, 0, sizeof(cfg));
    cfg.com = CAN_COM_0;
    cfg.baud = CAN_BAUD_500K;
    cfg.mode = CAN_MODE_NORMAL;
    cfg.en_canfd = FALSE;
    cfg.en_abr = TRUE;

    if (!BE_CAN_OpenCan(&cfg)) {
        _test_print_result(FALSE);
        return FALSE;
    }

    /* 2. 获取状态 */
    printf("2. 获取 CAN 状态...\n");
    if (!BE_CAN_GetStatus(CAN_COM_0, &status)) {
        printf("   获取失败\n");
        ret = FALSE;
    } else {
        printf("   REC:     %d\n", status.rec);
        printf("   TEC:     %d\n", status.tec);
        printf("   BusOff:  %d\n", status.busoff);
        printf("   Passive: %d\n", status.passive);
        printf("   Warning: %d\n", status.warning);
    }

    BE_CAN_CloseCan(CAN_COM_0);
    _test_print_result(ret);
    return ret;
}

/*
********************************************************************************
* 主测试函数
********************************************************************************
*/
void BE_CAN_RunTest(void)
{
    memset(&s_stat, 0, sizeof(s_stat));

    printf("\n\n");
    printf("****************************************\n");
    printf("*    BE-U1000 CAN 驱动测试套件        *\n");
    printf("****************************************\n");

    /* 初始化驱动 */
    BE_CAN_InitDrv();

    /* 执行测试用例 */
    _test_case_loopback();
    _test_case_filter();
    _test_case_canfd();
    _test_case_diag();
    _test_case_send_policy();
    _test_case_queue();
    _test_case_status();

    /* 打印统计 */
    _test_print_stat();

    printf("\n测试完成！\n");
}

/*
********************************************************************************
* 单个测试用例运行接口
********************************************************************************
*/
void BE_CAN_RunSingleTest(TEST_CASE_E test_case)
{
    memset(&s_stat, 0, sizeof(s_stat));
    BE_CAN_InitDrv();

    switch (test_case) {
        case TEST_CASE_LOOPBACK:
            _test_case_loopback();
            break;
        case TEST_CASE_FILTER:
            _test_case_filter();
            break;
        case TEST_CASE_CANFD:
            _test_case_canfd();
            break;
        case TEST_CASE_DIAG:
            _test_case_diag();
            break;
        case TEST_CASE_SEND_POLICY:
            _test_case_send_policy();
            break;
        case TEST_CASE_QUEUE:
            _test_case_queue();
            break;
        default:
            printf("无效的测试用例编号\n");
            break;
    }

    _test_print_stat();
}
