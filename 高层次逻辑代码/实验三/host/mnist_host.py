#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
实验三上位机：手写画板 + 串口发送 + 识别计时（tkinter + pyserial）

用法：
    E:\\hls_lab_2026\\venv311\\Scripts\\python.exe mnist_host.py

要点
----
1. 画板 28x28（界面按 10 倍放大显示），黑底白字，与 MNIST 训练分布一致；
2. 发送前做"重心居中"预处理：把笔迹的重心平移到 28x28 画布中心。
   原因：MNIST 官方预处理就是把字符按重心（center of mass）归一化到
   20x20 再居中到 28x28；不做这一步，现场手写的位置/大小偏差会让识别率
   明显下降，而且验收现场来不及补救。
3. 帧协议（与 mnist_top.v 一致，小端）：
        AA 55 | LEN=785 (2B) | SEQ (1B) | IMG 784B | CRC16 (2B, CCITT-FALSE)
   回复：AA 55 | SEQ (1B) | DIGIT (1B) | CRC8 (1B)
4. 识别时间 = 从 write() 返回 到 收到完整回复的时间（ms），逐帧统计。
"""
import os
import random
import struct
import sys
import threading
import time
import tkinter as tk
from tkinter import ttk, messagebox

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    print('缺少 pyserial：请先执行  pip install pyserial')
    sys.exit(1)

HERE = os.path.dirname(os.path.abspath(__file__))

HDR0, HDR1 = 0xAA, 0x55
NIMG = 784
PAYLOAD = 785          # SEQ + IMG


# ----------------------------------------------------------------------
# 协议
# ----------------------------------------------------------------------
def crc16(data, crc=0xFFFF):
    for b in data:
        crc ^= (b << 8) & 0xFFFF
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if (crc & 0x8000) else (crc << 1) & 0xFFFF
    return crc


def crc8_of(seq, digit):
    c = crc16(bytes([seq, digit & 0xFF]), 0xFFFF)
    return c & 0xFF


def build_frame(seq, img):
    body = bytes([seq]) + bytes(bytearray(img))
    length = struct.pack('<H', PAYLOAD)
    crc = crc16(length + body)
    return bytes([HDR0, HDR1]) + length + body + struct.pack('<H', crc)


# ----------------------------------------------------------------------
# 串口封装
# ----------------------------------------------------------------------
class Board:
    def __init__(self, port, baud):
        self.sp = serial.Serial(port, baud, timeout=0.05)
        self.sp.reset_input_buffer()

    def close(self):
        try:
            self.sp.close()
        except Exception:
            pass

    def infer(self, img, seq, timeout=1.0):
        """发送一帧并等回复，返回 (digit, ms)"""
        frame = build_frame(seq, img)
        t0 = time.perf_counter()
        self.sp.write(frame)
        self.sp.flush()
        buf = bytearray()
        t_end = t0 + timeout
        while time.perf_counter() < t_end:
            b = self.sp.read(1)
            if not b:
                continue
            buf += b
            if len(buf) >= 3 and buf[-3] == HDR0 and buf[-2] == HDR1:
                buf = buf[-3:]
            if len(buf) == 5 and buf[0] == HDR0 and buf[1] == HDR1:
                ms = (time.perf_counter() - t0) * 1000.0
                _, _, rseq, digit, c8 = buf
                if c8 != crc8_of(rseq, digit):
                    raise IOError('回复 CRC 错误: %s' % buf.hex())
                if rseq != seq & 0xFF:
                    raise IOError('回复序号不匹配: sent %d got %d' % (seq, rseq))
                return digit, ms
        raise TimeoutError('等待回复超时（%.0f ms）' % (timeout * 1000))


# ----------------------------------------------------------------------
# 图像工具
# ----------------------------------------------------------------------
def center_of_mass(img28):
    tot = 0.0
    sx = sy = 0.0
    for y in range(28):
        for x in range(28):
            v = img28[y * 28 + x]
            tot += v
            sx += v * x
            sy += v * y
    if tot <= 0:
        return None
    return sx / tot, sy / tot


def recenter(img28):
    """按重心把笔迹平移到画布中心（MNIST 的标准预处理）"""
    cm = center_of_mass(img28)
    if cm is None:
        return img28
    cx, cy = cm
    dx = int(round(13.5 - cx))
    dy = int(round(13.5 - cy))
    if dx == 0 and dy == 0:
        return img28
    out = [0] * 784
    for y in range(28):
        for x in range(28):
            nx, ny = x + dx, y + dy
            if 0 <= nx < 28 and 0 <= ny < 28:
                out[ny * 28 + nx] = img28[y * 28 + x]
    return out


def load_mnist_test(path, idx):
    with open(path, 'rb') as f:
        f.seek(idx * 784)
        return list(f.read(784))


# ----------------------------------------------------------------------
# 界面
# ----------------------------------------------------------------------
class App:
    def __init__(self, root):
        self.root = root
        root.title('手写数字识别 —— 实验三上位机')
        self.board = None
        self.seq = 0
        self.grid = [0] * 784          # 28x28 灰度
        self.cell = 10                 # 每格 10 像素 -> 280x280
        self.last_xy = None
        self.times = []

        # ---- 顶部：串口 ----
        top = ttk.Frame(root, padding=6)
        top.grid(row=0, column=0, columnspan=2, sticky='ew')
        ttk.Label(top, text='串口').pack(side='left')
        self.cb_port = ttk.Combobox(top, width=10, values=self.scan_ports())
        self.cb_port.pack(side='left', padx=4)
        ttk.Label(top, text='波特率').pack(side='left')
        self.cb_baud = ttk.Combobox(top, width=9, values=['921600', '460800', '115200'],
                                    state='readonly')
        self.cb_baud.current(0)
        self.cb_baud.pack(side='left', padx=4)
        self.btn_conn = ttk.Button(top, text='连接', command=self.toggle_conn)
        self.btn_conn.pack(side='left', padx=4)
        ttk.Button(top, text='刷新', command=self.refresh_ports).pack(side='left')

        # ---- 左侧：画板 ----
        self.cv = tk.Canvas(root, width=280, height=280, bg='black',
                            highlightthickness=1, highlightbackground='#888')
        self.cv.grid(row=1, column=0, padx=8, pady=6)
        self.cv.bind('<B1-Motion>', self.on_draw)
        self.cv.bind('<Button-1>', self.on_draw)
        self.cv.bind('<ButtonRelease-1>', self.on_release)
        self.cv.bind('<Button-3>', self.on_erase)

        # ---- 右侧：结果 ----
        side = ttk.Frame(root, padding=8)
        side.grid(row=1, column=1, sticky='n')
        self.lb_digit = ttk.Label(side, text='?', font=('Consolas', 56, 'bold'))
        self.lb_digit.pack()
        self.lb_time = ttk.Label(side, text='识别时间: -', font=('Consolas', 11))
        self.lb_time.pack(pady=4)
        self.lb_stat = ttk.Label(side, text='', font=('Consolas', 9), justify='left')
        self.lb_stat.pack(pady=4)

        btns = ttk.Frame(side)
        btns.pack(pady=6)
        ttk.Button(btns, text='识别 (空格)', command=self.do_infer).grid(row=0, column=0, padx=3, pady=3)
        ttk.Button(btns, text='清空', command=self.do_clear).grid(row=0, column=1, padx=3, pady=3)
        ttk.Button(btns, text='随机 MNIST 图', command=self.do_random).grid(row=1, column=0, padx=3, pady=3)
        ttk.Button(btns, text='批量测 50 张', command=self.do_batch).grid(row=1, column=1, padx=3, pady=3)

        self.lb_info = ttk.Label(root, text='提示：鼠标左键写，右键擦；横竖笔画要连贯，别断笔。',
                                 font=('Consolas', 9), foreground='#666')
        self.lb_info.grid(row=2, column=0, columnspan=2, pady=4)
        root.bind('<space>', lambda e: self.do_infer())

        # MNIST 测试集（批量测用）
        self.test_x = os.path.join(HERE, 'x_test.bin')
        self.test_y = os.path.join(HERE, 'y_test.bin')
        self.idx_list = list(range(10000))

    # ---------- 串口 ----------
    def scan_ports(self):
        return [p.device for p in list_ports.comports()]

    def refresh_ports(self):
        self.cb_port['values'] = self.scan_ports()

    def toggle_conn(self):
        if self.board:
            self.board.close()
            self.board = None
            self.btn_conn.config(text='连接')
            return
        port = self.cb_port.get().strip()
        if not port:
            messagebox.showwarning('提示', '先选择一个串口（板子插上 USB 后点"刷新"）')
            return
        try:
            self.board = Board(port, int(self.cb_baud.get()))
            self.btn_conn.config(text='断开')
        except Exception as e:
            messagebox.showerror('串口打开失败', str(e))

    # ---------- 画板 ----------
    def on_draw(self, ev):
        x, y = ev.x // self.cell, ev.y // self.cell
        if not (0 <= x < 28 and 0 <= y < 28):
            return
        if self.last_xy is not None:
            self.line(*self.last_xy, x, y, erase=False)
        else:
            self.dot(x, y, 255)
        self.last_xy = (x, y)

    def on_release(self, _ev):
        self.last_xy = None

    def on_erase(self, ev):
        x, y = ev.x // self.cell, ev.y // self.cell
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                self.dot(x + dx, y + dy, 0)

    def dot(self, x, y, v):
        if 0 <= x < 28 and 0 <= y < 28:
            self.grid[y * 28 + x] = v
            x0, y0 = x * self.cell, y * self.cell
            self.cv.create_rectangle(x0, y0, x0 + self.cell, y0 + self.cell,
                                     fill='#FFFFFF' if v else 'black', outline='')

    def line(self, x0, y0, x1, y1, erase=False):
        n = max(abs(x1 - x0), abs(y1 - y0), 1)
        for i in range(n + 1):
            x = round(x0 + (x1 - x0) * i / n)
            y = round(y0 + (y1 - y0) * i / n)
            self.dot(x, y, 0 if erase else 255)
            if not erase:                      # 笔画加粗一圈，避免细线断开
                self.dot(x + 1, y, 255)
                self.dot(x, y + 1, 255)

    def do_clear(self):
        self.grid = [0] * 784
        self.cv.delete('all')
        self.lb_digit.config(text='?')

    def do_random(self):
        if not os.path.exists(self.test_x):
            messagebox.showinfo('提示', '找不到 %s\n先运行 train/train_mnist.py 生成' % self.test_x)
            return
        i = random.randrange(10000)
        self.show_img(load_mnist_test(self.test_x, i))

    def show_img(self, img):
        self.grid = list(img)
        self.cv.delete('all')
        for y in range(28):
            for x in range(28):
                v = img[y * 28 + x]
                if v:
                    c = '#%02x%02x%02x' % (v, v, v)
                    x0, y0 = x * self.cell, y * self.cell
                    self.cv.create_rectangle(x0, y0, x0 + self.cell, y0 + self.cell,
                                             fill=c, outline='')

    # ---------- 识别 ----------
    def do_infer(self):
        if not self.board:
            messagebox.showwarning('提示', '先连接串口')
            return
        img = recenter(self.grid)
        if sum(img) == 0:
            messagebox.showinfo('提示', '画板是空的')
            return
        self.seq = (self.seq + 1) & 0xFF
        try:
            digit, ms = self.board.infer(img, self.seq)
        except Exception as e:
            self.lb_digit.config(text='E')
            self.lb_time.config(text='识别时间: --')
            messagebox.showerror('通信错误', str(e))
            return
        self.lb_digit.config(text=str(digit))
        self.times.append(ms)
        self.lb_time.config(text='识别时间: %.1f ms' % ms)
        n = len(self.times)
        self.lb_stat.config(text='已识别 %d 次\n平均 %.1f ms  最快 %.1f ms'
                                 % (n, sum(self.times) / n, min(self.times)))

    def do_batch(self):
        if not self.board:
            messagebox.showwarning('提示', '先连接串口')
            return
        if not os.path.exists(self.test_x):
            messagebox.showinfo('提示', '找不到 %s\n先运行 train/train_mnist.py' % self.test_x)
            return
        labels = list(open(self.test_y, 'rb').read(10000))
        imgs = [load_mnist_test(self.test_x, i) for i in range(50)]

        def run():
            ok, tt = 0, []
            for i, img in enumerate(imgs):
                self.seq = (self.seq + 1) & 0xFF
                try:
                    d, ms = self.board.infer(recenter(img), self.seq)
                except Exception as e:
                    print('frame %d 失败: %s' % (i, e))
                    continue
                ok += (d == labels[i])
                tt.append(ms)
            self.lb_stat.config(text='批量 50 张：正确 %d，平均 %.1f ms'
                                     % (ok, sum(tt) / max(1, len(tt))))
            self.lb_digit.config(text=str(ok * 100 // 50))

        threading.Thread(target=run, daemon=True).start()


def main():
    root = tk.Tk()
    App(root)
    root.mainloop()


if __name__ == '__main__':
    main()
