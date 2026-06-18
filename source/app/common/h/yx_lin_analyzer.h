/******************************************************************************
**
** 文件名   : yx_lin_analyzer.h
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
#ifndef H_YX_LIN_ANALYZER
#define H_YX_LIN_ANALYZER            1

/*
********************************************************************************
* 定义配置参数
********************************************************************************
*/

/* 多帧接收id */
#define NODE_RECV_BASE_ID      0x27      // 多帧接收基准id(从机id = base + Nx*2, Nx为从节点编号:(1~3))
#define NODE1_RECV_FIRST_ID    0x29      // 节点1多帧接收首帧ID
#define NODE1_RECV_CONTN_ID    0x2a      // 节点1多帧接收连续帧ID

#define NODE2_RECV_FIRST_ID    0x2b      // 节点2多帧接收首帧ID
#define NODE2_RECV_CONTN_ID    0x2c      // 节点2多帧接收连续帧ID

#define NODE3_RECV_FIRST_ID    0x2d      // 节点3多帧接收首帧ID
#define NODE3_RECV_CONTN_ID    0x2e      // 节点3多帧接收连续帧ID

/* 多帧发送id */
#define NODE_SEND_BASE_ID      0x21      // 多帧接收基准id(从机id = base + Nx*2, Nx为从节点编号:(1~3))
#define NODE1_SEND_FIRST_ID    0x23      // 节点1多帧接收首帧ID
#define NODE1_SEND_CONTN_ID    0x24      // 节点1多帧接收连续帧ID

#define NODE2_SEND_FIRST_ID    0x25      // 节点2多帧接收首帧ID
#define NODE2_SEND_CONTN_ID    0x26      // 节点2多帧接收连续帧ID

#define NODE3_SEND_FIRST_ID    0x27      // 节点3多帧接收首帧ID
#define NODE3_SEND_CONTN_ID    0x28      // 节点3多帧接收连续帧ID

// 请求的数据类型
typedef enum {
    LIN_DID_SN         = 0x01,           // SN码                                
    LIN_DID_SW         = 0x02,           // 软件版本号                   
    LIN_DID_HW         = 0x03,           // 硬件版本号                                      
    LIN_DID_IN_SW      = 0x04,           // 内部软件版本号                       
    LIN_DID_YJ_SDK_VER = 0x05,           // 银基SDK版本号 
    LIN_DID_YJ_RW_CMD  = 0x06,           // 银基读写指令
    LIN_DID_UPDATE_REQ     = 0x07,       // 请求从蓝牙升级         (读从蓝牙)
    LIN_DID_UPDATE_DAT     = 0x08,       // 下发从蓝牙升级数据     (写从蓝牙)
    LIN_DID_UPDATE_DAT_ACK = 0x09,       // 下发从蓝牙升级数据应答 (读从蓝牙)
    LIN_DID_UPDATE_RST     = 0x0A,       // 下发复位蓝牙数据
    MAX_LIN_DID
} LIN_DID_TYEP_E;

/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/
/* LIN多包数据发送结构 */
typedef struct {
    INT8U   id;                                                 /* 帧ID */
    INT8U   type;                                               /* 数据类型,见LIN_DATA_TYPE_E */
    INT8U   did;                                                /* DID数据类型,见LIN_DID_TYEP_E */                                            
    INT16U  dlc;                                                /* 数据长度,取值0~65535 */
    INT8U  *data;                                               /* 帧数据 */
} LIN_DATA_PACKET_T;

// LIN多帧发送结构
typedef struct {
    INT8U   isuse;                                              /* 是否使用 */
    INT8U   com;                                                /* Lin通道号 */
    INT8U   sndid;                                              /* 多帧发送id */
    INT16U  dlc;                                                /* 数据长度 */
    INT16U  idx;                                                /* 传输序号 */ 
    INT8U   type;                                               /* 多帧数据类型,见LIN_DATA_TYPE_E  */
    INT8U   did;                                                /* DID数据类型,见LIN_DID_TYEP_E */
    INT8U   curblock;                                           /* 当前已经发送块 */
    INT8U   maxblock;                                           /* 最大块大小 */
    INT8U   errcnt;                                             /* 错误计数器 */
    INT16U  timeout;                                            /* 超时计数,由于其他原因导致一直未收到指示 */
    INT8U   *buf;                                               /* 数据缓存 */
} LIN_PACKET_SEND_T;

// LIN多帧接收结构
typedef struct {
    INT8U   node;                                               /* 数据来着哪个从节点(1~3) */ 
    BOOLEAN did;                                                /* 请求数据类型，见LIN_DID_TYEP_E */
    BOOLEAN packet_isuse;                                       /* 标志是否开始多包传输 */
    BOOLEAN packet_isover;                                      /* 是否传输结束 */
    INT8U   packet_com;                                         /* Lin通道 */
    INT8U   packet_index;                                       /* 多包传输的包序号 */
    INT8U   packet_total;                                       /* 多包传输的总包数 */
    INT16U  packet_reclen;                                      /* 已经接收数据总长度 */
    INT16U  packet_datalen;                                     /* 多包传输的数据总长度 */
    INT16U  packet_tmrcnt;                                      /* 超时计数器 */ 
    INT8U*  packet_buf;                                         /* 多包传输缓存 */  
    INT8U   packet_id;                                          /* 多包传输的参数组号 */ 
} LIN_PACKET_RECV_T;

typedef void (* lin_recv_packet_t)(INT8U event, LIN_PACKET_RECV_T* recvPacket);
typedef void (* lin_send_packet_t)(INT8U event, INT8U sndid);

/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/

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
INT8U YX_LIN_Analyzer(INT8U com, LIN_DATA_T *rcvdata);

/*******************************************************************
** 函数名:     YX_LIN_SendPacket
** 函数描述:   发送多包数据
** 参数:       [in] candata: 需要分析的can数据
** 返回:       大于0: 该数据为高层协议数据
********************************************************************/
INT8U YX_LIN_SendPacket(INT8U com, LIN_DATA_PACKET_T *packet);

/*****************************************************************************
**  函数名:  YX_LIN_RegRecvPacketCb
**  函数描述: 注册多帧解析回调函数
**  参数:    [in] cb : 回调函数
**  返回:    无
*****************************************************************************/
void YX_LIN_RegRecvPacketCb(lin_recv_packet_t cb);

/*****************************************************************************
**  函数名:  YX_LIN_RegSendPacketCb
**  函数描述: 注册多帧发送回调函数
**  参数:    [in] cb :
**  返回:    无
*****************************************************************************/
void YX_LIN_RegSendPacketCb(lin_send_packet_t cb);

/*****************************************************************************
**  函数名:  YX_LIN_AN_Init
**  函数描述: LIN解析初始化
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_LIN_AN_Init(void);

#endif /* #ifndef H_YX_LIN_ANALYZER */ 

