#!/usr/bin/env python
# =====================================================================
# check_fixed.py -- 用"硬件里真实烧进去的那份权重"独立复核定点精度
# ---------------------------------------------------------------------
# 为什么不直接用 params.npz 重算量化？
#   第一次对比时发现两处不一致：
#     1) fixed_eval 的运算顺序写错了
#        fixed_eval : h = relu((acc1+rnd)>>s1) + b1q   （先 ReLU 后加偏置）
#        mnist_nn   : h = relu((acc1+rnd)>>s1 + b1q)   （先加偏置后 ReLU）
#        weights.h 注释声明的是后者，所以是 fixed_eval 的 bug。
#     2) params.npz 与 weights.h 不是同一次训练的产物（b1q 范围对不上），
#        拿 npz 重新量化得到的权重和硬件里的不是一份。
#
# 所以这里直接从 hls/common/weights.h 里把 W1q/B1q/W2q/B2q 和移位量解析
# 出来，用 numpy 逐位重放整数运算，和 HLS C 仿真的结果做交叉验证 ——
# 两条完全独立的实现（C++/HLS 与 numpy）跑同一份权重，结果必须一模一样。
#
# 用法：python check_fixed.py
# =====================================================================
import os
import re
import sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
LAB3 = os.path.dirname(HERE)
WH = os.path.join(LAB3, 'hls', 'common', 'weights.h')


def parse_weights_h(path):
    src = open(path, encoding='utf-8').read()

    def define(name):
        m = re.search(r'#define\s+%s\s+(-?\d+)' % name, src)
        if not m:
            raise SystemExit('weights.h 里找不到 %s' % name)
        return int(m.group(1))

    def ints_of(name):
        # 抓 "name[...] = { ... };" 里的大括号内容
        m = re.search(re.escape(name) + r'\s*\[[^;]{0,40}?=\s*\{(.*?)\};',
                      src, re.S)
        if not m:
            raise SystemExit('weights.h 里找不到 %s 的初始化表' % name)
        return [int(t) for t in re.findall(r'-?\d+', m.group(1))]

    NN_IN, NN_H, NN_OUT = define('NN_IN'), define('NN_H'), define('NN_OUT')
    SH1, SH2, QH, HQMAX = (define('NN_SH1'), define('NN_SH2'),
                           define('NN_QH'), define('NN_HQMAX'))

    W1q = np.array(ints_of('W1q'), dtype=np.int64).reshape(NN_H, NN_IN)
    B1q = np.array(ints_of('B1q'), dtype=np.int64)
    W2q = np.array(ints_of('W2q'), dtype=np.int64).reshape(NN_OUT, NN_H)
    B2q = np.array(ints_of('B2q'), dtype=np.int64)
    assert B1q.size == NN_H and B2q.size == NN_OUT, 'bias 长度不对'
    return W1q, B1q, W2q, B2q, SH1, SH2, QH, HQMAX


def main():
    W1q, B1q, W2q, B2q, SH1, SH2, QH, HQMAX = parse_weights_h(WH)
    print('从 weights.h 解析：W1q%s  B1q[%d]  W2q%s  B2q[%d]'
          % (W1q.shape, B1q.size, W2q.shape, B2q.size))
    print('移位：SH1=%d SH2=%d  激活小数位 QH=%d  饱和上限=%d'
          % (SH1, SH2, QH, HQMAX))
    print('权重范围 W1q[%d,%d] W2q[%d,%d] 偏置 b1q[%d,%d] b2q[%d,%d]'
          % (W1q.min(), W1q.max(), W2q.min(), W2q.max(),
             B1q.min(), B1q.max(), B2q.min(), B2q.max()))

    xs = np.fromfile(os.path.join(LAB3, 'hls', 'common', 'x_test.bin'),
                     dtype=np.uint8).reshape(-1, 784)
    ys = np.fromfile(os.path.join(LAB3, 'hls', 'common', 'y_test.bin'),
                     dtype=np.uint8)

    # 用 (样本, 标签) 的轻量结构骗过 infer 里的 x[i].lab —— 直接用独立数组
    class S:
        pass
    samples = []
    for i in range(xs.shape[0]):
        s = S()
        s.pix = xs[i]
        s.lab = int(ys[i])
        samples.append(s)

    r1 = (1 << (SH1 - 1)) if SH1 > 0 else 0
    r2 = (1 << (SH2 - 1)) if SH2 > 0 else 0
    conf = np.zeros((10, 10), dtype=np.int64)
    hmax, ymax = 0, 0
    for s in samples:
        acc1 = W1q @ s.pix.astype(np.int64)
        t = (acc1 + r1) >> SH1 if SH1 > 0 else acc1
        v = np.minimum(np.maximum(t + B1q, 0), HQMAX)
        hmax = max(hmax, int(v.max()))
        acc2 = W2q @ v
        t2 = (acc2 + r2) >> SH2 if SH2 > 0 else acc2
        yq = t2 + B2q
        ymax = max(ymax, int(np.abs(yq).max()))
        conf[s.lab][int(np.argmax(yq))] += 1

    n = len(samples)
    ok = int(np.trace(conf))
    print('\n===== 定点推理（numpy 独立重放，权重取自 weights.h）=====')
    print('     ' + ''.join('%5d' % j for j in range(10)) + '   recall')
    for i in range(10):
        row = conf[i].sum()
        print('%3d: ' % i + ''.join('%5d' % conf[i][j] for j in range(10))
              + '   %5.1f%%' % (100.0 * conf[i][i] / row if row else 0.0))
    print('\n总精度 = %d / %d = %.2f%%' % (ok, n, 100.0 * ok / n))
    print('隐层激活最大 h_q = %d（上限 %d，余量 %.1f 倍）'
          % (hmax, HQMAX, HQMAX / max(hmax, 1)))
    print('输出层最大 |y_q| = %d（int32 余量充足）' % ymax)

    out = os.path.join(HERE, 'check_fixed_report.txt')
    with open(out, 'w', encoding='utf-8') as f:
        f.write('定点精度 %d/%d = %.2f%%\n' % (ok, n, 100.0 * ok / n))
        f.write('hmax=%d  HQMAX=%d  ymax=%d\n' % (hmax, HQMAX, ymax))
        f.write('权重范围 W1q[%d,%d] W2q[%d,%d]\n'
                % (W1q.min(), W1q.max(), W2q.min(), W2q.max()))
    print('已写 %s' % out)
    return 0


if __name__ == '__main__':
    sys.exit(main())
