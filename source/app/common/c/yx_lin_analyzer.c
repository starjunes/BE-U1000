/******************************************************************************
**
** 文件名   : yx_lin_analyzer.c
** 版权所有 : (c) 2005-2022 厦门雅迅网络股份有限公司
** 文件描述 : LIN总线协议解析 
** 创建人   : cym  ,  2022年7月16日 
**
 ******************************************************************************
**             修改历史记录
**===============================================================================
**| 日期       | 作者    |  修改记录
**===============================================================================
**| 2022 /7/16 | cym     |  创建该文件
**
*********************************************************************************/
#include "yx_include.h"
#include "hal_lin_drv.h"
#include "yx_lin_analyzer.h"

#if EN_LIN_DRV > 0
/*
********************************************************************************
* 定义配置参数
********************************************************************************
*/
#if EN_DEBUG > 0
#define DEBUG_LIN 1
#else
#define DEBUG_LIN 0
#endif

#define MAX_LIN_ERR_CNT      5

#define MAX_LIN_SND_PACKETS  5
#define MAX_LIN_RCV_PACKETS  5

// 5000ms超时
#define OVERTIME_PACKET_REC  500
#define OVERTIME_PACKET_SND  500

/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/


/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/
static INT8U s_linTmr;
static LIN_PACKET_SEND_T s_sndPacket[MAX_LIN_SND_PACKETS];
static LIN_PACKET_RECV_T s_rcvPacket[MAX_LIN_RCV_PACKETS];
static BOOLEAN s_linInit = FALSE;
static lin_recv_packet_t s_packetRecvCb = NULL;
static lin_send_packet_t s_packetSendCb = NULL;
/*
********************************************************************************
* 定义本地接口
********************************************************************************
*/

/*****************************************************************************
**  函数名:  LIN_IsSendId
**  函数描述: 是否为多帧发送id
**  参数:    [in] sendId :
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
static BOOLEAN LIN_IsSendId(INT8U sendId)
{
    if ((sendId == NODE1_SEND_FIRST_ID) || (sendId == NODE2_SEND_FIRST_ID) || (sendId == NODE3_SEND_FIRST_ID) ||
        (sendId == NODE1_RECV_CONTN_ID) || (sendId == NODE2_RECV_CONTN_ID) || (sendId == NODE3_RECV_CONTN_ID)) {
        return TRUE;    
    }
    return FALSE;
}

/*****************************************************************************
**  函数名:  LIN_IsRecvId
**  函数描述: 是否为多帧接收id
**  参数:    [in] recvId :
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
static BOOLEAN LIN_IsRecvId(INT8U recvId)
{
    if ((recvId == NODE1_RECV_FIRST_ID) || (recvId == NODE1_RECV_CONTN_ID) || 
        (recvId == NODE2_RECV_FIRST_ID) || (recvId == NODE2_RECV_CONTN_ID) || 
        (recvId == NODE3_RECV_FIRST_ID) || (recvId == NODE3_RECV_CONTN_ID)) {
        return TRUE;    
    }
    return FALSE;
}

/*******************************************************************
** 函数名:     LIN_SND
** 函数描述:   发送LIN多帧数据
** 参数:       [in] snddata: 需发送的数据指针结构
** 返回:       0:失败 1:成功 2:等待
********************************************************************/
static BOOLEAN LIN_SND(LIN_PACKET_SEND_T * snddata)
{
    LIN_DATA_T lindata;
    INT8U sndlen;
    BOOLEAN isover;
    INT16U sndidx;
    
    if(!snddata->isuse) {
        return FALSE;
    }

    isover = FALSE;
    
    lindata.type = snddata->type;
    
    if (lindata.type == LIN_DATA_TYPE_SEND) {
        lindata.dlc = 8;
        YX_MEMSET(lindata.data, 0x00, sizeof(lindata.data));      /* 无效数据用0xff填充 */
    } else {
        lindata.dlc = 0;
    }
    
    if (snddata->idx == 0) {
        if (lindata.type == LIN_DATA_TYPE_SEND) {
            lindata.id = snddata->sndid;
            lindata.data[0]  = 0x20;                              /* 0x20表示首诊 */
            lindata.data[1]  = ((snddata->dlc & 0xFF00) >> 8);    /* 数据长度 */
            lindata.data[2]  = (snddata->dlc & 0x00FF);           /* 数据长度 */
            if ((snddata->dlc % 7) > 0) {                          /* 包长度 */
                lindata.data[3]  =  snddata->dlc / 7 + 1;           
            } else {
                lindata.data[3]  =  snddata->dlc / 7;
            }
            
            lindata.data[4]  = snddata->did;                      /* 多帧数据类型 */
            lindata.data[5]  = 0x00;
            lindata.data[6]  = 0x00;
            lindata.data[7]  = 0x00;
        } else {
            lindata.id = snddata->sndid;
            sndidx = 0;
            if ((snddata->dlc - sndidx) <= 7) {
                isover = TRUE;
            }           
        }
    } else {
        if (lindata.type == LIN_DATA_TYPE_SEND) {
            lindata.id = snddata->sndid + 0x01;
            lindata.data[0] = snddata->idx - 1;         /* 包序号 */
            sndidx = ((snddata->idx - 1) * 7);
            if ((snddata->dlc - sndidx) > 7) {
                sndlen = 7;
            } else {
                sndlen = snddata->dlc - sndidx;
                isover = TRUE;
            }
            YX_MEMCPY(&lindata.data[1], 7, &snddata->buf[sndidx], sndlen);
        } else {
            lindata.id = snddata->sndid;
            sndidx = ((snddata->idx) * 7);
            if ((snddata->dlc - sndidx) <= 7) {
                isover = TRUE;
            }           
        }
    }

    if (!HAL_LIN_SendData(snddata->com, &lindata)) {
        snddata->errcnt++;    // 错误计数
        return FALSE;
    }

    snddata->errcnt = 0;
    snddata->idx++;
    if (isover) {
        
        if ((snddata->did == LIN_DID_UPDATE_DAT) && (snddata->type == LIN_DATA_TYPE_SEND)) {
            if (s_packetSendCb != NULL) {
                if (snddata->buf[0] != 0x08) {    // 从蓝牙升级数据时，以0x08开头，无需应答
                    s_packetSendCb(0x01, snddata->sndid);
                } else {
                    s_packetSendCb(0x04, snddata->sndid);
                }
            }
        }
        
        if (snddata->buf != NULL) {
            YX_DYM_Free(snddata->buf);
            snddata->buf = 0;
        }
        
        YX_MEMSET(snddata, 0, sizeof(LIN_PACKET_SEND_T));
    }
    return TRUE;

}

/*******************************************************************
** 函数名:     LIN_Analyzer
** 函数描述:   LIN接收多帧数据解析
** 参数:       [in] para:   多包数据缓存
**             [in] candata: 需要分析的can数据
** 返回:       true: 成功 false:失败
********************************************************************/
static BOOLEAN LIN_Analyzer(INT8U com, LIN_PACKET_RECV_T *packpara, LIN_DATA_T *lindata)
{
    INT8U i;
    INT16U  leftlen;
    INT32U packet_id;
    
    packet_id = lindata->id;

    if ((packet_id == NODE1_RECV_FIRST_ID) || (packet_id == NODE2_RECV_FIRST_ID) || (packet_id == NODE3_RECV_FIRST_ID)) { /* 多包消息头 */
        
        for (i = 0; i < MAX_LIN_RCV_PACKETS; i++) {                      /*存在相同id且未接收完整，直接替换掉*/
            if ((packpara[i].packet_id  == packet_id)
                && (packpara[i].packet_isuse) && (!packpara[i].packet_isover) 
                && (packpara[i].packet_com == com)) {
                if(packpara[i].packet_buf != NULL){
                    YX_DYM_Free(packpara[i].packet_buf);
                    packpara[i].packet_buf = NULL;

                    YX_MEMSET(&packpara[i], 0, sizeof(LIN_PACKET_RECV_T));
                }
                break;
            }
        }
        
        if (i == MAX_LIN_RCV_PACKETS) {
            for (i = 0; i < MAX_LIN_RCV_PACKETS; i++) {
                if (packpara[i].packet_isuse == FALSE) {
                    break;
                }
            }
    
            if(i == MAX_LIN_RCV_PACKETS) {
                #if DEBUG_LIN > 0
                printf_com("LIN接收没内存\r\n");
                #endif
                return TRUE;
            }
        }
        
        if (lindata->data[0] == 0x20) {
            YX_MEMSET(&packpara[i], 0, sizeof(LIN_PACKET_RECV_T));
            
            packpara[i].packet_buf = YX_DYM_Alloc(lindata->data[3]*7);
            if (packpara[i].packet_buf == NULL) {
                return TRUE;
            }
            
            packpara[i].packet_isuse = TRUE;
            packpara[i].packet_datalen  = (lindata->data[1] << 8) + lindata->data[2];    // 总长度 
            packpara[i].packet_id = packet_id;
            packpara[i].packet_total = lindata->data[3];                                 // 总包数
            packpara[i].packet_com = com;
            packpara[i].did = lindata->data[4];                                          // 请求的数据类型
            packpara[i].node = lindata->data[5];                                         // 从节点标号
            
            // 首帧事件
            if (s_packetRecvCb != NULL) {
                s_packetRecvCb(0x01, packpara);
            }
            #if DEBUG_LIN > 0
            printf_com("LIN多帧请求,packet_id =%x\r\n",packet_id);
            #endif            
        }
    }
    else if ((packet_id == NODE1_RECV_CONTN_ID) || (packet_id == NODE2_RECV_CONTN_ID) || (packet_id == NODE3_RECV_CONTN_ID)){
        
        for (i = 0; i < MAX_LIN_RCV_PACKETS; i++) {
            if (((packpara[i].packet_id + 0x01) == lindata->id)
                && (packpara[i].packet_isuse) && (!packpara[i].packet_isover) 
                && (packpara[i].packet_com == com)) {
                break;
            }
        }
 
        if (i == MAX_LIN_RCV_PACKETS) {
            return TRUE;
        }  
        
        if (packpara[i].packet_buf != NULL){
            if ((lindata->data[0] <= packpara[i].packet_total) && ((lindata->data[0] + 0x01) != 0)) {
                if ((lindata->data[0] == packpara[i].packet_index) || (lindata->data[0] == packpara[i].packet_index + 1)) {
                   
                    packpara[i].packet_index++;
                    packpara[i].packet_tmrcnt  = 0;
                    
                    if ((packpara[i].packet_reclen + 7) < packpara[i].packet_datalen) {
                        YX_MEMCPY(&packpara[i].packet_buf[packpara[i].packet_reclen], 7, &lindata->data[1], 7);
                        packpara[i].packet_reclen += 7;
                    } else {
                        leftlen = packpara[i].packet_datalen - packpara[i].packet_reclen;
                        YX_MEMCPY(&packpara[i].packet_buf[packpara[i].packet_reclen], leftlen, &lindata->data[1], leftlen);
                        packpara[i].packet_reclen += leftlen;
                    }

                    /* 最后一帧数据 */
                    if (((lindata->data[0] + 1) == packpara[i].packet_total) || (packpara[i].packet_reclen >= packpara[i].packet_datalen)) {
                        #if DEBUG_LIN > 0
                        printf_com("LIN多帧接收最后一帧\r\n");
                        #endif   
                       
                        packpara[i].packet_isover = TRUE;
                        
                        // 接收完成事件
                        if (s_packetRecvCb != NULL) {
                            s_packetRecvCb(0x02, packpara);
                        }
                        
                        if (packpara[i].packet_buf != NULL){
                            YX_DYM_Free(packpara[i].packet_buf);
                            packpara[i].packet_buf = NULL;
                        }
                        YX_MEMSET(&packpara[i], 0, sizeof(LIN_PACKET_RECV_T));

                    }
                }
            }
        }
    }
    return TRUE;
}    
/*******************************************************************
** 函数名:     ScanTmrProc
** 函数描述:   定时器
** 参数:       [in] pdata：定时器特征值
** 返回:       无
********************************************************************/
static void ScanTmrProc(void *pdata)
{
    #if 1
    INT8U i = 0;
    INT8U result;
    LIN_PACKET_RECV_T * recmanager;
    LIN_PACKET_SEND_T * sndmanager;

    recmanager = s_rcvPacket;
    sndmanager = s_sndPacket;
    
    /* 多包接收超时处理 */
    for (i = 0 ;i < MAX_LIN_RCV_PACKETS; i++) {
        if (recmanager[i].packet_isuse == TRUE) {               /* 多包接收超时处理 */
            if (++recmanager[i].packet_tmrcnt > OVERTIME_PACKET_REC) {
                recmanager[i].packet_isuse = FALSE;
                if (recmanager[i].packet_buf != NULL ) {
                    YX_DYM_Free(recmanager[i].packet_buf);
                    recmanager[i].packet_buf = NULL;                  
                }

                YX_MEMSET(&recmanager[i], 0, sizeof(LIN_PACKET_RECV_T));
            }
        }
    }

    /* 多包发送处理 */
    for (i = 0; i < MAX_LIN_SND_PACKETS; i++) {
        if (!sndmanager[i].isuse) {
            continue;
        }
        
        sndmanager[i].timeout++;                         /* 每次进入都把超时时间置位 */
        if (sndmanager[i].timeout >= OVERTIME_PACKET_SND) {

            if ((sndmanager[i].did == LIN_DID_UPDATE_DAT) && (sndmanager[i].type == LIN_DATA_TYPE_SEND)) {
                if (s_packetSendCb != NULL) {
                    s_packetSendCb(0x02, sndmanager[i].sndid);
                }
            }
            
            if (sndmanager[i].buf != NULL) {
                YX_DYM_Free(sndmanager[i].buf);
            }
            YX_MEMSET(&sndmanager[i], 0, sizeof(LIN_PACKET_SEND_T));
            continue;
        }
        

        /* 已经发送了最大块 */
        if((sndmanager[i].maxblock != 0) && (sndmanager[i].curblock >= sndmanager[i].maxblock)) {
            continue;
        }

        result = LIN_SND(&sndmanager[i]);
        
        if (result) {
            sndmanager[i].curblock ++;
            sndmanager[i].errcnt = 0;
            sndmanager[i].timeout = 0;
        }
        if (sndmanager[i].errcnt >= MAX_LIN_ERR_CNT) {
            
            if ((sndmanager[i].did == LIN_DID_UPDATE_DAT) && (sndmanager[i].type == LIN_DATA_TYPE_SEND)) {
                if (s_packetSendCb != NULL) {
                    s_packetSendCb(0x03, sndmanager[i].sndid);
                }
            }
            
            if (sndmanager[i].buf != NULL) {
                YX_DYM_Free(sndmanager[i].buf);
            }
            YX_MEMSET(&sndmanager[i], 0, sizeof(LIN_PACKET_SEND_T));
        }
    }
    #endif
}

/*
********************************************************************************
* 定义对外接口
********************************************************************************
*/

/*******************************************************************
** 函数名:     YX_LIN_Analyzer
** 函数描述:   can数据分析
** 参数:       [in] con    : 端口号
**             [in] rcvdata: 需要分析的lin数据
** 返回:       大于0: 该数据为高层协议数据
********************************************************************/
INT8U YX_LIN_Analyzer(INT8U com, LIN_DATA_T *rcvdata)
{
    LIN_PACKET_RECV_T * recmanager;
    
    if(!s_linInit) {
        return 0;
    }

    if (!LIN_IsRecvId(rcvdata->id)) {
        return 0;
    }
    
    recmanager = s_rcvPacket;
    return LIN_Analyzer(com, recmanager, rcvdata);
}

/*******************************************************************
** 函数名:     YX_LIN_SendPacket
** 函数描述:   发送多包数据
** 参数:       [in] candata: 需要分析的can数据
** 返回:       大于0: 该数据为高层协议数据
********************************************************************/
INT8U YX_LIN_SendPacket(INT8U com, LIN_DATA_PACKET_T *packet)
{
    INT8U i;
    LIN_PACKET_SEND_T * sndmanager;

    if(!s_linInit) {
        return 0;
    }

    if (com >= MAX_LIN_COM) {
        return 0;
    }
    if (packet->dlc == 0) {
        return 0;
    }
    // 判断发送类型
    if (/* (packet->type != LIN_DATA_TYPE_HEAD) &&  */
        (packet->type != LIN_DATA_TYPE_SEND) && 
        (packet->type != LIN_DATA_TYPE_RECV)) {
        return 0;
    }

    if (!LIN_IsSendId(packet->id)) {
        return 0;
    }
    
    sndmanager = s_sndPacket;
   
    for (i = 0; i < MAX_LIN_SND_PACKETS; i++) {
        if(!sndmanager[i].isuse) {
            break;
        }
    }

    if (i == MAX_LIN_SND_PACKETS) {
        return 0;
    }
    YX_MEMSET(&sndmanager[i], 0x00, sizeof(LIN_PACKET_SEND_T));
    if (packet->type == LIN_DATA_TYPE_SEND) {
        sndmanager[i].buf = YX_DYM_Alloc(packet->dlc);
        if (sndmanager[i].buf == NULL) {
            return 0;
        }
        
        sndmanager[i].isuse = TRUE;
        sndmanager[i].com = com;
        sndmanager[i].sndid = packet->id;
        sndmanager[i].dlc = packet->dlc;
        sndmanager[i].type = packet->type;
        sndmanager[i].did = packet->did;
        YX_MEMCPY(sndmanager[i].buf, packet->dlc, packet->data, packet->dlc);

    } else {
        sndmanager[i].isuse = TRUE;
        sndmanager[i].com = com;
        sndmanager[i].sndid = packet->id;
        sndmanager[i].dlc = packet->dlc;
        sndmanager[i].type = packet->type;
    }
    return TRUE;
}

/*****************************************************************************
**  函数名:  YX_LIN_RegRecvPacketCb
**  函数描述: 注册多帧解析回调函数
**  参数:    [in] cb :
**  返回:    无
*****************************************************************************/
void YX_LIN_RegRecvPacketCb(lin_recv_packet_t cb)
{
    if (cb != NULL) {
        s_packetRecvCb = cb;
    }
}

/*****************************************************************************
**  函数名:  YX_LIN_RegSendPacketCb
**  函数描述: 注册多帧发送回调函数
**  参数:    [in] cb :
**  返回:    无
*****************************************************************************/
void YX_LIN_RegSendPacketCb(lin_send_packet_t cb)
{
    if (cb != NULL) {
        s_packetSendCb = cb;
    }
}

/*****************************************************************************
**  函数名:  YX_LIN_AN_Init
**  函数描述: LIN解析初始化
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_LIN_AN_Init(void)
{
    YX_MEMSET(s_sndPacket, 0, sizeof(s_sndPacket));
    YX_MEMSET(s_rcvPacket, 0, sizeof(s_rcvPacket));
    
    s_linTmr  = OS_CreateTmr(TSK_ID_APP, (void *)0, ScanTmrProc);
    OS_StartTmr(s_linTmr,  _TICK, 1);
    s_linInit = TRUE;
}
#endif
