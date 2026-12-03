/*
 *  RFC 1521 base64 encoding/decoding
 *
 *  Copyright (C) 2006-2010, Brainspark B.V.
 *
 *  This file is part of PolarSSL (http://www.polarssl.org)
 *  Lead Maintainer: Paul Bakker <polarssl_maintainer at polarssl.org>
 *
 *  All rights reserved.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
/*
 *  Pacman Notes:
 *
 *  Taken from the PolarSSL project at www.polarssl.org under terms of the
 *  GPL. This is from version 0.14.2 of the library, and has been modified
 *  as following, which may be helpful for future updates:
 *  * remove "polarssl/config.h" include
 *  * change include from "polarssl/base64.h" to "base64.h"
 *  * removal of SELF_TEST code
 */

#include <stdint.h>

#include "base64.h"

#if 0
静态 常量 无符号 字符 base64_enc_map[64] =
{
    'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J',
    'K', 'L', 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T',
    'U', 'V', 'W', 'X', 'Y', 'Z', 'a', 'b', 'c', 'd',
    'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n',
    'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x',
    'y', 'z', '0', '1', '2', '3', '4', '5', '6', '7',
    '8', '9', '+', '/'
};
#endif

静态 常量 无符号 字符 base64_dec_map[128] =
{
    127, 127, 127, 127, 127, 127, 127, 127, 127, 127,
    127, 127, 127, 127, 127, 127, 127, 127, 127, 127,
    127, 127, 127, 127, 127, 127, 127, 127, 127, 127,
    127, 127, 127, 127, 127, 127, 127, 127, 127, 127,
    127, 127, 127,  62, 127, 127, 127,  63,  52,  53,
     54,  55,  56,  57,  58,  59,  60,  61, 127, 127,
    127,  64, 127, 127, 127,   0,   1,   2,   3,   4,
      5,   6,   7,   8,   9,  10,  11,  12,  13,  14,
     15,  16,  17,  18,  19,  20,  21,  22,  23,  24,
     25, 127, 127, 127, 127, 127, 127,  26,  27,  28,
     29,  30,  31,  32,  33,  34,  35,  36,  37,  38,
     39,  40,  41,  42,  43,  44,  45,  46,  47,  48,
     49,  50,  51, 127, 127, 127, 127, 127
};

#if 0
/*
 * Encode a buffer into base64 format
 */
整数 base64_encode( 无符号 字符 *dst, size_t *dlen,
                   常量 无符号 字符 *src, size_t slen )
{
    size_t i, n;
    整数 C1, C2, C3;
    无符号 字符 *p;

    如果( slen == 0 )
        返回( 0 );

    n = (slen << 3) / 6;

    开关( (slen << 3) - (n * 6) )
    {
        情况  2: n += 3; 中断;
        情况  4: n += 2; 中断;
        默认: 中断;
    }

    如果( *dlen < n + 1 )
    {
        *dlen = n + 1;
        返回( POLARSSL_ERR_BASE64_BUFFER_TOO_SMALL );
    }

    n = (slen / 3) * 3;

    循环( i = 0, p = dst; i < n; i += 3 )
    {
        C1 = *src++;
        C2 = *src++;
        C3 = *src++;

        *p++ = base64_enc_map[(C1 >> 2) & 0x3F];
        *p++ = base64_enc_map[(((C1 &  3) << 4) + (C2 >> 4)) & 0x3F];
        *p++ = base64_enc_map[(((C2 & 15) << 2) + (C3 >> 6)) & 0x3F];
        *p++ = base64_enc_map[C3 & 0x3F];
    }

    如果( i < slen )
    {
        C1 = *src++;
        C2 = ((i + 1) < slen) ? *src++ : 0;

        *p++ = base64_enc_map[(C1 >> 2) & 0x3F];
        *p++ = base64_enc_map[(((C1 & 3) << 4) + (C2 >> 4)) & 0x3F];

        如果( (i + 1) < slen )
             *p++ = base64_enc_map[((C2 & 15) << 2) & 0x3F];
        否则 *p++ = '=';

        *p++ = '=';
    }

    *dlen = p - dst;
    *p = 0;

    返回( 0 );
}
#endif

/*
 * Decode a base64-formatted buffer
 */
整数 base64_decode( 无符号 字符 *dst, size_t *dlen,
                   常量 无符号 字符 *src, size_t slen )
{
    size_t i, n;
    uint32_t j, x;
    无符号 字符 *p;

    循环( i = j = n = 0; i < slen; i++ )
    {
        如果( ( slen - i ) >= 2 &&
            src[i] == '\r' && src[i + 1] == '\n' )
            继续;

        如果( src[i] == '\n' )
            继续;

        如果( src[i] == '=' && ++j > 2 )
            返回( POLARSSL_ERR_BASE64_INVALID_CHARACTER );

        如果( src[i] > 127 || base64_dec_map[src[i]] == 127 )
            返回( POLARSSL_ERR_BASE64_INVALID_CHARACTER );

        如果( base64_dec_map[src[i]] < 64 && j != 0 )
            返回( POLARSSL_ERR_BASE64_INVALID_CHARACTER );

        n++;
    }

    如果( n == 0 )
        返回( 0 );

    n = ((n * 6) + 7) >> 3;

    如果( *dlen < n )
    {
        *dlen = n;
        返回( POLARSSL_ERR_BASE64_BUFFER_TOO_SMALL );
    }

   循环( j = 3, n = x = 0, p = dst; i > 0; i--, src++ )
   {
        如果( *src == '\r' || *src == '\n' )
            继续;

        j -= ( base64_dec_map[*src] == 64 );
        x  = (x << 6) | ( base64_dec_map[*src] & 0x3F );

        如果( ++n == 4 )
        {
            n = 0;
            如果( j > 0 ) *p++ = (无符号 字符)( x >> 16 );
            如果( j > 1 ) *p++ = (无符号 字符)( x >>  8 );
            如果( j > 2 ) *p++ = (无符号 字符)( x       );
        }
    }

    *dlen = p - dst;

    返回( 0 );
}
