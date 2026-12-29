#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
ESP32 眼睛交互系统 —— Python 上位机桥接程序

职责：
  1. 以 150ms 周期轮询 ESP32-CAM 的 HTTP /status 接口，解析人脸检测框；
  2. 取人脸中心坐标，映射到 0..1023 的屏幕坐标系；
  3. 通过 UART 以 "x,y\\n" 格式发送给 ESP32 显示主控。

说明：本文件按原系统 HTTP + UART 双协议链路架构独立补写，
用于使开源仓库中的固件与硬件工程可完整复现。
"""
import argparse
import time
import requests
import serial

CAM_STATUS_PATH = "/status"
COORD_MIN, COORD_MAX = 0, 1023


def parse_face_center(status_json):
    """从 ESP32-CAM /status 的 JSON 中取最大人脸的中心坐标 (x, y)。"""
    faces = status_json.get("faces") or status_json.get("face") or []
    if not isinstance(faces, list) or not faces:
        return None
    # 兼容不同固件版本字段：{x, y, w, h} 或 [x, y, w, h]
    best = None
    for f in faces:
        if isinstance(f, dict):
            x, y, w, h = f.get("x", 0), f.get("y", 0), f.get("w", 0), f.get("h", 0)
        elif isinstance(f, (list, tuple)) and len(f) >= 4:
            x, y, w, h = f[:4]
        else:
            continue
        area = int(w) * int(h)
        if best is None or area > best[0]:
            best = (area, int(x) + int(w) / 2.0, int(y) + int(h) / 2.0)
    if best is None:
        return None
    return best[1], best[2]


def map_coord(value, src_w, src_h, dst_size=COORD_MAX):
    """把摄像头坐标系线性映射到 0..1023，并做限幅。"""
    scale = COORD_MAX / float(src_w if dst_size == COORD_MAX and src_w >= src_h else src_h)
    return int(max(COORD_MIN, min(COORD_MAX, round(value * scale))))


def main():
    ap = argparse.ArgumentParser(description="ESP32-CAM HTTP -> ESP32 UART 坐标桥接")
    ap.add_argument("--cam-url", default="http://192.168.1.50", help="ESP32-CAM 基础地址")
    ap.add_argument("--port", default="COM3", help="连接 ESP32 显示主控的串口号")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--period-ms", type=int, default=150, help="采集周期，默认 150ms")
    ap.add_argument("--frame-w", type=int, default=320)
    ap.add_argument("--frame-h", type=int, default=240)
    args = ap.parse_args()

    session = requests.Session()
    with serial.Serial(args.port, args.baud, timeout=0.2) as uart:
        print(f"[bridge] CAM={args.cam_url} UART={args.port}@{args.baud} period={args.period_ms}ms")
        while True:
            t0 = time.perf_counter()
            try:
                r = session.get(args.cam_url + CAM_STATUS_PATH, timeout=0.5)
                r.raise_for_status()
                center = parse_face_center(r.json())
                if center:
                    cx = map_coord(center[0], args.frame_w, args.frame_h)
                    cy = map_coord(center[1], args.frame_w, args.frame_h)
                    uart.write(f"{cx},{cy}\n".encode("ascii"))
                    latency = (time.perf_counter() - t0) * 1000
                    print(f"[bridge] face=({cx:4d},{cy:4d}) latency={latency:.0f}ms")
                else:
                    # 未检测到人脸时不发送，由 ESP32 端 3 秒超时机制自动回中
                    print("[bridge] no face, waiting...")
            except (requests.RequestException, ValueError, serial.SerialException) as e:
                print(f"[bridge] warn: {e}")
            time.sleep(max(0.01, args.period_ms / 1000.0 - (time.perf_counter() - t0)))


if __name__ == "__main__":
    main()
