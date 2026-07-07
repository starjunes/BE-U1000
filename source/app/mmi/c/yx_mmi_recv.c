/********************************************************************************
**
** 文件名:     yx_mmi_recv.c
** 版权所有:   (c) 2007-2008 厦门雅迅网络股份有限公司
** 文件描述:   该模块主要实现外设数据接收处理
**
*********************************************************************************
**             修改历史记录
**===============================================================================
**| 日期       | 作者   |  修改记录
**===============================================================================
**| 2011/01/22 | 叶德焰 |  创建第一版本
*********************************************************************************/
#define GLOBALS_MMI_RECV    1
#include "yx_include.h"
#include "yx_debug.h"

#if EN_MMI > 0
#include "yx_mmi_drv.h"

/*
********************************************************************************
* 宏定义
********************************************************************************
*/
#define MAX_REG              55
#define PE_TYPE_DEF          PE_TYPE_YXMMI

#define PERIOD_SCAN          _HIGHTICK, 1
/* 注: PERTICK=1ms，扫描周期 1ms，理论 1000 次/秒 */

/* 消息头 */
#define RECV_HEAD0           0xAA
#define RECV_HEAD1           0xE5

/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/
typedef struct protocolreg {
    struct protocolreg  *next;
    INT16U type;
    void  (*c_handler)(INT16U type, INT8U *ptr, INT16U len);
    void  (*b_handler)(INT16U type, INT8U *ptr, INT16U len);
} PROTOCOL_REG_T;

typedef struct {
    INT16U rlen;
    INT8U rbuf[MMI_SIZE_HDL];
} RCB_T;

/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/
static INT8U s_scantmr;
static RCB_T s_rcb;
static PROTOCOL_REG_T s_reg_tbl[MAX_REG];
static PROTOCOL_REG_T *s_usedlist, *s_freelist;


/*******************************************************************
** 函数名:     HdlRecvData
** 函数描述:   MMI调度屏协议处理
** 参数:       [in] ptr : 数据(从校验字段开始)
** 返回:       无
********************************************************************/
static void HdlRecvData(INT8U *ptr, INT16U len)
{
    INT16U type;
    INT8U pro_ver;
    INT16U datalen;
    PROTOCOL_REG_T *curptr;

    /* 协议版本 */
    pro_ver = *(ptr + 2);
    
    /* 命令类型 */
    type = *(ptr + 3);
    type <<= 8;
    type |= *(ptr + 4);
    
    /* 消息长度 */
    datalen = *(ptr + 5);
    datalen <<= 8;
    datalen |= *(ptr + 6);

    /* 判断协议版本、长度是否正确 */
    if ((pro_ver != COM_VER_MMI) || (len != datalen + 7)) {
        return;
    }

    curptr = s_usedlist;

    while (curptr != 0) {
        if (curptr->type == type) {                                            /* 搜索对应类型 */
            OS_ASSERT((curptr->c_handler != 0), RETURN_VOID);                  /* 注册的处理函数不能为空 */
            OS_ASSERT((curptr->c_handler == curptr->b_handler), RETURN_VOID);  /* 注册的处理函数有效 */
            
            curptr->c_handler(type, ptr + 7, datalen);                         /* 去掉校验码和协议字段 */
            break;
        } else {
            curptr = curptr->next;
        }
    }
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
        findpos = YX_FindUnCharPos(dataptr, RECV_HEAD0, 0, dlen);
        if (findpos == dlen - 1) return datalen - 1;
        if (findpos == dlen) return -1;
        if (*(dataptr + findpos + 1) == RECV_HEAD1) return findpos + (dataptr - pdata);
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

    if (s_rcb.rlen >= 9) {
        /* 消息长度 */
    	datalen = ((s_rcb.rbuf[7] << 8) + s_rcb.rbuf[8]);

        /* 总长超出缓存 */
        if ((datalen + 9) > MMI_SIZE_HDL) {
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
        if (s_rcb.rlen >= (datalen + 9)) {
            /* 校验,从外设类型开始 */
            if ((s_rcb.rbuf[2] ==  YX_ChkSum_XOR(s_rcb.rbuf + 5, datalen + 4)) && (s_rcb.rbuf[3] == PE_TYPE_DEF)) {
                /* 解析,从校验字段开始 */
                HdlRecvData(s_rcb.rbuf + 2, datalen + 7);

                s_rcb.rlen -= datalen + 9;
                if(s_rcb.rlen != 0) {
                	memmove(s_rcb.rbuf, s_rcb.rbuf + datalen + 9, s_rcb.rlen);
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
void RecvHandle(INT8U rdata)
{
    if (((s_rcb.rlen == 0) && (rdata == RECV_HEAD0)) ||
        ((s_rcb.rlen == 1) && (rdata == RECV_HEAD1)) ||
        (s_rcb.rlen >= 2)) {
        /* 边界检查：防止缓冲区溢出 */
        if (s_rcb.rlen >= MMI_SIZE_HDL) {
            s_rcb.rlen = 0;
            if (rdata == RECV_HEAD0) {
                s_rcb.rbuf[s_rcb.rlen++] = rdata;
            }
            return;
        }
    	s_rcb.rbuf[s_rcb.rlen++] = rdata;
		while (s_rcb.rlen >= 9) {
			if (!HandleFrame()) break;
		}
    } else {
    	if ((s_rcb.rlen == 1) && (rdata == RECV_HEAD0)) {
    		s_rcb.rlen = 0;
    		s_rcb.rbuf[s_rcb.rlen++] = rdata;
    	} else {
            s_rcb.rlen = 0;
    	}
    }
}

/*******************************************************************
** 函数名:     ScanTmrProc
** 函数描述:   扫描定时器
** 参数:       [in] pdata:定时器特征值
** 返回:       无
********************************************************************/
static void ScanTmrProc(void *pdata)
{
    INT8U ch;
    INT16S recv;

    OS_StartTmr(s_scantmr, PERIOD_SCAN);

    for (;;) {
        if ((recv = YX_MMI_ReadByte()) == -1) {
            break;
        }

        ch = recv;
        RecvHandle(ch);
    }
    ClearWatchdog();
}

/*******************************************************************
** 函数名:     YX_MMI_InitRecv
** 函数描述:   外设接收模块初始化
** 参数:       无
** 返回:       无
********************************************************************/
void YX_MMI_InitRecv(void)
{
    INT8U i;
    
    YX_MEMSET(&s_rcb, 0, sizeof(s_rcb));
    
    for (i = 0; i < MAX_REG - 1; i++) {
        s_reg_tbl[i].next = &s_reg_tbl[i + 1];
        s_reg_tbl[i].type = 0;
        s_reg_tbl[i].c_handler = 0;
        s_reg_tbl[i].b_handler = 0;
    }
    s_reg_tbl[i].next      = 0;
    s_reg_tbl[i].type      = 0;
    s_reg_tbl[i].c_handler = 0;
    s_reg_tbl[i].b_handler = 0;
    
    s_freelist             = &s_reg_tbl[0];
    s_usedlist             = 0;
    
    s_scantmr = OS_CreateTmr(TSK_ID_APP, (void *)0, ScanTmrProc);
    OS_StartTmr(s_scantmr, PERIOD_SCAN);
}

/*******************************************************************
** 函数名:     YX_MMI_Register
** 函数描述:   外设接收处理注册
** 参数:       [in] type:   协议类型
**             [in] handler:协议处理函数
** 返回:       注册成功返回true，注册失败返回false
********************************************************************/
BOOLEAN YX_MMI_Register(INT16U type, void (*handler)(INT16U type, INT8U *ptr, INT16U len))
{
    PROTOCOL_REG_T *curptr;

    curptr = s_usedlist;
    while (curptr != 0) {                                                      /* 不能重复注册 */
        OS_ASSERT((curptr->type != type), RETURN_FALSE);
        curptr = curptr->next;
    }
    
    OS_ASSERT(handler != 0, RETURN_FALSE);                                     /* 注册的处理函数不能为空 */
    OS_ASSERT(s_freelist != 0, RETURN_FALSE);                                  /* 注册表已满则出错 */
    
    curptr = s_freelist;                                                       /* 新注册 */
    if (curptr != 0) {
        s_freelist        = curptr->next;
        curptr->next      = s_usedlist;
        s_usedlist        = curptr;
        curptr->type      = type;
        curptr->c_handler = handler;                                           /* 处理函数 */
        curptr->b_handler = handler;
        return true;
    } else {
        return false;
    }
}

#endif
