/******************************************************************************
**
** 文件名:    yx_bat_man.c
** 版权所有: (c) 2005-2022 厦门雅迅网络股份有限公司
** 文件描述: 备用电池管理
** 创建人  : CYM  ,  2022年2月6日 
**
 ******************************************************************************
**             修改历史记录
**===============================================================================
**| 日期       | 作者    |  修改记录
**===============================================================================
**| 2022 /2/6  | CYM     |  创建该文件
**
*********************************************************************************/
#include "yx_include.h"
#include "yx_power_man.h"
#include "yx_bat_man.h"
#include "dal_gpio_cfg.h"
#include "dal_input_drv.h"
#include "ac_exti_drv.h"
#include "yx_mmi_gztest.h"
#include "yx_mmi_extprotocol.h"
#include "hal_can_drv.h"

/*
********************************************************************************
* 定义配置参数
********************************************************************************
*/
#if EN_DEBUG > 1
    #ifdef DEBUG_BAT
    #undef DEBUG_BAT
    #endif
    #define DEBUG_BAT 1
#else
    #ifdef DEBUG_BAT
    #undef DEBUG_BAT
    #endif
    #define DEBUG_BAT 0
#endif
#define DEBUG_ADC_MAINPWR           1
#define BAT_3V0                     1676    // 3.0v
#define BAT_3V9                     2177    // 3.9v
#define BAT_4V1                     2198    // 4.1v --> 3.9V
#define BAT_4V2                     2578    // 4.2v

#define BAT_TEMP_0                  2135    // 0度
#define BAT_TEMP_55                 15     // 55度
#define BAT_TEMP_MIN                BAT_TEMP_55                
#define BAT_TEMP_MAX                BAT_TEMP_0  

/* 通过电池热敏电阻判断是否有电池存在，未接时接近3300mv */
#define MIN_BAT_TMP_FOR_CON         8       // 约100度
#define MAX_BAT_TMP_FOR_CON         3668    // 约-30度

#define BAT_REG_THR                 1300    // bat内阻健康判断阈值(1300毫欧姆)

#define MAX_BAT_HEALTH_CHK_TIMES    100     // acc开关一定次数后，进行备电检测

#define B_ADC_HELTH           2229    // 35V，电池健康
#define B_ADC_DISCONNECT      3125    // 49V  电池红线断开
#define CHARGE_MODE_0       0x00    /* 停止充电 */
#define CHARGE_MODE_1       0x01    /* < 3.6V    超级充 */
#define CHARGE_MODE_2       0x02    /* 3.6-3.9   超级充 */
#define CHARGE_MODE_3       0x03    /* 3.9-4.2   超级充 */
#define CHARGE_MODE_4       0x04    /* > 4.2     脉冲涓流慢充 1s-1s */
#define CHARGE_MODE_5       0x05    /*           内阻复检前超级充 */

#define CHARGE_TIME_MODE_1   (5*60*60)
#define CHARGE_TIME_MODE_2   (5*60*60)
#define CHARGE_TIME_MODE_3   (5*60*60)
#define CHARGE_TIME_MODE_4   (4*60*60)
#define CHARGE_TIME_MODE_5   (1*60*60)

//AD值计算：
//AD = 64y - 11   (y为实际电压的10倍，例如4.2V y= 4.2x10 = 42 )
#define B_ADC_DELTA         0
#define B_ADC_580V          (2638-B_ADC_DELTA)      // 42V，满电,微调Delta
#define B_ADC_550V          2485    // 39V 
#define B_ADC_535V          2293    // 36V，开始充电
#define B_ADC_50V           2229    // 35V，电池健康
#define B_ADC_230V          1476    // 23V，有电池
#define B_ADC_DISCONNECT    3125    // 49V  电池红线断开


/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/
typedef enum {
    HEALTH_CHK_STEP_INIT,
    HEALTH_CHK_STEP_GET_OPEN_VOL,           //获取开路电压(备电不输出、且不充电时检测)
    HEALTH_CHK_STEP_GET_SHORT_VOL,          //获取短路电压(备电不输出、且不充电时检测)
    HEALTH_CHK_STEP_END
} HEALTH_CHK_STEP_E;

typedef struct {
    INT8U status;    /* 状态,见BAT_STA_E */
    INT8U step;      /* 健康检测状态机，见HEALTH_CHK_STEP_E */
} DCB_T;

/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/
static INT8U s_bat_tmr;
static INT8U s_bat_health_chk_tmr;
static DCB_T s_bat_man_dcb;
static INT8U s_acc_on_times;    /* acc上电次数，超过3次后，进行监控检测 */
static INT32U s_inter_reg = 0xffffffff; 
static INT8U  s_bat_close_delay = 0;

static INT32U  s_charge_timer = 0, s_under5v_timer = 0, s_charge_cuttime = 0; /* 备电充电计时 */
static INT8U   s_bat_disconn_count = 0,s_bat_disconn_toltal = 0, s_bat_disconn_status_pre = 0,s_bat_disconn_status = 0; 
static INT8U   s_charge_mode;         
static BOOLEAN s_charge_strans=false; /*充电模式转换时，电压值会跳变，此标志忽略跳变，直接转为新充电模式 */
static INT32U  s_trickle_charge_timer;   //涓流充电计时
static INT8U   s_charge_mode_slect = 3;
static INT8U   s_charge_last_step;    //最近一次充电步骤
static INT8U   s_bat_checkR_tast;
#define BAT_R_CNT           4       /* 内阻检测次数，不能超过4次 */
static INT16U s_R_Bat[BAT_R_CNT];

/*
********************************************************************************
* 定义本地接口
********************************************************************************
*/
/*******************************************************************************
 ** 函数名:	  Get_BatR_Avr
 ** 函数描述:  计算电池内阻的平均值
 ** 参数: 	 R_Bat: 内阻数组 
 ** 		   num:  数组长度 
 ** 返回: 	 内阻平均值
 ******************************************************************************/

static INT16U Get_BatR_Avr(INT16U R_Bat[], INT16U num, INT16U threshhold)
{
	INT16U i, ravg;
	INT32U sum		= 0;
	INT16U maxIdex	= 0;
	INT16U max		= R_Bat[0];
	
	sum = R_Bat[0];

	for ( i = 1; i < num ; i++) {
		sum += R_Bat[i];
		if (max < R_Bat[i]) {
			max = R_Bat[i];
			maxIdex = i;
		}
	}

	//内阻超过阈值，则去掉一个最大值，再做平均
	if (max > threshhold){	 
		sum -= max;
		ravg = sum/(num-1);
	}
	else{
		ravg = sum/num;
	}

	return ravg;
}

/*****************************************************************************
**  函数名:  BatHealthCheckTmrPro
**  函数描述: 备用电源健康处理定时器
**  参数:    [in] index :
**  返回:    无
*****************************************************************************/
static void BatHealthCheckTmrPro(void* index)
{
    #if EN_GZ_TEST > 0
    INT8U  result[2];
    #endif
    INT32U temp_vol;
    static INT8U check_times = 0;
    static INT32U open_vol, short_vol;
    INT32U bat_reg = 0;
    
    index = index;
    
    switch (s_bat_man_dcb.step) {
        case HEALTH_CHK_STEP_INIT:
            #if DEBUG_BAT > 0
            debug_printf("<**** 开始检测电池内阻 ****>\r\n");
            #endif
            
            check_times = 0;
            open_vol    = 0;
            short_vol   = 0;
            temp_vol    = 0;
            /* 健康检测时要断开输出、断开充电 */
            DAL_GPIO_PulldownBatCharEn();
            DAL_GPIO_PulldownBatOutCtl();

            /* 隔500ms后检测开路电压 */
            DAL_GPIO_PulldownBatCcvTest();
            s_bat_man_dcb.step = HEALTH_CHK_STEP_GET_OPEN_VOL;
            OS_StartTmr(s_bat_health_chk_tmr, _MILTICK, 5);
            break;
            
        case HEALTH_CHK_STEP_GET_OPEN_VOL:            
            /* 获取开路电压累加和(4次) */
            open_vol  = DAL_GPIO_ReadAD_Power(AD_POWER_BACK_CH);
            //open_vol += temp_vol;
            
            #if DEBUG_BAT > 0
            debug_printf("<**** (%d)读取备电Open Vol:%d ****>\r\n",check_times, temp_vol);
            #endif

            /* 隔500ms后检测短路电压 */
            DAL_GPIO_PullupBatCcvTest();
            s_bat_man_dcb.step = HEALTH_CHK_STEP_GET_SHORT_VOL;
            OS_StartTmr(s_bat_health_chk_tmr, _MILTICK, 5);            
            break;
            
        case HEALTH_CHK_STEP_GET_SHORT_VOL:       
            /* 获取短路电压累加和(4次) */
            short_vol   = DAL_GPIO_ReadAD_Power(AD_POWER_BACK_CH);
            //short_vol += temp_vol;

            #if DEBUG_BAT > 0
            debug_printf("<**** (%d)读取备电Short Vol:%d ****>\r\n",check_times, temp_vol);
            #endif
            
            if (++check_times < 4) {
                /* 隔500ms后检测开路路电压 */
                DAL_GPIO_PulldownBatCcvTest();
                s_bat_man_dcb.step = HEALTH_CHK_STEP_GET_OPEN_VOL;
                OS_StartTmr(s_bat_health_chk_tmr, _MILTICK, 5);  
            } else {
                /* 结束检测 */
                s_bat_man_dcb.step = HEALTH_CHK_STEP_END;
                OS_StartTmr(s_bat_health_chk_tmr, _MILTICK, 1);  
            }
			
            s_R_Bat[check_times - 1] = (open_vol - short_vol) * 20000 / short_vol;
            break;
            
        case HEALTH_CHK_STEP_END:
			#if 0
            /* 计算开路短路平均值(右移2位即除以4，取4次平均值) */
            open_vol  >>= 2;
            short_vol >>= 2;
            
            /* 转化成bat电压mv(为采集adc电压的2倍,所以要左移1位) */
            open_vol  <<= 1;
            short_vol <<= 1;
			#endif
            /* 计算内阻(Rbat = (Vopen - Vshort) * R / Vshort),
               R为短路负载电阻20欧姆，因为电压按mv计算，所以用
               20000m欧姆计算(还要考虑短路时3极管的压降)
            */
            //bat_reg = (open_vol - short_vol) * 20000 / short_vol;
			//s_inter_reg = bat_reg;
			
			s_inter_reg = Get_BatR_Avr(s_R_Bat, BAT_R_CNT, BAT_REG_THR); 
            /* 内阻小于1300欧姆表示健康，超过表示不健康 */
            if (bat_reg < BAT_REG_THR) {
                s_bat_man_dcb.status &= ~BAT_STA_HEALTH;
            } else {
                s_bat_man_dcb.status |= BAT_STA_HEALTH;
            }
            
            #if DEBUG_BAT > 0 
            debug_printf("<**** 完成检测,计算备电内阻:(%d) 毫欧姆,Vopen:(%d)mv, Vshort:(%d)mv ****>\r\n",bat_reg, open_vol, short_vol);
            #endif
            
            /* 检测结束要打开bat输出 */
            DAL_GPIO_PullupBatOutCtl();
            DAL_GPIO_PulldownBatCcvTest();
            OS_StopTmr(s_bat_health_chk_tmr);
            OS_StartTmr(s_bat_tmr, _MILTICK, 1);

            #if EN_GZ_TEST > 0
            /* 工装检测内阻，上报内阻值 */
            if (YX_COM_GzTestTypeSta(GZ_TEST_TYPE_INTER_REG_DET)) {
                YX_COM_EndGzTestType(GZ_TEST_TYPE_INTER_REG_DET);
                YX_HWToBigEndMode(result, bat_reg);
                YX_COM_SendGzTestResult(GZ_TEST_TYPE_INTER_REG_DET, result, 2);
                #if DEBUG_GZ_TEST > 0
                debug_printf("<**** <<工装测试>>:备用电池内阻检测结束,result:%d 欧姆 ****>\r\n",bat_reg);
                #endif                     
            }
            #endif
        default:

            break;
    }
    

}
/*******************************************************************************
**  函数名称:  GetBatTemp
**  功能描述:  根据adc计算电池温度
**  输入参数:   无
**  返回参数:  温度值（放大10倍，保留一位小数点）
*******************************************************************************/

static INT32S GetBatTemp(INT32U temp_ad)
{
    FP32 tmp, R;

    R = 10.0f*temp_ad/(4096-temp_ad);

    /* > 60*/
    if (R < 3.112) {
        tmp = -12.44298454*R  + 97.45151166;
    }/* 50 ~ 60*/
    else if (R < 4.16) {
        tmp = -8.656311617*R  + 85.8038197;
    }/* 40 ~ 50*/ 
    else if (R < 5.825) {
        tmp = -5.900601423 * R + 74.14049113;
    }/* 30 ~ 40*/ 
    else if (R < 8.309) {
        tmp = -3.945808064 * R + 62.54325249;
    }/* 20 ~ 30*/ 
    else if (R < 12.009) {
        tmp = -2.583205037 * R + 51.00032551;
    }/* 10 ~ 20*/
    else if (R < 18.016) {
        tmp = -1.652359894 * R + 39.50549275;
    }/* 0 ~ 10*/
    else if (R < 27.531) {
        tmp = -1.029148701 * R + 28.03055882;
    }/* -10 ~ 0*/
    else if (R < 43.144) {
        tmp = -0.624003636 * R + 16.62211449;
    }/* -20 ~ -10*/
    else if ((R < 69.665) && (R > 45.201)) {
        tmp = -0.367267025 * R + 5.268252437;
    }/* < -20 */
    else {
        tmp = -0.20936494 * R + (-6.025459483);
    }

    #if DEBUG_SIGNAL_STATUS > 0
    debug_printf("GetBatTemp=%d.%.02d°C s_batadc=%d R=%d.%.02d\r\n", (int)(tmp), (int)(fabs(tmp)*100)%100, s_batadc, (int)(R), (int)(fabs(R)*100)%100);
    #endif
    
    return (INT32S)(tmp* 10);
}

/*****************************************************************************
**  函数名:  BatPowerTmrPro
**  函数描述: 备用电源处理定时器
**  参数:    [in] index :
**  返回:    无
*****************************************************************************/
static void BatPowerTmrPro(void* index)
{
    INT32U  bat_ad_val, pwmain_ad_val; 
    INT32U  bat_tmp_ad_val;
    INT8U   bat_con;
    BOOLEAN bat_low;
    BOOLEAN acc_sta, pwr_det;
    INT8U temp_charge_mode = 0;
    INT32S battemp = -650;
    CAN_DATA_T sdata;

    static INT32U charge_delay   = 0;      // 开始充电延迟
    static INT32U uncharge_delay = 0;      // 关闭重电延迟
    static INT32U fast_chage_delay = 0;    // 快充切换延时
    static INT32U slow_chage_delay = 0;    // 慢充切换延时
    static INT32U temp_invalid_delay = 0;  // 充电温度无效延时关闭充电
    static INT32U charge_time_out    = 0;  // 充电时间计时，最多充6小时
    static INT8U  bat_low_close_delay = 0; // 电池低压时延迟关闭输出
    index = index;
    
    OS_StartTmr(s_bat_tmr, _SECOND, 1);

    #if EN_GZ_TEST > 0
    if (YX_COM_GzTestSta()) {
        #if DEBUG_BAT > 0
        debug_printf("<**** (BAT MAN)工装测试,不处理备电逻辑 ****>\r\n");
        #endif        
        return;
    }
    #endif
    
    bat_con        = YX_BAT_IsConnect();
    bat_low        = DAL_INPUT_ReadFilterStatus(IPT_BATLOW);
    pwr_det        = DAL_INPUT_ReadFilterStatus(IPT_POWDECT2);
    acc_sta        = DAL_INPUT_ReadFilterStatus(IPT_ACC);
    
    pwmain_ad_val     = AC_ADC_GetValue(ADC_CH_POWER);//DAL_GPIO_ReadAD_Power(AD_POWER_BACK_CH);
    bat_ad_val     = AC_ADC_GetValue(ADC_CH_POWER_BACK);//DAL_GPIO_ReadAD_Power(AD_POWER_BACK_CH);
    bat_tmp_ad_val = AC_ADC_GetValue(ADC_CH_BAT_TEMP);//DAL_GPIO_ReadAD_Power(AD_POWER_BACK_TEMP);
	battemp        = GetBatTemp(bat_tmp_ad_val);

    #if DEBUG_BAT > 0
    debug_printf("<**** bat_con:%d, bat low:%d, pwr_det:%d, acc_sta:%d, bat_adv:%d, bat_temp_adc:%d, 充电使能状态:%d ****>\r\n",
                        bat_con,    bat_low,    pwr_det,    acc_sta,    bat_ad_val, bat_tmp_ad_val,  DAL_GPIO_GetBatCharEnSta());

    debug_printf("<#### acc times:%d, bat_val:%d mv ####>\r\n", s_acc_on_times, (bat_ad_val << 1));
    #endif

	if ((acc_sta) && (pwr_det)) {
		if ((s_bat_man_dcb.status & BAT_STA_CHARGE) != 0) {
			if (bat_ad_val < B_ADC_HELTH) {
				s_under5v_timer++;
			}else{
				s_under5v_timer = 0;
			}
        }			
        if(s_under5v_timer >= 28800){
            s_bat_man_dcb.status |= BAT_STA_HEALTH;
        }
        s_bat_disconn_toltal++;
        if (bat_ad_val > B_ADC_DISCONNECT){
            s_bat_disconn_count++;	  
        }
        
        if (s_bat_disconn_toltal >= 7) {
            if (s_bat_disconn_count >= 3){
                s_bat_man_dcb.status |= BAT_STA_HEALTH;
                s_bat_disconn_status = 1;  
                #if DEBUG_ADC_MAINPWR > 0
                debug_printf("设置备电异常 toltal=%d count=%d\r\n", s_bat_disconn_toltal, s_bat_disconn_count);
                #endif
            }
            else{
                s_bat_disconn_status = 0;
            }
        
            if ((s_bat_disconn_status_pre != s_bat_disconn_status) && s_bat_disconn_status_pre == 1)
            {
                s_bat_man_dcb.status &= ~BAT_STA_HEALTH;
                #if DEBUG_ADC_MAINPWR > 0
                debug_printf("取消备电异常 toltal=%d count=%d\r\n", s_bat_disconn_toltal, s_bat_disconn_count);
                #endif
            }
        
            s_bat_disconn_status_pre = s_bat_disconn_status;
        
            s_bat_disconn_toltal = 0;
            s_bat_disconn_count  = 0;
        }

		if (bat_con) {
            s_bat_man_dcb.status |= BAT_STA_CON;
			if ((s_bat_man_dcb.status & BAT_STA_CHARGE) == 0) {
                if (s_charge_mode >= CHARGE_MODE_1) temp_charge_mode = s_charge_mode;
                s_charge_strans = false;
			
				if ((battemp >= -100) && (battemp <= 600)) {
					/* 开始充电 */
					s_bat_man_dcb.status |= BAT_STA_CHARGE;
					
					if (s_bat_checkR_tast == 1) //有电池内阻复检验证任务前充电
					{
						s_charge_mode		= CHARGE_MODE_5;
						s_charge_cuttime	= CHARGE_TIME_MODE_5;
						DAL_GPIO_PullupBatCharEn(TRUE); 	 // 打开快速充电
					}
					else if (bat_ad_val < B_ADC_535V)	//小于3.6V时，超级充
					{
            			#if DEBUG_ADC_MAINPWR
						debug_printf("电池电压小于3.6V，开始超级充\r\n");
            			#endif
						s_charge_mode		= CHARGE_MODE_1;
						s_charge_cuttime	= CHARGE_TIME_MODE_1;
						DAL_GPIO_PullupBatCharEn(TRUE); 	 // 打开快速充电

					} 
					else if ((bat_ad_val >= B_ADC_535V) && (bat_ad_val < B_ADC_550V))  //小于3.6-3.9V时，超级充
					{
            			#if DEBUG_ADC_MAINPWR
						debug_printf("电池电压大于3.6-3.9 V，开始超级充\r\n");
            			#endif
						s_charge_mode		= CHARGE_MODE_2;
						s_charge_cuttime	= CHARGE_TIME_MODE_2;
						DAL_GPIO_PullupBatCharEn(TRUE); 	 // 打开快速充电
					}
					else if ((bat_ad_val >= B_ADC_550V) && (bat_ad_val < B_ADC_580V))  //小于3.9-4.2V时，超级充
					{
            			#if DEBUG_ADC_MAINPWR
						debug_printf("电池电压大于3.9-4.2V，开始超级充\r\n");
            			#endif
						s_charge_mode		= CHARGE_MODE_3;
						s_charge_cuttime	= CHARGE_TIME_MODE_3;
						DAL_GPIO_PullupBatCharEn(TRUE); 	 // 打开快速充电
					}
					else  //大于4.2V时，涓流充
					{
            			#if DEBUG_ADC_MAINPWR
						debug_printf("电池电压大于4.2V，开始涓流充\r\n");
            			#endif
						s_charge_mode		= CHARGE_MODE_4;
						s_charge_cuttime	= CHARGE_TIME_MODE_4;

						s_trickle_charge_timer = 0;    

						DAL_GPIO_PullupBatCharEn(FALSE);
					}

					//与之前的充电模式不同，直接转入新模式
					if (temp_charge_mode != s_charge_mode) s_charge_strans = true;

        			#if DEBUG_ADC_MAINPWR
					debug_printf("直冲状态s_charge_strans：%d s_charge_mode:%d temp_charge_mode:%d ...\r\n", s_charge_strans,s_charge_mode,temp_charge_mode);
       				#endif
					
					s_charge_timer = 0;

				}
				else
				{
        			#if DEBUG_ADC_MAINPWR
					debug_printf("电池温度(battemp:%d)异常，停止充电持续检测温度...\r\n", battemp);
        			#endif
				}
			} else {
				/* 电池充电状态 */
				INT8S  charge_step = -1;
				INT8S  temp_charge_step;

				if ((battemp >= -100) && (battemp <= 600)) {
	                charge_step = 0;
	                s_charge_timer++;

	                if(s_charge_mode_slect == 1)
	                {
	                    s_charge_mode = CHARGE_MODE_1;
						DAL_GPIO_PullupBatCharEn(TRUE); 	 // 打开快速充电
						
	                    #if DEBUG_ADC_MAINPWR
	                    debug_printf("强制快充，保持快充...\r\n");
	                    #endif

	                }else if(s_charge_mode_slect == 2)
	                {
	                    s_charge_mode = CHARGE_MODE_4;
						DAL_GPIO_PullupBatCharEn(FALSE); 	 // 打开慢速充电
	                    
	                    #if DEBUG_ADC_MAINPWR
	                    debug_printf("强制慢充，保持慢充...\r\n");
	                    #endif
	                }
	    
	                if (s_charge_mode == CHARGE_MODE_1) 
	                {
	                    if (s_charge_strans || (bat_ad_val < (B_ADC_535V+B_ADC_DELTA)))
	                    {
	                        #if DEBUG_ADC_MAINPWR
	                        debug_printf("电池电压小于 3.6V，继续超级充...\r\n");
	                        #endif
	                        charge_step = 1;
	                    }
	                } 
	                else if (s_charge_mode == CHARGE_MODE_2) 
	                {
	                    if (s_charge_strans || ((bat_ad_val >= B_ADC_535V) && (bat_ad_val < (B_ADC_550V+B_ADC_DELTA))))
	                    {
	                        #if DEBUG_ADC_MAINPWR
	                        debug_printf("电池电压 3.6-3.9V，继续超级充...\r\n");
	                        #endif
	                        charge_step = 1;
	                    }
	                }
	                else if (s_charge_mode == CHARGE_MODE_3) 
	                {
	                    if (s_charge_strans || ((bat_ad_val >= B_ADC_550V) && (bat_ad_val < (B_ADC_580V+B_ADC_DELTA))))
	                    {
	                        #if DEBUG_ADC_MAINPWR
	                        debug_printf("电池电压小于 3.9-4.2V，继续超级充...\r\n");
	                        #endif
	                        charge_step = 1;
	                    }
	                }
	                else if (s_charge_mode == CHARGE_MODE_4)
	                {
	                    if (s_charge_strans || (bat_ad_val >= B_ADC_580V))
	                    {
	                        #if DEBUG_ADC_MAINPWR
	                        debug_printf("电池电压大于 4.2V，涓流慢充...\r\n");
	                        #endif   
	                        charge_step = 2;
	                    }
	                }
	                else if (s_charge_mode == CHARGE_MODE_5)
	                {
	                    #if DEBUG_ADC_MAINPWR
	                    debug_printf("内阻复测验证，超级充...\r\n");
	                    #endif   
	                    charge_step = 1;
	                }

	                //该模式时间到，必须停止充电 
	                if (s_charge_timer > s_charge_cuttime)
	                {
	                    charge_step = -1;
	                }
	                else
	                {
	                    if (charge_step > 0)   s_charge_last_step = charge_step;
	                    if (charge_step == 0)
	                    {
	                        charge_step = s_charge_last_step;
	                        #if DEBUG_ADC_MAINPWR
	                        debug_printf("该模式(s_charge_mode:%d) 充电电压OK 时间未到，继续充电...\r\n",s_charge_mode);
	                        #endif  
	                    }  
	                }

	                //直转模式使用完毕，下次不能再使用
	                s_charge_strans  = false;
	            }
				if (charge_step == 1)
			   {
				   //超级充
			   		DAL_GPIO_PullupBatCharEn(TRUE);		// 打开快速充电

					#if DEBUG_ADC_MAINPWR
				   debug_printf("恒流模式，超级充继续...\r\n");
					#endif  
			   }
			   else if (charge_step == 2)
			   {
				   //涓流充
				   s_trickle_charge_timer++;
				   if (s_trickle_charge_timer&0x01)
				   {
					   DAL_GPIO_PullupBatCharEn(FALSE);		// 打开慢速充电
	   				   #if DEBUG_ADC_MAINPWR
					   debug_printf("涓流模式，慢充继续...\r\n");
	   				   #endif  
				   } 
				   else
				   {
					   DAL_GPIO_PulldownBatCharEn();

					   //电量往下掉，但仍然是涓流模式
					   s_charge_strans = true;
	   				   #if DEBUG_ADC_MAINPWR
					   debug_printf("涓流模式，慢充停止...\r\n");
	   				   #endif 
				   }		
			   }
			   else if (charge_step < 0)
			   {
				   #if DEBUG_ADC_MAINPWR
				   debug_printf("电池温度(battemp:%d)异常 或者该阶段(s_charge_mode:%d)充电达完成 或者 充电截止时间(cuttime：%d)，关闭电池充电\r\n", battemp,s_charge_mode,s_charge_cuttime);
				   #endif

				   s_bat_man_dcb.status &= ~BAT_STA_CHARGE;
				   DAL_GPIO_PulldownBatCharEn();			  //停止充电
				   s_charge_timer  = 0;
				   s_charge_cuttime    = 0;
				   s_charge_mode	   = 0;
				   #if 0
				   if (s_bat_checkR_tast == 1){
					   //开启内阻检测验证流程
					   if ((battemp >= -100) && (battemp <= 600) && (bat_ad_val > B_ADC_550V) && (bat_con)) {
		   					#if DEBUG_ADC_MAINPWR
						   debug_printf("内阻复测验证流程\r\n");
		   					#endif

						   s_checkbat_cnt = 0;
						   s_checkbat = CHECKBAT_NONE;
						   //关闭备电对外供电
						   YX_Power_BatteryOFF(); 
						   //关闭备电电池充电
						   YX_Power_ChargeDisable();
						   
						   s_batocnt = 0;
						   //获取电池开路电压
						   s_BatOcv = YX_Power_GetBatADC(); 		  
						   //打开备电负载
						   PORT_SetGpioPin(PIN_CCVEN);
						   OS_StartTmr(s_batvalidate_tmr, MILTICK, 50);
					   }
					   else{
						   //是否内阻要报故障
						   s_bat_checkR_tast = 0;
		   					#if DEBUG_ADC_MAINPWR
						   debug_printf("结束内阻复测验证流程\r\n");
		   					#endif
					   }
				   }
				   #endif
			   }
			}
		}else {
			s_bat_man_dcb.status &= ~BAT_STA_CON;
			//s_bat_man_dcb.status |= BAT_STA_HEALTH;	  // 电池未连接,表示不健康
			
			DAL_GPIO_PulldownBatCcvTest();
			DAL_GPIO_PulldownBatCharEn();
			DAL_GPIO_PulldownBatOutCtl();
			
			#if DEBUG_BAT > 0
			debug_printf("<*** 未插入电池 ****>\r\n");
			#endif			 
		}
		return;
	}
	
    //有电池 ACC OFF状态
	if ((!acc_sta) && bat_con) {
		if (s_bat_man_dcb.status & BAT_STA_CHARGE) {
            DAL_GPIO_PulldownBatCharEn();          		//充电断开
            s_charge_timer = 0;
    	    s_bat_man_dcb.status &= ~BAT_STA_CHARGE;	//充电标志位置零
    	    #if 0
    	    if (s_checkbat == CHECKBAT_ACC_HOLD) {
    	        s_checkbat = CHECKBAT_ACC_TRIG;
    	    } else {
    	        s_checkbat = CHECKBAT_ACC;
    	    }
			#endif
			#if DEBUG_ADC_MAINPWR
            debug_printf("acc off 停止充电\r\n");
			#endif
		}

		if (1) {	//主电供电 是否切入备电

		} else {	//主电未供电 是否切回主电

		}
	}

    //无电池 ACC OFF , 此时能跑说明是主电在供电
    if ((!acc_sta) && ((!bat_con))) {

	}


	
}

/*****************************************************************************
**  函数名:  AccStatusChange
**  函数描述: ACC状态变化
**  参数:    [in] port : 输入口，见INPUT_IO_E
**           [in] mode : 触发模式，见INPUT_TRIG_E
**  返回:    无
*****************************************************************************/
static void AccStatusChange(INT8U port, INT8U mode)
{
    OS_ASSERT((port == IPT_ACC), RETURN_VOID);
    
    if (INPUT_TRIG_POSITIVE == mode) {
        if (s_acc_on_times < MAX_BAT_HEALTH_CHK_TIMES) {
            s_acc_on_times++;
        }
    } else if (INPUT_TRIG_NEGATIVE == mode) {
        
    }
}

/*****************************************************************************
**  函数名:  MainPwrDectCallbk
**  函数描述: 主电检测回调(表示主电端口)
**  参数:    无
**  返回:    无
*****************************************************************************/
__attribute__ ((section ("IRQ_HANDLE"))) static void MainPwrDectCallbk(void)
{
    OS_StartTmr(s_bat_tmr, _SECOND, 5);
    DAL_GPIO_PullupBatOutCtl();    
    s_bat_close_delay = 20;
    #if DEBUG_BAT > 0 
    debug_printf("<**** 主电断开,切换到备用电池 ****>\r\n");
    #endif
}

/*
********************************************************************************
* 定义对外接口
********************************************************************************
*/

/*****************************************************************************
**  函数名:  YX_BAT_IsConnect
**  函数描述: 是否有连接电池
**  参数:    无
**  返回:    0:未连接电池, 大于1表示连接电池
*****************************************************************************/
INT8U YX_BAT_IsConnect(void)
{
    INT8U   rt;
    INT32U  bat_tmp_val;
    
    rt = 0x00;
    if (DAL_INPUT_ReadFilterStatus(IPT_BATDET)) {
        rt |= 0x01;
    }

    /* 通过热敏电阻adc值作为判断 */
    bat_tmp_val = AC_ADC_GetValue(ADC_CH_BAT_TEMP);
    if ((bat_tmp_val >= MIN_BAT_TMP_FOR_CON) && (bat_tmp_val <= MAX_BAT_TMP_FOR_CON)) {
        rt |= 0x02;
    }
    
    return rt;
}

/*****************************************************************************
**  函数名:  YX_BAT_Status
**  函数描述: 获取电池状态
**  参数:    无
**  返回:    
*****************************************************************************/
INT8U YX_BAT_Status(void)
{
    
    return s_bat_man_dcb.status;
}

/*****************************************************************************
**  函数名:  YX_BAT_InterRegTestStar
**  函数描述: 启动内阻检测
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_BAT_InterRegTestStar(void)
{
    OS_StopTmr(s_bat_tmr);
    s_bat_man_dcb.step = HEALTH_CHK_STEP_INIT;
    OS_StartTmr(s_bat_health_chk_tmr, _TICK, 1);    
}

/*****************************************************************************
**  函数名:  YX_BAT_GetInterRegVale
**  函数描述: 获取电池内阻
**  参数:    无
**  返回:    电池内阻值(-1无效)
*****************************************************************************/
INT32U YX_BAT_GetInterRegVale(void)
{
    return s_inter_reg;
}

/*****************************************************************************
**  函数名:  YX_BAT_GetBatStatus
**  函数描述: 获取bat状态
**  参数:    无
**  返回:    bat 状态,见BAT_STA_E
*****************************************************************************/
INT8U YX_BAT_GetBatStatus(void)
{
    INT8U sta;
    sta = s_bat_man_dcb.status;
    /* 是否正在充电 */
    if (DAL_GPIO_GetBatCharEnSta()) {
        sta |= BAT_STA_CHARGE;
    } else {
        sta &= ~BAT_STA_CHARGE;
    }
    return sta;
}

/*****************************************************************************
**  函数名:  YX_BAT_SleepCtrl
**  函数描述: 备用电池相关控制口休眠唤醒控制
**  参数:    [in] ctl : TRUE:休眠设置, FALSE:唤醒设置
**  返回:    无
*****************************************************************************/
void YX_BAT_SleepCtrl(BOOLEAN ctl)
{
    if (ctl) {    /* 休眠 */
        OS_StopTmr(s_bat_tmr);
        OS_StopTmr(s_bat_health_chk_tmr);
        DAL_GPIO_PulldownBatOutCtl();
        DAL_GPIO_PulldownBatCcvTest();
        DAL_GPIO_PulldownBatCharEn();
        
    } else {      /* 唤醒 */
        OS_StartTmr(s_bat_tmr, _SECOND, 5);
        OS_StopTmr(s_bat_health_chk_tmr);
        DAL_GPIO_PullupBatOutCtl();
    }
}

/*****************************************************************************
**  函数名:  YX_BAT_MAN_Init
**  函数描述: 备电初始化
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_BAT_MAN_Init(void) 
{
    s_acc_on_times = 1;
    YX_MEMSET(&s_bat_man_dcb, 0x00, sizeof(DCB_T));
    
    DAL_GPIO_InitBatOutCtl();
    DAL_GPIO_InitBatCcvTest();
    DAL_GPIO_InitBatCharEn();

    DAL_INPUT_InstallTriggerProc(IPT_ACC, INPUT_TRIG_POSITIVE | INPUT_TRIG_NEGATIVE, AccStatusChange);

    s_bat_tmr = OS_CreateTmr(TSK_ID_APP, 0, BatPowerTmrPro);
    OS_StartTmr(s_bat_tmr, _SECOND, 3);
    
    s_bat_health_chk_tmr = OS_CreateTmr(TSK_ID_APP, 0, BatHealthCheckTmrPro);
    OS_StopTmr(s_bat_health_chk_tmr);
    
    /* 设置POW_DECT为唤醒源 */
    AC_EXTI_OpenExtiFunction(GPIO_PIN_E9, EXTI_TRIG_FALL, MainPwrDectCallbk);
}

