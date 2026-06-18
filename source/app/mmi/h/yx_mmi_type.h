/********************************************************************************
**
** 文件名:     yx_mmi_ptype.h
** 版权所有:   (c) 2007-2008 厦门雅迅网络股份有限公司
** 文件描述:   MMI协议命令宏文件
**
*********************************************************************************
**             修改历史记录
**===============================================================================
**| 日期       | 作者   |  修改记录
**===============================================================================
**| 2014/05/02 | 叶德焰 |  创建第一版本
*********************************************************************************/
#ifndef H_YX_MMI_PTYPE
#define H_YX_MMI_PTYPE          1


/* 命令处理结构体 */
typedef struct {
    INT16U cmd;
    void  (*entryproc)(INT16U cmd, INT8U *data, INT16U datalen);
} FUNCENTRY_MMI_T;

#define PE_TYPE_YXMMI      0x0E      /* 外设编号 */
#define COM_VER_MMI        0x03      /* 通信协议版本 */

#define PE_ACK_MMI         0x01
#define PE_NAK_MMI         0x02

/* 复位类型 */
typedef enum {
    MMI_RESET_EVENT_NULL = 0,
    MMI_RESET_EVENT_NORMAL,         /* 常规复位,如主动复位 */
    MMI_RESET_EVENT_ERROR,          /* 异常复位，如出现ASSERT等异常问题 */
    MMI_RESET_EVENT_WDG,            /* 看门狗异常复位 */
    MMI_RESET_EVENT_SLEEP,          /* 进入省电，关闭主机 */
    MMI_RESET_EVENT_UPDATE,         /* 程序升级复位，如启动外设程序升级，外设程序升级完毕 */
    MMI_RESET_EVENT_POWERDOWN,      /* 主电源断电 */
    MMI_RESET_EVENT_POWERUP,        /* 主电源上电 利用新协议0x0A上报*/
    MMI_RESET_EVENT_WAKEUP,         /* 休眠唤醒   利用新协议0x0A上报*/
    MMI_RESET_EVENT_MAX
} MMI_RESET_EVENT_E;

/*************************************************************************************************/
/*                           定义功能命令编码                                                    */
/*************************************************************************************************/
typedef enum {
    /* 通用管理协议 */ 
    UP_PE_CMD_LINK_REQ                  = 0x0001,                /* 上电指示请求 (UP) */
    DN_PE_ACK_LINK_REQ                  = 0x0001,                /* 上电指示请求应答 (DOWN) */
    
    UP_PE_CMD_BEAT_REQ                  = 0x0002,                /* 链路维护请求 (UP) */
    DN_PE_ACK_BEAT_REQ                  = 0x0002,                /* 链路维护请求应答 (DOWN)*/
    
    DN_PE_CMD_VERSION_REQ               = 0x0004,                /* 版本查询请求(DOWN) */
    UP_PE_ACK_VERSION_REQ               = 0x0004,                /* 版本查询请求应答 (UP) */ 
    
    DN_PE_CMD_RESET_INFORM              = 0x0005,                /* 主机即将复位通知请求 (DOWN) */
    UP_PE_ACK_RESET_INFORM              = 0x0005,                /* 主机即将复位通知请求应答 (UP) */
    
    UP_PE_CMD_PE_RESET_INFORM           = 0x0006,                /* 外设通知主机，外设即将复位通知请求 (UP) */
    DN_PE_ACK_PE_RESET_INFORM           = 0x0006,                /* 外设通知主机，外设即将复位通知请求 (DOWN)*/
    
    DN_PE_CMD_RESTART_REQ               = 0x0007,                /* 复位重启请求 (DOWN) */
    UP_PE_ACK_RESTART_REQ               = 0x0007,                /* 复位重启请求应答 (UP) */
    
    UP_PE_CMD_HOST_RESET_INFORM         = 0x0008,                /* 外设通知主机，外设即将关闭或重启主机通知请求 (UP) */
    DN_PE_ACK_HOST_RESET_INFORM         = 0x0008,                /* 外设通知主机，外设即将关闭或重启主机通知请求应答 (DOWN)*/
    
    DN_PE_CMD_GET_RESET_REC             = 0x0009,                /* 复位记录查询请求 (DOWN) */
    UP_PE_ACK_GET_RESET_REC             = 0x0009,                /* 复位记录查询请求应答 (UP) */

    UP_PE_CMD_HOST_RESET_INFORM_NEW     = 0x000A,                /* 外设通知主机，外设即将关闭或重启主机通知请求 (UP) (新 增加休眠唤醒和上电状态上报)*/
    DN_PE_ACK_HOST_RESET_INFORM_NEW     = 0x000A,                /* 外设通知主机，外设即将关闭或重启主机通知请求应答 (DOWN)(新 增加休眠唤醒和上电状态上报)*/
 
    
    /* 基础业务协议 */
    DN_PE_CMD_CTL_GPIO                  = 0x0041,                /* 控制GPIO输出 (DOWN) */
    UP_PE_ACK_CTL_GPIO                  = 0x0041,                /* 控制GPIO输出应答 (UP) */
    
    DN_PE_CMD_CLEAR_WATCHDOG            = 0x0042,                /* 看门狗喂狗 (DOWN) */
    UP_PE_ACK_CLEAR_WATCHDOG            = 0x0042,                /* 看门狗喂狗应答 (UP) */
    
    DN_PE_CMD_SET_REALCLOCK             = 0x0043,                /* 设置实时时钟 (DOWN) */
    UP_PE_ACK_SET_REALCLOCK             = 0x0043,                /* 设置实时时钟应答 (UP) */
    
    UP_PE_CMD_REPORT_REALCLOCK          = 0x0044,                /* 上报实时时钟 (DOWN) */
    DN_PE_ACK_REPORT_REALCLOCK          = 0x0044,                /* 上报实时时钟应答 (UP) */
    
    DN_PE_CMD_READ_REALCLOCK            = 0x0045,                /* 读取实时时钟 (DOWN) */
    UP_PE_ACK_READ_REALCLOCK            = 0x0045,                /* 读取实时时钟应答 (UP) */
    
    DN_PE_CMD_HOST_SET_PARA             = 0x0046,                /* 设置通用参数 (DOWN) */
    UP_PE_ACK_HOST_SET_PARA             = 0x0046,                /* 设置通用参数应答 (UP) */
    
    UP_PE_CMD_SLAVE_GET_PARA            = 0x0047,                /* 从机查询通用参数 (UP)  */
    DN_PE_ACK_SLAVE_GET_PARA            = 0x0047,                /* 从机查询通用参数应答(DOWN)  */
    
    DN_PE_CMD_CTL_FUNCTION              = 0x0048,                /* 功能控制(DOWN)  */
    UP_PE_ACK_CTL_FUNCTION              = 0x0048,                /* 功能控制应答(UP) */
    
    DN_PE_CMD_HOST_GET_PARA             = 0x0049,                /* 主机查询通用参数(DOWN)  */
    UP_PE_ACK_HOST_GET_PARA             = 0x0049,                /* 主机查询通用参数应答(UP) */
    
    DN_PE_CMD_START_OR_STOP_LOG         = 0x004B,                /* 开启或关闭日志请求(DOWN) */
    UP_PE_ACK_START_OR_STOP_LOG         = 0x004B,                /* 开启或关闭日志应答(UP) */   

    DN_PE_CMD_REAL_TIME_STATUS          = 0x0050,                /* 主机实时状态下发(DOWN) */
    UP_PE_CMD_REAL_TIME_STATUS          = 0x0050,                /* MCU实时状态上报(UP) */

    /* 六轴传感器 */
    DN_PE_CMD_GSEN_SWITCH               = 0x0069,                /* 设置陀螺仪角度上报开关请求(DOWN) */
    UP_PE_ACK_GSEN_SWITCH               = 0x0069,                /* 设置陀螺仪角度上报开关应答(UP) */
    UP_PE_CMD_GSEN_REPORT               = 0x006A,                /* 从机陀螺仪角度上报(UP) */
    DN_PE_ACK_GSEN_REPORT               = 0x006A,                /* 从机陀螺仪角度上报应答(DOWN) */   
    
    /* 传感器信号协议 */
    UP_PE_CMD_REPORT_SENSOR_STATUS      = 0x0071,                /* 主动上报GPIO传感器状态(UP) */
    DN_PE_ACK_REPORT_SENSOR_STATUS      = 0x0071,                /* 主动上报GPIO传感器状态应答(DOWN) */
    DN_PE_CMD_SET_SENSOR_FILTER         = 0x0072,                /* 设置GPIO滤波参数(DOWN) */
    UP_PE_ACK_SET_SENSOR_FILTER         = 0x0072,                /* 设置GPIO滤波参数应答 (UP) */
    DN_PE_CMD_SET_SENSOR_PARA           = 0x0073,                /* 设置GPIO传感器参数(DOWN) */
    UP_PE_ACK_SET_SENSOR_PARA           = 0x0073,                /* 设置GPIO传感器参数应答 (UP) */
    
    UP_PE_CMD_REPORT_ODOPULSE           = 0x0074,                /* 主动上报里程脉冲(UP) */
    DN_PE_ACK_REPORT_ODOPULSE           = 0x0074,                /* 主动上报里程脉冲应答(DOWN) */
    DN_PE_CMD_SET_ODOPULSE_PARA         = 0x0075,                /* 设置里程脉冲参数(DOWN) */
    UP_PE_ACK_SET_ODOPULSE_PARA         = 0x0075,                /* 设置里程脉冲参数应答 (UP) */
    
    DN_PE_CMD_SET_AD_PARA               = 0x0078,                /* 设置AD采集参数(DOWN) */
    UP_PE_ACK_SET_AD_PARA               = 0x0078,                /* 设置AD采集参数应答 (UP) */
    DN_PE_CMD_GET_AD                    = 0x0079,                /* 获取AD值(DOWN) */
    UP_PE_ACK_GET_AD                    = 0x0079,                /* 获取AD值应答 (UP) */
    UP_PE_CMD_REPORT_AD                 = 0x007A,                /* 主动上报AD值(UP) */
    DN_PE_ACK_REPORT_AD                 = 0x007A,                /* 主动上报AD值应答(DOWN) */
    
    UP_PE_CMD_REPORT_KEY                = 0x007B,                /* 主动上报按键值(UP) */
    DN_PE_ACK_REPORT_KEY                = 0x007B,                /* 主动上报按键值应答(DOWN) */
    
	/* 扩展串口业务 */
    DN_PE_CMD_SET_UART_PARA             = 0x0081,                /* 设置扩展串口参数 (DOWN) */
    UP_PE_ACK_SET_UART_PARA             = 0x0081,                /* 设置扩展串口参数应答 (UP) */
    
    DN_PE_CMD_GET_UART_PARA             = 0x0082,                /* 获取扩展串口参数 (DOWN) */
    UP_PE_ACK_GET_UART_PARA             = 0x0082,                /* 获取扩展串口参数应答 (UP) */
    
    DN_PE_CMD_CTL_UART_POWER            = 0x0083,                /* 控制扩展串口电源 (DOWN) */
    UP_PE_ACK_CTL_UART_POWER            = 0x0083,                /* 控制扩展串口电源应答 (UP) */
    
    UP_PE_CMD_UART_DATA_SEND            = 0x0084,                 /* UART数据上行透传请求(UP) */
    DN_PE_ACK_UART_DATA_SEND            = 0x0084,                 /* UART数据上行透传请求应答(DOWN) */
    DN_PE_CMD_UART_DATA_SEND            = 0x0085,                 /* UART数据下行透传请求 (DOWN) */
    UP_PE_ACK_UART_DATA_SEND            = 0x0085,                 /* UART数据下行透传请求应答(UP) */

    /* CAN扩展业务 */
    DN_PE_CMD_CAN_SET_PARA              = 0x0901,                /* CAN通信参数设置请求(DOWN) */
    UP_PE_ACK_CAN_SET_PARA              = 0x0901,                /* CAN通信参数设置请求的应答(UP) */
    
    DN_PE_CMD_CAN_CLOSE                 = 0x0902,                /* CAN通信关闭请求(DOWN) */
    UP_PE_ACK_CAN_CLOSE                 = 0x0902,                /* CAN通信关闭请求的应答(UP) */
    
    DN_PE_CMD_CAN_RESET                 = 0x0903,                /* CAN通信总线复位请求(DOWN) */
    UP_PE_ACK_CAN_RESET                 = 0x0903,                /* CAN通信总线复位请求的应答(UP) */
    
    DN_PE_CMD_CAN_SET_FILTER_ID_LIST    = 0x0904,                /* CAN滤波ID设置,列表式(DOWN) */
    UP_PE_ACK_CAN_SET_FILTER_ID_LIST    = 0x0904,                /* CAN滤波ID设置,列表式的应答(UP) */
    
    DN_PE_CMD_CAN_SET_FILTER_ID_MASK    = 0x0905,                /* CAN滤波ID设置,掩码式(DOWN) */
    UP_PE_ACK_CAN_SET_FILTER_ID_MASK    = 0x0905,                /* CAN滤波ID设置,掩码式的应答(UP) */

    DN_PE_CMD_CAN_SET_SOFT_FILTERID_MODE = 0x0906,                /* CAN软件滤波方式(DOWN) */
    UP_PE_ACK_CAN_SET_SOFT_FILTERID_MODE = 0x0906,                /* CAN软件滤波方式(UP) */    
    
    UP_PE_CMD_CAN_DATA_REPORT           = 0x0908,                /* 主动上报CAN数据请求(UP) */
    DN_PE_ACK_CAN_DATA_REPORT           = 0x0908,                /* 主动上报CAN数据请求的应答(DOWN)*/
    
    DN_PE_CMD_CAN_SEND_DATA             = 0x0909,                /* 发送CAN数据请求(DOWN) */
    UP_PE_ACK_CAN_SEND_DATA             = 0x0909,                /* 发送CAN数据请求的应答(UP)*/
    
    UP_PE_CMD_CAN_BUS_STATUS_REPORT     = 0x090A,                /* 主动上报CAN总线状态(UP) */
    DN_PE_ACK_CAN_BUS_STATUS_REPORT     = 0x090A,                /* 主动上报CAN总线状态的应答(DOWN) */

    DN_PE_CAN_CAN_PERIOD_SEND_DATA      = 0x090B,                /* 主机数据通过CAN周期发送请求(DOWN) */
    UP_PE_CAN_CAN_PERIOD_SEND_DATA      = 0x090B,                /* 主机数据通过CAN周期发送应答(UP) */           

    DN_PE_CMD_CAN_SET_SOFT_FILTERID     = 0x090D,                /* CAN软件滤波ID参数(DOWN) */
    UP_PE_ACK_CAN_SET_SOFT_FILTERID     = 0x090D,                /* CAN软件滤波ID参数(UP) */   

    DN_PE_CMD_CAN_UDS_ID_CONFIG         = 0x0910,                /* ISO15765(UDS)规则配置(DOWN) */
    UP_PE_ACK_CAN_UDS_ID_CONFIG         = 0x0910,                /* ISO15765(UDS)规则配置(UP)*/ 
    
    DN_PE_CMD_CAN_UDS_DATA_QUERY_MPU    = 0x0912,                /* UDS数据查询(DOWN) */
    UP_PE_ACK_CAN_UDS_DATA_QUERY_MPU    = 0x0912,                /* UDS数据查询(UP)*/  

    UP_PE_CMD_CAN_UDS_DATA_QUERY_MCU    = 0x0913,                /* UDS数据查询(UP) */
    DN_PE_ACK_CAN_UDS_DATA_QUERY_MCU    = 0x0913,                /* UDS数据查询(DOWN)*/   

    DN_PE_CMD_CAN_UDS_DATA_SYNC_MPU     = 0x0914,                /* UDS数据同步(DOWN) */
    UP_PE_ACK_CAN_UDS_DATA_SYNC_MPU     = 0x0914,                /* UDS数据同步(UP)*/  

    UP_PE_CMD_CAN_UDS_DATA_SYNC_MCU     = 0x0915,                /* UDS数据同步(UP) */
    DN_PE_ACK_CAN_UDS_DATA_SYNC_MCU     = 0x0915,                /* UDS数据同步(DOWN)*/     

    DN_PE_CMD_DTC_CODE_REG              = 0x0918,                 /* DTC故障码注册(DOWN) */
    UP_PE_ACK_DTC_CODE_REG              = 0x0918,                 /* DTC故障码注册(UP) */   
    DN_PE_CMD_DTC_CODE_STATUS           = 0x0919,                 /* DTC故障码状态(DOWN) */
    UP_PE_ACK_DTC_CODE_STATUS           = 0x0919,                 /* DTC故障码状态(UP) */  

    DN_PE_CMD_CAR_CTRL_REQ              = 0x091A,                 /* (透传)车控请求(DOWN) */
    UP_PE_ACK_CAR_CTRL_REQ              = 0x091A,                 /* (透传)车控请求应答(UP) */

    UP_PE_CMD_CAR_CTRL_RESULT           = 0x091B,                 /* (透传)车控结果上报(UP) */
    DN_PE_ACK_CAR_CTRL_RESULT           = 0x091B,                 /* (透传)车控结果上报应答(DOWN) */

    /* 蓝牙升级 */
    DN_PE_CMD_BT_CTRL_REQ               = 0x1001,                 /* (透传)蓝牙操作请求(DOWN) */
    UP_PE_ACK_BT_CTRL_REQ               = 0x1001,                 /* (透传)蓝牙操作请求应答(UP) */
    // MPU-> MCU-> BT
    DN_PE_CMD_BT_DATA_DOWN              = 0x1002,                 /* (透传)蓝牙数据透传下行(DOWN) */
    UP_PE_ACK_BT_DATA_DOWN              = 0x1002,                 /* (透传)蓝牙数据透传下行应答(UP) */    
    // BT-> MCU-> MPU
    UP_PE_CMD_BT_DATA_UP                = 0x1003,                 /* (透传)蓝牙数据透传上行(UP) */  
    DN_PE_ACK_BT_DATA_UP                = 0x1003,                 /* (透传)蓝牙数据透传上行应答(DOWN) */

	// ecall 新增
    UP_PE_CMD_AIRBAG_STA_UP             = 0x0093,                 /* (透传)安全气囊状态上报(UP) */  
    DN_PE_ACK_AIRBAG_STA_UP             = 0x0093,                 /* (透传)安全气囊状态上报应答(DOWN) */
    
	UP_PE_CMD_EBCALL_KEY				= 0x0094,				  /* (透传)主动上报ebcall按键触发相关功能(UP) */
	DN_PE_ACK_EBCALL_KEY				= 0x0094,				  /* (透传)主动上报ebcall按键触发相关功能应答(DOWN) */
	
	UP_PE_CMD_DVP_DATA_UP				= 0x0095,				  /* (透传)dvp数据上报(UP) */	
	DN_PE_ACK_DVP_DATA_UP				= 0x0095,				  /* (透传)dvp数据上报应答(DOWN) */

	UP_PE_CMD_BEEP_SOUND				= 0x0096,				  /* (透传)蜂鸣器(UP) */
	DN_PE_ACK_BEEP_SOUND				= 0x0096,				  /* (透传)蜂鸣器(DOWN) */

    /* 碰撞侧翻 */
    DN_PE_CMD_HITCK_DMC_START           = 0x00A1,                 /* 启动碰撞检测标定请求(DOWN) */
    UP_PE_ACK_HITCK_DMC_START           = 0x00A1,                 /* 启动碰撞检测标定应答(UP) */
    
    DN_PE_CMD_HITCK_DMC_STOP            = 0x00A2,                 /* 停止碰撞检测标定请求(DOWN) */
    UP_PE_ACK_HITCK_DMC_STOP            = 0x00A2,                 /* 停止碰撞检测标定应答(UP) */
    
    DN_PE_CMD_HITCK_PARA_SET            = 0x00A3,                 /* 碰撞检测参数设置请求(DOWN) */
    UP_PE_ACK_HITCK_PARA_SET            = 0x00A3,                 /* 碰撞检测参数设置应答(UP) */
    
    UP_PE_CMD_HITCK_REPORT              = 0x00A4,                 /* 碰撞检测信号上报(UP) */
    DN_PE_ACK_HITCK_REPORT              = 0x00A4,                 /* 碰撞检测信号上报应答(DOWN) */
        
    /* 固件升级 */
    UP_PE_CMD_FIRMWARE_UPDATE_REQ       = 0x00E1,                 /* 从机请求固件升级(UP) */
    DN_PE_ACK_FIRMWARE_UPDATE_REQ       = 0x00E1,                 /* 从机请求固件升级应答(DOWN) */
    
    DN_PE_CMD_FIRMWARE_UPDATE_REQ       = 0x00E2,                 /* 主机下发固件升级请求 (DOWN) */
    UP_PE_ACK_FIRMWARE_UPDATE_REQ       = 0x00E2,                 /* 主机下发固件升级请求应答(UP) */
    
    UP_PE_CMD_FIRMWARE_DATA_REQ         = 0x00E3,                 /* 从机请求固件数据(UP) */
    DN_PE_ACK_FIRMWARE_DATA_REQ         = 0x00E3,                 /* 从机请求固件数据应答(DOWN) */
    
    UP_PE_CMD_INFORM_UPDATE_RESULT      = 0x00E4,                 /* 固件更新结果通知(UP) */
    DN_PE_ACK_INFORM_UPDATE_RESULT      = 0x00E4,                 /* 固件更新结果通知应答(DOWN) */

    /* 工装业务 */
    DN_PE_CMD_GZ_REQ                    = 0x0F01,                 /* 工装检测请求(DOWN) */
    UP_PE_ACK_COM_GZ_REQ                = 0x0F01,                 /* 工装检测请求(UP) */    

    DN_PE_CMD_COM_TRANSPARANT           = 0xFFF0,                 /* 通讯业务透传(DOWN) */
    UP_PE_ACK_COM_TRANSPARANT           = 0xFFF0,                 /* 通讯业务透传应答(UP) */
    UP_PE_CMD_CLIENT_EXT_UP             = 0xFFF1,                 /* 客户特特殊扩展上行(UP) */
    DN_PE_ACK_CLIENT_EXT_UP             = 0xFFF1,                 /* 客户特特殊扩展上行应答(DOWN) */
    DN_PE_CMD_CLIENT_EXT_DOWN           = 0xFFF2,                 /* 客户特特殊扩展下行(DOWN) */
    UP_PE_CMD_CLIENT_EXT_DOWN           = 0xFFF2,                 /* 客户特特殊扩展下行应答(UP) */
    
    UP_PE_CMD_MCU_LOG                   = 0xFFF3,                 /* (透传)日志上行协议(UP) */
    DN_PE_ACK_MCU_LOG                   = 0xFFF3,                 /* (透传)日志上行协议应答(DOWN) */

    PROTOCOL_COMMAND_MAX
} PROTOCOL_COMMAND_E;
 
/* 通用参数定义 */
typedef enum {
    /* 基本参数类 */
    PARA_BASE_START,
    PARA_MYTEL            = 0x01,                /* 本机号码 */
    PARA_SMSC             = 0x02,                /* 短信服务中心号码 */
    PARA_ALARMTEL         = 0x03,                /* 报警号码 */
    
    PARA_SERVER1_MAIN     = 0x04,                /* 第一服务器通信参数（主） */
    PARA_SERVER1_BACK     = 0x05,                /* 第一服务器通信参数（副） */
    PARA_SERVER1_ATTRIB   = 0x06,                /* 第一服务器通信属性 */
    PARA_SERVER1_AUTHCODE = 0x07,                /* 第一服务器鉴权码 */
    PARA_SERVER1_LINK     = 0x08,                /* 第一服务器链路维护参数 */
    PARA_SERVER2_MAIN     = 0x09,                /* 第二服务器通信参数（主） */
    PARA_SERVER2_BACK     = 0x0A,                /* 第二服务器通信参数（副） */
    PARA_SERVER2_ATTRIB   = 0x0B,                /* 第二服务器通信属性 */
    PARA_SERVER2_AUTHCODE = 0x0C,                /* 第二服务器鉴权码 */
    PARA_SERVER2_LINK     = 0x0D,                /* 第二服务器链路维护参数 */
    
    PARA_VEHICHE_PROVINCE = 0x0E,                /* 车辆归属地 */
    PARA_VEHICHE_CODE     = 0x0F,                /* 车牌号 */
    PARA_VEHICHE_COLOUR   = 0x10,                /* 车辆颜色 */
    PARA_VEHICHE_BRAND    = 0x11,                /* 车辆分类 */
    PARA_VEHICHE_VIN      = 0x12,                /* 车辆VIN */
    
    PARA_DEVICEINFO       = 0x13,                /* 设备信息 */
    PARA_SLEEP            = 0x14,                /* 省电参数 */
    PARA_AUTOREPT         = 0x15,                /* 主动上报参数 */
    PARA_DEVICEID         = 0x16,                /* 设备ID */
    PARA_SMSPSW           = 0x17,                /* 短信命令密码 */
    PARA_SLEEP_WAKEUP     = 0x18,                /* 终端休眠唤醒模式数据 */
    PARA_WAKEUP_EVENT     = 0x19,                /* 休眠唤醒事件 */
    PARA_ALARM_STA        = 0x1F,                /* 紧急报警状态 */
    PARA_DEV_TUHAO        = 0x25,                /* 图号 */

    PARA_WAKE_TIME        = 0x2C,                /* 定时唤醒(定位秒)(RW) */
    PARA_GET_MCU_VER      = 0x2F,                /* 获取MCU版本 */ 
    
    PARA_PART_SOFT_VER    = 0xC1,                /* 配件软件版本(R) */
    PARA_PART_HARD_VER    = 0xC2,                /* 配件硬件版本(R) */
    PARA_PART_DEVID       = 0xC3,                /* 配件ID(SN码)(RW) */
    PARA_PART_DRAW_NUM    = 0xC4,                /* 配件图号(零件号)(RW) */
    PARA_PART_SKEY        = 0xC5,                /* 配件密钥(RW) */
    PARA_PART_BT_MAC      = 0xC6,                /* 蓝牙mac地址(R) */
    PARA_PART_BT_IN_VER   = 0xC7,                /* 蓝牙内部版本号(R) */

    PARA_BASE_END,
    
    /* 数据类 */
    PARA_DATA_START = 0x80,
    PARA_DATA_GPS         = 0x81,                /* GPS数据 */
    PARA_DATA_TAX_STATE   = 0x82,                /* 厦门出租车营运数据 */
    PARA_DATA_FT_SELF     = 0x85,                /* 福田0200自定义数据*/
    PARA_DATA_END,
    
    PARA_MAX
} PARA_E;

#endif
