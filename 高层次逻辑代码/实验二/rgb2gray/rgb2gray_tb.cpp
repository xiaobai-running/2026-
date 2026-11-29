// =====================================================================
// rgb2gray_tb.cpp -- 任务一测试激励（自动比对，输出 PASS/FAIL）
// ---------------------------------------------------------------------
// 1) 生成一帧合成时序（含行/场消隐）：H_TOTAL=80, H_ACTIVE=64,
//    V_TOTAL=56, V_ACTIVE=48，正好覆盖"消隐 + 有效"的完整节拍；
// 2) 图像内容：横向渐变 + 白色方块 + 边框，覆盖 0 / 255 极值；
// 3) CPU 参考实现逐点比对（含灰阶、纯红/纯绿/纯蓝三种极端色）。
// =====================================================================
#include <cstdio>
#include <cstdlib>
#include "video_types.h"
#include <hls_stream.h>

#define H_ACT  64
#define H_BLK  16
#define H_TOT  (H_ACT + H_BLK)
#define V_ACT  48
#define V_BLK  8
#define V_TOT  (V_ACT + V_BLK)
#define NPIX   (H_TOT * V_TOT)

void rgb2gray(hls::stream<rgb_t> &src, hls::stream<pix_t> &dst);

// ---- CPU 参考：BT.601 整数移位 ----
static int ref_gray(int r, int g, int b)
{
    int y = (66 * r + 129 * g + 25 * b + 128) >> 8;
    return (y > 255) ? 255 : y;
}

// ---- 合成测试图：返回 r/g/b ----
static void gen_pixel(int row, int col, int *r, int *g, int *b)
{
    if (row < 2 || row >= V_ACT - 2 || col < 2 || col >= H_ACT - 2) {
        *r = 255; *g = 255; *b = 255;            // 白边框
    } else if (row >= 16 && row < 32 && col >= 16 && col < 32) {
        *r = 255; *g = 0;   *b = 0;              // 纯红方块
    } else if (row >= 32 && row < 44 && col >= 40 && col < 56) {
        *r = 0;   *g = 255; *b = 0;              // 纯绿方块
    } else if (row >= 4 && row < 12 && col >= 40 && col < 56) {
        *r = 0;   *g = 0;   *b = 255;            // 纯蓝方块
    } else {
        *r = (col * 255) / (H_ACT - 1);          // 横向渐变
        *g = (row * 255) / (V_ACT - 1);
        *b = 128;                                // 灰阶/中间值
    }
}

int main()
{
    static rgb_t in_img[NPIX];
    static pix_t out_img[NPIX];
    hls::stream<rgb_t> src("src");
    hls::stream<pix_t> dst("dst");

    // ---------- 1) 造激励 ----------
    int k = 0;
    for (int line = 0; line < V_TOT; line++) {
        for (int col = 0; col < H_TOT; col++) {
            int r = 0, g = 0, b = 0;
            int de = (line >= V_BLK) && (col >= H_BLK);
            if (de) gen_pixel(line - V_BLK, col - H_BLK, &r, &g, &b);
            rgb_t p = 0;
            p[RGB_VS] = (line < 3);                    // vs 宽 3 行
            p[RGB_HS] = (col < 2);                     // hs 宽 2 拍
            p[RGB_DE] = de;
            p(23, 16) = (ap_uint<8>)r;
            p(15, 8)  = (ap_uint<8>)g;
            p(7, 0)   = (ap_uint<8>)b;
            if (k == NPIX - 1) p[RGB_LAST] = 1;
            in_img[k++] = p;
        }
    }

    // ---------- 2) 送进 DUT 并取出结果 ----------
    for (int i = 0; i < NPIX; i++) src.write(in_img[i]);
    rgb2gray(src, dst);
    for (int i = 0; i < NPIX; i++) out_img[i] = dst.read();

    // ---------- 3) 逐点比对（只比对 de=1 的有效像素） ----------
    int err = 0, cnt = 0;
    for (int i = 0; i < NPIX; i++) {
        if (!in_img[i][RGB_DE]) continue;
        cnt++;
        int r = in_img[i](23, 16);
        int g = in_img[i](15, 8);
        int b = in_img[i](7, 0);
        int e = ref_gray(r, g, b);
        int a = out_img[i](7, 0);
        if (a != e) {
            if (err < 5)
                printf("  [ERR] pix %d (%d,%d,%d): dut=%d expect=%d\n", i, r, g, b, a, e);
            err++;
        }
        // 同步位必须原样跟随
        if (out_img[i][PX_DE] != in_img[i][RGB_DE] ||
            out_img[i][PX_HS] != in_img[i][RGB_HS] ||
            out_img[i][PX_VS] != in_img[i][RGB_VS]) {
            if (err < 5) printf("  [ERR] sync mismatch at pix %d\n", i);
            err++;
        }
    }

    printf("RGB2GRAY: %d active pixels checked\n", cnt);
    printf("RGB2GRAY: error count = %d\n", err);
    if (err == 0 && cnt == H_ACT * V_ACT) {
        printf("*** TEST PASSED ***\n");
        return 0;
    }
    printf("*** TEST FAILED ***\n");
    return 1;
}
