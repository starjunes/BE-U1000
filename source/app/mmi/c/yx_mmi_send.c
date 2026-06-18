/********************************************************************************
**
** 文件名:     yx_mmi_send.c
** 版权所有:   (c) 2007-2008 厦门雅迅网络股份有限公司
** 文件描述:   该模块主要实现MMI外设协议封装发送，发送链表管理
**
*********************************************************************************
**             修改历史记录
**===============================================================================
**| 日期       | 作者   |  修改记录
**===============================================================================
**| 2011/01/22 | 叶德焰 |  创建第一版本
*********************************************************************************/
#include "yx_include.h"
#include "yx_dym_drv.h"
#include "yx_list.h"
#include "yx_debug.h"

#if EN_MMI > 0
#include "yx_mmi_drv.h"



/*
********************************************************************************
* 宏定义
********************************************************************************
*/
#define NUM_MEM              20
#define MAX_SIZE             512       /* 数据长度限制 */
#define PE_TYPE_DEF          PE_TYPE_YXMMI

#define PERIOD_SEND          _TICK,  1

/* 消息头 */
#define SEND_HEAD0           0x55
#define SEND_HEAD1           0xEA
/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/
typedef struct {
    INT16U type;                       /* 命令类型 */
    INT16U seq;                        /* 命令流水号 */
    INT8U  ct_send;                    /* 重发次数 */
    INT16U ct_time;                    /* 重发等待时间计数 */
    INT16U flowtime;                   /* 重发等待时间 */
    INT16U slen;                       /* 数据长度 */
    INT8U  *sptr;                      /* 数据指针 */
    void   (*fp)(INT8U result);        /* 发送结果通知回调 */
} CELL_T;
/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/
static struct {
    NODE_T reserve;
    CELL_T cell;
} s_memory[NUM_MEM];

static INT8U s_sendtmr;
static LIST_T s_waitlist, s_readylist, s_freelist;
static INT16U s_seq;

/*****************************************************************************
**  函数名   : IsCmdTransparent
**  函数描述 : 是否为透传指令
**  参数     : [in] type : 指令
**  返回     : FALSE:不算透传指令 TRUE:透传指令
*****************************************************************************/
static BOOLEAN IsCmdTransparent(INT16U type)
{
    if (((type >= UP_PE_ACK_HOST_SET_PARA) && (type <= UP_PE_ACK_HOST_GET_PARA)) ||
         (type == UP_PE_ACK_DTC_CODE_REG) || (type == UP_PE_ACK_DTC_CODE_STATUS) ||
         (type == UP_PE_CMD_REAL_TIME_STATUS) || (type == UP_PE_ACK_COM_TRANSPARANT) ||
         (type == UP_PE_ACK_GSEN_SWITCH) || (type == UP_PE_CMD_GSEN_REPORT) ||
         (type == UP_PE_ACK_CAR_CTRL_REQ) || (type == UP_PE_CMD_CAR_CTRL_RESULT) || 
         (type == UP_PE_CMD_MCU_LOG) || (type == UP_PE_ACK_COM_GZ_REQ) ||
         (type == UP_PE_ACK_BT_CTRL_REQ) || (type == UP_PE_ACK_BT_DATA_DOWN) || (type == UP_PE_CMD_BT_DATA_UP) ||
         (type == UP_PE_CMD_AIRBAG_STA_UP) || (type == UP_PE_CMD_EBCALL_KEY || (type == UP_PE_CMD_BEEP_SOUND)  || 
		 (type == UP_PE_CMD_DVP_DATA_UP))
       ) {
        return TRUE;
    }
    return FALSE;
}

/*******************************************************************
** 函数名:     DelCell
** 函数描述:   删除节点
** 参数:       [in] cell:链表节点
** 参数:       [in] result:结果
** 返回:       无
********************************************************************/

static void DelCell(CELL_T *cell, INT8U result)
{
    void (*fp)(INT8U result);
    
    fp = cell->fp;
    
    if (cell->sptr != 0) {
        YX_DYM_Free(cell->sptr);
        cell->sptr = 0;
    }
    YX_LIST_AppendListEle(&s_freelist, (INT8U *)cell);            
    if (fp != 0) { 
        fp(result);
    }
}

/*******************************************************************
** 函数名:     ScanTmrProc
** 函数描述:   扫描定时器
** 参数:       [in] pdata:定时器特征值
** 返回:       无
********************************************************************/
static void SendTmrProc(void *pdata)
{
    CELL_T *cell, *next;
    
    pdata = pdata;
    
    if (YX_LIST_GetNodeNum(&s_waitlist) + YX_LIST_GetNodeNum(&s_readylist) == 0) {
        OS_StopTmr(s_sendtmr);
        return;
    }
    
    OS_StartTmr(s_sendtmr, PERIOD_SEND);
       
    cell = (CELL_T *)YX_LIST_GetListHead(&s_waitlist);                         /* 扫描等待链表，检测重传时间是否超时 */
    for (;;) {
        if (cell == 0) break;
        if (++cell->ct_time > cell->flowtime) {                                /* 重传时间超时 */
            cell->ct_time = 0;
            next = (CELL_T *)YX_LIST_DeleListEle(&s_waitlist,(INT8U *)cell);
            if (--cell->ct_send == 0) {                                        /* 超过最大重传次数 */
                DelCell(cell, _OVERTIME);
            } else {
                YX_LIST_AppendListEle(&s_readylist, (INT8U *)cell);
            }
            cell = next;
        } else { 
            cell = (CELL_T *)YX_LIST_GetNextEle((INT8U *)cell);
        }
    }
    
    cell = (CELL_T *)YX_LIST_GetListHead(&s_readylist);                        /* 扫描准备就绪链表，检查等待时间是否超时 */
    for (;;) {
        if (cell == 0) break;
        if (++cell->ct_time > cell->flowtime) {                                /* 等待时间超时 */
            cell->ct_time = 0;
            if (cell->ct_send == 0) {
                next = (CELL_T *)YX_LIST_DeleListEle(&s_readylist, (INT8U *)cell); /* 从就绪链表中删除节点 */
                DelCell(cell, _OVERTIME);
                cell = next;
                continue;
            } else {
                cell->ct_send--;
            }
        }
        cell = (CELL_T *)YX_LIST_GetNextEle((INT8U *)cell);
    }
   
    if (YX_LIST_GetNodeNum(&s_readylist) > 0) {                                /* 就绪链表中存在待发送节点 */
        cell = (CELL_T *)YX_LIST_GetListHead(&s_readylist);
        for (;;) {
            if (cell == 0) break;  
                
            if (cell->slen <= YX_MMI_UartLeftOfSendbuf()) {
                YX_MMI_SendData(cell->sptr, cell->slen);
            } else {
                #if DEBUG_ERR > 0 
                printf_com("串口缓存已满\r\n");   
                #endif
            }

            next = (CELL_T *)YX_LIST_DeleListEle(&s_readylist, (INT8U *)cell);
            if (cell->ct_send > 0) {                                           /* 需要重传的数据帧 */
                cell->ct_time = 0;
                YX_LIST_AppendListEle(&s_waitlist,(INT8U *)cell);
            } else {                                                           /* 无需继续重传的数据帧 */
                DelCell(cell, _SUCCESS);
            }
            cell = next;
        }
    }
}
/*******************************************************************
** 函数名:     DiagnoseProc
** 函数描述:   诊断函数
** 参数:       无
** 返回:       无
********************************************************************/
static void DiagnoseProc(void)
{
    INT16U count;
    
    count = YX_LIST_GetNodeNum(&s_waitlist) + YX_LIST_GetNodeNum(&s_readylist) + YX_LIST_GetNodeNum(&s_freelist);
    OS_ASSERT(count == sizeof(s_memory)/sizeof(s_memory[0]), RETURN_VOID);
    
     if (YX_LIST_GetNodeNum(&s_waitlist) + YX_LIST_GetNodeNum(&s_readylist) > 0) {
        OS_ASSERT(OS_TmrIsRun(s_sendtmr), RETURN_VOID);
    }
}

/*******************************************************************
** 函数名:     YX_MMI_InitSend
** 函数描述:   MMI调度屏发送模块初始化
** 参数:       无
** 返回:       无
********************************************************************/
void YX_MMI_InitSend(void)
{
    s_seq = 0;
    YX_LIST_Init(&s_waitlist);
    YX_LIST_Init(&s_readylist);
    YX_LIST_CreateList(&s_freelist, (INT8U *)s_memory, sizeof(s_memory)/sizeof(s_memory[0]), sizeof(s_memory[0]));
    
    s_sendtmr = OS_CreateTmr(TSK_ID_APP, (void *)0, SendTmrProc);
  
    printf("[MMI] Timers started\r\n");

    OS_RegistDiagnoseProc(DiagnoseProc);
}

/*******************************************************************
** 函数名:     YX_MMI_ListSend
** 函数描述:   MMI调度屏数据链表发送
** 参数:       [in] type: 协议类型
**             [in] ptr:  数据指针
**             [in] len:  数据长度
**             [in] ct_send:  发送次数
**             [in] ct_time:  重发等待时间，单位：秒
**             [in] fp:   发送结果通知
** 返回:       成功返回true，失败返回false
********************************************************************/
BOOLEAN YX_MMI_ListSend(INT16U type, INT8U *ptr, INT16U len, INT8U ct_send, INT16U ct_time, void(*fp)(INT8U))
{
    INT16U len_tmp;
    CELL_T *cell;         
   
	if (len > MAX_SIZE) {                                                      /* 数据帧长度过长 */
	    return false;
	}
	
    if ((cell = (CELL_T *)YX_LIST_DeleListHead(&s_freelist)) != 0) {           /* 申请链表节点 */
        cell->slen = len + 9;
        cell->sptr = YX_DYM_Alloc(cell->slen + 2);  //预留2字节给透传指令
        if (cell->sptr == 0) {
            #if DEBUG_ERR > 0 
            printf_com("YX_MMI_ListSend malloc memfail>\r\n");   
            #endif
            
            YX_LIST_AppendListEle(&s_freelist, (INT8U *)cell);                 /* 重新释放回已获取的空闲链表 */
            return false;
        }
        cell->type     = type;
        cell->seq      = s_seq++;
        cell->ct_send  = ct_send;
        cell->flowtime = ct_time * 50 + 1;                                     /* 等待重传时间 */
        cell->ct_time  = 0;
        cell->fp       = fp;

        /* 消息头 */
        cell->sptr[0] = SEND_HEAD0;
        cell->sptr[1] = SEND_HEAD1;    
        /* 外设类型 */
        cell->sptr[3] = PE_TYPE_DEF;      
        /* 协议版本 */
        cell->sptr[4] = COM_VER_MMI;        

        if (IsCmdTransparent(type)) { 
            /* 命令类型(大端模式) */
            cell->sptr[5] = (INT8U)(UP_PE_ACK_COM_TRANSPARANT >> 8);  
            cell->sptr[6] = (INT8U)UP_PE_ACK_COM_TRANSPARANT;                                                             
            
            /* 消息长度(大端模式) */
            len_tmp = len;
            len += 2;
            cell->sptr[7] = len >> 8;  
            cell->sptr[8] = len; 

            /* 增加2字节子命令 */
            cell->slen += 2;   
            /* 命令类型(大端模式) */
            cell->sptr[9] = type >> 8;  
            cell->sptr[10] = type;                 
            
            YX_MEMCPY(&(cell->sptr[11]), len_tmp, ptr, len_tmp);
            
            /* 异或校验和(从外设类型开始) */
            cell->sptr[2] = YX_ChkSum_XOR(cell->sptr + 5, len_tmp + 6);
            #if EN_DEBUG > 1
            printf_com("<**** (1)发送数据 ****>\r\n");
            printf_hex(cell->sptr, len_tmp + 11);
            printf_com("\r\n");
            #endif              
        } else {
            /* 命令类型(大端模式) */
            cell->sptr[5] = type >> 8;  
            cell->sptr[6] = type;                                                   
            
            /* 消息长度(大端模式) */
            cell->sptr[7] = len >> 8;  
            cell->sptr[8] = len; 
            
            YX_MEMCPY(&(cell->sptr[9]), len, ptr, len);
            
            /* 异或校验和(从外设类型开始) */
            cell->sptr[2] = YX_ChkSum_XOR(cell->sptr + 5, len + 4);
            #if EN_DEBUG > 1
            printf_com("<**** (2)发送数据 ****>\r\n");
            printf_hex(cell->sptr, len+9);
            printf_com("\r\n");
            #endif           
        }

        YX_LIST_AppendListEle(&s_readylist, (INT8U *)cell);                    /* 将新增节点放入就绪链表 */
        
        if (!OS_TmrIsRun(s_sendtmr)) {
            OS_StartTmr(s_sendtmr, PERIOD_SEND);
        }
        
        return true;
    } else {
        return false;
    }
}

/*******************************************************************
** 函数名:     YX_MMI_DirSend
** 函数描述:   直接发送，不挂到链表发送
** 参数:       [in] cmd: 协议类型
**             [in] ptr: 数据指针
**             [in] len: 数据长度
** 返回:       发送成功返回true，失败返回false
********************************************************************/
BOOLEAN YX_MMI_DirSend(INT16U type, INT8U *ptr, INT16U len)
{
    INT8U *memptr;
    INT16U dlen, memlen, len_tmp;
    BOOLEAN result;
    
    memlen = len + 12;
    memptr = YX_DYM_Alloc(memlen);
    if (memptr == 0) {
        #if DEBUG_ERR > 0
        printf_com("<YX_MMI_DirSend malloc memory fail>\r\n");
        #endif
        return false;
    }
    s_seq++;

    /* 消息头 */
    memptr[0] = SEND_HEAD0;
    memptr[1] = SEND_HEAD1;    
    /* 外设类型 */
    memptr[3] = PE_TYPE_DEF;      
    /* 协议版本 */
    memptr[4] = COM_VER_MMI;        

    if (IsCmdTransparent(type)) {
        /* 命令类型(大端模式) */
        memptr[5] = (INT8U)(UP_PE_ACK_COM_TRANSPARANT >> 8);  
        memptr[6] = (INT8U)UP_PE_ACK_COM_TRANSPARANT;                                                             
        
        /* 消息长度(大端模式) */
        len_tmp = len;
        len += 2;
        memptr[7] = len >> 8;  
        memptr[8] = len; 
        
        /* 命令类型(大端模式) */
        memptr[9] = type >> 8;  
        memptr[10] = type;   
        
        YX_MEMCPY(&memptr[11], len_tmp, ptr, len_tmp);
        
        /* 异或校验和(从外设类型开始) */
        memptr[2] = YX_ChkSum_XOR(&memptr[5], len_tmp + 6);
        dlen = len_tmp + 11;
        #if EN_DEBUG > 1
        printf_com("<**** (3)发送数据 ****>\r\n");
        printf_hex(memptr, len_tmp + 11);
        printf_com("\r\n");
        #endif            
    } else {
        /* 命令类型(大端模式) */
        memptr[5] = type >> 8;  
        memptr[6] = type;                                                   
        
        /* 消息长度(大端模式) */
        memptr[7] = len >> 8;  
        memptr[8] = len; 
        
        YX_MEMCPY(&memptr[9], len, ptr, len);
        
        /* 异或校验和(从外设类型开始) */
        memptr[2] = YX_ChkSum_XOR(&memptr[5], len + 4);
        dlen = len + 9;
        #if EN_DEBUG > 1
        printf_com("<**** (4)发送数据 ****>\r\n");
        printf_hex(memptr, len + 9);
        printf_com("\r\n");
        #endif            
    }

    result = YX_MMI_SendData(memptr, dlen);
    
    if (memptr != NULL) {
        YX_DYM_Free(memptr);
        memptr = NULL;
    }    

    return result;
}

/*******************************************************************
** 函数名:     YX_MMI_ListAck
** 函数描述:   MMI调度屏发送链表确认
** 参数:       [in] type: 协议类型
**             [in] result: 结果
** 返回:       成功返回true，失败返回false
********************************************************************/
BOOLEAN YX_MMI_ListAck(INT16U type, INT8U result)
{
    CELL_T  *cell;
    
    cell = (CELL_T *)YX_LIST_GetListHead(&s_waitlist);
    for (;;) {                                                                 /* 查找等待链表 */
        if (cell == 0) break;
        if ((cell->type == type) && (cell->ct_send > 0)) {                                              /* 查找到匹配的节点 */
            YX_LIST_DeleListEle(&s_waitlist, (INT8U *)cell);
            DelCell(cell, result);
            return true;
        } else {
            cell = (CELL_T *)YX_LIST_GetNextEle((INT8U *)cell);                /* 扫描下个节点 */
        }
    }

    cell = (CELL_T *)YX_LIST_GetListHead(&s_readylist);                        /* 查找就绪链表 */
    for (;;) {
        if (cell == 0) break;
        if ((cell->type == type) && (cell->ct_send > 0)) {                                              /* 查找到匹配节点 */
            YX_LIST_DeleListEle(&s_readylist, (INT8U *)cell);
            DelCell(cell, result);
            return true;
        } else {
            cell = (CELL_T *)YX_LIST_GetNextEle((INT8U *)cell);                /* 扫描下个节点 */
        }
    }
    return false;        
}

/*******************************************************************
** 函数名:     YX_MMI_ListSeqAck
** 函数描述:   MMI调度屏发送链表确认(带流水号)
** 参数:       [in] type: 协议类型
**             [in] seq: 流水号
**             [in] result: 结果
** 返回:       成功返回true，失败返回false
********************************************************************/
BOOLEAN YX_MMI_ListSeqAck(INT16U type, INT16U seq, INT8U result)
{
    CELL_T  *cell;
    
    cell = (CELL_T *)YX_LIST_GetListHead(&s_waitlist);
    for (;;) {                                                                 /* 查找等待链表 */
        if (cell == 0) break;
        if ((cell->type == type) && (cell->seq == seq)) {                      /* 查找到匹配的节点 */
            YX_LIST_DeleListEle(&s_waitlist, (INT8U *)cell);
            DelCell(cell, result);
            return true;
        } else {
            cell = (CELL_T *)YX_LIST_GetNextEle((INT8U *)cell);                /* 扫描下个节点 */
        }
    }

    cell = (CELL_T *)YX_LIST_GetListHead(&s_readylist);                        /* 查找就绪链表 */
    for (;;) {
        if (cell == 0) break;
        if ((cell->type == type) && (cell->seq == seq)) {                      /* 查找到匹配节点 */
            YX_LIST_DeleListEle(&s_readylist, (INT8U *)cell);
            DelCell(cell, result);
            return true;
        } else {
            cell = (CELL_T *)YX_LIST_GetNextEle((INT8U *)cell);                /* 扫描下个节点 */
        }
    }
    return false;        
}

/*******************************************************************
**  函数名  :  YX_MMI_GetSendSeq
** 函数描述:  获取发送流水号
** 参数:      无
**  返回参数:  无
********************************************************************/
INT16U YX_MMI_GetSendSeq(void)
{
    return s_seq;
}

#endif


