// =====================================================================
// gauss3x3_tb.cpp -- 任务二测试激励：自动比对（PASS/FAIL），并给出延迟
// ---------------------------------------------------------------------
// 参考模型：零填充 3x3 高斯卷积（与 DUT 的"消隐当 0"语义一致）
// 比对方式：DUT 输出第 k 个像素的同步位来自第 k-(H_TOT+1) 个输入像素，
//           因此在 out[k] 的 de=1 时，其中心像素 = in[k-(H_TOT+1)]，
//           据此定位到图像坐标并逐点比对。
// =====================================================================
#include <cstdio>
#include "video_types.h"
#include <hls_stream.h>

#define H_ACT   64                      // 有效列数
#define H_BLK   16                      // 行首消隐（hs + back porch）
#define H_TRAIL 8                       // 行尾消隐（front porch），对应真实 1080p 的 280 拍
#define H_TOT   (H_BLK + H_ACT + H_TRAIL)
#define V_ACT  48
#define V_BLK  8
#define V_TOT  (V_ACT + V_BLK)
#define V_PAD  2                        // 末尾多送 2 行消隐，让最后一行的输出全部流出
#define NV     (V_TOT + V_PAD)
#define NPIX   (H_TOT * NV)
#define DELAY  (H_TOT + 1)          // 输出相对输入的整体延迟（像素/拍）

void gauss3x3(hls::stream<pix_t> &src, hls::stream<pix_t> &dst);

static int img[V_ACT][H_ACT];
static int ref_img[V_ACT][H_ACT];

static void gen_image()
{
    for (int r = 0; r < V_ACT; r++)
        for (int c = 0; c < H_ACT; c++) {
            if (r < 2 || r >= V_ACT - 2 || c < 2 || c >= H_ACT - 2)
                img[r][c] = 255;
            else if (r >= 12 && r < 28 && c >= 12 && c < 28)
                img[r][c] = 0;
            else if (r >= 20 && r < 40 && c >= 24 && c < 44)
                img[r][c] = 200;
            else
                img[r][c] = (c * 255) / (H_ACT - 1);
        }
}

static int at(int r, int c)
{
    if (r < 0 || r >= V_ACT || c < 0 || c >= H_ACT) return 0;   // 边界补 0
    return img[r][c];
}

static void ref_conv()
{
    const int w[3][3] = { {1, 2, 1}, {2, 4, 2}, {1, 2, 1} };
    for (int r = 0; r < V_ACT; r++)
        for (int c = 0; c < H_ACT; c++) {
            int s = 0;
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++)
                    s += w[i][j] * at(r - 1 + i, c - 1 + j);
            int v = (s + 8) >> 4;
            ref_img[r][c] = (v < 0) ? 0 : (v > 255 ? 255 : v);
        }
}

int main()
{
    static pix_t in_img[NPIX];
    static pix_t out_img[NPIX];
    hls::stream<pix_t> src("src");
    hls::stream<pix_t> dst("dst");

    gen_image();
    ref_conv();

    int k = 0;
    for (int line = 0; line < NV; line++)
        for (int col = 0; col < H_TOT; col++) {
            int de = (line >= V_BLK) && (line < V_TOT) &&
                     (col >= H_BLK) && (col < H_BLK + H_ACT);
            pix_t p = 0;
            p[PX_VS] = (line < 3);
            p[PX_HS] = (col < 2);
            p[PX_DE] = de;
            p(7, 0)  = de ? (ap_uint<8>)img[line - V_BLK][col - H_BLK] : (ap_uint<8>)0;
            if (k == NPIX - 1) p[PX_LAST] = 1;
            in_img[k++] = p;
        }

    for (int i = 0; i < NPIX; i++) src.write(in_img[i]);
    gauss3x3(src, dst);
    for (int i = 0; i < NPIX; i++) out_img[i] = dst.read();

    int err = 0, cnt = 0, bad_pos = 0;
    for (int i = 0; i < NPIX; i++) {
        if (!out_img[i][PX_DE]) continue;
        cnt++;
        int idx = i - DELAY;
        if (idx < 0) { bad_pos++; continue; }
        int row = idx / H_TOT, col = idx % H_TOT;
        int ar = row - V_BLK, ac = col - H_BLK;
        if (ar < 0 || ar >= V_ACT || ac < 0 || ac >= H_ACT) {
            if (bad_pos < 3) printf("  [WARN] out[%d] center out of image: idx=%d row=%d col=%d\n",
                                    i, idx, row, col);
            bad_pos++; continue;
        }
        int a = out_img[i](7, 0);
        int e = ref_img[ar][ac];
        if (a != e) {
            if (err < 5)
                printf("  [ERR] out[%d] center=(%d,%d) dut=%d expect=%d\n",
                       i, ar, ac, a, e);
            err++;
        }
        // 随行的行/场同步也必须与该中心像素一致
        if (out_img[i][PX_HS] != in_img[idx][PX_HS] ||
            out_img[i][PX_VS] != in_img[idx][PX_VS]) {
            if (err < 5) printf("  [ERR] sync mismatch at out[%d]\n", i);
            err++;
        }
    }

    printf("GAUSS3X3 : active pixels = %d (expect %d)\n", cnt, H_ACT * V_ACT);
    printf("GAUSS3X3 : latency D = %d pixels (1 line + 1 pixel)\n", DELAY);
    printf("GAUSS3X3 : bad position = %d, error count = %d\n", bad_pos, err);
    if (err == 0 && bad_pos == 0 && cnt == H_ACT * V_ACT) {
        printf("*** TEST PASSED ***\n");
        return 0;
    }
    printf("*** TEST FAILED ***\n");
    return 1;
}
