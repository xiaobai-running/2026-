// =====================================================================
// video_types.h -- 实验二各处理核共用的像素包定义
// ---------------------------------------------------------------------
// 设计要点（"同步随数据走"的 video 式架构）：
//   把 vs / hs / de 三个同步位与像素值打包在同一个数据字里，
//   让它们像"随行行李"一样穿过行缓存与窗口寄存器。这样处理核输出侧
//   取中心像素的同步位，天生与输出数据对齐，不需要额外标定延迟 D。
// =====================================================================
#ifndef VIDEO_TYPES_H
#define VIDEO_TYPES_H

#include <ap_int.h>

// 输入侧像素包（rgb2gray 的输入）：[27]=last [26]=vs [25]=hs [24]=de [23:16]=R [15:8]=G [7:0]=B
typedef ap_uint<28> rgb_t;

// 处理链内部像素包（8 bit 灰度 + 4 个控制位）
typedef ap_uint<12> pix_t;

#define RGB_LAST 27
#define RGB_VS   26
#define RGB_HS   25
#define RGB_DE   24

#define PX_LAST  11
#define PX_VS    10
#define PX_HS    9
#define PX_DE    8

// 1080p60 行总长（1920 有效 + 280 消隐）。行缓存按整行（含消隐）寻址，
// 于是窗口核在行首/行尾天然"补"到消隐数据，等效于边界补 0。
#define H_TOTAL  2200

#endif // VIDEO_TYPES_H
