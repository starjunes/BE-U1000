/******************************************************************************
**
** 文件名   : yx_bluetooth.c
** 版权所有 : (c) 2005-2022 厦门雅迅网络股份有限公司
** 文件描述 : 蓝牙功能
** 创建人   : cym  ,  2022年2月14日 
**
 ******************************************************************************
**             修改历史记录
**===============================================================================
**| 日期       | 作者    |  修改记录
**===============================================================================
**| 2022 /2/14 | cym     |  创建该文件
**
*********************************************************************************/
#include "yx_include.h"    
#include "yx_bluetooth.h"
#include "dal_gpio_cfg.h"
#include "yx_dtc_drv.h"
#include "hal_lin_drv.h"
#include "yx_loopbuf.h"
#include "hal_can_drv.h"
#include "ac_uart_drv.h"
#include "yx_car_control.h"
#include "yx_car_control_type.h"
#include "yx_mmi_extprotocol.h"
#include "yx_mmi_type.h"
#include "yx_uds_did.h"
#include "yx_misc.h"
#include "yx_lin_analyzer.h"
#include "dal_input_drv.h"
#include "yx_mmi_extprotocol.h"
#include "yx_nm_man.h"
#include "yx_mmi_gztest.h"

/*
********************************************************************************
* 定义配置参数
********************************************************************************
*/

#define EN_BT_CARCTL_LOG_REPORT 1    // 1:上报蓝牙车控指令日志
#define EN_BT_AUTO_BD           1
#define MAX_BLUE_RECV_BUF    1024

/* 接收状态定义 */
#define MYTSK_RX_DATA   	 0
#define MYTSK_RX_FIRST  	 1

/* 接收消息头 */
#define BT_RECV_HEAD0        0xAA
#define BT_RECV_HEAD1        0xE5

/* 发送消息头 */
#define BT_SEND_HEAD0        0x55
#define BT_SEND_HEAD1        0xEA

/* 外设类型 */
#define BT_PE_TYPE           0x0E
/* 协议版本 */
#define BT_PROTOL_VER        0x03

// 链接状态
#define BT_STA_ON                0x01
#define BT_STA_SLEEP             0x02

#define BT_MAX_QUERY             10                /* 链路发送周期 */
#define BT_MAX_OVERTIME_FIRST    300               /* 第一次上电5分钟超时 */
#define BT_MAX_OVERTIME_NOFIRST  180               /* 非第一次上电3分钟超时 */ 

#define BT_CAR_CTRL_CAN_CH       CAN_COM_0

// lin节点标定
#define LIN_BD_SENDID            0x10
#define LIN_BD_RECVID            0x11

#define LIN_DATA_REQ_ID          0x20

// 一次点火循环内，最多5次执行polling相关功能 
#define MAX_POLLING_HDL_TIMES    5   

// 最大蓝牙车控数量
#define MAX_BT_CAR_CTRL_TYPE     10

#define MAX_LIN_REQ_LIST         5

#define MAX_SLAVER_NODE          3                 /* 最大节点数 */
#define MAX_LIN_SEND_LOOP        10                /* 发送缓冲数 */

#define EN_BT_RECV_AN            1                 /* 1:新的串口接收解析 */

/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/

/* 蓝牙通讯协议指令 */
typedef enum {
    /* 通用管理协议 */ 
    BT_UP_PE_CMD_LINK_REQ                  = 0x01,                /* 上电指示请求 (UP) */
    BT_DN_PE_ACK_LINK_REQ                  = 0x01,                /* 上电指示请求应答 (DOWN) */
    
    BT_UP_PE_CMD_BEAT_REQ                  = 0x02,                /* 链路维护请求 (UP) */
    BT_DN_PE_ACK_BEAT_REQ                  = 0x02,                /* 链路维护请求应答 (DOWN)*/

    /* 一般通讯协议 */
    BT_DN_PE_CMD_CAR_CTRL_REQ              = 0x40,                /* 车控指令请求 (DOWN)*/ 
    BT_UP_PE_ACK_CAR_CTRL_REQ              = 0x40,                /* 车控指令请求应答 (UP) */
    
    BT_DN_PE_CMD_DTC_REQ                   = 0x41,                /* 蓝牙故障码请求 (DOWN)*/ 
    BT_UP_PE_ACK_DTC_REQ                   = 0x41,                /* 蓝牙故障码请求应答 (UP) */

    BT_DN_PE_CMD_LIN_REQ                   = 0x42,                /* LIN数据透传 (DOWN)*/ 
    BT_UP_PE_ACK_LIN_REQ                   = 0x42,                /* LIN数据透传应答 (UP) */

    BT_UP_PE_CMD_CAR_CTRL_RESULT           = 0x43,                 /* 车控结果上报(UP) */
    BT_DN_PE_ACK_CAR_CTRL_RESULT           = 0x43,                 /* 车控结果上报应答(DOWN) */ 

    BT_UP_PE_CMD_MCU_SET_PARA              = 0x44,                 /* MCU设置蓝牙参数(UP) */
    BT_DN_PE_ACK_MCU_SET_PARA              = 0x44,                 /* MCU设置蓝牙参数(DN) */

    BT_UP_PE_CMD_MCU_GET_PARA              = 0x45,                 /* MCU查询蓝牙参数(UP) */
    BT_DN_PE_ACK_MCU_GET_PARA              = 0x45,                 /* MCU查询蓝牙参数(DN) */

    BT_DN_PE_CMD_POS                       = 0x46,                 /* 蓝牙位置信息(DN) */
    BT_UP_PE_ACK_POS                       = 0x46,                 /* 蓝牙位置信息(UP) */

    BT_UP_PE_CMD_MCU_STATUS_REPORT         = 0x47,                 /* MCU状态上报(UP) */
    BT_DN_PE_ACK_MCU_STATUS_REPORT         = 0x47,                 /* MCU状态上报(DN) */

    BT_UP_PE_CMD_MCU_COMMAND               = 0x48,                 /* MCU指令(UP) */
    BT_DN_PE_ACK_MCU_COMMAND               = 0x48,                 /* MCU指令(DN) */

    /* 蓝牙升级 */
    BT_UP_PE_CMD_BT_CTRL_REQ               = 0xA1,                 /* 蓝牙操作请求应答(UP) */
    BT_DN_PE_ACK_BT_CTRL_REQ               = 0xA1,                 /* 蓝牙操作请求(DOWN) */
    
    // MPU-> MCU-> BT
    BT_UP_PE_CMD_BT_DATA_UP                = 0xA2,                 /* 蓝牙数据透传上行(UP) */ 
    BT_DN_PE_ACK_BT_DATA_UP                = 0xA2,                 /* 蓝牙数据透传上行应答(DOWN) */
} BT_PROTOL_E;

typedef struct {
    INT8U  state;       /* 数据的接收状态 */
    INT8U  predata;     /* 保存上次接收的数据 */
    INT8U  curdata;     /* 保存这次接收的数据 */
    INT8U  reserved;    /* 预留 */
    INT16U rlen;
    INT8U  rbuf[MAX_BLUE_RECV_BUF];
} BLUE_CB_T;

typedef struct {
    INT8U codevalue;
    void  (* const codefunc)(INT8U *buffer, INT16U len);
} STRCMD;

typedef struct {
    INT8U     status;                  /* MMI状态 */
    INT16U    ct_query;                /* 链路维护计数器 */
    INT16U    ct_overtime;             /* 链路超时计数器 */
} BLE_TCB_T;

typedef enum {
    BT_PWR_STEP_INIT = 0,
    BT_PWR_STEP_RESET,
    BT_PWR_STEP_CLOSE,
    BT_PWR_STEP_OPEN,
    BT_PWR_STEP_OVER,
} BT_PWR_STEP_E;

typedef struct {
    INT8U step;       // 见BT_PWR_STEP_E
    INT8U timeCnt;    // 计时(单位:100ms)
} BT_POWMAN_T;

// 从蓝牙标定
typedef struct {
    INT8U step;
    INT8U wait;
    INT8U reCfg;
    INT8U curNode;
    INT8U nodeBdStatus;    // 置1表示标定成功，bit0~bit2 对应: node1~node3
    INT16U delayBd;         // 延时标定
    INT8U readData[8];
} BT_NODE_CFG_T;

typedef struct {
    INT8U   step;
    INT8U   req;
    INT8U   node;       // 从节点: 1~3
    INT8U   wait;
    BOOLEAN isGetFF;    // 收到首帧数据
    INT16U  len;
} LIN_DATA_REQ_T;

/* 蓝牙位置信息 */
typedef enum {
    BT_POS_MSG_STARTUP = 0x00,         
    BT_POS_MSG_LINK_AREA,            // 连接区
    BT_POS_MSG_LIGHT_AREA,           // 迎宾区
    BT_POS_MSG_LOCK_AREA,            // 远离上锁区
    BT_POS_MSG_RESERVED,             // 预留
    BT_POS_MSG_PS_AREA,              // PS区
    BT_POS_MSG_DRIVER_PE_AREA,       // 主驾PE区
    BT_POS_MSG_PASSENGER_PE_AREA,    // 副驾侧PE区
    BT_POS_MSG_TAILGATE_PE_AREA,     // 后背门PE区
    BT_POS_MSG_BLE_PE_AREA,          // 单蓝牙PE(预留)
    BT_POS_MSG_MAX                   // Reserved
} BT_POS_MSG_E;

typedef struct {
    BOOLEAN      needAuth;           // off-on-off后，需要重新鉴权
    INT8U        pollingCnt;         // 一次点火循环内，最多5次执行polling相关功能
    INT8U        delaySendCmdCnt;    // 延时发送指令
    INT8U        cmd;                // 指令
    BT_POS_MSG_E curPosMsg;          // 当前BT位置信息
} BT_POS_MSG_HDL_T;

// 从蓝牙升级数据应答处理结构
typedef struct {
    INT8U node;                      // 请求节点: 1~3
    INT8U delay;                     // 请求延时
    INT8U reReq;                     // 重发次数
} SLAVER_BT_DAT_ACK_T;

typedef struct {
    INT8U node;
    INT8U req;
} LIN_REQ_ITEM_T;

typedef struct {
    LOOP_BUF_T      reqLinLoop; 
    LIN_REQ_ITEM_T  reqList[MAX_LIN_REQ_LIST];
} LIN_REQ_T;

typedef struct {
    LIN_DATA_T   s_lin_snd[MAX_LIN_SEND_LOOP];
    LIN_DATA_Q_T sndloop;
} LIN_SND_LOOP_T;

/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/

extern BOOLEAN debug_printf_2_mpu(const char * fmt, ...);

static INT8U     s_bluettoothtmr;
#if EN_BT_RECV_AN == 0
static BLUE_CB_T s_blue_cb;
#else
typedef struct {
    INT16U rlen;
    INT8U rbuf[MAX_BLUE_RECV_BUF];
} RCB_T;
static RCB_T s_rcb;
#endif

static INT16U    s_bt_seq = 0;
static BLE_TCB_T s_bt_tcb;
static BOOLEAN   s_bt_first_link;
static BOOLEAN   s_bt_link_tmr_start = FALSE;
static BT_POWMAN_T s_bt_pwr = {BT_PWR_STEP_INIT, 0};

// 指令转换
static const INT8U c_cmdChangeMap[MAX_BT_CAR_CTRL_TYPE] = {
    CMD_TYPE_DOOR_CTRL,         // 控制门锁(设防/解防)
    CMD_TYPE_CTRL_TRUNK,        // 控制后备箱
    CMD_TYPE_SEARCH_CAR,        // 寻车
    CMD_TYPE_CTRL_CAR_WIN,      // 控制车窗户
    CMD_TYPE_CTRL_AIR_CON,      // 控制空调
    CMD_TYPE_CTRL_ENGINE,       // 控制发动机
    CMD_TYPE_CTRL_SKYLIGHT,     // 控制天窗 
    CMD_TYPE_CTRL_AIR_CON,      // 控制空调(一键净化)
    CMD_TYPE_CTRL_SEAT,         // 主驾驶或副驾驶座椅加热、通风
    CMD_TYPE_CTRL_SEAT,         // 副驾驶或副驾驶座椅加热、通风
};

static BOOLEAN isGetMainBtMsg = FALSE;
static INT8U getMainBtMsgCnt = 0;
static INT8U maxGetMainBtMsgCnt = 0;
static BOOLEAN s_isMainBtSkVaild = FALSE;

// LIN从机标定
static BT_NODE_CFG_T s_bt_node_cfg;

static LIN_DATA_REQ_T s_linDataReq;

static BT_POS_MSG_HDL_T s_bt_pos_msg = {FALSE, 0, 0, 0, BT_POS_MSG_MAX};

static SLAVER_BT_DAT_ACK_T s_slaver_bt_dat_ack; 
static INT16U s_slaver_update_timeout = 0;

static LIN_REQ_T s_linReqList[MAX_SLAVER_NODE];

static LIN_SND_LOOP_T s_lin_snd_loop[MAX_SLAVER_NODE];
static INT32U s_bt_cmd_delay_sleep = 0;

/*
********************************************************************************
* 定义本地函数
********************************************************************************
*/

/*****************************************************************************
**  函数名:  BT_CarCtrlDelaySleepHdl
**  函数描述: 车控延迟休眠处理
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_CarCtrlDelaySleepHdl(void)
{
    if (s_bt_cmd_delay_sleep) {
        s_bt_cmd_delay_sleep--;
    }
}

/*****************************************************************************
**  函数名:  BT_CarCtrlSetDelaySleep
**  函数描述: 车控制报文延时5分钟休眠
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_CarCtrlSetDelaySleep(void)
{
    s_bt_cmd_delay_sleep = 30000;    // 300s(单位10ms)
}

#if EN_LIN_DRV > 0
static void BT_StartReqSlaverUpdateAck(INT8U node);
static void BT_StopReqSlaveUpdateAck(void);
static void BT_StartLinNodeBd(INT16U delayBd);

/*****************************************************************************
**  函数名:  BT_IsSlaverBtUpdate
**  函数描述: 从蓝牙是否正在升级
**  参数:    无
**  返回:    TRUE:正在升级 FALSE:退出升级
*****************************************************************************/
static BOOLEAN BT_IsSlaverBtUpdate(void)
{
    if (s_slaver_update_timeout) {
        return TRUE;
    }

    return FALSE;
}

/*****************************************************************************
**  函数名:  BT_SetSlaverBtUpdateStatus
**  函数描述: 设置从蓝牙升级超时计数
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_SetSlaverBtUpdateStatus(void)
{
    s_slaver_update_timeout = 500;
}

/*****************************************************************************
**  函数名:  BT_SlaverBtUpdateStatusHdl
**  函数描述: 从蓝牙升级计数超时
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_SlaverBtUpdateStatusHdl(void)
{
    if (s_slaver_update_timeout) {
        s_slaver_update_timeout--;
        if (!s_slaver_update_timeout) {
            // 超时后，表示升级结束，重新标定从蓝牙(为了重新标定app)
            BT_StartLinNodeBd(10);
        }
    }
    
}

/*****************************************************************************
**  函数名   : BT_LinRecv_Callbk
**  函数描述 : 注册Lin接收回调  
**  参数     : 无
**  返回:    
*****************************************************************************/
static void BT_LinRecv_Callbk(INT8U com, LIN_DATA_T* rData)
{
    
}

/*****************************************************************************
**  函数名:  BT_LinSelectSlaver
**  函数描述: 选择从机控制脚
**  参数:    [in] slaverNum : 0~2:对应从机1~3, 0xFF:全选, 其他数值全不选
**  返回:    无
*****************************************************************************/
static void BT_LinSelectSlaver(INT8U slaverNum)
{
    if (slaverNum == 0x00) {
        DAL_GPIO_PullupBM_BECT1();
        DAL_GPIO_PulldownBM_BECT2();
        DAL_GPIO_PulldownBM_BECT3();        
    } else if (slaverNum == 0x01) {
        DAL_GPIO_PullupBM_BECT2();
        DAL_GPIO_PulldownBM_BECT1();
        DAL_GPIO_PulldownBM_BECT3();  
    } else if (slaverNum == 0x02) {
        DAL_GPIO_PullupBM_BECT3();
        DAL_GPIO_PulldownBM_BECT1();
        DAL_GPIO_PulldownBM_BECT2();  
    } else if (slaverNum == 0xFF) {
        DAL_GPIO_PullupBM_BECT1();
        DAL_GPIO_PullupBM_BECT2();   
        DAL_GPIO_PullupBM_BECT3();
    } else {
        // 不选
        DAL_GPIO_PulldownBM_BECT1();
        DAL_GPIO_PulldownBM_BECT2();
        DAL_GPIO_PulldownBM_BECT3(); 
    }
}

/*****************************************************************************
**  函数名:  BT_AckLinData
**  函数描述: 上报lin数据
**  参数:    [in] node     : 从机编号1~3
**           [in] rwType   : 0:读 1:写 
**           [in] id       : id
**           [in] data     : 数据
**           [in] len      : 数据长度
**  返回:    无
*****************************************************************************/
static void BT_AckLinData(INT8U node, INT8U rwType, INT8U id, INT8U* data, INT8U len)
{
    STREAM_T* wstrm;

    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteBYTE_Strm(wstrm, node);
    YX_WriteBYTE_Strm(wstrm, rwType);
    YX_WriteBYTE_Strm(wstrm, id);
    YX_WriteBYTE_Strm(wstrm, len);
    if (len != 0) {
        YX_WriteDATA_Strm(wstrm, data, len);
    }
    YX_BLUETOOTH_DirSend(BT_UP_PE_ACK_LIN_REQ, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));          
}

/*****************************************************************************
**  函数名:  BT_AckLinData2
**  函数描述: 上报lin数据
**  参数:    [in] node     : 从机编号1~3
**           [in] rwType   : 0:读 1:写 
**           [in] id       : id
**           [in] did      : 数据类型，见LIN_DID_TYEP_E
**           [in] data     : 数据
**           [in] len      : 数据长度
**  返回:    无
*****************************************************************************/
static void BT_AckLinData2(INT8U node, INT8U rwType, INT8U id, LIN_DID_TYEP_E did, INT8U* data, INT8U len)
{
    STREAM_T* wstrm;

    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteBYTE_Strm(wstrm, node);
    YX_WriteBYTE_Strm(wstrm, rwType);
    YX_WriteBYTE_Strm(wstrm, id);
    YX_WriteBYTE_Strm(wstrm, len + 1);
    YX_WriteBYTE_Strm(wstrm, did);
    if (len != 0) {
        YX_WriteDATA_Strm(wstrm, data, len);
    }
    YX_BLUETOOTH_DirSend(BT_UP_PE_ACK_LIN_REQ, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));      
}

/*****************************************************************************
**  函数名:  BT_LinEnable
**  函数描述: 使能LIN
**  参数:    [in] sw : TRUE:使能LIN总线
**  返回:    无
*****************************************************************************/
static void BT_LinEnable(BOOLEAN sw)
{
    LIN_CFG_T cfg;

    if (sw) {
        // LIN电源控制打开
        DAL_GPIO_PullupLinSave();
        DAL_GPIO_PullupLinSLPN();
        
        cfg.com  = LIN_COM_0;
        cfg.mode = LIN_DEFAULT_MODE;
        cfg.baud = LIN_DEFAULT_BAUD;
        HAL_LIN_Open(&cfg);
        HAL_LIN_RegisterRecvDataHdl(LIN_COM_0, BT_LinRecv_Callbk);
    } else {
        HAL_LIN_Close(LIN_COM_0);
        // LIN电源控制关闭
        DAL_GPIO_PulldownLinSLPN();
        DAL_GPIO_PulldownLinSave();
    }
}

/*****************************************************************************
**  函数名:  BT_StartLinNodeBd
**  函数描述: 如果未标定，则启动一次标定启动lin节点标定
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_StartLinNodeBd(INT16U delayBd)
{
    if (s_bt_node_cfg.step == 0x00) {
        s_bt_node_cfg.step = 0x01;
        s_bt_node_cfg.wait = 0;
        s_bt_node_cfg.reCfg = 0;
        s_bt_node_cfg.curNode = 0;
        s_bt_node_cfg.nodeBdStatus = 0;
        s_bt_node_cfg.delayBd = delayBd;
        #if DEBUG_BT > 0
        printf_com("<**** 启动Lin从节点标定 ****>\r\n");
        #endif
        //CanPrintf(0x11, 0x11);
    }
}

/*****************************************************************************
**  函数名:  BT_IsNodeBd
**  函数描述: 节点是否已标定
**  参数:    [in] node : 1~3
**  返回:    TRUE:已标定 FALSE:未标定
*****************************************************************************/
static BOOLEAN BT_IsNodeBd(INT8U node)
{
    if ((node == 0) || (node > MAX_SLAVER_NODE)) {
        return FALSE;
    }
    
    if ((s_bt_node_cfg.nodeBdStatus) & (0x01 << (node - 1))) {
        return TRUE;
    }
    return FALSE;
}

#if EN_BT_AUTO_BD > 0
static INT8U s_cbt_restart_delay = 0;
/*****************************************************************************
**  函数名:  BT_LinComFaildHdl
**  函数描述: lin通讯异常处理(10ms定时器)
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_LinComFaildHdl(void)
{
    INT8U comSta, *pDid, len;
    static INT16U timeout = 0;
    
    if (YX_BT_MMI_IsON() && HAL_LIN_IsOpen(LIN_COM_0) && (!BT_IsSlaverBtUpdate())) {
        comSta = YX_UDS_DTC_GetBtDtcStatus();
        if ((comSta & 0x15) != 0x00) {
            if (timeout++ >= 6000) {    // 1分钟
                timeout = 0;
                pDid = YX_UDS_DID_GetDidData(DID_NUM_7401, &len);
                if ((pDid[1] & 0x60) == 0x40) {    // 配置成1+3多蓝牙类型才需要标定
                    s_cbt_restart_delay = 50;
                    #if EN_LIN_DRV > 0
                    // 关闭LIN
                    BT_LinEnable(FALSE);
                    debug_printf_2_mpu("<***** close lin and slave bt *****>\r\n");
                    #endif
                    BT_StartLinNodeBd(60);
                    #if DEBUG_BT > 0
                    printf_com("<**** Lin通讯故障(0x%x),启动标定 ****>\r\n",comSta);
                    #endif
                }
            }
        } else {
            timeout = 0;
        }
    } else {
        timeout = 0;
    }
}
#endif

/*****************************************************************************
**  函数名:  BT_LinNodeBdHdl
**  函数描述: LIN从节点标定(定时器10ms)
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_LinNodeBdHdl(void)
{
    INT8U i;
    LIN_DATA_T linData;
    BOOLEAN curAccSta, isCheck;
    static BOOLEAN preAccSta = 0xFF;

    curAccSta = DAL_INPUT_ReadFilterStatus(IPT_ACC);

    // ACC状态变化，如果未标定则启动标定一次
    if (curAccSta != preAccSta) {
        preAccSta = curAccSta;
        BT_StartLinNodeBd(0);
    }

    #if EN_BT_AUTO_BD > 0
    BT_LinComFaildHdl();
    if (s_cbt_restart_delay) {
        s_cbt_restart_delay--;
        if (s_cbt_restart_delay == 0) {
            BT_LinEnable(TRUE);
            debug_printf_2_mpu("<***** restart lin and slave bt *****>\r\n");
            return;
        }
    }
    #endif
    
    if (!HAL_LIN_IsOpen(LIN_COM_0)) {
        return;
    }

    // 延时标定
    if (s_bt_node_cfg.delayBd) {
        s_bt_node_cfg.delayBd--;
        return;
    }

    switch (s_bt_node_cfg.step) {
        case 0x01:    // 拉高IO
            BT_LinSelectSlaver(0x00 + s_bt_node_cfg.curNode);
            s_bt_node_cfg.step++;
            s_bt_node_cfg.wait = 0;
            #if DEBUG_BT > 0
            printf_com("<**** 拉高节点(%d)IO ****>\r\n",s_bt_node_cfg.curNode + 0x01);
            #endif             
            break;
            
        case 0x02:    // 发送标定数据
            linData.id = LIN_BD_SENDID;
            linData.type = LIN_DATA_TYPE_SEND;
            linData.dlc = 8;
            YX_MEMSET(linData.data, 0x01 + s_bt_node_cfg.curNode, linData.dlc);
            HAL_LIN_SendData(LIN_COM_0, &linData);
            s_bt_node_cfg.step++;
            #if DEBUG_BT > 0
            printf_com("<**** 发送节点(%d)标定数据 ****>\r\n",s_bt_node_cfg.curNode + 0x01);
            #endif             
            break;
            
        case 0x03:    // 回读标定数据
            // 先清空读取缓存
            YX_MEMSET(s_bt_node_cfg.readData, 0x00, sizeof(s_bt_node_cfg.readData));
            // 发送请求回调ID
            linData.id = LIN_BD_RECVID;
            linData.type = LIN_DATA_TYPE_RECV;
            linData.dlc = 0;
            YX_MEMSET(linData.data, 0x01 + s_bt_node_cfg.curNode, linData.dlc);
            HAL_LIN_SendData(LIN_COM_0, &linData);

            s_bt_node_cfg.step++;
            s_bt_node_cfg.wait = 0;
            
            #if DEBUG_BT > 0
            printf_com("<**** 读取节点(%d)标定数据 ****>\r\n",s_bt_node_cfg.curNode + 0x01);
            #endif 

            break;
            
        case 0x04:    // 判断校验值
            // 100ms后判断数据是否收到校验值
            if (++s_bt_node_cfg.wait >= 10) {
                s_bt_node_cfg.wait = 0;
                #if DEBUG_BT > 0
                printf_com("<**** 校验节点(%d)标定数据 ****>\r\n",s_bt_node_cfg.curNode + 0x01);
                #endif
                
                isCheck = FALSE;
                for (i = 0; i < 8; i++) {
                    if (s_bt_node_cfg.readData[i] != (0x01 + s_bt_node_cfg.curNode)) {
                        break;
                    }
                }
                if (i == 8) {
                    isCheck = TRUE;
                }
                //CanPrintf(0xaa, s_bt_node_cfg.curNode + 0x01);
                //CanPrintfHex(s_bt_node_cfg.readData, 8);
                
                if (!isCheck) {    // 校验失败
                    #if DEBUG_BT > 0
                    printf_com("<**** lin节点(%d)标定失败, 标定次数(%d) ****>\r\n", 
                                s_bt_node_cfg.curNode + 0x01, s_bt_node_cfg.reCfg);
                    #endif  

                    if (s_bt_node_cfg.reCfg < 3) {
                        s_bt_node_cfg.reCfg++;
                        if (s_bt_node_cfg.reCfg == 3) {
                            if (s_bt_node_cfg.curNode < MAX_SLAVER_NODE) {
                                ++s_bt_node_cfg.curNode;
                                if (s_bt_node_cfg.curNode == MAX_SLAVER_NODE) {
                                    s_bt_node_cfg.step = 0x00;
                                    #if DEBUG_BT > 0
                                    printf_com("<**** (1)标定结束 ****>\r\n");
                                    #endif                                     
                                } else {
                                    s_bt_node_cfg.reCfg = 0;
                                    s_bt_node_cfg.step = 0x01;
                                    #if DEBUG_BT > 0
                                    printf_com("<**** (1)开始标定节点(%d) ****>\r\n",s_bt_node_cfg.curNode + 0x01);
                                    #endif   
                                }
                            }
                        } else {
                            s_bt_node_cfg.step = 0x01;
                            #if DEBUG_BT > 0
                            printf_com("<**** 重新标定节点(%d) ****>\r\n",s_bt_node_cfg.curNode + 0x01);
                            #endif                              
                        }
                    }                
                } else {           // 校验成功
                    
                    #if DEBUG_BT > 0
                    printf_com("<**** lin节点(%d)标定成功, 标定次数(%d) ****>\r\n", 
                                s_bt_node_cfg.curNode + 0x01, s_bt_node_cfg.reCfg);
                    #endif
                    
                    s_bt_node_cfg.nodeBdStatus |= (0x01 << s_bt_node_cfg.curNode);

                    //CanPrintf(0xBB, s_bt_node_cfg.curNode + 0x01);
                    //CanPrintf(0xCC, s_bt_node_cfg.nodeBdStatus);
                    
                    if (s_bt_node_cfg.curNode < MAX_SLAVER_NODE) {
                        ++s_bt_node_cfg.curNode;
                        if (s_bt_node_cfg.curNode == MAX_SLAVER_NODE) {
                            s_bt_node_cfg.step = 0x00;
                            #if DEBUG_BT > 0
                            printf_com("<**** (2)标定结束 ****>\r\n");
                            #endif                                     
                        } else {
                            s_bt_node_cfg.reCfg = 0;
                            s_bt_node_cfg.step = 0x01;
                            #if DEBUG_BT > 0
                            printf_com("<**** (2)开始标定节点(%d) ****>\r\n",s_bt_node_cfg.curNode + 0x01);
                            #endif   
                        }
                    }                    
                }
            }
            break;
            
        default:
            BT_LinSelectSlaver(0x03);    // 关闭所有io选择脚
            s_bt_node_cfg.step = 0x00;
            break;
    }
}

/*****************************************************************************
**  函数名:  BT_GetNodeNumByLinId
**  函数描述: 更加lin的id区分来着哪个lin节点
**  参数:    [in] id :
**  返回:    节点号 1~3
*****************************************************************************/
static INT8U BT_GetNodeNumByLinId(INT8U id)
{
    if ((id == 0x02) || (id == 0x03) || (id == 0x0A)) {
        return 0x01;
    } else if ((id == 0x05) || (id == 0x06) || (id == 0x0B)) {
        return 0x02;
    } else if ((id == 0x08) || (id == 0x09) || (id == 0x0C)) {
        return 0x03;
    } 
    return 0xFF;
}

/*****************************************************************************
**  函数名:  BT_LinDataRecvHdl
**  函数描述: lin数据接收处理
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_LinDataRecvHdl(void)
{
    INT8U i, num, node;
    LIN_DATA_T lindata;

    for (i = LIN_COM_0; i < MAX_LIN_COM; i++) {
        num = HAL_LIN_UsedOfRecvbuf(i);
        if (num > 10) {
            num = 10;
        }

        if (num > 0) {
             for (; num > 0; num--) {
                if (HAL_LIN_RecvData(i, &lindata)) {
                    if (lindata.id == LIN_BD_RECVID) {
                        if (lindata.dlc == 8) {
                            YX_MEMCPY(s_bt_node_cfg.readData, 8, lindata.data, 8);
                        }   
                    } else {
                        if (!YX_LIN_Analyzer(i, &lindata)) {
                            node = BT_GetNodeNumByLinId(lindata.id);
                            if (node != 0xFF) {
                                BT_AckLinData(node, 0x00, lindata.id, lindata.data, lindata.dlc);
                            }
                        }
                    }
                }
             }
        }
    }
}

/*****************************************************************************
**  函数名:  BT_LinSingleFrameHdl
**  函数描述: Lin单帧发送
**  参数:    无
**  返回:    
*****************************************************************************/
static void BT_LinSingleFrameSend(INT8U id, INT8U* data, INT8U len)
{
    LIN_DATA_T linData; 

    if (len > 8) return;
    
    linData.id  = id;
    linData.dlc = len;
    linData.type = LIN_DATA_TYPE_SEND;
    YX_MEMCPY(linData.data, len, data, len);
    HAL_LIN_SendData(LIN_COM_0, &linData);
}

/*****************************************************************************
**  函数名:  BT_SendLinDataReq
**  函数描述: 发送LIN多帧数据请求
**  参数:    [in] node : 1~3
**           [in] req  :
**           [in] data :
**           [in] len  :
**  返回:    无
*****************************************************************************/
static BOOLEAN BT_SendLinDataReq(INT8U node, LIN_DID_TYEP_E req, INT8U* data, INT16U len)
{
    LIN_DATA_PACKET_T linPack;

    if ((node == 0) || (node > MAX_SLAVER_NODE)) return FALSE;
    if ((data == NULL) || (len == 0)) return FALSE;
    if ((req == 0) || (req >= MAX_LIN_DID)) return FALSE;

    linPack.id = NODE_SEND_BASE_ID + (node * 2);
    linPack.type = LIN_DATA_TYPE_SEND;
    linPack.dlc = len;
    linPack.did = req;
    linPack.data = data;
    return YX_LIN_SendPacket(LIN_COM_0, &linPack);
}

/*****************************************************************************
**  函数名:  BT_ReqLinData
**  函数描述  : 请求Lin数据
**  参数:    [in] node :
**           [in] req  :
**  返回:    无
*****************************************************************************/
static BOOLEAN BT_ReqLinData(INT8U node, LIN_DID_TYEP_E req)
{
    LIN_REQ_ITEM_T linReqItem;

    if ((node == 0) || (node > MAX_SLAVER_NODE)) return FALSE;
    if ((req == 0) || (req >= MAX_LIN_DID)) return FALSE;

    linReqItem.node = node;
    linReqItem.req  = req;
    return YX_WriteBlockLoopBuffer(&s_linReqList[node - 1].reqLinLoop, (INT8U*)&linReqItem, sizeof(LIN_REQ_ITEM_T));
}

/*****************************************************************************
**  函数名:  BT_ReqLinDataListHdl
**  函数描述: 请求lin数据链表处理
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_ReqLinDataListHdl(void)
{
    INT8U i, size, node;
    INT8U *ptmp;
    LIN_REQ_ITEM_T rItem;

    if (BT_IsSlaverBtUpdate()) {    // 升级时，标定结束才能开启lin数据请求
        if (s_bt_node_cfg.step) {    
            return;
        }
    }

    if (!s_linDataReq.step) {
        size = sizeof(LIN_REQ_ITEM_T);
        for (node = 0; node < MAX_SLAVER_NODE; node++) {

            // 是否已标定
            if (!BT_IsNodeBd(node + 1)) continue;
            
            if (YX_UsedOfLoopBuffer_INT(&s_linReqList[node].reqLinLoop) >= size) {
                ptmp = (INT8U*)&rItem;
                for (i = 0; i < size; i++) {
                    *ptmp++ = YX_ReadLoopBuffer(&s_linReqList[node].reqLinLoop);
                }
            
                // 更新请求
                s_linDataReq.req  = rItem.req;
                s_linDataReq.node = rItem.node;
                s_linDataReq.step = 0x01;
                break;
            }
        }
    }
}

/*****************************************************************************
**  函数名:  BT_LinSingleFrameRecv
**  函数描述: Lin单帧接收
**  参数:    无
**  返回:    
*****************************************************************************/
static void BT_LinSingleFrameRecv(INT8U id)
{
    LIN_DATA_T linData; 
    
    linData.id  = id;
    linData.dlc = 0;
    linData.type = LIN_DATA_TYPE_RECV;
    
    HAL_LIN_SendData(LIN_COM_0, &linData);
}

/*****************************************************************************
**  函数名:  BT_ReqLinDataHdl
**  函数描述: 多帧请求数据处理
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_ReqLinDataHdl(void)
{
    LIN_DATA_T linData;    
    LIN_DATA_PACKET_T linPack;
        
    switch (s_linDataReq.step) {
        // 发送请求类型
        case 0x01:
            linData.id  = LIN_DATA_REQ_ID;
            linData.dlc = 8;
            linData.type = LIN_DATA_TYPE_SEND;
            linData.data[0] = s_linDataReq.node;    // Nx: 节点号，0x01~0x03
            linData.data[1] = s_linDataReq.req;     // Dx: 节点号，0x01~0x03
            YX_MEMSET(&linData.data[2], 0x00, 6);
            HAL_LIN_SendData(LIN_COM_0, &linData);
            s_linDataReq.step++;
            break;

        // 读取首帧内容(包含长度等信息)
        case 0x02:
            s_linDataReq.isGetFF = FALSE;
            s_linDataReq.step++;
            s_linDataReq.wait = 0;
            s_linDataReq.len = 0;
            // 发出请求首帧ID
            linData.id  = NODE_RECV_BASE_ID + (s_linDataReq.node * 2);
            linData.dlc = 0;
            linData.type = LIN_DATA_TYPE_RECV;
            HAL_LIN_SendData(LIN_COM_0, &linData);
            break;

        // 等待结果:
        case 0x03:
            if (s_linDataReq.wait++ > 10) {
                s_linDataReq.step = 0x00;                // 结束
                //CanPrintf(0xaa, 0x01);
            } else {
                if (s_linDataReq.isGetFF) {
                    s_linDataReq.isGetFF = FALSE;
                    //s_linDataReq.step = 0x00;            // 结束
                    if (s_linDataReq.len) {
                        if (s_linDataReq.len > 128) {
                            return;
                        } else {
                            // 发送请求id
                            linPack.id = (NODE_RECV_BASE_ID + 0x01) + (s_linDataReq.node * 2);
                            linPack.type = LIN_DATA_TYPE_RECV;
                            linPack.dlc = s_linDataReq.len;
                            YX_LIN_SendPacket(LIN_COM_0, &linPack);
                            //CanPrintf(0xbb, linPack.dlc);
                        }
                    }
                }
            }
            break;  

    }
}

/*****************************************************************************
**  函数名:  BT_LinRecvPacketCb
**  函数描述: LIN多帧解析回调函数
**  参数:    [in] event      : 0x01: 首帧 0x02:接收完成
**           [in] recvPacket :
**  返回:    无
*****************************************************************************/
static void BT_LinRecvPacketCb(INT8U event, LIN_PACKET_RECV_T* recvPacket)
{
    INT8U node, rw;
    INT8U type;

    if (event == 0x01) {
        if (recvPacket->packet_id == NODE1_RECV_FIRST_ID) {
            if (recvPacket->node == 0x01) {
                s_linDataReq.len = recvPacket->packet_datalen;
                s_linDataReq.isGetFF = TRUE;
            }
        } else if (recvPacket->packet_id == NODE2_RECV_FIRST_ID) {
            if (recvPacket->node == 0x02) {
                s_linDataReq.len = recvPacket->packet_datalen;
                s_linDataReq.isGetFF = TRUE;
            }            
        } else if (recvPacket->packet_id == NODE3_RECV_FIRST_ID) {
            if (recvPacket->node == 0x03) {
                s_linDataReq.len = recvPacket->packet_datalen;
                s_linDataReq.isGetFF = TRUE;
            }            
        } else {
            return;
        }

    } else if (event == 0x02) {
        node = 0;
        rw = 0;
        s_linDataReq.step = 0;    
        if (recvPacket->packet_id == NODE1_RECV_FIRST_ID) {
            node = 0;
        } else if (recvPacket->packet_id == NODE2_RECV_FIRST_ID) {
            node = 1;
        } else if (recvPacket->packet_id == NODE3_RECV_FIRST_ID) {
            node = 2;
        } else {
            return;
        }
        
        // 上报接收数据到MPU
        if (recvPacket->did == LIN_DID_SN) {
            type = PARA_PART_DEVID;
            YX_MMI_ExtProtocol_GetPara(type, node + 2, recvPacket->packet_buf, recvPacket->packet_datalen);        
        } else if (recvPacket->did == LIN_DID_SW) {
            type = PARA_PART_SOFT_VER;
            YX_MMI_ExtProtocol_GetPara(type, node + 2, recvPacket->packet_buf, recvPacket->packet_datalen);
        } else if (recvPacket->did == LIN_DID_HW) {
            type = PARA_PART_HARD_VER;
            YX_MMI_ExtProtocol_GetPara(type, node + 2, recvPacket->packet_buf, recvPacket->packet_datalen);              
        } else if (recvPacket->did == LIN_DID_IN_SW) {
            type = PARA_PART_BT_IN_VER;
            YX_MMI_ExtProtocol_GetPara(type, node + 2, recvPacket->packet_buf, recvPacket->packet_datalen);                
        } else if (recvPacket->did == LIN_DID_UPDATE_REQ) {      // 从蓝牙升级请求
            if (recvPacket->packet_datalen == 0x01) {
                // 请求升级后重新标定从蓝牙(主要是为了boot能被标定)
                BT_StartLinNodeBd(10);
                YX_MMI_ExtProtocl_GetBtCtrlReqResult(node + 2, recvPacket->packet_buf[0]);
            }
        } else if (recvPacket->did == LIN_DID_UPDATE_DAT_ACK) {  // 从蓝牙升级数据传输应答
            if (recvPacket->packet_datalen > 2) {

                // 收到应答，停止重发
                BT_StopReqSlaveUpdateAck();   

                // 将应答数据透传给主机
                YX_MMI_ExtProtocol_BtDataUpload(node + 2, recvPacket->packet_buf, recvPacket->packet_datalen);
            }
        } else {
            // 上报接收数据到主蓝牙
            BT_AckLinData2(node, rw, recvPacket->packet_id, recvPacket->did, recvPacket->packet_buf, recvPacket->packet_datalen); 
        }
    }
}

/*****************************************************************************
**  函数名:  BT_LinSendPacketCb
**  函数描述: LIN多帧发送回调函数
**  参数:    [in] event : 0x01: 发送完成, 0x02:发送超时， 0x03:发送失败超过次数
**           [in] sndid : 发送id
**  返回:    无
*****************************************************************************/
static void BT_LinSendPacketCb(INT8U event, INT8U sndid)
{
    INT8U node;
    
    if (sndid == NODE1_SEND_FIRST_ID) {
        node = 0x01;
    } else if (sndid == NODE2_SEND_FIRST_ID) {
        node = 0x02;
    } else if (sndid == NODE3_SEND_FIRST_ID) {
        node = 0x03;
    } else {
        return;
    }  

    if (event == 0x01) {
        BT_StartReqSlaverUpdateAck(node);
    } else if (event == 0x02) {

    } else if (event == 0x03) {

    } else if (event == 0x04) {
        YX_MMI_ExtProtocol_AckBTDownload(node + 1, 0x01);
    }
}

/*****************************************************************************
**  函数名:  BT_CMD_LinData
**  函数描述: lin数据透传
**  参数:    [in] buf :
**           [in] len :
**  返回:    无
*****************************************************************************/
static void BT_CMD_LinData(INT8U* buf, INT16U datalen)
{
    STREAM_T rstrm;
    INT8U node, rw, id, len, did;
    LIN_DATA_T linData; 
    
    if (BT_IsSlaverBtUpdate()) return;
    
    YX_InitStrm(&rstrm, buf, datalen);
    
    if (datalen < 4) {
        return;
    }
    #if DEBUG_BT > 0
    printf_com("\r\n[收到蓝牙LIN数据]:%d\r\n",datalen);
    printf_hex(buf, datalen);
    #endif

    node = YX_ReadBYTE_Strm(&rstrm);    // 从机编号
    rw   = YX_ReadBYTE_Strm(&rstrm);    // 0x00读/ 0x01写
    id   = YX_ReadBYTE_Strm(&rstrm);    // ID
    len  = YX_ReadBYTE_Strm(&rstrm);    // 数据长度

    if (!BT_IsNodeBd(node)) {
        #if DEBUG_BT > 0
        printf_com("BT node-%d 未标定\r\n");
        #endif
        return;
    }

    if (rw == 0x00) {                   // 读
        if (id == NODE_RECV_BASE_ID) {
            // 多帧请求
            did = YX_ReadBYTE_Strm(&rstrm);  
            BT_ReqLinData(node, did);
        } else {
            // 单帧接收
            BT_LinSingleFrameRecv(id);
        }
    } else {                            // 写
        if (len) {
            if (len <= 8) {     
                if (!BT_IsNodeBd(node)) {     // 未标定,先缓存数据，等标定完成后重新上报
                    if ((node == 0) || (node > MAX_SLAVER_NODE)) return;
                    
                    linData.id  = id;
                    linData.dlc = len;
                    linData.type = LIN_DATA_TYPE_SEND;
                    YX_MEMCPY(linData.data, len, YX_GetStrmPtr(&rstrm), len);
                    // 写入缓存
                    HAL_LIN_WriteLoopData(&s_lin_snd_loop[node - 1].sndloop, &linData);
                } else {                                                // 已标定
                    // 单帧发送
                    BT_LinSingleFrameSend(id, YX_GetStrmPtr(&rstrm), len);
                }
            } else {
                if (id == NODE_SEND_BASE_ID) {
                    // 数据类型,见LIN_DID_TYEP_E
                    did = YX_ReadBYTE_Strm(&rstrm);    
                    if ((did < LIN_DID_SN) || (did >= MAX_LIN_DID)) {
                        return;
                    }
                    // 多帧发送
                    BT_SendLinDataReq(node, did, YX_GetStrmPtr(&rstrm), len - 1);
                }
            }
        }   
    }

}

/*****************************************************************************
**  函数名:  BT_LinSendLoopHdl
**  函数描述: lin发送缓冲处理
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_LinSendLoopHdl(void)
{
    INT8U node;

    LIN_DATA_T linData; 

    for (node = 0; node < MAX_SLAVER_NODE; node++) {
        if (BT_IsNodeBd(node + 1)) {
            if (HAL_LIN_UsedOfLoopBuffer(&s_lin_snd_loop[node].sndloop)) {
                if (HAL_LIN_ReadLoopData(&s_lin_snd_loop[node].sndloop, &linData)) {
                    HAL_LIN_SendData(LIN_COM_0, &linData);
                }
            }
        }
    }
}

/*****************************************************************************
**  函数名:  BT_StartReqSlaverUpdateAck
**  函数描述: 启动请求从蓝牙升级数据应答
**  参数:    [in] node : 1~3
**  返回:    无
*****************************************************************************/
static void BT_StartReqSlaverUpdateAck(INT8U node)
{
    s_slaver_bt_dat_ack.reReq = 3;    // 超时发送3次
    s_slaver_bt_dat_ack.delay = 1;
    s_slaver_bt_dat_ack.node  = node;
}

/*****************************************************************************
**  函数名:  BT_StopReqSlaveUpdateAck
**  函数描述: 停止请求从蓝牙升级数据应答
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_StopReqSlaveUpdateAck(void)
{
    s_slaver_bt_dat_ack.reReq = 0;
    s_slaver_bt_dat_ack.delay = 0;
    s_slaver_bt_dat_ack.node  = 0;    
}

/*****************************************************************************
**  函数名:  BT_ReqSlaveUpdateAckHdl
**  函数描述: 处理从蓝牙升级数据应答
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_ReqSlaveUpdateAckHdl(void)
{
    if (s_slaver_bt_dat_ack.delay) {
        s_slaver_bt_dat_ack.delay--;
        if (!s_slaver_bt_dat_ack.delay) {
            
            if (s_slaver_bt_dat_ack.reReq) {
                // 请求从蓝牙升级数据应答
                BT_ReqLinData(s_slaver_bt_dat_ack.node, LIN_DID_UPDATE_DAT_ACK);

                s_slaver_bt_dat_ack.reReq--;
                if (!s_slaver_bt_dat_ack.reReq) {
                    s_slaver_bt_dat_ack.delay = 0;
                } else {
                    // 100ms超时计时，超时后重新请求
                    s_slaver_bt_dat_ack.delay = 10;
                }
            }
        }
    }
}

#else

/*****************************************************************************
**  函数名:  BT_CMD_LinData
**  函数描述: lin数据透传
**  参数:    [in] buf :
**           [in] len :
**  返回:    无
*****************************************************************************/
static void BT_CMD_LinData(INT8U* buf, INT16U datalen)
{
    STREAM_T rstrm;
    INT8U node, rw, id, len, did;
    
    YX_InitStrm(&rstrm, buf, datalen);
    
    if (datalen < 4) {
        return;
    }
    #if DEBUG_BT > 0
    printf_com("\r\n[收到蓝牙LIN数据]:%d\r\n",datalen);
    printf_hex(buf, datalen);
    #endif

    
    node = YX_ReadBYTE_Strm(&rstrm);    // 从机编号
    rw   = YX_ReadBYTE_Strm(&rstrm);    // 0x00读/ 0x01写
    id   = YX_ReadBYTE_Strm(&rstrm);    // ID
    len  = YX_ReadBYTE_Strm(&rstrm);    // 数据长度
}

#endif

/*****************************************************************************
**  函数名:  BT_UartOpen
**  函数描述: 蓝牙串口使能
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_UartOpen(void)
{
    UART_CFG_T cfg;
    cfg.com     = UART_COM_BT;
    cfg.baud    = BT_BAUD;
    cfg.parity  = UART_PARITY_DISABLED;
    cfg.databit = UART_DATABIT_8;
    cfg.stopbit = UART_STOPBIT_1;
    
    cfg.rx_fcm  = UART_FCM_NULL;     /* 接收流控模式,见UART_FCM_E */
    cfg.tx_fcm  = UART_FCM_NULL;     /* 发送流控模式,见UART_FCM_E */
            
    cfg.rx_len  = BT_RX_BUF_SIZE;              /* 配置平台接收缓存长度 */
    cfg.tx_len  = BT_TX_BUF_SIZE;              /* 配置平台发送缓存长度 */  
    AC_UART_OpenUart(&cfg);
}

/*****************************************************************************
**  函数名:  BT_UartClose
**  函数描述: 关闭蓝牙通讯串口
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_UartClose(void)
{
    AC_UART_CloseUart(UART_COM_BT);
}

/*******************************************************************
** 函数名:     BT_SendSetupLinkCommand
** 函数描述:   外设发送上电建立连接请求指令
** 参数:       无
** 返回:       无
********************************************************************/
static void BT_SendSetupLinkCommand(void)   
{
    STREAM_T *wstrm;
    
    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteBYTE_Strm(wstrm, BT_MAX_QUERY);                                       /* 链路维护时间 */
    YX_BLUETOOTH_DirSend(BT_UP_PE_CMD_LINK_REQ, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
}

/*******************************************************************
** 函数名:     BT_SendBeatCommand
** 函数描述:   外设发送心跳请求指令
** 参数:       无
** 返回:       无
********************************************************************/
static void BT_SendBeatCommand(void)   
{
    STREAM_T *wstrm;
    
    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteBYTE_Strm(wstrm, BT_MAX_QUERY);                                       /* 链路维护时间 */
    YX_BLUETOOTH_DirSend(BT_UP_PE_CMD_BEAT_REQ, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
}

/*****************************************************************************
**  函数名:  BT_CMD_LinkReqAck
**  函数描述: 链接请求应答
**  参数:    [in] buf     :
**           [in] datalen :
**  返回:    无
*****************************************************************************/
static void BT_CMD_LinkReqAck(INT8U* buf, INT16U datalen)
{
    if (buf[0] == 0x01) {
        s_bt_tcb.ct_query = 0;
        s_bt_tcb.ct_overtime = 0;
        s_bt_tcb.status |= BT_STA_ON;                                                   /* MMI连接状态 */
        s_bt_first_link = TRUE;
        BT_SendBeatCommand();
        #if DEBUG_BT > 0
        printf_com("<**** 收到BT Link应答 ****>\r\n");
        #endif
        
        // 获取蓝牙信息
        getMainBtMsgCnt = 0;
        maxGetMainBtMsgCnt = 3;
        isGetMainBtMsg = TRUE;
        s_isMainBtSkVaild = FALSE;
    }
}

/*****************************************************************************
**  函数名:  BT_CMD_LinkReqAck
**  函数描述: 链路探寻请求应答
**  参数:    [in] buf     :
**           [in] datalen :
**  返回:    无
*****************************************************************************/
static void BT_CMD_BeatReqAck(INT8U* buf, INT16U datalen)
{
    if (buf[0] == 0x01) {
        s_bt_tcb.ct_query = 0;
        s_bt_tcb.ct_overtime = 0;
        s_bt_tcb.status |= BT_STA_ON;                                                       /* MMI连接状态 */
        #if DEBUG_BT > 0
        printf_com("<**** 收到BT beat应答 ****>\r\n");
        #endif        
    }
}

#if EN_BT_CARCTL_LOG_REPORT > 0
/*****************************************************************************
**  函数名:  BT_ReportCarCtrlLog
**  函数描述: 报告蓝牙车控日志
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_ReportCarCtrlLog(INT8U type, INT8U* data, INT16U datalen)
{
    INT8U i, ch;
    INT32U len, index;
    INT8U s_log_buf[128];
    
    len = 0;
    index = 0; 
    len = sprintf((char *)&s_log_buf[index], "[BT Log Car-Ctrl]:");
    index += len;
    if (datalen > (sizeof(s_log_buf) - index)) {
        datalen = sizeof(s_log_buf) - index;
    }
    for (i = 0; i < datalen; i++) {
        ch = *data++;
        s_log_buf[index++] = YX_HexToChar((ch >> 4) & 0x0F);
        s_log_buf[index++] = YX_HexToChar(ch & 0x0F);
        s_log_buf[index++] = ' ';
    }
    
    if (index > sizeof(s_log_buf)) {
        index = sizeof(s_log_buf);
    }    
    YX_MMI_ReportMcuLog(type, s_log_buf, index);
}

/*****************************************************************************
**  函数名:  BT_ReportCarCtrlLog
**  函数描述: 报告蓝牙车控日志
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_ReportCarCtrlResultLog(INT8U type, INT8U* data, INT16U datalen)
{
    INT8U i, ch;
    INT32U len, index;
    INT8U s_log_buf[128];
    
    len = 0;
    index = 0; 
    len = sprintf((char *)&s_log_buf[index], "[BT Log Car-Ctrl-result]:");
    index += len;
    if (datalen > (sizeof(s_log_buf) - index)) {
        datalen = sizeof(s_log_buf) - index;
    }
    for (i = 0; i < datalen; i++) {
        ch = *data++;
        s_log_buf[index++] = YX_HexToChar((ch >> 4) & 0x0F);
        s_log_buf[index++] = YX_HexToChar(ch & 0x0F);
        s_log_buf[index++] = ' ';
    }
    
    if (index > sizeof(s_log_buf)) {
        index = sizeof(s_log_buf);
    }    
    YX_MMI_ReportMcuLog(type, s_log_buf, index);
}

static void BT_ReportBtCarCtrlLog(INT8U log)
{
    INT32U len, index;
    INT8U s_log_buf[64];
    
    len = 0;
    index = 0; 
    len = sprintf((char *)&s_log_buf[index], "[BT Log Car-Ctrl]:(0x%x)\r\n",log);
    index += len;
    
    if (index > sizeof(s_log_buf)) {
        index = sizeof(s_log_buf);
    }    
    YX_MMI_ReportMcuLog(0x01, s_log_buf, index);
}

static void BT_ReportBtLinkLog(INT8U log)
{
    INT32U len, index;
    INT8U s_log_buf[64];
    
    len = 0;
    index = 0; 
    len = sprintf((char *)&s_log_buf[index], "[BT Log Bt-link]:(0x%x)\r\n",log);
    index += len;
    
    if (index > sizeof(s_log_buf)) {
        index = sizeof(s_log_buf);
    }    
    YX_MMI_ReportMcuLog(0x01, s_log_buf, index);
}
#endif

/*****************************************************************************
**  函数名:  BT_StartAnth
**  函数描述: 开始鉴权
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_StartAnth(void)
{
    INT8U      cmdMsg;
    TBOX_CMD_E cc_cmd;

    cc_cmd = TBOX4_BleConnectAuthorized;
    cmdMsg = 0x01;
    YX_CAR_CTRL_SetCommand(1, &cc_cmd, &cmdMsg);
    
    // 开启2秒认证窗口
    YX_CAR_CTRL_StartAnth();   

    #if EN_BT_CARCTL_LOG_REPORT > 0
    BT_ReportBtCarCtrlLog(0x05);    
    #endif
}

/*****************************************************************************
**  函数名:  BT_PollingCmd
**  函数描述: 发送polling指令
**  参数:    [in] cmd : 00:设防 01:解防 02:迎宾灯 03:ps
**  返回:    0x02:执行失败 0x01:执行成功
*****************************************************************************/
static INT8U BT_PollingCmd(INT8U cmd)
{
    INT8U result;

    result = 0x01;
    // 是否需要发送鉴权
    if ((s_bt_pos_msg.needAuth) && (cmd <= 0x03)) {
        s_bt_pos_msg.needAuth = FALSE;

        // 发送鉴权指令
        BT_StartAnth();
        
        #if DEBUG_BT > 0
        printf_com("<**** 蓝牙钥匙鉴权 ****\r\n");
        #endif    
        s_bt_pos_msg.cmd = cmd;
        s_bt_pos_msg.delaySendCmdCnt = 50;    // 发送鉴权500ms后发送指令
    } else {
        s_bt_pos_msg.cmd = cmd;
        //s_bt_pos_msg.delaySendCmdCnt = 0;

        if (s_bt_pos_msg.cmd <= 0x03) {
            if (s_bt_pos_msg.cmd == 0x00) {
                s_bt_pos_msg.delaySendCmdCnt = 0;
                YX_CAR_CTRL_UpdatePollingCmd(POLLING_CMD_LOCK);    // 设防
                #if EN_BT_CARCTL_LOG_REPORT > 0
                BT_ReportBtCarCtrlLog(0x10 | result);
                #endif  
            } else if (s_bt_pos_msg.cmd == 0x01) {
                s_bt_pos_msg.delaySendCmdCnt = 0;
                YX_CAR_CTRL_UpdatePollingCmd(POLLING_CMD_UNLOCK);    // 解防
                #if EN_BT_CARCTL_LOG_REPORT > 0
                BT_ReportBtCarCtrlLog(0x20 | result);
                #endif  
            } else if (s_bt_pos_msg.cmd == 0x02) {
                // 迎宾区
                YX_CAR_CTRL_UpdatePollingCmd(POLLING_CMD_POLLING);
                #if EN_BT_CARCTL_LOG_REPORT > 0
                BT_ReportBtCarCtrlLog(0x30 | result);
                #endif  
            } else if (s_bt_pos_msg.cmd == 0x03) {
                // PS区
                YX_NM_CarCtrlSetSleepFlag(TRUE);
            }
        } else {
            result = 0x02;
        }
    }

    return result;
}

/*****************************************************************************
**  函数名:  BT_CMD_CAR_CTRL
**  函数描述: 触控指令
**  参数:    [in] buf :
**           [in] len :
**  返回:    无
*****************************************************************************/
static void BT_CMD_CAR_CTRL(INT8U* buf, INT16U datalen)
{
    STREAM_T rstrm;
    INT8U cmd, len, opcode, result, newCmd, valLen;
    INT8U sendbuf[4];
    INT16U seq;
    INT8U cmdVal[8];
    INT8U  pollingSta;
    INT8U* p_swcfg;
    
    YX_InitStrm(&rstrm, buf, datalen);
    seq = YX_ReadHWORD_Strm(&rstrm);
    cmd = YX_ReadBYTE_Strm(&rstrm);
    len = YX_ReadBYTE_Strm(&rstrm);

    if (!cmd) {
        return;
    } else {
        if (cmd == 0x11) {    // 蓝牙钥匙polling指令
            if ((datalen != 5) || (len != 1)) {
                return;
            }
            #if EN_BT_CARCTL_LOG_REPORT > 0
            BT_ReportCarCtrlLog(0x01, buf, datalen);
            #endif

            // polling报文状态
            pollingSta = YX_CAR_CTRL_GetPollingEnSta();
            p_swcfg = YX_UDS_DID_GetDidData(DID_NUM_7401, &len);
            opcode = YX_ReadBYTE_Strm(&rstrm);
            
            if (((opcode == 0x00) || (opcode == 0x01)) && (pollingSta == 0x01) && (p_swcfg[1] & 0x10)) {
                // 解锁闭锁
                result = BT_PollingCmd(opcode);
                sendbuf[0] = seq >> 8;
                sendbuf[1] = seq;
                sendbuf[2] = cmd;
                sendbuf[3] = result;
                #if EN_BT_CARCTL_LOG_REPORT > 0
                BT_ReportBtCarCtrlLog(0x01);
                #endif
            } else if ((opcode == 0x02) && (pollingSta == 0x01) && (p_swcfg[1] & 0x08)) {
                // 迎宾
                result = BT_PollingCmd(opcode);
                sendbuf[0] = seq >> 8;
                sendbuf[1] = seq;
                sendbuf[2] = cmd;
                sendbuf[3] = result;
                #if EN_BT_CARCTL_LOG_REPORT > 0
                BT_ReportBtCarCtrlLog(0x02);
                #endif                
            } else if (opcode == 0x03) {
                // PS
                result = BT_PollingCmd(opcode);
                sendbuf[0] = seq >> 8;
                sendbuf[1] = seq;
                sendbuf[2] = cmd;
                sendbuf[3] = result;
                #if EN_BT_CARCTL_LOG_REPORT > 0
                BT_ReportBtCarCtrlLog(0x03);
                #endif                
            } else {
                result = 0x02;    // 失败
                sendbuf[0] = seq >> 8;
                sendbuf[1] = seq;
                sendbuf[2] = cmd;
                sendbuf[3] = result;    
                YX_CAR_CTRL_UpdatePollingCmd(POLLING_CMD_NO_CMD);
                #if EN_BT_CARCTL_LOG_REPORT > 0
                BT_ReportBtCarCtrlLog(0x04);
                #endif    
            }

            // 蓝牙车控延时5分钟休眠
            BT_CarCtrlSetDelaySleep();
 
            YX_BLUETOOTH_DirSend(BT_UP_PE_ACK_CAR_CTRL_REQ, sendbuf, 4);
            return;
        } else {
            if ((cmd > MAX_BT_CAR_CTRL_TYPE) && (cmd != 0x10)) {
                return;
            }
        }
    }
    
    if ((datalen != 5) || (len != 1)) {
        return;
    }

    if (cmd == 0x10) {
        newCmd = c_cmdChangeMap[10 - 1];
    } else {
        newCmd = c_cmdChangeMap[cmd - 1];
    }
    
    opcode = YX_ReadBYTE_Strm(&rstrm);
    valLen = 1;
    if (cmd == 0x08) {    // 空气净化
        if (opcode == 0x00) {
            // 关闭
            cmdVal[0] = 0x06;
        } else {
            // 开启
            cmdVal[0] = 0x05;
        }
    } else if ((cmd == 0x09) || (cmd == 0x10)) {
        if (cmd == 0x09) {
            cmdVal[0] = 0x00;    // 主驾驶
        } else {
            cmdVal[0] = 0x01;    // 副驾驶
        }
    
        if (opcode == 0x00) {           // 加热关闭
            cmdVal[1] = 0x00;
            cmdVal[2] = 0x04;           // off
        } else if (opcode == 0x01) {    // 加热开启
            cmdVal[1] = 0x00;
            cmdVal[2] = 0x02;           // level2
        } else if (opcode == 0x02) {    // 通风关闭
            cmdVal[1] = 0x01;
            cmdVal[2] = 0x04;           // off
        } else if (opcode == 0x03) {    // 通风开启
            cmdVal[1] = 0x01;
            cmdVal[2] = 0x02;           // level2
        } else {
            return;
        }
        valLen = 3;
    } else {
        cmdVal[0] = opcode;
    }
    
    // 蓝牙车控延时5分钟休眠
    BT_CarCtrlSetDelaySleep();  
    
    result = YX_CAR_CTRL_TYPE_SetComand(BT_CAR_CTRL_CAN_CH, seq, CMD_SRC_BT, newCmd, cmdVal, valLen); 

    sendbuf[0] = seq >> 8;
    sendbuf[1] = seq;
    sendbuf[2] = cmd;
    sendbuf[3] = result;
    YX_BLUETOOTH_DirSend(BT_UP_PE_ACK_CAR_CTRL_REQ, sendbuf, 4);

    #if EN_BT_CARCTL_LOG_REPORT > 0
    BT_ReportCarCtrlLog(0x01, buf, datalen);
    #endif
}

/*****************************************************************************
**  函数名:  BT_CMD_DTC
**  函数描述: 蓝牙故障码
**  参数:    [in] buf :
**           [in] len :
**  返回:    无
*****************************************************************************/
static void BT_CMD_GetDTC(INT8U* buf, INT16U datalen)
{
    STREAM_T rstrm;
    INT8U result, i, dtc_code, dtc_status; 
    INT16U num;
    
    YX_InitStrm(&rstrm, buf, datalen);
    num = YX_ReadBYTE_Strm(&rstrm);

    if (datalen != ((num * 2) + 1)) {
        return;
    }

    result = 0x01;
    
    for (i = 0; i < num; i++) {
        dtc_code   = YX_ReadBYTE_Strm(&rstrm);
        dtc_status = YX_ReadBYTE_Strm(&rstrm);

        if (dtc_code > 0x05) {
            result = 0x02;
            break;
        } else {
            YX_UDS_DTC_BTUpdateDtcStatus(dtc_code, dtc_status);
        }
    }

    YX_BLUETOOTH_DirSend(BT_UP_PE_ACK_DTC_REQ, &result, 1);    
}

/*****************************************************************************
**  函数名:  BT_ACK_McuSetPara
**  函数描述: MCU设置蓝牙参数应答
**  参数:    [in] buf     :
**           [in] datalen :
**  返回:    无
*****************************************************************************/
static void BT_ACK_McuSetPara(INT8U* buf, INT16U datalen)    
{
    STREAM_T rstrm;
    INT8U type, pos, result;
    
    YX_InitStrm(&rstrm, buf, datalen);
    type = YX_ReadBYTE_Strm(&rstrm);
    pos = YX_ReadBYTE_Strm(&rstrm);
    result = YX_ReadBYTE_Strm(&rstrm);
    result = result;
    
    debug_printf_2_mpu("BT Ack:type:%d pos:%d result:%d", type, pos, result);
    
    if ((type == 0x00) || (type > 0x03)) {
        return;
    }
    if ((pos == 0x00) || (pos > 0x04)) {
        return;
    }    
 

    switch (type) {
        case 0x01:  // SN码
            
            break;
            
        case 0x02:  // 图号
            
            break;
            
        case 0x03:  // 密钥

            break;
    }
}

/*****************************************************************************
**  函数名:  BT_ACK_McuGetPara
**  函数描述: MCU获取蓝牙参数
**  参数:    [in] buf     :
**           [in] datalen :
**  返回:    无
*****************************************************************************/
static void BT_ACK_McuGetPara(INT8U* buf, INT16U datalen)    
{
    STREAM_T rstrm;
    INT8U type, pos, len, didLen, i, j;
    INT8U* pTmp;
    
    YX_InitStrm(&rstrm, buf, datalen);
    type = YX_ReadBYTE_Strm(&rstrm);
    pos = YX_ReadBYTE_Strm(&rstrm);
    len = YX_ReadBYTE_Strm(&rstrm);
    #if DEBUG_BT > 0
    printf_com("\r\n<type:0x%x, pos:0x%x, len:0x%x>\r\n", type, pos, len);
    printf_hex(buf, datalen);
    #endif   
    
    #if DEBUG_BT > 0
    printf_com("\r\n蓝牙应答查询参数结果<type:0x%x, pos:0x%x, len:0x%x>\r\n", type, pos, len);
    printf_hex(buf, datalen);
    #endif   
    
    if ((type == 0x00) || (type > 0x09)) {
        return;
    }
    if ((pos == 0x00) || (pos > 0x04)) {
        return;
    }    
 

    switch (type) {
        case 0x01:  // SN码
            YX_MMI_ExtProtocol_GetPara(PARA_PART_DEVID, pos, YX_GetStrmPtr(&rstrm), len);
            break;
            
        case 0x02:  // 图号
            YX_MMI_ExtProtocol_GetPara(PARA_PART_DRAW_NUM, pos, YX_GetStrmPtr(&rstrm), len);
            break;
            
        case 0x03:  // 密钥
            YX_MMI_ExtProtocol_GetPara(PARA_PART_SKEY, pos, YX_GetStrmPtr(&rstrm), len);
            if (len == 64) {
                // 判断是否全0
                for (i = 0; i < 64; i++) {
                    if (buf[3 + i] != 0x00) {
                        break;
                    }
                }
                if (i == 64) {
                    // 密钥无效
                    s_isMainBtSkVaild = FALSE;
                    return;
                }
                
                // 判断是否全0xff
                for (i = 0; i < 64; i++) {
                    if (buf[3 + i] != 0xff) {
                        break;
                    }
                }
                if (i == 64) {
                    // 密钥无效
                    s_isMainBtSkVaild = FALSE;
                    return;
                }  
                // 密钥有效
                s_isMainBtSkVaild = TRUE;
            } else {
                s_isMainBtSkVaild = FALSE;
            }
            break;
            
        case 0x04:  // 软件版本
            YX_MMI_ExtProtocol_GetPara(PARA_PART_SOFT_VER, pos, YX_GetStrmPtr(&rstrm), len);
            didLen = 0;
            pTmp = YX_UDS_DID_GetDidData(DID_NUM_743E, &didLen);
            if (len >= 12) {
                len = 12;
            }
            YX_MEMCPY(&pTmp[35], len, &buf[3], len);
            break;
            
        case 0x05:  // 硬件版本
            YX_MMI_ExtProtocol_GetPara(PARA_PART_HARD_VER, pos, YX_GetStrmPtr(&rstrm), len);
            didLen = 0;
            pTmp = YX_UDS_DID_GetDidData(DID_NUM_743E, &didLen);
            if (len >= 12) {
                len = 12;
            }
            YX_MEMCPY(&pTmp[23], len, &buf[3], len);           
            break; 
            
        case 0x06:  // MAC地址
            YX_MMI_ExtProtocol_GetPara(PARA_PART_BT_MAC, pos, YX_GetStrmPtr(&rstrm), len);
            if (len == 6) {
                j = 0;
                didLen = 0;
                pTmp = YX_UDS_DID_GetDidData(DID_NUM_743E, &didLen);
                for (i = 0; i < 17; ) {
                    if ((i == 2) || (i == 5) || (i == 8) || (i == 11) || (i == 14)) {
                        pTmp[i] = ':';
                        i++;
                    } else {
                        pTmp[i++] = YX_HexToChar(buf[3 + j] >> 4);
                        pTmp[i++] = YX_HexToChar(buf[3 + j]);
                        j++;
                        
                    }
                }  
            }
            break;  
        case 0x07: // 蓝牙内部版本号
            YX_MMI_ExtProtocol_GetPara(PARA_PART_BT_IN_VER, pos, YX_GetStrmPtr(&rstrm), len);
            break;    

        case 0x08:// 银基SDK版本
            didLen = 0;
            pTmp = YX_UDS_DID_GetDidData(DID_NUM_743E, &didLen);
            if (len > 6) {
                len = 6;
            } 
            YX_MEMCPY(&pTmp[17], len, &buf[3], len);                
            break;
    }

}

#if 1

extern GPS_STATUS_T* YX_MMI_ExtProtocol_GetGpsStatus(void);
extern GPS_VAL_T* YX_MMI_ExtProtocol_GetGpsVal(void);

/*****************************************************************************
**  函数名:  BT_UpDateMcuStatus
**  函数描述: 上报MCU状态
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_UpDateMcuStatus(void)
{
    INT8U* pData;
    INT8U len;
    STREAM_T* wstrm;
    CAR_BODY_STATSU_T* getSta;
    BOOLEAN curAccStatus;
    static BOOLEAN preAccStatus = FALSE;    
    static INT16U reportPeriod = 0;
    INT8U  pollingSta, temp;
    INT16U tmp16Bit = 0;
    GPS_STATUS_T* gps_sta;
    GPS_VAL_T* gps_val;

    curAccStatus = DAL_INPUT_ReadFilterStatus(IPT_ACC);
    
    // ACC变化后，立刻上报acc状态
    if (preAccStatus != curAccStatus) {
        preAccStatus = curAccStatus;
        wstrm = YX_STREAM_GetBufferStream();
        // 个数
        YX_WriteBYTE_Strm(wstrm, 0x01);
        // 类型(ACC)
        YX_WriteBYTE_Strm(wstrm, 0x09); 
        // 长度
        YX_WriteBYTE_Strm(wstrm, 1); 
        // 数据内容
        YX_WriteBYTE_Strm(wstrm, curAccStatus);  
        
        YX_BLUETOOTH_DirSend(BT_UP_PE_CMD_MCU_STATUS_REPORT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));          
    }

    // 2秒上报1次实时状态
    if (reportPeriod++ >= 200) {
        reportPeriod = 0;

        wstrm = YX_STREAM_GetBufferStream();
        
        getSta = YX_CAR_CTRL_GetCarBodySta();
        
        // 个数
        YX_WriteBYTE_Strm(wstrm, 0x0c);
        
        // 类型
        YX_WriteBYTE_Strm(wstrm, 0x01); 
        pData = (INT8U*)getSta->leftOil;
        len = sizeof(getSta->leftOil);
        // 长度
        YX_WriteBYTE_Strm(wstrm, len); 
        // 数据内容
        YX_WriteDATA_Strm(wstrm, pData, len);

        // 类型
        YX_WriteBYTE_Strm(wstrm, 0x02); 
        pData = getSta->resOdo;
        len = sizeof(getSta->resOdo);
        // 长度
        YX_WriteBYTE_Strm(wstrm, len); 
        // 数据内容
        YX_WriteDATA_Strm(wstrm, pData, len);

        // 类型
        YX_WriteBYTE_Strm(wstrm, 0x03); 
        pData = getSta->totalOdo;
        len = sizeof(getSta->totalOdo);
        // 长度
        YX_WriteBYTE_Strm(wstrm, len); 
        // 数据内容
        YX_WriteDATA_Strm(wstrm, pData, len);

        // 类型
        YX_WriteBYTE_Strm(wstrm, 0x04); 
        pData = getSta->doorSta;
        len = sizeof(getSta->doorSta);
        // 长度
        YX_WriteBYTE_Strm(wstrm, len); 
        // 数据内容
        YX_WriteBYTE_Strm(wstrm, pData[1]);
        YX_WriteBYTE_Strm(wstrm, pData[0]);
        //YX_WriteDATA_Strm(wstrm, pData, len);        

        // 类型
        YX_WriteBYTE_Strm(wstrm, 0x05); 
        pData = getSta->tirePressSta;
        len = sizeof(getSta->tirePressSta);
        // 长度
        YX_WriteBYTE_Strm(wstrm, len); 
        // 数据内容
        YX_WriteDATA_Strm(wstrm, pData, len);

        // 类型
        YX_WriteBYTE_Strm(wstrm, 0x06); 
        pData = getSta->winSta;
        len = sizeof(getSta->winSta);
        // 长度
        YX_WriteBYTE_Strm(wstrm, len); 
        // 数据内容
        YX_WriteDATA_Strm(wstrm, pData, len);

        // 类型
        YX_WriteBYTE_Strm(wstrm, 0x07); 
        pData = getSta->lightSta.data;
        len = sizeof(getSta->lightSta.data);
        // 长度
        YX_WriteBYTE_Strm(wstrm, len); 
        // 数据内容
        //YX_WriteDATA_Strm(wstrm, pData, len);
        YX_WriteBYTE_Strm(wstrm, pData[4]);
        YX_WriteBYTE_Strm(wstrm, pData[3]);
        YX_WriteBYTE_Strm(wstrm, pData[2]);
        YX_WriteBYTE_Strm(wstrm, pData[1]);
        YX_WriteBYTE_Strm(wstrm, pData[0]);

        // 类型
        YX_WriteBYTE_Strm(wstrm, 0x08); 
        pData = getSta->ctrlSta;
        len = sizeof(getSta->ctrlSta);
        // 长度
        YX_WriteBYTE_Strm(wstrm, len); 
        // 数据内容
        //YX_WriteDATA_Strm(wstrm, pData, len);    
        YX_WriteBYTE_Strm(wstrm, pData[1]);
        YX_WriteBYTE_Strm(wstrm, pData[0]);

        // 类型(ACC)
        YX_WriteBYTE_Strm(wstrm, 0x09); 
        // 长度
        YX_WriteBYTE_Strm(wstrm, 1); 
        // 数据内容
        YX_WriteBYTE_Strm(wstrm, curAccStatus);  

        // 类型Polling状态
        temp  = YX_CAR_CTRL_GetPollingEnSta();
        pData = YX_UDS_DID_GetDidData(DID_NUM_7401, &len);     
        pollingSta = 0x00;
        if (pData[1] & 0x08) {
            pollingSta |= 0x01;
        }
        if (pData[1] & 0x10) {
            pollingSta |= 0x02;
        }       
        if (temp == 0x01) {
            pollingSta |= 0x04;
        }

        YX_WriteBYTE_Strm(wstrm, 0x0A); 
        // 长度
        YX_WriteBYTE_Strm(wstrm, 1); 
        // 数据内容
        YX_WriteBYTE_Strm(wstrm, pollingSta);  

        YX_CART_CTRL_UpdateChargeStatus();
        YX_WriteBYTE_Strm(wstrm, 0x0B); 
        pData = getSta->carStaEle;
        len = sizeof(getSta->carStaEle);
        // 长度
        YX_WriteBYTE_Strm(wstrm, 11);//len); 
        // 数据内容
        //YX_WriteDATA_Strm(wstrm, pData, len);
        YX_WriteBYTE_Strm(wstrm, getSta->carStaEle[1]);
        YX_WriteBYTE_Strm(wstrm, getSta->carStaEle[0]);
        YX_WriteBYTE_Strm(wstrm, (getSta->carStaEle[2]) << 1);    // (??????)??1bit,?????2,?????0.5%
        tmp16Bit = 0;
        tmp16Bit = getSta->carStaEle[3];
        tmp16Bit <<= 8;
        tmp16Bit |= getSta->carStaEle[4];
        //tmp16Bit *= 3; 
        // ??3,??????min
        tmp16Bit >>= 6;
        YX_WriteHWORD_Strm(wstrm, tmp16Bit);                      // (??????)
        
        tmp16Bit = 0;
        tmp16Bit = getSta->carStaEle[5];
        tmp16Bit <<= 8;
        tmp16Bit |= getSta->carStaEle[6];
        //tmp16Bit >>= 6;                                           
        YX_WriteHWORD_Strm(wstrm, tmp16Bit);                      // ??????(??)

        tmp16Bit = getSta->carStaEle[7];
        tmp16Bit <<= 8;
        tmp16Bit |= getSta->carStaEle[8];
        tmp16Bit >>= 4;                                           
        YX_WriteHWORD_Strm(wstrm, tmp16Bit);                      // ??????(WLTC)
        
        tmp16Bit = getSta->carStaEle[9];
        tmp16Bit <<= 8;
        tmp16Bit |= getSta->carStaEle[10];
        tmp16Bit >>= 6;                                           
        YX_WriteHWORD_Strm(wstrm, tmp16Bit);                      // ??????(CLTC)            
        
        /**** ???? ****/
        // ??
        YX_WriteBYTE_Strm(wstrm, 0x0c); 
        // ??
        YX_WriteBYTE_Strm(wstrm, 9); 
        // ????
        gps_sta = YX_MMI_ExtProtocol_GetGpsStatus();
        gps_val = YX_MMI_ExtProtocol_GetGpsVal();
        temp = 0;
        // ????
        if ((gps_sta->TBOX_GPS_Location == 0x01) || (gps_sta->TBOX_GPS_Location == 0x02)) {
            temp |= 0x01;
        }
        // ????
        if (gps_sta->TBOX_GPS_LongitudeType) {
            temp |= 0x02;
        } 
        // ????
        if (gps_val->TBOX_GPS_LatitudeType) {
            temp |= 0x04;
        } 
        YX_WriteBYTE_Strm(wstrm, temp); 
        // ??
        YX_WriteLONG_Strm(wstrm, gps_sta->TBOX_GPS_Longitude);
        // ??
        YX_WriteLONG_Strm(wstrm, gps_val->TBOX_GPS_Latitude);        
        
        
        #if DEBUG_BT > 0
        printf_com("<**** 上报车身状态给主蓝牙 ****>\r\n");
        printf_hex(YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
        #endif
        YX_BLUETOOTH_DirSend(BT_UP_PE_CMD_MCU_STATUS_REPORT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));  
    }
}

/*****************************************************************************
**  函数名:  BT_BtPosMsgHdl
**  函数描述: 蓝牙位置信息处理
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_BtPosMsgHdl(void)
{  
    BOOLEAN curAccStatus, curBcmStatus;
    static INT8U accStatus = 0xFF;
    static INT8U bcmStstus = 0xFF;
    
    curAccStatus = DAL_INPUT_ReadFilterStatus(IPT_ACC);
    if (accStatus != curAccStatus) {
        accStatus = curAccStatus;
        #if 0
        if (!curAccStatus) {
            // 表示从ACC ON到OFF，需要重新鉴权
            #if 0
            s_bt_pos_msg.needAuth = TRUE;
            s_bt_pos_msg.pollingCnt = 0;            
            #else
            s_bt_pos_msg.pollingCnt = 0; 
            // 网络休眠后，保留需要鉴权标志，等蓝牙发送车控报文后再鉴权
            if (YX_NM_SleepStatus()) {    
                // 需要重新鉴权
                s_bt_pos_msg.needAuth = TRUE;
            } else {
                BT_StartAnth();
            }            
            #endif
        } else {
            // 一次点火循环重新开始polling操作
            s_bt_pos_msg.pollingCnt = 0;
        }
        #else
        s_bt_pos_msg.pollingCnt = 0; 
        // 网络休眠后，保留需要鉴权标志，等蓝牙发送车控报文后再鉴权
        if (YX_NM_SleepStatus()) {    
            // 需要重新鉴权
            s_bt_pos_msg.needAuth = TRUE;
        } else {
            BT_StartAnth();
        }                      
        #endif
    }

    curBcmStatus = YX_CAR_CTRL_TYPE_GetBcmStatus();
    if (bcmStstus != curBcmStatus) {
        bcmStstus = curBcmStatus;
        if (!curBcmStatus) {
            // BCM断开，需要重新鉴权
            #if 0
            s_bt_pos_msg.needAuth = TRUE;
            s_bt_pos_msg.pollingCnt = 0;
            #else
            if (DAL_INPUT_ReadInstantStatus(IPT_ACC)) {
                s_bt_pos_msg.pollingCnt = 0; 
                // 网络休眠后，保留需要鉴权标志，等蓝牙发送车控报文后再鉴权
                if (YX_NM_SleepStatus()) {    
                    // 需要重新鉴权
                    s_bt_pos_msg.needAuth = TRUE;
                } else {
                    BT_StartAnth();
                }  
            }
            #endif
        }
    }    

    // 延迟发送指令
    if (s_bt_pos_msg.delaySendCmdCnt) {
        s_bt_pos_msg.delaySendCmdCnt--;
        if (!s_bt_pos_msg.delaySendCmdCnt) {
            if (1 /* YX_CAR_CTRL_GetPepsRzStatus() == 0x01 */) {
                if (s_bt_pos_msg.cmd == 0x00) {           // 设防
                    YX_CAR_CTRL_UpdatePollingCmd(POLLING_CMD_LOCK);
                } else if (s_bt_pos_msg.cmd == 0x01) {    // 解防
                    YX_CAR_CTRL_UpdatePollingCmd(POLLING_CMD_UNLOCK);
                } else if (s_bt_pos_msg.cmd == 0x02) {    // 迎宾灯
                    YX_CAR_CTRL_UpdatePollingCmd(POLLING_CMD_POLLING);
                }
            }
        }
    }

    // 试实状态上报
    if (YX_BT_MMI_IsON()) {
        BT_UpDateMcuStatus();
    }

}

static BT_POS_MSG_E s_ble_location_cur, s_ble_location_pre;

/*****************************************************************************
**  函数名:  BT_UpdateBtPosMsg
**  函数描述: 更新位置信息
**  参数:    [in] newPosMsg :
**  返回:    无
*****************************************************************************/
static void BT_UpdateBtPosMsg(BT_POS_MSG_E newPosMsg)
{
    INT8U  pollingSta, len;
    INT8U* p_swcfg;

    s_ble_location_cur = newPosMsg;
    if ((s_ble_location_cur == BT_POS_MSG_STARTUP) && (s_ble_location_pre != BT_POS_MSG_STARTUP)) { //判定为断连
        pollingSta = YX_CAR_CTRL_GetPollingEnSta();
        p_swcfg = YX_UDS_DID_GetDidData(DID_NUM_7401, &len);
        
        if ((pollingSta == 0x01) && (p_swcfg[1] & 0x10)) {
            BT_PollingCmd(0);
            BT_CarCtrlSetDelaySleep();
        }
    }
    s_ble_location_pre = s_ble_location_cur;

    // 更新BT位置报文
    YX_CAR_CTRL_UpdateBtPosMsg(newPosMsg);      

}

/*****************************************************************************
**  函数名   : BT_CMD_GetBtPos
**  函数描述 : 获取蓝牙位置信息
**  参数     : [in] buf     :
**             [in] datalen :
**  返回     : 无
*****************************************************************************/
static void BT_CMD_GetBtPos(INT8U* buf, INT16U datalen)    
{
    STREAM_T rstrm;
    INT8U ackTemp[2];
    INT8U type, posMsg, len, linkMsg;
    
    YX_InitStrm(&rstrm, buf, datalen);
    type = YX_ReadBYTE_Strm(&rstrm);    
    len  = YX_ReadBYTE_Strm(&rstrm);
    ackTemp[0] = type;
    ackTemp[1] = 0x02;
    
    if (type == 0x01) {    // 蓝牙位置信息
        if (len == 0x01) {
            posMsg = YX_ReadBYTE_Strm(&rstrm);
            if (posMsg < BT_POS_MSG_MAX) {
                // 更新位置信息
                BT_UpdateBtPosMsg(posMsg);
                
                ackTemp[1] = 0x01;
                YX_BLUETOOTH_DirSend(BT_UP_PE_ACK_POS, ackTemp, 2);
                return;
            }
        }
    } else if (type == 0x02) {    // 蓝牙与APP连接通知
        if (len == 0x01) {
            linkMsg = YX_ReadBYTE_Strm(&rstrm);
            if (linkMsg == 0x01) {
                if (YX_NM_SleepStatus()) {    // 网络休眠后，保留需要鉴权标志，等蓝牙发送车控报文后再鉴权
                    // 需要重新鉴权
                    s_bt_pos_msg.needAuth = TRUE;
                    
                    #if EN_BT_CARCTL_LOG_REPORT > 0
                    BT_ReportBtLinkLog(0x01);
                    #endif
                } else {
                    BT_StartAnth();
                    
                    #if EN_BT_CARCTL_LOG_REPORT > 0
                    BT_ReportBtLinkLog(0x02);
                    #endif
                }
            }
        }
    }
    YX_BLUETOOTH_DirSend(BT_UP_PE_ACK_POS, ackTemp, 2);
}

/*****************************************************************************
**  函数名   : BT_ACK_BT_CTRL_REQ
**  函数描述 : 蓝牙操作请求应答
**  参数     : [in] buf     :
**             [in] datalen :
**  返回     : 无
*****************************************************************************/
static void BT_ACK_BT_CTRL_REQ(INT8U* buf, INT16U datalen)    
{
    if (datalen != 1) return;

    YX_MMI_ExtProtocl_GetBtCtrlReqResult(0x01, buf[0]);
}

/*****************************************************************************
**  函数名   : BT_ACK_BT_DATA_UP
**  函数描述 : 蓝牙数据透传上行
**  参数     : [in] buf     :
**             [in] datalen :
**  返回     : 无
*****************************************************************************/
static void BT_ACK_BT_DATA_UP(INT8U* buf, INT16U datalen)    
{
    INT16U len;

    if (datalen <= 2) return;
    
    len = YX_BigEndModeToHWord(buf);

    YX_MMI_ExtProtocol_BtDataUpload(0x01, &buf[2], len);
}

#endif

// 接收指令列表
const STRCMD CmdTbl[] = {
    {BT_DN_PE_ACK_LINK_REQ,         BT_CMD_LinkReqAck},    // 上电链接
    {BT_DN_PE_ACK_BEAT_REQ,         BT_CMD_BeatReqAck},    // 链路探寻
    {BT_DN_PE_CMD_CAR_CTRL_REQ,     BT_CMD_CAR_CTRL  },    // 车控指令
    {BT_DN_PE_CMD_DTC_REQ,          BT_CMD_GetDTC    },    // 获取蓝牙故障码
    #if EN_LIN_DRV > 0
    {BT_DN_PE_CMD_LIN_REQ,          BT_CMD_LinData   },    // LIN数据透传
    #endif
    {BT_DN_PE_ACK_MCU_SET_PARA,     BT_ACK_McuSetPara},    // MCU设置蓝牙参数
    {BT_DN_PE_ACK_MCU_GET_PARA,     BT_ACK_McuGetPara},    // MCU获取蓝牙参数
    {BT_DN_PE_CMD_POS,              BT_CMD_GetBtPos  },    // 获取蓝牙位置信息

    // 蓝牙升级
    {BT_DN_PE_ACK_BT_CTRL_REQ,      BT_ACK_BT_CTRL_REQ },
    {BT_DN_PE_ACK_BT_DATA_UP,       BT_ACK_BT_DATA_UP  },
    {0xFF,                          NULL}
};

/*****************************************************************************
**  函数名:  BT_PowerManProc
**  函数描述: 蓝牙电源管理
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_PowerManProc(void)
{
    static INT8U one_msec_cnt = 0;
    
    // 100ms秒计时
    if (++one_msec_cnt >= 10) {
        one_msec_cnt = 0;
        
        if (s_bt_pwr.timeCnt) {
            s_bt_pwr.timeCnt--;
        }
        switch (s_bt_pwr.step) {
            case BT_PWR_STEP_INIT:
                if (s_bt_pwr.timeCnt == 0) {
                    DAL_GPIO_InitBTSAVE();
                    DAL_GPIO_InitBTWAKE();
                    // 从机选择io初始化
                    DAL_GPIO_InitBM_BECT1();
                    DAL_GPIO_InitBM_BECT2();
                    DAL_GPIO_InitBM_BECT3();
                    // LIN电源控制初始化
                    DAL_GPIO_InitLinSave();
                    DAL_GPIO_InitLinSLPN();
                    
                    s_bt_pwr.timeCnt = 2; // 200ms
                    s_bt_pwr.step = BT_PWR_STEP_CLOSE;
                    #if DEBUG_BT > 0
                    printf_com("[BT: (init -> close)]\r\n");
                    #endif
                }
                break;

            case BT_PWR_STEP_CLOSE:
                if (s_bt_pwr.timeCnt == 0) {
                    BT_UartClose();
                    DAL_GPIO_PulldownBTSAVE();
                    DAL_GPIO_PulldownBTWAKE();
                    #if EN_LIN_DRV > 0
                    // 关闭LIN
                    BT_LinEnable(FALSE);
                    #endif
                    
                    s_bt_pwr.timeCnt = 5; // 500ms
                    s_bt_pwr.step = BT_PWR_STEP_OPEN;
                    #if DEBUG_BT > 0
                    printf_com("[BT: (close -> open)]\r\n");
                    #endif                    
                }
                break;
                
            case BT_PWR_STEP_OPEN:
                if (s_bt_pwr.timeCnt == 0) {
                    BT_UartOpen();
                    DAL_GPIO_PullupBTSAVE();
                    DAL_GPIO_PullupBTWAKE();
                    #if EN_LIN_DRV > 0
                    // 打开LIN
                    BT_LinEnable(TRUE);
                    #endif
                    
                    s_bt_pwr.timeCnt = 1; // 100ms
                    s_bt_pwr.step = BT_PWR_STEP_OVER;
                    #if DEBUG_BT > 0
                    printf_com("[BT: (open -> over)]\r\n");
                    #endif                      
                }
                break;
                
            case BT_PWR_STEP_OVER:
                break;
            default:
                break;
        }
    }    
}

/*****************************************************************************
**  函数名:  BT_PowerReset
**  函数描述: 复位蓝牙电源
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_PowerReset(void)
{
    s_bt_pwr.timeCnt = 0;
    s_bt_pwr.step = BT_PWR_STEP_INIT;
}

/*******************************************************************
** 函数名:     BT_LinkTmrProc
** 函数描述:   链路探寻定时器
** 参数:       [in] pdata：定时器特征值
** 返回:       无
********************************************************************/
static void BT_LinkProc(void)
{
    INT16U timeout;
    static INT8U one_sec_cnt = 0;

    if (!s_bt_link_tmr_start) return;

    // 1秒计时
    if (++one_sec_cnt >= 100) {
        one_sec_cnt = 0;
        
        if (!YX_BT_MMI_IsON()) {
            BT_SendSetupLinkCommand();
            #if DEBUG_BT > 0
            printf_com("[BT: (链路请求)]\r\n");
            #endif            
        } else {
            if (++s_bt_tcb.ct_query >= BT_MAX_QUERY) {                                   /* 心跳发送周期 */
                s_bt_tcb.ct_query = 0;
                BT_SendBeatCommand();
                #if DEBUG_BT > 0
                printf_com("[BT: (心跳请求)]\r\n");
                #endif                
            }
            
        }
        
        if (s_bt_first_link) {
            timeout = BT_MAX_OVERTIME_NOFIRST;
        } else {
            timeout = BT_MAX_OVERTIME_FIRST;
        }
        
        if (++s_bt_tcb.ct_overtime >= timeout) {                                       /* 链路维护超时 */
            s_bt_tcb.status &= (~BT_STA_ON);
            s_bt_tcb.ct_query = 0;
            s_bt_tcb.ct_overtime = 0;
            BT_PowerReset();
            #if DEBUG_BT > 0
            printf_com("[BT: (重启蓝牙)]\r\n");
            #endif            
        } else if (s_bt_tcb.ct_overtime == timeout - 10) {
            BT_UartOpen();
            #if DEBUG_BT > 0
            printf_com("[BT: (重启蓝牙通讯串口)]\r\n");
            #endif
        }        
    }
}

/*******************************************************************
** 函数名:     BT_CommandHdl
** 函数描述:   命令处理
** 参数:       无
** 返回:       无
********************************************************************/
static void BT_CommandHdl(INT8U *ptr, INT16U len, const STRCMD *pCmd)
{
    INT8U i, cmd;

    #if DEBUG_BT > 1
    printf_com("<接收, 长度(%d):", len);
    printf_hex(false, ptr, len);
    printf_com(">\r\n");
    #endif

    cmd = *ptr;
    ptr = ptr + 3;    // 指向消息内容

    for(i = 0; i < 0xFF; i++) {
        if (pCmd[i].codevalue == 0xFF) {
            break;
        }
        if (cmd == pCmd[i].codevalue) {
            if (pCmd[i].codefunc != NULL) {
                pCmd[i].codefunc(ptr, len);
            }
            break;
        }
    }
}

/*****************************************************************************
**  函数名:  BT_GetMainBtMsg
**  函数描述: 获取蓝牙信息
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_GetMainBtMsg(void)
{
    // 获取蓝牙信息
    if (isGetMainBtMsg) {
        if (getMainBtMsgCnt == 5) {
            YX_BT_GetBtPara(0x03, 0x01);//获取密钥
        } else if (getMainBtMsgCnt == 10) {
            YX_BT_GetBtPara(0x04, 0x01);//获取软件版本
        } else if (getMainBtMsgCnt == 15) {
            YX_BT_GetBtPara(0x05, 0x01);//获取硬件版本
        } else if (getMainBtMsgCnt == 20) {
            YX_BT_GetBtPara(0x06, 0x01);//获MAC地址
        } else if (getMainBtMsgCnt == 25) {
            YX_BT_GetBtPara(0x08, 0x01);//获银基SDK版本
        } 
        
        if (++getMainBtMsgCnt >= 50) {
            getMainBtMsgCnt = 0;
            if (maxGetMainBtMsgCnt) {
                maxGetMainBtMsgCnt--;
                if (maxGetMainBtMsgCnt == 0) {
                    isGetMainBtMsg = FALSE;
                }
            } 
        }
    }
}

#if EN_BT_RECV_AN > 0
/*******************************************************************
** 函数名:     HdlRecvData
** 函数描述:   MMI调度屏协议处理
** 参数:       [in] ptr : 数据(从校验字段开始)
** 返回:       无
********************************************************************/
static void HdlRecvData(INT8U *ptr, INT16U len)
{
    //INT8U type;
    INT8U pro_ver;
    INT16U datalen;

    /* 协议版本 */
    pro_ver = *(ptr + 2);
    
    /* 命令类型 */
    //type = *(ptr + 3);
    
    /* 消息长度 */
    datalen = *(ptr + 4);
    datalen <<= 8;
    datalen |= *(ptr + 5);

    /* 判断协议版本、长度是否正确 */
    if ((pro_ver != BT_PROTOL_VER) || (len != datalen + 6)) {
        return;
    }

    BT_CommandHdl(ptr + 3, datalen, CmdTbl);
}

/*******************************************************************************
**  函数名称:  FindFrameHead
**  功能描述:  查找帧头
**  输入参数:  None
**  返回参数:  None
*******************************************************************************/
static INT16S FindFrameHead(INT8U *pdata, INT16U datalen)
{
    INT16U findpos, dlen;
    INT8U *dataptr;

    dataptr = pdata;
    dlen = datalen;
    while (dlen > 0) {
        findpos = YX_FindUnCharPos(dataptr, BT_RECV_HEAD0, 0, dlen);
        if (findpos == dlen - 1) return datalen - 1;
        if (findpos == dlen) return -1;
        if (*(dataptr + findpos + 1) == BT_RECV_HEAD1) return findpos + (dataptr - pdata);
        dataptr += findpos + 1;
        dlen -= findpos + 1;
    }
    return -1;
}

/*****************************************************************************
**  函数名:  HandleFrame
**  函数描述: 查找协议头
**  参数:    无
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
static BOOLEAN HandleFrame(void)
{
    INT16U datalen;
    INT16S findpos;

    if (s_rcb.rlen >= 8) {
        /* 消息长度 */
    	datalen = ((s_rcb.rbuf[6] << 8) + s_rcb.rbuf[7]);

        /* 总长超出缓存 */
        if ((datalen + 8) > MAX_BLUE_RECV_BUF) {
            s_rcb.rlen -= 2;
            findpos = FindFrameHead(s_rcb.rbuf + 2, s_rcb.rlen);
            if (findpos != -1) {
                s_rcb.rlen -= findpos;
                memmove(s_rcb.rbuf, s_rcb.rbuf + 2 + findpos, s_rcb.rlen);
                return TRUE;
            } else {
                s_rcb.rlen = 0;
                return FALSE;
            }
        }
        
        /* 接收完成 */
        if (s_rcb.rlen >= (datalen + 8)) {
            /* 校验,从命令类型开始 */
            if ((s_rcb.rbuf[2] ==  YX_ChkSum_XOR(s_rcb.rbuf + 5, datalen + 3)) && (s_rcb.rbuf[3] == BT_PE_TYPE)) {
                /* 解析,从校验字段开始 */
                HdlRecvData(s_rcb.rbuf + 2, datalen + 6);

                s_rcb.rlen -= datalen + 8;
                if(s_rcb.rlen != 0) {
                	memmove(s_rcb.rbuf, s_rcb.rbuf + datalen + 8, s_rcb.rlen);
                }
            } else {
                /* 移动协议头长度，继续寻找协议头 */
                s_rcb.rlen -= 2;
                findpos = FindFrameHead(s_rcb.rbuf + 2, s_rcb.rlen);
                if (findpos != -1) {
                    s_rcb.rlen -= findpos;
                    memmove(s_rcb.rbuf, s_rcb.rbuf + 2 + findpos, s_rcb.rlen);
                }
            }
        } else {
            return FALSE;
        }
    }
    return TRUE;
}

/*****************************************************************************
**  函数名:  RecvHandle
**  函数描述: 处理接收数据
**  参数:    [in] rdata : 接收数据内容
**  返回:    无
*****************************************************************************/
static void RecvHandle(INT8U rdata)
{
    if (((s_rcb.rlen == 0) && (rdata == BT_RECV_HEAD0)) || 
        ((s_rcb.rlen == 1) && (rdata == BT_RECV_HEAD1)) || 
        (s_rcb.rlen >= 2)) {
    	s_rcb.rbuf[s_rcb.rlen++] = rdata;
        while (s_rcb.rlen >= 8) {
            if (!HandleFrame()) break;
        }
    } else {
    	if ((s_rcb.rlen == 1) && (rdata == BT_RECV_HEAD0)) {
            s_rcb.rlen = 0;
            s_rcb.rbuf[s_rcb.rlen++] = rdata;
    	} else {
            s_rcb.rlen = 0;
    	}
    } 
}
#else

/*****************************************************************************
**  函数名:  RecvHandleOld
**  函数描述: 旧接收处理函数
**  参数:    [in] ch :
**  返回:    无
*****************************************************************************/
static void RecvHandleOld(INT8U ch)
{
    INT16U datalen;

    s_blue_cb.curdata = ch;
    if (s_blue_cb.state == MYTSK_RX_DATA) {
        s_blue_cb.rbuf[s_blue_cb.rlen++] = s_blue_cb.curdata;
        if (s_blue_cb.rlen >= MAX_BLUE_RECV_BUF) {
            // 重新开始接收帧头
            s_blue_cb.state = MYTSK_RX_FIRST;
            s_blue_cb.predata = s_blue_cb.curdata;
            break;
        }
    
        if (s_blue_cb.rlen > 7) {
            datalen = s_blue_cb.rbuf[6];  //消息长度高字节
            datalen <<= 8;
            datalen |= s_blue_cb.rbuf[7]; //消息长度低字节
            
            if ((datalen + 8) == s_blue_cb.rlen) {    //接收完一帧数据
                if (s_blue_cb.rbuf[2] == YX_ChkSum_XOR(&s_blue_cb.rbuf[5], s_blue_cb.rlen - 5)) {    /* 计算校验和 */
                    // 判断外设类型、协议版本
                    if ((s_blue_cb.rbuf[3] == BT_PE_TYPE) && (s_blue_cb.rbuf[4] == BT_PROTOL_VER)) {
                        BT_CommandHdl(&s_blue_cb.rbuf[5], datalen, CmdTbl);
                    }
                } else {
                #if EN_DEBUG > 1
                    printf_com("<校验错误(%d):  %d %d\r\n", s_blue_cb.rlen, s_blue_cb.rbuf[2], YX_ChkSum_XOR(&s_blue_cb.rbuf[5], s_blue_cb.rlen - 5));
                    printf_hex(false, s_blue_cb.rbuf, s_blue_cb.rlen);
                    printf_com(">\r\n");
                #endif
                }
                s_blue_cb.state = MYTSK_RX_FIRST;
                break;
            } else if ((datalen + 8) < s_blue_cb.rlen) {    //前一帧接收出现异常时
                s_blue_cb.state = MYTSK_RX_FIRST;
                break;
            }
        }
    } else if (s_blue_cb.state == MYTSK_RX_FIRST) {
        if ((BT_RECV_HEAD0 == s_blue_cb.predata) && (BT_RECV_HEAD1 == s_blue_cb.curdata)) {
            s_blue_cb.rlen = 0;
            s_blue_cb.rbuf[s_blue_cb.rlen++] = BT_RECV_HEAD0;
            s_blue_cb.rbuf[s_blue_cb.rlen++] = BT_RECV_HEAD1;
            s_blue_cb.state = MYTSK_RX_DATA;
        }
    }
    s_blue_cb.predata = s_blue_cb.curdata;//保存这次的数据

}
#endif

/*****************************************************************************
**  函数名:  BT_ReportBtStatus
**  函数描述: 上报蓝牙状态
**  参数:    无
**  返回:    无
*****************************************************************************/
static void BT_ReportBtStatus(void)
{
    static INT16U period;
    
    INT8U bdSta, comSta, btSta[5], len;
    INT8U* pDid;

    if (period++ >= 500) {
        period = 0;

        pDid = YX_UDS_DID_GetDidData(DID_NUM_7401, &len);
        if ((pDid[1] & 0x60) == 0x40) {    // 1+3多蓝牙
            bdSta  = YX_BT_GetLinNodeBdStatus();
            comSta = YX_UDS_DTC_GetBtDtcStatus();
            
            btSta[0] = 4;
            
            btSta[1] = 0;
            if (!YX_BT_MMI_IsON()) {              // 主蓝牙
                btSta[1] = 0x01;
            }

            btSta[2] = 0;
            btSta[3] = 0;
            btSta[4] = 0;
            if (bdSta & 0x01) btSta[2] |= 0x02;    // 后从
            if (bdSta & 0x02) btSta[3] |= 0x02;    // 左从
            if (bdSta & 0x04) btSta[4] |= 0x02;    // 右从
                
            if (comSta & 0x10) btSta[2] |= 0x01;    // 后从
            if (comSta & 0x01) btSta[3] |= 0x01;    // 左从
            if (comSta & 0x04) btSta[4] |= 0x01;    // 右从
        } else if ((pDid[1] & 0x60) == 0x20) {    // 单蓝牙
            btSta[0] = 4;
            
            btSta[1] = 0;
            if (!YX_BT_MMI_IsON()) {              // 主蓝牙
                btSta[1] = 0x01;
            }
             
            btSta[2] = 0;
            btSta[3] = 0;
            btSta[4] = 0;
        } else if (YX_COM_GzTestSta()) {
            bdSta  = YX_BT_GetLinNodeBdStatus();
            comSta = YX_UDS_DTC_GetBtDtcStatus();
            
            btSta[0] = 4;
            
            btSta[1] = 0;
            if (!YX_BT_MMI_IsON()) {              // 主蓝牙
                btSta[1] = 0x01;
            }

            btSta[2] = 0;
            btSta[3] = 0;
            btSta[4] = 0;
            if ((bdSta & 0x01) == 0) btSta[2] |= 0x01;//0x02;    // 后从
            if ((bdSta & 0x02) == 0) btSta[3] |= 0x01;//0x02;    // 左从
            if ((bdSta & 0x04) == 0) btSta[4] |= 0x01;//0x02;    // 右从
            #if 0    
            if (comSta & 0x10) btSta[2] |= 0x01;    // 后从
            if (comSta & 0x01) btSta[3] |= 0x01;    // 左从
            if (comSta & 0x04) btSta[4] |= 0x01;    // 右从
            #endif
        } else {
            YX_MEMSET(btSta, 0, 5);
        }

        YX_MMI_ExtProtocol_SendMcuStatus2(0x04, btSta, 5);        
    }
}

/*******************************************************************
** 函数名:     BT_ScanTmrProc
** 函数描述:   扫描定时器
** 参数:       [in] pdata:定时器特征值
** 返回:       无
********************************************************************/
static void BT_ScanTmrProc(void *pdata)
{
    INT8U ch;
    INT32S recv;
    
    OS_StartTmr(s_bluettoothtmr, _TICK, 1);

    #if EN_LIN_DRV > 0
    // Lin从节点标定
    BT_LinNodeBdHdl();
    BT_ReqLinDataHdl();
    BT_LinDataRecvHdl();
    BT_ReqSlaveUpdateAckHdl();
    BT_SlaverBtUpdateStatusHdl();
    BT_ReqLinDataListHdl();
    BT_LinSendLoopHdl();
    #endif

    BT_ReportBtStatus();
    BT_GetMainBtMsg();
    BT_PowerManProc();
    BT_LinkProc();
    BT_BtPosMsgHdl();
    BT_CarCtrlDelaySleepHdl();
    
    for (;;) {
        if ((recv = AC_UART_ReadChar(UART_COM_BT)) == -1) {
            break;
        }
        
        ch = recv;

        #if EN_BT_RECV_AN > 0
        RecvHandle(ch);
        #else
        RecvHandleOld(ch);
        #endif
    }
}

/*
********************************************************************************
* 定义对外接口
********************************************************************************
*/

/*******************************************************************
** 函数名  :  YX_BLUETOOTH_GetSeq
** 函数描述:  获取发送流水号
** 参数    :  无
** 返回参数:  当前流水号
********************************************************************/
INT16U YX_BLUETOOTH_GetSeq(void)
{
    return s_bt_seq;
}

/*******************************************************************
** 函数名:     YX_BLUETOOTH_DirSend
** 函数描述:   直接发送，不挂到链表发送
** 参数:       [in] type: 命令类型
**             [in] ptr : 数据指针
**             [in] len : 数据长度
** 返回:       发送成功返回true，失败返回false
********************************************************************/
BOOLEAN YX_BLUETOOTH_DirSend(INT8U type, INT8U *ptr, INT16U len)
{
    INT8U *memptr;
    INT16U dlen, memlen;
    BOOLEAN result;
    
    memlen = len + 8;
    memptr = YX_DYM_Alloc(memlen);
    if (memptr == 0) {
        #if DEBUG_ERR > 0
        printf_com("<YX_BLUETOOTH_DirSend malloc memory fail>\r\n");
        #endif
        return false;
    }
    s_bt_seq++;

    /* 消息头 */
    memptr[0] = BT_SEND_HEAD0;
    memptr[1] = BT_SEND_HEAD1;    
    /* 外设类型 */
    memptr[3] = BT_PE_TYPE;      
    /* 协议版本 */
    memptr[4] = BT_PROTOL_VER;        

    /* 命令类型 */
    memptr[5] = type;                                                    
    
    /* 消息长度(大端模式) */
    memptr[6] = len >> 8;  
    memptr[7] = len; 

    if (len) {
        YX_MEMCPY(&memptr[8], len, ptr, len);
    }
    
    /* 异或校验和(从外设类型开始) */
    memptr[2] = YX_ChkSum_XOR(&memptr[5], len + 3);
    dlen = len + 8;

    #if DEBUG_BT > 1
    printf_com("<**** (BT)发送数据 ****>\r\n");
    printf_hex(memptr, len + 8);
    printf_com("\r\n");
    #endif            

    result = AC_UART_WriteBlock(UART_COM_BT, memptr, dlen);
    
    if (memptr != NULL) {
        YX_DYM_Free(memptr);
        memptr = NULL;
    }    

    return result;
}

/*******************************************************************
** 函数名:     YX_BT_MMI_IsON
** 函数描述:   判断MMI是否连接
** 参数:       无
** 返回:       已连接返回true，未连接返回false
********************************************************************/
BOOLEAN YX_BT_MMI_IsON(void)
{
    if ((s_bt_tcb.status & BT_STA_ON) != 0) {
        return true;
    } else {
        return false;
    }
}

/*******************************************************************
** 函数名:     YX_MMI_Sleep
** 函数描述:   省电
** 参数:       无
** 返回:       已连接返回true，未连接返回false
********************************************************************/
BOOLEAN YX_BT_MMI_Sleep(void)
{
    INT8U node;

    // 重置状态
    s_bt_cmd_delay_sleep = 0;
    s_bt_pos_msg.needAuth = FALSE;
    s_bt_pos_msg.curPosMsg = BT_POS_MSG_MAX;
    s_bt_pos_msg.delaySendCmdCnt = 0;
    s_bt_pos_msg.cmd = 0;
    s_bt_pos_msg.pollingCnt = 0;

    s_isMainBtSkVaild = FALSE;
    s_bt_link_tmr_start = FALSE;
    s_bt_tcb.status = 0;
    s_bt_first_link = FALSE;    
    YX_MEMSET(&s_bt_node_cfg, 0x00, sizeof(s_bt_node_cfg));
    #if EN_LIN_DRV > 0
    for (node = 0; node < MAX_SLAVER_NODE; node++) {
        HAL_LIN_ResetLoopData(&s_lin_snd_loop[node].sndloop);
    }
    #endif
    return true;
}

/*******************************************************************
** 函数名:     YX_MMI_Wakeup
** 函数描述:   唤醒
** 参数:       无
** 返回:       已连接返回true，未连接返回false
********************************************************************/
BOOLEAN YX_BT_MMI_Wakeup(void)
{
    s_bt_link_tmr_start = TRUE;
    #if EN_LIN_DRV > 0
    BT_StartLinNodeBd(81);
    #endif
    return true;
}

/*****************************************************************************
**  函数名:  YX_BT_LinCtrl
**  函数描述: LIN开关控制
**  参数:    [in] sw : TRUE:打开LIN FALSE: 关闭LIN
**  返回:    无
*****************************************************************************/
void YX_BT_LinCtrl(BOOLEAN sw)
{
    #if EN_LIN_DRV > 0
    BT_LinEnable(sw);
    #endif
}

/*****************************************************************************
**  函数名:  YX_BT_CarCtrlReport
**  函数描述: 上报车控制结果给蓝牙
**  参数:    [in] cmd     : 车控指令,见
**           [in] req_seq : 车控指令流水号
**           [in] cmdPara : 车控参数
**           [in] result  : 车控结果
**           [in] reason  : 结果原因
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
BOOLEAN YX_BT_CarCtrlReport(INT8U cmd, INT16U req_seq, INT8U cmdPara, INT8U result, INT8U reason)
{
    STREAM_T *wstrm;
    INT8U data_temp[3];
    
    if (!YX_BT_MMI_IsON()) {
        return FALSE;
    }

    data_temp[0] = cmd;
    data_temp[1] = result;
    data_temp[2] = reason;

    BT_ReportCarCtrlResultLog(0x01, data_temp, 3);

    wstrm = YX_STREAM_GetBufferStream();
    // 流水号
    YX_WriteHWORD_Strm(wstrm, YX_BLUETOOTH_GetSeq());
    // 请求流水号
    YX_WriteHWORD_Strm(wstrm, req_seq);
    // 控制个数
    YX_WriteBYTE_Strm(wstrm, 0x01);
    // 控制类型
    YX_WriteBYTE_Strm(wstrm, cmd);
    // 控制结果长度
    YX_WriteBYTE_Strm(wstrm, 0x02);
    // 控制结果
    YX_WriteBYTE_Strm(wstrm, result);    
    // 结果原因
    YX_WriteBYTE_Strm(wstrm, reason);  

    #if DEBUG_BT > 0
    printf_com("<**** (%d)[BT]上报车控结果:(cmd:%d), (result:0x%x), reason(0x%x) ****>\r\n",req_seq, cmd, reason);
    #endif

    return YX_BLUETOOTH_DirSend(BT_UP_PE_CMD_CAR_CTRL_RESULT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
}

/*****************************************************************************
**  函数名:  YX_BT_SetBtPara
**  函数描述: 设置蓝牙参数
**  参数:    [in] type : 0x01 : SN码; 0x02 : 图号; 0x03:密钥
**           [in] pos  : 蓝牙位置: 0x01主蓝牙; 0x02从蓝牙;1 0x03从蓝牙2; 0x04从蓝牙3;
**           [in] data :
**           [in] len  :
**  返回:    无
*****************************************************************************/
BOOLEAN YX_BT_SetBtPara(INT8U type, INT8U pos, INT8U* data, INT8U len)
{
    STREAM_T wstrm;
    INT8U wTmp[128];

    if (!YX_BT_MMI_IsON()) {
        return FALSE;
    }
    if ((len + 3) > 128) {
        return FALSE;
    }
    if ((type == 0x00) || (type > 0x03)) {
        return FALSE;
    }
    if ((pos == 0x00) || (pos > 0x04)) {
        return FALSE;
    }    
    
    if (!YX_InitStrm(&wstrm, wTmp, sizeof(wTmp))) {
        return FALSE;
    }

    YX_WriteBYTE_Strm(&wstrm, type);   
    YX_WriteBYTE_Strm(&wstrm, pos); 
    YX_WriteBYTE_Strm(&wstrm, len); 
    YX_WriteDATA_Strm(&wstrm, data, len);
    #if DEBUG_BT > 0
    printf_com("收到主机设置蓝牙参数:\r\n");
    printf_hex(YX_GetStrmStartPtr(&wstrm), YX_GetStrmLen(&wstrm));
    #endif
    return YX_BLUETOOTH_DirSend(BT_UP_PE_CMD_MCU_SET_PARA, YX_GetStrmStartPtr(&wstrm), YX_GetStrmLen(&wstrm));
}

/*****************************************************************************
**  函数名:  YX_BT_GetBtPara
**  函数描述: 获取蓝牙参数
**  参数:    [in] type : 0x01 : SN码; 0x02 : 图号; 0x03:密钥; 0x04:软件版 0x05:硬件版本; 0x06:MAC地址，0x07内部版本号
                         0x08:银基SDK版本 0x09:银基多帧读取
**           [in] pos  : 蓝牙位置: 0x01主蓝牙; 0x02从蓝牙;1 0x03从蓝牙2; 0x04从蓝牙3;
**  返回:    无
*****************************************************************************/
BOOLEAN YX_BT_GetBtPara(INT8U type, INT8U pos)
{
    INT8U wTmp[4], req;

    if ((type == 0x00) || (type > 0x09)) {
        return FALSE;
    }
    if ((pos == 0x00) || (pos > 0x04)) {
        return FALSE;
    }   

    if (pos == 0x01) {    // 主蓝牙
        if (!YX_BT_MMI_IsON()) {
            return FALSE;
        }    
        wTmp[0] = type;   
        wTmp[1] = pos; 
        
        #if DEBUG_BT > 0
        printf_com("<**** 查询蓝牙数据:type:0x%x, pos:0x%x ****>\r\n",type, pos);
        #endif
        #if DEBUG_BT > 0
        printf_com("收到主机查询主蓝牙参数:type:0x%x, pos:0x%x ****>\r\n",type, pos);
        #endif        
        return YX_BLUETOOTH_DirSend(BT_UP_PE_CMD_MCU_GET_PARA, wTmp, 2);
    } else {              // 从蓝牙由MCU直接获取
        #if EN_LIN_DRV > 0
        // 蓝牙升级时,不处理其他lin数据
        if (BT_IsSlaverBtUpdate()) {
            return FALSE;
        }
        #endif

        if (type == 0x01) {
            req = LIN_DID_SN;
        } else if (type == 0x04) {
            req = LIN_DID_SW;
        } else if (type == 0x05) {
            req = LIN_DID_HW;
        } else if (type == 0x07) {
            req = LIN_DID_IN_SW;
        } else {
            return FALSE;
        }
        #if EN_LIN_DRV > 0
        BT_ReqLinData(pos - 1, req);
        #endif
        #if DEBUG_BT > 0
        printf_com("收到主机查询从蓝牙参数:type:0x%x, pos:0x%x ****>\r\n",type, pos);
        #endif            
    }
    return TRUE;
}

/*****************************************************************************
**  函数名:  YX_BT_GetMainBtSkStatus
**  函数描述: 获取主蓝牙密钥状态
**  参数:    无
**  返回:    TRUE:有效 FASLE:无效
*****************************************************************************/
BOOLEAN YX_BT_GetMainBtSkStatus(void)
{
    if (!YX_BT_MMI_IsON()) {
        return TRUE;
    }
    return s_isMainBtSkVaild;
}

/*****************************************************************************
**  函数名:  YX_BT_CtrlReq
**  函数描述: 升级控制请求
**  参数:    [in] pos : 蓝牙类型，0x01:主蓝牙 0x02~0x04:从蓝牙
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
BOOLEAN YX_BT_CtrlReq(INT8U pos)
{
    if ((!pos) || (pos > 4)) return FALSE;

    if (pos == 0x01) {
        YX_BT_ResetRecvBuf();
        AC_UART_ClearRecvBuf(UART_COM_BT);
        return YX_BLUETOOTH_DirSend(BT_UP_PE_CMD_BT_CTRL_REQ, NULL, 0);
    } else {
        #if EN_LIN_DRV > 0
        //CanPrintf(0x01, 0xA1);
        BT_SetSlaverBtUpdateStatus();
        // 请求升级后重新标定从蓝牙(主要是为了boot能被标定)
        BT_StartLinNodeBd(0);
        return BT_ReqLinData(pos - 1, LIN_DID_UPDATE_REQ);
        #else
        return FALSE;
        #endif
    }
}

/*****************************************************************************
**  函数名:  YX_BT_UpdateDataUpload
**  函数描述: 上传升级数据
**  参数:    [in] pos  : 1:主蓝牙 2~3:从蓝牙
**           [in] data :
**           [in] len  :
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
BOOLEAN YX_BT_UpdateDataUpload(INT8U pos, INT8U* data, INT16U len)
{
    STREAM_T* wstrm;

    if ((!pos) || (pos > 4)) return FALSE;

    if (pos == 1) {
        wstrm = YX_STREAM_GetBufferStream();
        YX_WriteHWORD_Strm(wstrm, len);
        YX_WriteDATA_Strm(wstrm, data, len);
        return YX_BLUETOOTH_DirSend(BT_UP_PE_CMD_BT_DATA_UP, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
    } else {
        #if EN_LIN_DRV > 0
        //CanPrintf(0x02, 0xA2);
        BT_SetSlaverBtUpdateStatus();
        wstrm = YX_STREAM_GetBufferStream();
        YX_WriteDATA_Strm(wstrm, data, len);
        return BT_SendLinDataReq(pos - 1, LIN_DID_UPDATE_DAT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
        #else
        return FALSE;
        #endif
    }
}

/*****************************************************************************
**  函数名:  YX_BT_GetLinNodeBdStatus
**  函数描述: 获取从蓝牙lin节点标定情况
**  参数:    无
**  返回:    // 置1表示标定成功，bit0~bit2 对应: node1~node3
*****************************************************************************/
INT8U YX_BT_GetLinNodeBdStatus(void)
{
    return s_bt_node_cfg.nodeBdStatus;
}

/*****************************************************************************
**  函数名:  YX_BT_IsDelaySleep
**  函数描述: 蓝牙延时休眠(5)分钟
**  参数:    无
**  返回:    TRUE:可以休眠 FALSE:延时钟
*****************************************************************************/
BOOLEAN YX_BT_IsDelaySleep(void)
{
    if (!s_bt_cmd_delay_sleep) {
        return TRUE;
    }
    return FALSE;
}

/*****************************************************************************
**  函数名:  YX_BT_ResetRecvBuf
**  函数描述: 复位接收缓存
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_BT_ResetRecvBuf(void)
{
    YX_MEMSET(&s_rcb, 0, sizeof(s_rcb));
}

/*****************************************************************************
**  函数名:  YX_BT_ResetSlaverCmd
**  函数描述: 复位从机指令
**  参数:    [in] node : 1~3
**  返回:    无
*****************************************************************************/
void YX_BT_ResetSlaverCmd(INT8U node)
{
    INT8U testData[8];

    if ((node == 0) || (node > 3)) {
        return;
    }
    
    YX_MEMSET(testData, 0x00, 8);
    BT_SendLinDataReq(node, LIN_DID_UPDATE_RST, testData, 7);
}

/*****************************************************************************
**  函数名:  YX_BT_ReqUpdateSlaverTestCmd
**  函数描述: 测试启动从蓝牙升级
**  参数:    [in] node : 1~3
**  返回:    无
*****************************************************************************/
void YX_BT_ReqUpdateSlaverTestCmd(INT8U node)
{
    if ((node == 0) || (node > 3)) {
        return;
    }

    BT_StartLinNodeBd(0);
    BT_ReqLinData(node, LIN_DID_UPDATE_REQ);
}

/*****************************************************************************
**  函数名:  YX_BT_SlaveBtBd
**  函数描述: 从蓝牙标定
**  参数:    无
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
void YX_BT_SlaveBtBd(void)
{
    #if EN_LIN_DRV > 0
    BT_StartLinNodeBd(0);
    #endif
}

/*****************************************************************************
**  函数名  : YX_BT_Command
**  函数描述: 发送擦除蓝牙密钥指令
**  参数    : 无
**  返回    : 0:执行失败 1:执行成功
*****************************************************************************/
BOOLEAN YX_BT_Command(void)
{
    INT8U sbuf[2];

    if (!YX_BT_MMI_IsON()) return FALSE;
    
    sbuf[0] = 0x00;
    sbuf[1] = 0x01;
    
    return YX_BLUETOOTH_DirSend(BT_UP_PE_CMD_MCU_COMMAND, sbuf, 2);
}

/*****************************************************************************
**  函数名:  YX_BLUETOOTH_Init
**  函数描述: 蓝牙功能初始化
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_BLUETOOTH_Init(void)
{
    INT8U node;

    s_bt_first_link = FALSE;  //app

    // YX_MEMSET(&s_linDataReq, 0x00, sizeof(s_linDataReq));
    // YX_MEMSET(&s_bt_node_cfg, 0x00, sizeof(s_bt_node_cfg));
    // YX_MEMSET(&s_slaver_bt_dat_ack, 0x00, sizeof(s_slaver_bt_dat_ack));
    #if EN_BT_RECV_AN == 0
    YX_MEMSET(&s_blue_cb, 0x00, sizeof(s_blue_cb));
    s_blue_cb.state = MYTSK_RX_FIRST;
    #else
    YX_MEMSET(&s_rcb, 0, sizeof(s_rcb)); 1
    #endif
    
    // #if EN_LIN_DRV > 0
    // for (node = 0; node < MAX_SLAVER_NODE; node++) {
    //     YX_InitLoopBuffer(&s_linReqList[node].reqLinLoop, (INT8U*)s_linReqList[node].reqList, sizeof(LIN_REQ_ITEM_T) * MAX_LIN_REQ_LIST);
    //     HAL_LIN_InitLoopData(&s_lin_snd_loop[node].sndloop, &s_lin_snd_loop[node].s_lin_snd[0], MAX_LIN_SEND_LOOP);
    // }
    // #endif

    YX_MEMSET(&s_bt_tcb, 0x00, sizeof(s_bt_tcb));
    
    s_bluettoothtmr = OS_CreateTmr(TSK_ID_APP, (void *)0, BT_ScanTmrProc);
    OS_StartTmr(s_bluettoothtmr, _TICK, 1);   

    BT_PowerReset();
    YX_BT_MMI_Wakeup();

    #if EN_LIN_DRV > 0
    YX_LIN_AN_Init();
    YX_LIN_RegRecvPacketCb(BT_LinRecvPacketCb);
    YX_LIN_RegSendPacketCb(BT_LinSendPacketCb);
    #endif
}

