/******************************************************************************
**
** Filename:     yx_misc.c
** Copyright:    
** Description:  该模块主要实现通用杂项工具类函数
**
-------------------------------------------------------------------------------
**             Revision history
**-----------------------------------------------------------------------------
**| 2014/03/09 | 叶德焰 |  创建文件
*******************************************************************************/
#include "hal_include.h"
#include "yx_misc.h"
#include "time.h"


/*
********************************************************************************
* define config parameters
********************************************************************************
*/

/*
********************************************************************************
* define struct
********************************************************************************
*/

/*
********************************************************************************
* define module variants
********************************************************************************
*/
 static INT16U const crc16_table[256] =
    {
        0x0000, 0x8005, 0x800F, 0x000A, 0x801B, 0x001E, 0x0014, 0x8011,
        0x8033, 0x0036, 0x003C, 0x8039, 0x0028, 0x802D, 0x8027, 0x0022,
        0x8063, 0x0066, 0x006C, 0x8069, 0x0078, 0x807D, 0x8077, 0x0072,
        0x0050, 0x8055, 0x805F, 0x005A, 0x804B, 0x004E, 0x0044, 0x8041,
        0x80C3, 0x00C6, 0x00CC, 0x80C9, 0x00D8, 0x80DD, 0x80D7, 0x00D2,
        0x00F0, 0x80F5, 0x80FF, 0x00FA, 0x80EB, 0x00EE, 0x00E4, 0x80E1,
        0x00A0, 0x80A5, 0x80AF, 0x00AA, 0x80BB, 0x00BE, 0x00B4, 0x80B1,
        0x8093, 0x0096, 0x009C, 0x8099, 0x0088, 0x808D, 0x8087, 0x0082,
        0x8183, 0x0186, 0x018C, 0x8189, 0x0198, 0x819D, 0x8197, 0x0192,
        0x01B0, 0x81B5, 0x81BF, 0x01BA, 0x81AB, 0x01AE, 0x01A4, 0x81A1,
        0x01E0, 0x81E5, 0x81EF, 0x01EA, 0x81FB, 0x01FE, 0x01F4, 0x81F1,
        0x81D3, 0x01D6, 0x01DC, 0x81D9, 0x01C8, 0x81CD, 0x81C7, 0x01C2,
        0x0140, 0x8145, 0x814F, 0x014A, 0x815B, 0x015E, 0x0154, 0x8151,
        0x8173, 0x0176, 0x017C, 0x8179, 0x0168, 0x816D, 0x8167, 0x0162,
        0x8123, 0x0126, 0x012C, 0x8129, 0x0138, 0x813D, 0x8137, 0x0132,
        0x0110, 0x8115, 0x811F, 0x011A, 0x810B, 0x010E, 0x0104, 0x8101,
        0x8303, 0x0306, 0x030C, 0x8309, 0x0318, 0x831D, 0x8317, 0x0312,
        0x0330, 0x8335, 0x833F, 0x033A, 0x832B, 0x032E, 0x0324, 0x8321,
        0x0360, 0x8365, 0x836F, 0x036A, 0x837B, 0x037E, 0x0374, 0x8371,
        0x8353, 0x0356, 0x035C, 0x8359, 0x0348, 0x834D, 0x8347, 0x0342,
        0x03C0, 0x83C5, 0x83CF, 0x03CA, 0x83DB, 0x03DE, 0x03D4, 0x83D1,
        0x83F3, 0x03F6, 0x03FC, 0x83F9, 0x03E8, 0x83ED, 0x83E7, 0x03E2,
        0x83A3, 0x03A6, 0x03AC, 0x83A9, 0x03B8, 0x83BD, 0x83B7, 0x03B2,
        0x0390, 0x8395, 0x839F, 0x039A, 0x838B, 0x038E, 0x0384, 0x8381,
        0x0280, 0x8285, 0x828F, 0x028A, 0x829B, 0x029E, 0x0294, 0x8291,
        0x82B3, 0x02B6, 0x02BC, 0x82B9, 0x02A8, 0x82AD, 0x82A7, 0x02A2,
        0x82E3, 0x02E6, 0x02EC, 0x82E9, 0x02F8, 0x82FD, 0x82F7, 0x02F2,
        0x02D0, 0x82D5, 0x82DF, 0x02DA, 0x82CB, 0x02CE, 0x02C4, 0x82C1,
        0x8243, 0x0246, 0x024C, 0x8249, 0x0258, 0x825D, 0x8257, 0x0252,
        0x0270, 0x8275, 0x827F, 0x027A, 0x826B, 0x026E, 0x0264, 0x8261,
        0x0220, 0x8225, 0x822F, 0x022A, 0x823B, 0x023E, 0x0234, 0x8231,
        0x8213, 0x0216, 0x021C, 0x8219, 0x0208, 0x820D, 0x8207, 0x0202,
    };



/*******************************************************************
** 函数名称:   YX_HexToChar
** 函数描述:   将输入16进制字节数据的低4位值转换成字符
** 参数:       [in]  inbyte: 输入字节
** 返回:       返回字符
********************************************************************/
INT8U YX_HexToChar(INT8U inbyte)
{
    INT8U temp;
    
    temp = inbyte & 0x0F;
    if (temp < 0x0A) {
        return (temp + '0');
    } else {
        return (temp - 0x0A + 'A');
    }
}

/*******************************************************************
** 函数名称:   YX_CharToHex
** 函数描述:   将输入字符转化成16进制字节数据
** 参数:       [in]  inchar: 输入字符
** 返回:       返回16进制值
********************************************************************/
INT8U YX_CharToHex(INT8U inchar)
{
    if (inchar >= '0' && inchar <= '9') {
        return (inchar - '0');
    } else if (inchar >= 'A' && inchar <= 'F') {
        return (inchar - 'A' + 0x0A);
    } else if (inchar >= 'a' && inchar <= 'f') {
        return (inchar - 'a' + 0x0A);
    } else {
        return 0;
    }
}

/*******************************************************************
** 函数名:     YX_GetChkSum
** 函数描述:   计算逐个字节累加校验码,取最低字节
** 参数:       [in] dptr:      数据区地址
**             [in] len:       数据区长度
** 返回:       单字节累加校验码
********************************************************************/
INT8U YX_GetChkSum(INT8U *dptr, INT32U len)
{
    INT8U result;
	
    result = 0;
    for (; len > 0; len--) {
        result += *dptr++;
    }
    return result;
}

/*******************************************************************
** 函数名:     YX_GetChkSum_N
** 函数描述:   计算逐个字节累加校验码,取最低字节取反
** 参数:       [in] dptr:      数据区地址
**             [in] len:       数据区长度
** 返回:       单字节累加校验码反码
********************************************************************/
INT8U YX_GetChkSum_N(INT8U *dptr, INT32U len)
{
    return (~YX_GetChkSum(dptr, len));
}

/*******************************************************************
** 函数名:     YX_GetNChkSum
** 函数描述:   计算逐个字节取反后累加校验码,取最低字节
** 参数:       [in] dptr:      数据区地址
**             [in] len:       数据区长度
** 返回:       单字节累加校验码
********************************************************************/
INT8U YX_GetNChkSum(INT8U *dptr, INT32U len)
{
    INT8U result;
	
    result = 0;
    for (; len > 0; len--) {
        result += (INT8U)(~(*dptr++));
    }
    return result;
}

/*******************************************************************
** 函数名:     YX_ChkSum_XOR
** 函数描述:   计算逐个字节异或校验码
** 参数:       [in] dptr:      数据区地址
**             [in] len:       数据区长度
** 返回:       校验码
********************************************************************/
INT8U YX_ChkSum_XOR(INT8U *dptr, INT32U len)
{
    INT8U result;
	
    result = 0;
    for (; len > 0; len--) {
        result ^= *dptr++;
    }
    return result;
}

/*******************************************************************
** 函数名:     YX_CheckSum_1U
** 函数描述:   单字节校验码算法
** 参数:       [in] ptr:      目标数据地址
**             [in] len:      目标数据长度
** 返回:       单字节校验码
********************************************************************/
INT8U YX_CheckSum_1U(INT8U *ptr, INT32U len)
{
    INT32U i;
    INT16U chksum;
    
    chksum = 0;
    for (i = 0; i < len; i++) {
        chksum += *ptr++;
        chksum = (chksum & 0xFF) + (chksum >> 8);
    }
    chksum += 1;
    return chksum;
}

/*******************************************************************
** 函数名:     YX_CheckSum_1UB
** 函数描述:   单字节校验码算法,数据取反码后再计算校验和
** 参数:       [in] ptr:      目标数据地址
**             [in] len:      目标数据长度
** 返回:       单字节校验码
********************************************************************/
INT8U YX_CheckSum_1UB(INT8U *ptr, INT32U len)
{
    INT32U i;
    INT16U chksum;
    
    chksum = 0;
    for (i = 0; i < len; i++) {
        chksum += (INT8U)(~(*ptr++));
        chksum = (chksum & 0xFF) + (chksum >> 8);
    }
    chksum += 1;
    return chksum;
}

/*******************************************************************
** 函数名:     YX_CheckSum_2U
** 函数描述:   双字节校验码算法
** 参数:       [in] ptr:      目标数据地址
**             [in] len:      目标数据长度
** 返回:       双字节校验码
********************************************************************/
INT16U YX_CheckSum_2U(INT8U *ptr, INT32U len)
{
    INT8U  temp;
    INT16U chksum;
    
    temp    = YX_CheckSum_1U(ptr, len);
    chksum  = (INT16U)temp << 8;
    temp    = YX_CheckSum_1UB(ptr, len);
    chksum |= temp;
    return chksum;
}

/*******************************************************************
** 函数名:     YX_AsciiToBcd
** 函数描述:   ASCII码转换为BCD码
** 参数:       [out] dptr: 输出转换数据
** 参数:       [out] dptr: 输入转换数据
**             [in]  len:  转换数据长度
** 返回:       校验码
********************************************************************/
INT32U YX_AsciiToBcd(INT8U *dptr, INT8U *sptr, INT32U slen)
{
    INT32U retlen, i;

    if (0 == slen) {
        return 0;
    }
    
    retlen = 0;
    if ((slen % 2) != 0) {
        *dptr++ = YX_CharToHex(*sptr++);
        slen--;
        retlen++;
    }
    
    for (i = 0; i < slen; i++) {
       if ((i % 2) == 0) {
           *dptr = (YX_CharToHex(*sptr++) << 4) & 0xF0;
       } else {
           *dptr += YX_CharToHex(*sptr++);
 	       dptr++;
 	       retlen++;
       }
   }
   
   return retlen;
}

/*******************************************************************
** 函数名:     YX_EncodeStuffData
** 函数描述:   编码填充指定填充字
** 参数:       [out] dptr:   目的数据指针
**             [in]  maxlen: 目的数据最大长度
**             [in]  sptr:   源数据指针
**             [in]  slen:   源数据长度
**             [in]  flag:   填充字
** 返回:       无
********************************************************************/
void YX_EncodeStuffData(INT8U *dptr, INT16U maxlen, INT8U *sptr, INT16U slen, INT8U flag)
{
    if (slen > maxlen) {
        slen = maxlen;
    }
    
    for (; slen > 0; slen--, maxlen--) {
        *dptr++ = *sptr++;
    }
    
    for (; maxlen > 0; maxlen--) {
        *dptr++ = flag;
    }
}

/*******************************************************************
** 函数名:     YX_DecodeStuffData
** 函数描述:   解码以填充字为结束符数据
** 参数:       [out] dptr:   目的数据指针
**             [in]  maxlen: 目的数据最大长度
**             [in]  sptr:   源数据指针
**             [in]  slen:   源数据长度
**             [in]  flag:   填充字
** 返回:       返回解码后长度
********************************************************************/
INT16U YX_DecodeStuffData(INT8U *dptr, INT16U maxlen, INT8U *sptr, INT16U slen, INT8U flag)
{
    INT16U rlen;
    
    rlen = 0;
    for (; slen > 0 && maxlen > 0; slen--, maxlen--) {
        if (*sptr == flag) {
            break;
        }
        *dptr++ = *sptr++;
        rlen++;
    }
    return rlen;
}

/*******************************************************************
** 函数名:     YX_DecodeStuffDataLen
** 函数描述:   解码以填充字为结束符数据
** 参数:       [in]  sptr:   源数据指针
**             [in]  slen:   源数据长度
**             [in]  flag:   填充字
** 返回:       返回解码后长度
********************************************************************/
INT16U YX_DecodeStuffDataLen(INT8U *sptr, INT16U slen, INT8U flag)
{
    INT16U rlen;
    
    rlen = 0;
    for (; slen > 0; slen--) {
        if (*sptr++ == flag) {
            break;
        }
        rlen++;
    }
    return rlen;
}

/*******************************************************************
** 函数名:     YX_DecToAscii
** 函数描述:   10进制转化为ASCII码字符串,如0x11->"17"
** 参数:       [out] dptr:   目的数据指针
**             [in]  data:   待转换数据
**             [in]  reflen: 转换后长度,如果填0，则以实际转换位数为准,不在前面填充0
** 返回:       返回转换后长度
********************************************************************/
INT8U YX_DecToAscii(INT8U *dptr, INT32U data, INT8U reflen)
{
    INT8U i, len, temp;
    INT8U *tempptr;
    
    len     = 0;
    tempptr = dptr;
    for (;;) {
        *dptr++ = YX_HexToChar(data % 10);
        len++;
        if (data < 10) {
            break;
        } else {
            data /= 10;
        }
    }
    
    if (len != 0) {
        dptr = tempptr;
        for (i = 0; i < (len/2); i++) {
            temp = *(dptr + i);
            *(dptr + i) = *(dptr + (len - 1 - i));
            *(dptr + (len - 1 - i)) = temp;
        }
        
        if (reflen > len) {
            dptr = tempptr + (len - 1);
            for (i = 1; i <= reflen; i++) {
                if (i <= len) {
                    *(dptr + (reflen - len)) = *dptr;
                } else {
                    *(dptr + (reflen - len)) = '0';
                }
                dptr--;
            }
            len = reflen;
        }
    }
    return len;
}

/*******************************************************************
** 函数名:     YX_HexToBcd
** 函数描述:   HEX转换为BCD
** 参数:       [in]  sptr:   待转换数据指针
**             [in]  slen:   待转换数据最大长度
**             [out] dptr:   转换后数据
**             [in]  maxlen: 数据缓存最大长度
** 返回:       无
********************************************************************/
void YX_HexToBcd(INT8U *sptr, INT32U slen, INT8U *dptr, INT32U maxlen)
{
    INT32U i;
    
    if (maxlen < slen) {
        return;
    }
    
    for (i = 0; i < slen; i++) {
        dptr[i] = (sptr[i] / 10) * 16 + (sptr[i] % 10);
    }
}

/*******************************************************************
** 函数名:     YX_HexToAscii
** 函数描述:   HEX转换为ASCII码
** 参数:       [in]  sptr:   待转换数据指针
**             [in]  len:   待转换数据最大长度
**             [out] dptr:   转换后数据
** 返回:       转换后长度
********************************************************************/
INT16U YX_HexToAscii(INT8U *dptr, INT8U *sptr, INT16U len)
{
    INT16U i;
    INT8U  stemp;
    
    for (i = 1; i <= len; i++) {
        stemp = *sptr++;
        *dptr++ = YX_HexToChar(stemp >> 4);
        *dptr++ = YX_HexToChar(stemp & 0x0F);
    }
    return (2 * len);
}

/*******************************************************************
** 函数名:     YX_AsciiToHex
** 函数描述:   ASCII转换为HEX,如"1122"->0x11 0x22
** 参数:       [out] dptr:   转换后数据
**             [in]  maxlen: 转换后数据缓存最大长度
**             [in]  sptr:   待转换数据指针
**             [in]  slen:   待转换数据长度,必须为偶数
** 返回:       返回转后长度,失败返回0
********************************************************************/
INT32U YX_AsciiToHex(INT8U *dptr, INT32U maxlen, INT8U *sptr, INT32U slen)
{
    INT32U i;
    INT8U dtemp, stemp;
    
    if (slen % 2) {
        return 0;
    }
    slen /= 2;
    for (i = 0; i < slen; i++) {
        stemp   = YX_CharToHex(*sptr++);
        dtemp   = stemp << 4;
        *dptr++ = YX_CharToHex(*sptr++) | dtemp;
    }
    return slen;
}

/*******************************************************************
** 函数名:     YX_DeassembleByRules
** 函数描述:   标准外设数据解码
** 参数:       [out] dptr:   目的数据指针
**             [in]  dlen:   目的缓存最大长度
**             [in]  sptr:   待转换数据
**             [in]  slen:   转转换数据长度
**             [in]  rule:   转转规则
** 返回:       返回转换后长度
********************************************************************/
INT16U YX_DeassembleByRules(INT8U *dptr, INT16U dlen, INT8U *sptr, INT16U slen, ASMRULE_T const *rule)
{
    INT16U rlen;
    INT8U  prechar, curchar, c_convert0;
    
    if (rule == 0) {
        return 0;
    }
    
    c_convert0 = rule->c_convert0;
    rlen = 0;
    prechar = (~c_convert0);
    for (; slen > 0; slen--) {
        curchar = *sptr++;
        if (prechar == c_convert0) {
            if (curchar == rule->c_convert1) {            /* c_convert0 + c_convert1 = c_flags */
                prechar = (~c_convert0);
                if (rlen < dlen) {
                    *dptr++ = rule->c_flags;
                    rlen++;
                } else {
                    return 0;
                }
            } else if (curchar == rule->c_convert2) {     /* c_convert0 + c_convert2 = c_convert0 */
                prechar = (~c_convert0);
                if (rlen < dlen) {
                    *dptr++ = c_convert0;
                    rlen++;
                } else {
                    return 0;
                }
            } else if ((curchar == rule->c_convert3) && (rule->c_flags_ext != 0)) {     /* c_convert0 + c_convert3 = c_flags_ext */
                prechar = (~c_convert0);
                if (rlen < dlen) {
                    *dptr++ = rule->c_flags_ext;
                    rlen++;
                } else {
                    return 0;
                }
            } else {
                return 0;
            }
        } else {
            if ((prechar = curchar) != c_convert0) {
                if (rlen < dlen) {
                    *dptr++ = curchar;
                    rlen++;
                } else {
                    return 0;
                }
            }
        }
    }
    return rlen;
}

/*******************************************************************
** 函数名:     YX_AssembleByRules
** 函数描述:   标准外设数据编码
** 参数:       [out] dptr:   目的数据指针
**             [in]  dlen:   目的缓存最大长度
**             [in]  sptr:   待转换数据
**             [in]  slen:   转转换数据长度
**             [in]  rule:   转转规则
** 返回:       返回转换后长度
********************************************************************/
INT16U YX_AssembleByRules(INT8U *dptr, INT16U dlen, INT8U *sptr, INT16U slen, ASMRULE_T const *rule)
{
    INT8U  temp;
    INT16U rlen;
    
    if (rule == 0) {
        return 0;
    }
    
    *dptr++ = rule->c_flags;
    rlen    = 1;
    for (; slen > 0; slen--) {
        temp = *sptr++;
        if (temp == rule->c_flags) {            /* c_flags    = c_convert0 + c_convert1 */
            if (rlen < dlen - 2) {
                *dptr++ = rule->c_convert0;
                *dptr++ = rule->c_convert1;
                 rlen += 2;
             } else {
                 return 0;
             }
        } else if (temp == rule->c_convert0) {  /* c_convert0 = c_convert0 + c_convert2 */
            if (rlen < dlen - 2) {
                *dptr++ = rule->c_convert0;
                *dptr++ = rule->c_convert2;
                rlen += 2;
            } else {
                return 0;
            }
        } else if((temp == rule->c_flags_ext) && (rule->c_flags_ext != 0)) {
          
            if (rlen < dlen - 2) {
                *dptr++ = rule->c_convert0;
                *dptr++ = rule->c_convert3;
                rlen += 2;
            } else {
                return 0;
            }

        } else {
            if (rlen < dlen - 1) {
                *dptr++ = temp;
                rlen++;
            } else {
                 return 0;
             }
        }
    }
    
    *dptr = rule->c_flags;
    rlen++;
    return rlen;
}

//#if EN_AT > 0
static INT8U YX_UpperChar(INT8U ch)
{
    if (ch >= 'a' && ch <= 'z') 
        ch = 'A' + (ch - 'a');
    return ch;
}

static INT8U YX_CmpChar(BOOLEAN matchcase, INT8U ch1, INT8U ch2)
{
    if (matchcase != CASESENSITIVE) {
        ch1 = YX_UpperChar(ch1);
        ch2 = YX_UpperChar(ch2);
    }
    if (ch1 > ch2) return STR_GREAT;
    else if (ch1 < ch2) return STR_LESS;
    else return STR_EQUAL;
}

INT16U YX_FindCharPos(INT8U *sptr, char findchar, INT8U numchar, INT16U maxlen)
{
    INT16U pos;
    
    if (maxlen == 0) return 0;
    pos = 0;
    for (;;) {
        if (*sptr++ == findchar) {
            if (numchar == 0) break;
            else numchar--;
        }
        maxlen--;
        pos++;
        if (maxlen == 0) break;
    }
    return pos;
}

INT16U YX_FindUnCharPos(INT8U *sptr, INT8U findchar, INT8U numchar, INT16U maxlen)
{
    INT16U pos;
    
    if (maxlen == 0) return 0;
    pos = 0;
    for (;;) {
        if (*sptr++ == findchar) {
            if (numchar == 0) break;
            else numchar--;
        }
        maxlen--;
        pos++;
        if (maxlen == 0) break;
    }
    return pos;
}

INT16U YX_SearchDigitalString(INT8U *ptr, INT16U maxlen, INT8U flagchar, INT8U numflag)
{
    BOOLEAN find;
    INT16U  result;
    volatile INT8U *bptr = 0, *eptr = 0;
    
    find = FALSE;
    for(;;) {
        if (maxlen == 0) {
            find = FALSE;
            break;
        }
        if (*ptr == flagchar) {
            numflag--;
            if (numflag == 0) {
                eptr = ptr;
                break;
            }
        }
        if (*ptr >= '0' && *ptr <= '9') {
            if (!find) {
                find = TRUE;
                bptr = ptr;
            }
        } else {
            find = FALSE;
        }
        ptr++;
        maxlen--;
    }
    
    if (find) {
        result = 0;
        for(;;) {
            result = result * 10 + YX_CharToHex(*bptr++);
            if (bptr == eptr) break;
        }
    } else {
        result = 0xffff;
    }
    return result;
}

INT16U YX_SearchString(INT8U *dptr, INT16U limitlen, INT8U *sptr, INT16U maxlen, INT8U flagchar, INT8U numflag)
{
    BOOLEAN find;
    INT16U  len;
    volatile INT8U *bptr, *eptr;
    
    find = FALSE;
    for(;;) {
        if (maxlen == 0) {
            find = FALSE;
            break;
        }
        if (*sptr == flagchar) {
            if (!find) {
                find = TRUE;
                bptr = sptr;
            } else {
                numflag--;
                if (numflag == 0) {
                    eptr = sptr;
                    break;
                } else {
                    find = FALSE;
                }
            }
        }
        sptr++;
        maxlen--;
    }
    
    if (find) {
        len = 0;
        bptr++;
        while(bptr != eptr) {
            if (len >= limitlen) {
                len = 0;
                break;
            }
            *dptr++ = *bptr++;
            len++;
        }
        return len;
    } else {
        return 0;
    }
}

INT8U YX_ACmpString(BOOLEAN matchcase, INT8U *ptr1, INT8U *ptr2, INT16U len1, INT16U len2)
{
    INT8U result;
    
    for (;;) {
        if (len1 == 0 && len2 == 0) return STR_EQUAL;
        if (len1 == 0) return STR_LESS;
        if (len2 == 0) return STR_GREAT;
        
        result = YX_CmpChar(matchcase, *ptr1++, *ptr2++);
        if (result != STR_EQUAL) {
            return result;
        } else {
            len1--;
            len2--;
        }
    }
}

INT8U YX_CmpString(INT8U *ptr1, INT8U *ptr2, INT16U len)
{
    INT8U result;
    
    for (;;) {
        if (len == 0) return STR_EQUAL;
        result = YX_CmpChar(CASESENSITIVE, *ptr1++, *ptr2++);
        if (result != STR_EQUAL) return result;
        else len--;
    }
}

INT8U YX_GetSmall(INT8U Data1,INT8U Data2)
{
  if(Data1<Data2) return Data1;
  else return Data2;
}

INT8U YX_CmpData(INT8U *Buf1,INT8U *Buf2,INT8U Len1,INT8U Len2){  
    INT8U Result;  
    Result = YX_CmpString(Buf1,Buf2,YX_GetSmall(Len1,Len2));  
    if(Result==STR_EQUAL)     {      
        if(Len1>Len2) return STR_GREAT;
        else if(Len1<Len2) return STR_LESS;
    }   
    return Result;
}

BOOLEAN YX_SearchKeyWordFromHead(INT8U *ptr, INT16U maxlen, char *sptr)
{
    if (*sptr == 0) return FALSE;
    while(maxlen > 0) {
        if (*ptr++ == *sptr++) {
            if (*sptr == 0) return TRUE;
        } else {
            return FALSE;
        }
        maxlen--;
    }
    return FALSE;
}

/*******************************************************************
** 函数名:     YX_SearchKeyWord
** 函数描述:   搜索字符串
** 参数:       [in] ptr:    数据指针
**              [in] maxlen: 数据长度
**              [in] sptr:   需要在ptr中查找的字符串，以‘\0’为结束符
** 返回:       成功返回TRUE,失败返回false
********************************************************************/
BOOLEAN YX_SearchKeyWord(INT8U *ptr, INT16U maxlen, char *sptr)
{
    INT16U len;
    INT8U *xptr;
    char *cptr;

    if (*sptr == 0) return false;
    cptr = sptr;
    xptr = ptr;
    len  = maxlen;
    while(maxlen > 0) {
        if (*xptr++ == *cptr++) {
            if (*cptr == 0) return true;
            if (--len == 0) return false;
        } else {
            cptr = sptr;
            ptr++;
            maxlen--;
            xptr = ptr;
            len  = maxlen;
        }
    }
    return false;
}

/*******************************************************************
** 函数名:     YX_ConvertIpStringToHex
** 函数描述:   解析IP地址,如ip_string为：11.12.13.14，则转换后的ip_long为0x0B0C0D0E
** 参数:       [out] ip_long:  ip地址，依次从从高位到低位
**             [out] sbits:    子网位数
**             [in]  ip_string:ip字符串，以'\0'为结束符，如“11.12.13.14”
** 返回:       转换成功返回0，失败返回失败描述符
********************************************************************/
char *YX_ConvertIpStringToHex(INT32U *ip_long, INT8U *sbits, char *ip_string)
{
    char *cp;
    INT8U dots = 0;
    INT32U number, tempbyte;
    char *toobig = "over 255";
    
    if (YX_STRLEN(ip_string) > 15) {
        return ("too long");
    }
        
    cp = ip_string;
    while (*cp) {
        if ((*cp >= '0' && *cp <= '9') || *cp == '.') {
            if (*cp == '.') {
                dots++;
            }
        } else {
            return ("error chars");
        }
        cp++;
    }
    
    if (dots != 3 ) {
        return ("error dots");
    }
    
    number = 0;
    tempbyte = 0;
    cp = ip_string;
    while (*cp) {
        if (*cp == '.') {
            if (tempbyte > 255) {
                return toobig;
            }
                
            number <<= 8;
            number += tempbyte;
            tempbyte = 0;
        } else {
            tempbyte *= 10;
            tempbyte += (*cp - 0x30);
        }
        cp++;
    }
    number <<= 8;
    number += tempbyte;
    
    *ip_long = number;
    return 0; 
}

/*******************************************************************
** 函数名:     YX_ConvertIpHexToString
** 函数描述:   装欢IP地址,将hex格式转换为string格式,,如ip_string为0x0B0C0D0E，则转换后的ip_long为"11.12.13.14"
** 参数:       [in] ip:  hex格式ip地址
** 返回:       成功返回string格式IP地址,以"\0"为结束符
********************************************************************/
static INT8U s_ipstring[20];
char *YX_ConvertIpHexToString(INT32U ip)
{
    INT8U byte1, byte2, byte3, byte4, iplen;
    
    byte1 = ip >> 24;
    byte2 = ip >> 16;
    byte3 = ip >> 8;
    byte4 = ip;
    
    iplen = 0;
    iplen += YX_DecToAscii(&s_ipstring[iplen], byte1, 0);
    s_ipstring[iplen++] = '.';
    iplen += YX_DecToAscii(&s_ipstring[iplen], byte2, 0);
    s_ipstring[iplen++] = '.';
    iplen += YX_DecToAscii(&s_ipstring[iplen], byte3, 0);
    s_ipstring[iplen++] = '.';
    iplen += YX_DecToAscii(&s_ipstring[iplen], byte4, 0);
    s_ipstring[iplen++] = '\0';
    
    return (char *)s_ipstring;
}

/***************************************************************
** 函数名:    YX_ConvertLatitudeOrLongitude
** 功能描述:  转换度+分+小数分格式为度数据格式(度×1000000格式)
** 参数:      [in] sptr: 度+分+小数分
** 返回值:    返回转换后值
***************************************************************/
INT32U YX_ConvertLatitudeOrLongitude(INT8U *sptr)
{
    if (sptr[1] >= 60) {
       sptr[0] += sptr[1]/60;
       sptr[1] %= 60;
    }
    return (sptr[0]*1000000L + (sptr[1]*1000000L + sptr[2]*10000L + sptr[3]*100L) / 60);
}

INT8U YX_SemiOctetToChar(INT8U sbyte)
{
    sbyte &= 0x0F;
    switch(sbyte)
    {
        case 0x0A:
            return '*';
        case 0x0B:
            return '#';
        case 0x0C:
            return 'a';
        case 0x0D:
            return 'b';
        case 0x0E:
            return 'c';
        case 0x0F:
            return 0;
        default:
            return (sbyte + '0');
    }
}

INT8U YX_CharToSemiOctet(INT8U schar)
{
    if (schar >= '0' && schar <= '9') return (schar - '0');
    switch(schar)
    {
        case '*':
            return 0x0A;
        case '#':
            return 0x0B;
        case 'a':
            return 0x0C;
        case 'b':
            return 0x0D;
        case 'c':
            return 0x0E;
        default:
            return 0x0F;
    }
}

INT16U YX_Bit7ToOctet(INT8U *dptr, INT8U *sptr, INT16U len)
{
    INT8U  j, pos, stemp, dtemp;
    INT16U rlen;
    INT8U mask[] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80};
    
    pos   = 0;
    rlen  = 0;
    dtemp = 0;
    for (; len > 0; len--) {
        stemp = *sptr++;
        for (j = 0; j <= 6; j++) {
            if (stemp & mask[j]) dtemp |= mask[pos];
            pos++;
            if (pos == 8) {
               *dptr++ = dtemp;
               pos   = 0;
               dtemp = 0;
               rlen++;
            }
        }
    }
    if (pos != 0) {
        *dptr = dtemp;
        rlen++;
    }
    return rlen;
}

INT16U YX_OctetToBit7(INT8U *dptr, INT8U *sptr, INT16U len, INT8U leftbit)
{
    INT8U  j, pos, stemp, dtemp;
    INT16U rlen;
    INT8U mask[] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80};
    
    pos   = 0;
    rlen  = 0;
    dtemp = 0;
    for (; len > 0; len--) {
        stemp = *sptr++;
        for (j = (8 - leftbit); j <= 7; j++) {
            if (stemp & mask[j]) dtemp |= mask[pos];
            pos++;
            if (pos == 7) {
                *dptr++ = dtemp;
                pos   = 0;
                dtemp = 0;
                rlen++;
                if (len == 1 && j != 0) break;
            }
        }
        leftbit = 8;
    }
    return rlen;
}

INT16U YX_SemiOctetToAscii(INT8U *dptr, INT8U *sptr, INT16U len)
{
    INT16U rlen;
    INT8U  stemp, temp;
    
    rlen = 0;
    for (; len > 0; len--) {
        stemp = *sptr++;
        if ((temp = YX_SemiOctetToChar(stemp)) == 0) break;
        else {
            *dptr++ = temp;
            rlen++;
            stemp >>= 4;
            if ((temp = YX_SemiOctetToChar(stemp)) == 0) break;
            else {
                *dptr++ = temp;
                rlen++;
            }
        }
    }
    return rlen;
}

void YX_SemiOctetToHex(INT8U *dptr, INT8U *sptr, INT16U len)
{
    INT8U stemp, temp;
    
    for (; len > 0; len--) {
        stemp   = *sptr++;
        temp    = stemp >> 4;
        stemp  &= 0x0F;
        *dptr++ = stemp*10 + temp;
    }
}

INT16U YX_AsciiToSemiOctet(INT8U *dptr, INT8U *sptr, INT16U len)
{
    INT16U  rlen;
    INT8U   stemp, dtemp = 0;
    BOOLEAN isodd;
    
    rlen   = 0;
    isodd  = TRUE;
    for (; len > 0; len--) {
        stemp = *sptr++;
        if ((stemp = YX_CharToSemiOctet(stemp)) == 0x0F) break;
        if (isodd) {
            isodd = FALSE;
            dtemp = stemp;
        } else {
            isodd   = TRUE;
            stemp <<= 4;
            *dptr++ = dtemp | stemp;
            rlen++;
        }
    }
    if (!isodd) {
        *dptr = dtemp | 0xF0;
        rlen++;
    }
    return rlen;
}

/*******************************************************************
** 函数名:     YX_DiffTime
** 函数描述:   相差的秒数 (time1 - time0)
** 参数:     none
** 返回:       无
********************************************************************/
INT32S YX_DiffTime(SYSTIME_T* time1, SYSTIME_T* time0)
{
    struct tm timeinfo;
    time_t timestamp1;
    time_t timestamp0;

    timeinfo.tm_year    = time1->date.year + 2000 - 1900;     /* years since 1900 */
    timeinfo.tm_mon     = time1->date.month - 1;              /* months since January, 0 to 11 */
    timeinfo.tm_mday    = time1->date.day;                    /* day of the month, 1 to 31 */
    timeinfo.tm_hour    = time1->time.hour;                   /* hours since midnight, 0 to 23 */
    timeinfo.tm_min     = time1->time.minute;                 /* minutes after the hour, 0 to 59 */
    timeinfo.tm_sec     = time1->time.second;                 /* seconds after the minute, 0 to 60 */
    timeinfo.tm_isdst   = 0;                                    /* Daylight Savings Time flag */
    timestamp1 = mktime(&timeinfo);

    timeinfo.tm_year    = time0->date.year + 2000 - 1900;     /* years since 1900 */
    timeinfo.tm_mon     = time0->date.month - 1;              /* months since January, 0 to 11 */
    timeinfo.tm_mday    = time0->date.day;                    /* day of the month, 1 to 31 */
    timeinfo.tm_hour    = time0->time.hour;                   /* hours since midnight, 0 to 23 */
    timeinfo.tm_min     = time0->time.minute;                 /* minutes after the hour, 0 to 59 */
    timeinfo.tm_sec     = time0->time.second;                 /* seconds after the minute, 0 to 60 */
    timeinfo.tm_isdst   = 0;                                    /* Daylight Savings Time flag */
    timestamp0 = mktime(&timeinfo);

    return (INT32S)difftime(timestamp1, timestamp0);
}

/*******************************************************************
** 函数名:     YX_SysTimeAddSeconds
** 函数描述:   系统时间加上指定秒数
** 参数:       second:秒
** 返回:       无
********************************************************************/
BOOLEAN YX_SysTimeAddSeconds(SYSTIME_T* systime, INT32U second)
{
    struct tm timeinfo;
    struct tm* timelocal;
    time_t timestamp;

    timeinfo.tm_year    = systime->date.year + 2000 - 1900;     /* years since 1900 */
    timeinfo.tm_mon     = systime->date.month - 1;              /* months since January, 0 to 11 */
    timeinfo.tm_mday    = systime->date.day;                    /* day of the month, 1 to 31 */
    timeinfo.tm_hour    = systime->time.hour;                   /* hours since midnight, 0 to 23 */
    timeinfo.tm_min     = systime->time.minute;                 /* minutes after the hour, 0 to 59 */
    timeinfo.tm_sec     = systime->time.second;                 /* seconds after the minute, 0 to 60 */
    timeinfo.tm_isdst   = 0;                                    /* Daylight Savings Time flag */
    timestamp = mktime(&timeinfo);

    timestamp += second;

    timelocal = localtime(&timestamp);
    systime->date.year  = timelocal->tm_year + 1900 - 2000;
    systime->date.month = timelocal->tm_mon + 1;
    systime->date.day   = timelocal->tm_mday;
    systime->time.hour  = timelocal->tm_hour;
    systime->time.minute= timelocal->tm_min;
    systime->time.second= timelocal->tm_sec;

    return true;
}

/*******************************************************************
** 函数名:     YX_GetTimeStamp
** 函数描述:   根据输入的格林尼志日期和时间, 计算对应的秒
** 参数:       [in]  date:     输入格林尼志日期
**             [in]  time:     输入格林尼志时间      
** 返回:       GPS秒数, 自2000年1月1日零时起算
********************************************************************/
INT64U YX_GetTimeStamp(DATE_T *date, TIME_T *time)
{
    static const INT8U s_month_day[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    INT8U  i;
    INT16U days, year;

    year = date->year;
    if (year == 0) days = 0; //2000年
    else days = year*365 + ((year - 1)/4 + 1);

    for (i = 1; i < date->month; i++) {
        days += s_month_day[i - 1];
    }

    if ((date->month > 2) && (date->year % 4) == 0) {
        days++;
    }
    days += date->day - 1;
    return (days * (24*3600) + time->hour * 3600 + time->minute * 60 + time->second);
}

/*******************************************************************
** 函数名:     YX_GetTimeStampSecond
** 函数描述:   根据输入的格林尼志日期和时间, 计算对应的毫秒
** 参数:       [in]  date:     输入格林尼志日期
**             [in]  time:     输入格林尼志时间
** 返回:       GPS毫秒数, 自1970年1月1日零时起算
********************************************************************/
INT64U YX_GetTimeStampSecond(DATE_T *date, TIME_T *time)
{
    return ((INT64U)YX_GetTimeStamp(date, time) + 946656000) * 1000;
}

/*******************************************************************
** 函数名:     YX_ConvertTimeStamp
** 函数描述:   根据时间戳转换为日期时间格式
** 参数:       [in] time: 格林尼志日期
**             [in] timestamp: 时间戳
** 返回:       无
********************************************************************/
void YX_ConvertTimeStamp(SYSTIME_T *time, INT64U timestamp)
{
    static const INT8U s_month_day[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    INT8U  i;
    INT32U timestamp_com;
    INT32U temp;

    //timestamp += 8 * 3600;
    time->date.year = 0;                                                        /* 2000年1月1日 */
    time->date.month = 1;
    time->date.day = 1;

    time->date.year = timestamp / (3600 * 24 * 365);                            /* 计算年 */
    if (time->date.year > 1) {
        timestamp_com = (time->date.year * 365 + ((time->date.year - 1) / 4 + 1)) * 3600 * 24;
        if (timestamp_com > timestamp) {
            time->date.year--;
            timestamp_com = (time->date.year * 365 + ((time->date.year - 1) / 4 + 1)) * 3600 * 24;
        }
    } else {
        timestamp_com = 0;
    }
    timestamp -= timestamp_com;
    
    timestamp_com = timestamp / (3600 * 24);                                    /* 计算月 */
    temp = 0;
    for (i = 0; i < 12; i++) {
        temp = s_month_day[i];
        if ((i == 1) && (time->date.year % 4) == 0) {
            temp++;
        }
        if (timestamp_com >= temp) {
            timestamp_com -= temp;
            time->date.month++;
        }
    }

    time->date.day += timestamp_com;                                            /* 计算日 */

    time->time.hour = (timestamp % (3600 * 24)) / 3600;
    time->time.minute = (timestamp % 3600) / 60;
    time->time.second = timestamp % 60;
}

/*
*******************************************************************************
* Function Name  : YX_Atois
* Description    : 转换多个数值，如：“123ab321 564”-> 123，321，564
* Arguments      : [in] dest
*                : [in] src
* Return         : None
*******************************************************************************
*/
INT8U YX_AtoIs(INT32U *dest, INT8U destlen, INT8U *src, INT16U srclen)
{
    INT8U *chr = src;
    INT8U cnt = 0, ch, numflg = FALSE;
    INT16U chrlen = srclen;

    if ((dest == NULL) || (destlen == 0) || (src == NULL) || (srclen == 0)) {
        return 0;
    }

    for (ch = 0; ch < destlen; ch++) {
        dest[ch] = 0;
    }

    while ((*chr != '\0') && (chrlen > 0)) {
        ch = *chr;
        if ((ch >= '0') && (ch <= '9')) {
            dest[cnt] = dest[cnt] * 10 + (ch - '0');
            numflg = TRUE;
        } else {
            if (numflg) {
                numflg = FALSE;
                cnt += 1;
                if (cnt >= destlen) {   //溢出
                    break;
                }
            }
        }
        chrlen -= 1;
        chr += 1;
    }

    return cnt;
}

/*******************************************************************
** 函数名:     HQ_GetChkSum_CRC816
** 函数描述:   获取数据区异或校验码
** 参数:       [in] Ptr:       数据区地址
**             [in] Len:       数据区长度
** 返回:       单字节带异或校验码
********************************************************************/

INT16U HQ_GetChkSum_CRC816(INT16U _crc, const void *_data, INT32U _size)
{
    INT8U crc;
    INT8U *data = (INT8U *)_data;

    while (_size--)
    {
        crc = _crc >> 8;
        _crc <<= 8;
        _crc ^= crc16_table[*data ^ crc];
        data++;
    }

    return _crc;
}

/*******************************************************************
** 函数名:      YX_BigEndModeToHWord
** 函数描述:    将大端存储的2字节数据转换为半字
** 参数:        [in]  sptr:             源缓冲区
** 返回:        双字值
********************************************************************/
INT16U YX_BigEndModeToHWord(INT8U *sptr)
{
    return ((sptr[0] << 8) + sptr[1]);
}

/*******************************************************************
** 函数名:      YX_HWToBigEndMode
** 函数描述:    将半字转换为大端存储模式
** 参数:        [out]  dptr:            目的缓冲区
                [in]  hwvalue:          双字值
** 返回:        NULL
********************************************************************/
void YX_HWToBigEndMode(INT8U *dptr, INT16U hwvalue)
{
    dptr[0] = (hwvalue >> 8);
    dptr[1] = hwvalue;
}


/*******************************************************************
** 函数名:      YX_HWToLitEndMode
** 函数描述:    将半字转换为小端存储模式
** 参数:        [out]  dptr:            目的缓冲区
                [in]  hwvalue:          双字值
** 返回:        NULL
********************************************************************/
void YX_HWToLitEndMode(INT8U *dptr, INT16U hwvalue)
{
    dptr[0] = hwvalue;
    dptr[1] = (hwvalue >> 8);
}

/*******************************************************************
** 函数名:      YX_LitEndModeToHWord
** 函数描述:    将小端存储的2字节数据转换为双字
** 参数:        [in]  sptr:             源缓冲区
** 返回:        双字值
********************************************************************/
INT16U YX_LitEndModeToHWord(INT8U *sptr)
{
    return ((sptr[1] << 8) + sptr[0]);
}


/*******************************************************************
** 函数名:      YX_DW_BigToLit
** 函数描述:    将大端存储的4字节数据转换小端模式存储
** 参数:        [in]  sptr:             源缓冲区
** 返回:        双字值
********************************************************************/
INT8U YX_DW_BigToLit(INT8U *sptr, INT8U *dptr)
{
    dptr[0] = sptr[3];
    dptr[1] = sptr[2];
    dptr[2] = sptr[1];
    dptr[3] = sptr[0];
    return 4;
}

/*******************************************************************
** 函数名:      YX_HW_BigToLit
** 函数描述:    将大端存储的2字节数据转换为小端模式存储
** 参数:        [in]  sptr:             源缓冲区
** 返回:        双字值
********************************************************************/
INT8U YX_HW_BigToLit(INT8U *sptr, INT8U *dptr)
{
    dptr[0] = sptr[1];
    dptr[1] = sptr[0];
    return 2;

}

/*
*******************************************************************************
* Function Name  : Longtochar
* Description    : convert format from long to char
* Arguments      : [in] dest
*                : [in] src
* Return         : None
*******************************************************************************
*/
void Longtochar(INT8U *dest, INT32U src)
{
    dest[0] = (INT8U)(src >> 24);
    dest[1] = (INT8U)(src >> 16);
    dest[2] = (INT8U)(src >> 8);
    dest[3] = (INT8U)(src);
}

/*
*******************************************************************************
* Function Name  : Longtochar
* Description    : convert format from char to long
* Arguments      : [in] dest
*                : [in] src
* Return         : None
*******************************************************************************
*/
void Chartolong(INT32U *dest, INT8U *src)
{
    *dest  = (INT32U)(src[0]) << 24;
    *dest |= (INT32U)(src[1]) << 16;
    *dest |= (INT32U)(src[2]) << 8;
    *dest |= (INT32U)(src[3]);
}

/*
*******************************************************************************
* Function Name  : Shorttochar
* Description    : convert format from short to char
* Arguments      : [in] dest
*                : [in] src
* Return         : None
*******************************************************************************
*/
void Shorttochar(INT8U *dest, INT16U src)
{
    dest[0] = (INT8U)(src >> 8);
    dest[1] = (INT8U)(src);
}

/*
*******************************************************************************
* Function Name  : Chartoshort
* Description    : convert format from char to short
* Arguments      : [in] dest
*                : [in] src
* Return         : None
*******************************************************************************
*/
void Chartoshort(INT16U *dest, INT8U *src)
{
    *dest  = (INT16U)((INT16U)(src[0]) << 8);
    *dest |= (INT16U)(src[1]);
}

/*******************************************************************
** 函数名:     YX_FT_TelAsciiToBcd
** 函数描述:   根据福田定制转换规则，6字节BCD 最多放13位手机号 范围到(1499999999999)
** 参数:       [in] Ascii_tel : 数据指针 
**             [in] Ascii_tel_len : 数据长度
               [out] bcdtel :目的数据指针
** 返回:       长度
********************************************************************/
BOOLEAN YX_FT_TelAsciiToBcd (INT8U *Ascii_tel,INT8U Ascii_tel_len, INT8U *bcdtel) 
{
    INT8U FT_BCD_tel[6];
    INT8U f_temp;
    if (Ascii_tel_len <= 12) {
        YX_AsciiToBcd(FT_BCD_tel, Ascii_tel, 12);
    } else if(Ascii_tel_len == 13) {
        if ((Ascii_tel[0] == '1') && ((Ascii_tel[1] - '0') <= 4)) {
            f_temp = Ascii_tel[0] - 0x30;
            f_temp = (f_temp << 4) + (Ascii_tel[1] - 0x30);
            f_temp -= 0x06; 
            YX_AsciiToBcd(FT_BCD_tel, &Ascii_tel[2], 11);
            FT_BCD_tel[0] += (f_temp << 4);
        } else {
            return 0;
        }
    } else {
        return 0;
    }

    YX_MEMCPY(bcdtel,sizeof(FT_BCD_tel),FT_BCD_tel,sizeof(FT_BCD_tel));
    return sizeof(FT_BCD_tel);
}


/*******************************************************************
** 函数名:      YX_AddSysTime
** 函数描述:    系统时间加上秒数
** 参数:        [in/out] systime:       系统时间
                [in] diff_seconds:      秒数
** 返回:        无
********************************************************************/
void YX_AddSysTime(SYSTIME_T *systime, INT32U diff_seconds)
{
    static INT8U s_CDAY[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    INT8U   i, j;
    INT16U  yeardays, monthdays;
    INT32U  days, seconds;

    #if EN_DEBUG > 0
    //printf_com("<IN:%d-%d-%d %d:%d:%d, diff:%d>\r\n", systime->date.year, systime->date.month, systime->date.day, systime->time.hour, systime->time.minute, systime->time.second, diff_seconds);
    #endif
    days = 0;
    for (i = 10; i < systime->date.year; i++) {
        days += 365;        
        if ((i % 4) == 0) {
            days++;
        }
    }
    for (j = 1; j < systime->date.month; j++) {
        days += s_CDAY[j - 1];
        if (j == 2 && (systime->date.year % 4) == 0) {
            days++;
        }
    }
    days += systime->date.day;

    seconds = systime->time.hour * 3600 + systime->time.minute * 60 + systime->time.second;
    seconds += diff_seconds;
    
    days += (seconds / 86400);               //(24 * 3600L));
    seconds %= 86400;

    systime->time.hour = seconds / 3600;
    systime->time.minute = (seconds % 3600) / 60;
    systime->time.second = (seconds % 60);

    //systime->date.year = 10;
    while (1) {
        yeardays = 365;
        if ((systime->date.year % 4) == 0) {
            yeardays++;
        }
        
        if (days > yeardays) {
            systime->date.year++;
            days -= yeardays;
        } else {
            break;
        }
    }

    systime->date.month = 1;
    while (1) {
        monthdays = s_CDAY[systime->date.month - 1];
        if (((systime->date.year % 4) == 0) && (systime->date.month == 2)) {
            monthdays++;
        }
        if (days > monthdays) {
            systime->date.month++;
            days -= monthdays; 
        } else {
            break;
        }
    }
    systime->date.day = days;
    #if EN_DEBUG > 0
    //printf_com("<OUT:%d-%d-%d %d:%d:%d, diff:%d>\r\n", systime->date.year, systime->date.month, systime->date.day, systime->time.hour, systime->time.minute, systime->time.second, diff_seconds);
    #endif    
}

