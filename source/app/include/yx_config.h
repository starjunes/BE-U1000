/******************************************************************************
**
** filename:     yx_config.h
** copyright:    
** description:  该模块主要实现功能配置
**
-------------------------------------------------------------------------------
**             Revision history
**-----------------------------------------------------------------------------
**| 2014/03/09 | 叶德焰 |  创建文件
*******************************************************************************/
#ifndef YX_CONFIG_H
#define YX_CONFIG_H

/*
********************************************************************************
* define config parameters
********************************************************************************
*/

#define VERSION_HW_OLD       0                   /* 旧硬件版本 */
#define VERSION_HW_NEW       1                   /* 新硬件版本 */
#define VERSION_HW           VERSION_HW_NEW

#define EN_APP               1                   /* 0表示BOOT程序,1表示应用程序 */
#define EN_FREECONST         1
#define EN_ICCARD            0                   /* IC卡刷卡 */
#define EN_ICCARD_PASER      0                   /* IC卡刷卡,解析数据 */
#define EN_MMI               1                   /* 与主机通信驱动 */
#define EN_GSENSOR           1                   /* 重力传感器 */
#define EN_CAN               1                   /* CAN总线通信 */
#define EN_UARTEXT           1                   /* UART3串口扩展与AD1/AD2共用 */
#define EN_RTC               1                   /* 实时时钟 */
#define EN_EXRTC             1                   /* 外部RTC */
#define EN_EXRTCWK           0                   /* 外部RTC唤醒 */
#define EN_GPS               0                   /* GPS  */
#define EN_PULSE             0                   /* 脉冲   */
#define EN_ALARM             1                   /* 报警器 */
#define EN_SLEEP             1                   /* 使能休眠功能 */

#define EN_AT                0                   /* AT指令驱动 */
#define EN_AT_SMS            0                   /* 短消息 */
#define EN_AT_GPRS           0                   /* GPRS */
#define EN_WDG_SF            1                   /* 使能软件看门狗 */
#define EN_PIC               1                   /* 使能PIC省电管理通信及驱动业务 */
#define EN_PRINTER           0                   /* 使能打印机业务 */    
#define EN_JT_LINK           0                   /* JT1 JT2协议 */ 
#define EN_UDS               0                   /* uds功能 */
#define EN_CHARGE            0                   /* 智能补电 */

#define GSM_SIM800           0
#define GSM_SIMCOM           1
#define GSM_BENQ             2
#define GSM_EC20             3
#define GSM_TYPE             GSM_EC20
#define EN_JT_CHECK          1                  /* 实现在M4上实现JT1076标准休眠唤醒录像功能*/
#define SLAG_VER             2                  /* 渣土车特殊版本 1: 带防拆功能  2: 不带防拆功能，只转换TSC1报文 */
#define EN_ADC_TRAN_S32K     1                  /* 1:上报的adc值转换成原来的s23k值，主机不需要修改计算; 0:按新的adc电路读取值上报,主机需要根据新的电路修改计算公式 */
#define EN_CANMSG_PERIOD     1                  /* 新增上电发送周期报文 */
#define ACCOFF_STOP_SENDCAN  0                  /* ACC off 后停发报文 */
#define EN_GSENSOR_IRQ_WAKE  0                  /* 六轴中断唤醒 */
#define EN_MPU_CAN_PARA_SET  0                  /* 1:接收can参数配置 0:不允许配置 */


#if EN_DEBUG > 0
#define DEBUG_MMI            1                   /* 调试外设通信 */
#define DEBUG_ICCARD         0                   /* 调试IC卡刷卡功能 */
#define DEBUG_PP             0                   /* 调试PP 存储驱动 */
#define DEBUG_KEYBOARD       0                   /* 调试按键 */
#define DEBUG_ADC            0                   /* ADC采样 */
#define DEBUG_GSENSOR        0                   /* 重力传感器 */
#define DEBUG_AT             0                   /* AT指令驱动 */
#define DEBUG_TLINK          0                   /* 调试与服务器通信链路 */
#define DEBUG_PIC            0                   /* 与pic通信调试 */
#define DEBUG_RTC            0                   /* rtc调试 */
#define DEBUG_LOCK			 0
#define DEBUG_APP_CUSTOMER   0                   /* 客户相关调试 */
#define DEBUG_ALARM          0                   /* 报警调试 */
#define DEBUG_POWER          1                   /* 电源相关调试 */
#define DEBUG_CAN_HEAT       1                   /* 链路异常发送心跳can */
#define DEBUG_CHARGE         1                   /* 智能充电 */
#else

#define DEBUG_MMI            0
#define DEBUG_ICCARD         0
#define DEBUG_PP             0
#define DEBUG_KEYBOARD       0
#define DEBUG_ADC            0
#define DEBUG_GSENSOR        0
#define DEBUG_AT             0
#define DEBUG_TLINK          0
#define DEBUG_PIC            0
#define DEBUG_RTC            0
#define DEBUG_LOCK			     0
#define DEBUG_APP_CUSTOMER   0
#define DEBUG_ALARM          0                   /* 报警调试 */
#define DEBUG_POWER          0                   /* 电源相关调试 */
#define DEBUG_CAN_HEAT       0                   /* 链路异常发送心跳can */
#define DEBUG_CHARGE         0                   /* 智能充电 */
#endif


#endif

/*****END OF FILE****/
