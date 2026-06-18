/******************************************************************************
**
** 文件名:   yx_com_pro_gztest.c
** 版权所有: (c) 2005-2021 厦门雅迅网络股份有限公司
** 文件描述: 实现串口协议工装检测业务功能
** 创建人:   cym  ,  2021年5月8日 
**
 ******************************************************************************
**             修改历史记录
**===============================================================================
**| 日期       | 作者    |  修改记录
**===============================================================================
**| 2021 /5/8  | cym     |  创建该文件
**
*********************************************************************************/
#include "yx_include.h"
#include "yx_mmi_gztest.h"
#include "dal_gpio_cfg.h"
#include "ac_gpio_drv.h"
#include "yx_bat_man.h"
#include "yx_ecall.h"

#if EN_GZ_TEST > 0
#include "yx_mmi_drv.h"

#if EN_DAL_EXT_RTC > 0
#include "dal_ext_rtc_drv.h"
#endif

/*
********************************************************************************
* 定义配置参数
********************************************************************************
*/
#define PIN_MCU_WKUP	GPIO_PIN_A17
/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/

typedef struct {
    BOOLEAN is_gz_test;                    /* TRUE:工装测试模式, FALSE: 正常模式 */
    INT8U   gz_test_type;                  /* 工装测试类型,见GZ_TEST_TYPE_E */
} GZ_TEST_T;

/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/
static INT8U     s_gz_tmr;
static GZ_TEST_T s_gz_test;
/*
********************************************************************************
* 定义本地接口
********************************************************************************
*/
extern INT8U YX_Get_Pulse_Freq(void);

/*******************************************************************
** 函数名:     AdcTmrProc
** 函数描述:   定时器
** 参数:       [in] pdata：定时器特征值
** 返回:       无
********************************************************************/
static void GzTestTmrProc(void *pdata)
{
    INT8U result;

    pdata = pdata;    
    OS_StopTmr(s_gz_tmr);

    /* 充电测试 */
    if (YX_COM_GzTestTypeSta(GZ_TEST_TYPE_CHG_DET)) {
           
        YX_COM_EndGzTestType(GZ_TEST_TYPE_CHG_DET);
        result = DAL_GPIO_GetBatCharEnSta();
        YX_COM_SendGzTestResult(GZ_TEST_TYPE_CHG_DET, &result, 1);
        DAL_GPIO_PulldownBatCharEn();                             /* 关闭充电 */     
        #if DEBUG_GZ_TEST > 0
        debug_printf("<**** <<工装测试>>:充电检测结束,result:%d ****>\r\n",result);
        #endif              
    }

    /* 放电测试 */
    if (YX_COM_GzTestTypeSta(GZ_TEST_TYPE_DIS_CHG_DET)) {
        YX_COM_EndGzTestType(GZ_TEST_TYPE_DIS_CHG_DET);
        DAL_GPIO_PullupDCDC();
        result = 0x01;
        YX_COM_SendGzTestResult(GZ_TEST_TYPE_DIS_CHG_DET, &result, 1);   
        #if DEBUG_GZ_TEST > 0
        debug_printf("<**** <<工装测试>>:放电检测结束,result:%d ****>\r\n",result);
        #endif          
    }

    /* 双向IO测试 */
    if (YX_COM_GzTestTypeSta(GZ_TEST_TYPE_TWO_WAY_WK_DET)) {
        
        YX_COM_EndGzTestType(GZ_TEST_TYPE_TWO_WAY_WK_DET);

        if (AC_GPIO_ReadPin(PIN_MCU_WKUP)) {
            result = 0x01;            
        } else {
            result = 0x00;
        }
        
        YX_COM_SendGzTestResult(GZ_TEST_TYPE_TWO_WAY_WK_DET, &result, 1);   
        DAL_GPIO_PulldownGsmWake();                             /* 拉低GSM WAKEUP */
        #if DEBUG_GZ_TEST > 0
        debug_printf("<**** <<工装测试>>:双向io检测结束,result:%d ****>\r\n",result);
        #endif     
    }
}

/*
********************************************************************************
* 定义对外接口
********************************************************************************
*/
/*****************************************************************************
**  函数名:  YX_COM_EndGzTest
**  函数描述: 结束工装检测
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_COM_EndGzTest(void)
{
    s_gz_test.gz_test_type = 0;
    s_gz_test.is_gz_test   = 0;
    OS_StopTmr(s_gz_tmr);
}

/*****************************************************************************
**  函数名:  YX_COM_EndGzTestType
**  函数描述: 结束工装检测项
**  参数:    [in] type : 工装检测项目，见GZ_TEST_TYPE_E
**  返回:    无
*****************************************************************************/
void YX_COM_EndGzTestType(INT8U type)
{
    s_gz_test.gz_test_type &= ~type;
}

/*****************************************************************************
**  函数名:  YX_COM_GzTestSta
**  函数描述: 是否正在工装测试
**  参数:    无
**  返回:    TRUE:正在工装测试  FALSE:未在工装测试
*****************************************************************************/
BOOLEAN YX_COM_GzTestSta(void)
{
    if ((s_gz_test.is_gz_test) || (s_gz_test.gz_test_type)) {
        return TRUE;
    }
    
    return FALSE;
}

/*****************************************************************************
**  函数名:  YX_COM_GzTestTypeSta
**  函数描述: 是否正在工装类型测试
**  参数:    [in] type : 见GZ_TEST_TYPE_E
**  返回:    TRUE:正在工装测试  FALSE:未在工装测试
*****************************************************************************/
BOOLEAN YX_COM_GzTestTypeSta(INT8U type)
{
    if (s_gz_test.gz_test_type & type) {
        return TRUE;
    }
    
    return FALSE;
}

/*****************************************************************************
**  函数名:  YX_COM_SendGzTestResult
**  函数描述: 上报工装测试结果
**  参数:    [in] type   : 工装测试类型，见GZ_TEST_TYPE_E
**           [in] result : 检测结果
**           [in] len    : 结果长度
**  返回:    无
*****************************************************************************/
void YX_COM_SendGzTestResult(INT32U type, INT8U* result, INT8U len)
{
    INT8U ack[4];

    if (len > 2) {
        return;
    }

    if (type == GZ_TEST_TYPE_CHG_DET) {
        type = 0x01;
    } else if (type == GZ_TEST_TYPE_DIS_CHG_DET) {
        type = 0x02;
    } else if (type == GZ_TEST_TYPE_BPS_DET) {
        type = 0x03;
    } else if (type == GZ_TEST_TYPE_INTER_REG_DET) {
        type = 0x04;
    } else if (type == GZ_TEST_TYPE_TWO_WAY_WK_DET) {
        type = 0x05;
    } else if (type == GZ_TEST_TYPE_GZ_TEST_NOTICE) {
        type = 0x06;
    } else if (type == GZ_TEST_TYPE_RTC_TEST) {
        type = 0x09;
    } else if (type == GZ_TEST_TYPE_GSEN_TEST) {
        type = 0x0A;
    }  else if (type == GZ_TEST_TYPE_GSEN_TEST) {
        type = 0x0A;
    }  else if (type == GZ_TEST_TYPE_MUTEN_H_TEST) {
        type = 0x0B;
    }  else if (type == GZ_TEST_TYPE_MUTEP_L_TEST) {
        type = 0x0E;
    }  else if (type == GZ_TEST_TYPE_MUTEP_H_TEST) {
        type = 0x0F;
    }  else if (type == GZ_TEST_TYPE_MUTEN_L_TEST) {
        type = 0x10;
    }  else if (type == GZ_TEST_TYPE_PULSE_TEST) {
        type = 0x11;
    }  else if (type == GZ_TEST_TYPE_RECORD_START_TEST) {
        type = 0x12;
    }  else if (type == GZ_TEST_TYPE_RECORD_STOP_TEST) {
        type = 0x13;
    }else {
        return;
    }

    ack[0] = type;
    ack[1] = len;

    YX_MEMCPY(&ack[2], len, result, len);
    
    YX_MMI_DirSend(UP_PE_ACK_COM_GZ_REQ, ack, len + 2);
}

/*****************************************************************************
**  函数名:  YX_MMI_GzTestReqHdl
**  函数描述: 工装测试处理
**  参数:    [in] cmd     :
**           [in] data    :
**           [in] datalen :
**  返回:    无
*****************************************************************************/
void YX_MMI_GzTestReqHdl(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U ack[8], result,result_res[2];
    cmd = cmd;

    if (datalen != 1) {
        return;
    }

    if ((data[0] > 0x0A)) {
        //return;
    }

    switch (data[0]) {
        case 0x00:    /* 工装测试开始 */
		case 0x0C:
            s_gz_test.is_gz_test = TRUE;
            s_gz_test.gz_test_type = 0;
            
            ack[0] = data[0];//0x00;
            ack[1] = 1;
            ack[2] = 0x01;
            
            YX_MMI_DirSend(UP_PE_ACK_COM_GZ_REQ, ack, 3);

            #if DEBUG_GZ_TEST > 0
            debug_printf("<**** <<工装测试>>:工装检测开始通知 ****>\r\n");
            #endif              
            break;
        
        case 0x01:    /* 充电检测 */
            s_gz_test.is_gz_test    = TRUE;
            s_gz_test.gz_test_type |= GZ_TEST_TYPE_CHG_DET; 
            DAL_GPIO_PullupBatCharEn(FALSE);                        /* 打开慢充 */
            OS_StartTmr(s_gz_tmr, _SECOND, 1);
            #if DEBUG_GZ_TEST > 0
            debug_printf("<**** <<工装测试>>:充电检测 ****>\r\n");
            #endif
            break;
            
        case 0x02:    /* 放电检测 */
            s_gz_test.is_gz_test    = TRUE;
            s_gz_test.gz_test_type |= GZ_TEST_TYPE_DIS_CHG_DET;     
            DAL_GPIO_PullupBatOutCtl();                             /* 打开BAT供电 */
            OS_StartTmr(s_gz_tmr, _SECOND, 1);
            #if DEBUG_GZ_TEST > 0
            debug_printf("<**** <<工装测试>>:放电检测 ****>\r\n");
            #endif            
            break;
            
        case 0x03:    /* 气压传感器检测 */           
            break;
            
        case 0x04:    /* 备电内阻检测 */
            s_gz_test.is_gz_test    = TRUE;
            s_gz_test.gz_test_type |= GZ_TEST_TYPE_INTER_REG_DET;
			if (YX_BAT_GetBatStatus() & BAT_STA_CON) {
            	YX_BAT_InterRegTestStar();
			} else {
				result_res[0] = 0xff;
				result_res[1] = 0xff;
				YX_COM_SendGzTestResult(GZ_TEST_TYPE_INTER_REG_DET, result_res, 2);
			}
            #if DEBUG_GZ_TEST > 0
            debug_printf("<**** <<工装测试>>:备用电池内阻检测 ****>\r\n");
            #endif            
            break;
            
        case 0x05:    /* 双向唤醒检测通知 */
            if (!AC_GPIO_ReadPin(PIN_MCU_WKUP)) {
                s_gz_test.is_gz_test    = TRUE;
                s_gz_test.gz_test_type |= GZ_TEST_TYPE_TWO_WAY_WK_DET;    
                DAL_GPIO_PullupGsmWake();                          /* 打开GSM唤醒脚 */
                OS_StartTmr(s_gz_tmr, _SECOND, 1);
                #if DEBUG_GZ_TEST > 0
                debug_printf("<**** <<工装测试>>:双向io检测开始 ****>\r\n");
                #endif                
            } else {
                result = 0x00;
                YX_COM_SendGzTestResult(GZ_TEST_TYPE_TWO_WAY_WK_DET, &result, 1);
                #if DEBUG_GZ_TEST > 0
                debug_printf("<**** <<工装测试>>:双向io检测启动失败 ****>\r\n");
                #endif                
            }
            break;
            
        case 0x06:    /* 工装检测通知(用于结束工装测试) */   
		case 0x0D:
            s_gz_test.is_gz_test    = FALSE;
            s_gz_test.gz_test_type  = 0;   
            result = 0x01;
            ack[0] = data[0];//0x00;
            ack[1] = 1;
            ack[2] = 0x01;
            YX_MMI_DirSend(UP_PE_ACK_COM_GZ_REQ, ack, 3);
            //YX_COM_SendGzTestResult(GZ_TEST_TYPE_GZ_TEST_NOTICE, &result, 1);
            #if DEBUG_GZ_TEST > 0
            debug_printf("<**** <<工装测试>>:工装检测通知 ****>\r\n");
            #endif  
            break;
            
        case 0x09:    /* RTC芯片检测 */
            if (DAL_EXTRTC_IsInit()) {
                result = 0x01;
            } else {
                result = 0x00;
            }
            
            YX_COM_SendGzTestResult(GZ_TEST_TYPE_RTC_TEST, &result, 1);
            
            break;
            
        case 0x0A:    /* 六轴陀螺仪检测 */
            if (DAL_EXTRTC_IsInit()) {
                result = 0x01;
            } else {
                result = 0x00;
            }    
            
            YX_COM_SendGzTestResult(GZ_TEST_TYPE_GSEN_TEST, &result, 1);      
            break;

		case 0x0B:	  /* MUTE-拉高 */
            s_gz_test.is_gz_test = TRUE;
			DAL_GPIO_PulldownMuteExt_Ctrl();	//外部反向
			result = 0x01;
			YX_COM_SendGzTestResult(GZ_TEST_TYPE_MUTEN_H_TEST, &result, 1);	  
			break;

		case 0x10:	  /* MUTE-拉低 */
            s_gz_test.is_gz_test = TRUE;
			DAL_GPIO_PullupMuteExt_Ctrl();	//外部反向
			result = 0x01;
			YX_COM_SendGzTestResult(GZ_TEST_TYPE_MUTEN_L_TEST, &result, 1);	  
			break;

		case 0x0E://0x0F:	  /* MUTE+拉高 */
            s_gz_test.is_gz_test = TRUE;
			DAL_GPIO_PulldownMuteExt_Ctrl();	//外部反向
			result = 0x01;
			YX_COM_SendGzTestResult(GZ_TEST_TYPE_MUTEP_H_TEST, &result, 1);	  
			break;
		
		case 0x0F://0x0E:	  /* MUTE+拉低 */
            s_gz_test.is_gz_test = TRUE;
			DAL_GPIO_PullupMuteExt_Ctrl();	//外部反向
			result = 0x01;
			YX_COM_SendGzTestResult(GZ_TEST_TYPE_MUTEP_L_TEST, &result, 1);	  
			break;
			
		case 0x11:	/* 脉冲输入检测 */
			ack[0] = 0x11;
			ack[1] = 0x02;
			ack[2] = 0x00; 
			ack[3] = (0xff & YX_Get_Pulse_Freq());             
            YX_MMI_DirSend(UP_PE_ACK_COM_GZ_REQ, ack, 4);
			break;
			
		case 0x12:	/* 开始录音 */  
            s_gz_test.gz_test_type |= GZ_TEST_TYPE_RECORD_START_TEST;
    		YX_LED_Flash(2);
			Set_TestMuteStatus(true);		  //录音开始要静音 
        
            ack[0] = data[0];//0x00;
            ack[1] = 1;
            ack[2] = 0x01;
            YX_MMI_DirSend(UP_PE_ACK_COM_GZ_REQ, ack, 3);			
			break;
			
		case 0x13:	/* 结束录音 */
            s_gz_test.gz_test_type &= ~GZ_TEST_TYPE_RECORD_START_TEST;
            YX_LED_Close();
            //ledOut1();
			Set_TestMuteStatus(false);		  //录音开始要静音  			

            ack[0] = data[0];//0x00;
            ack[1] = 1;
            ack[2] = 0x01;
            YX_MMI_DirSend(UP_PE_ACK_COM_GZ_REQ, ack, 3);			
			break;

		default:
			result = 0x00;
			YX_COM_SendGzTestResult(GZ_TEST_TYPE_RTC_TEST, &result, 1);
			break;
			
    }
}

/*****************************************************************************
**  函数名:  YX_MMI_InitGzTest
**  函数描述: 串口协议工装测试业务
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_MMI_InitGzTest(void)
{
    YX_MEMSET(&s_gz_test, 0x00, sizeof(GZ_TEST_T));
   
    s_gz_tmr = OS_CreateTmr(TSK_ID_APP, (void *)0, GzTestTmrProc);
    OS_StopTmr(s_gz_tmr);
}
#endif

