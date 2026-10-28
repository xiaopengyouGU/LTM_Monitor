#!/usr/bin/env python3
"""在 MaixCAM 上启动可供浏览器访问的 JPEG 视频流。"""

import gc
import time

from maix import app, camera, http


# 当前热点分配给 MaixCAM 的固定地址。
MAIXCAM_IP = "192.168.43.7"
DEFAULT_PORT = 8000
HTML_PAGE = """<!DOCTYPE html>
<html lang="zh-CN">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>MaixCAM JPEG Stream</title>
    <style>
        body { margin: 0; background: #10151f; color: #e7edf7;
               font: 16px/1.5 sans-serif; text-align: center; }
        main { width: 96vw; max-width: 1100px; margin: 16px auto; }
        img { width: 100%; height: auto; background: #000; }
    </style>
</head>
<body>
    <main>
        <img src="/stream" alt="MaixCAM stream">
    </main>
</body>
</html>
"""


def open_camera():
    return camera.Camera(640, 480)


def close_camera(cam):
    if cam is None:
        return
    try:
        cam.close()
    except Exception:
        pass
    gc.collect()


def main():
    cam = open_camera()
    stream = http.JpegStreamer()
    stream.set_html(HTML_PAGE)
    stream.start()

    port = stream.port() or DEFAULT_PORT
    stream_url = f"http://{MAIXCAM_IP}:{port}/"

    print("MaixCAM 图像服务已启动")
    print(f"浏览器打开: {stream_url}")
    print("保持本程序运行，按 Ctrl+C 或按设备退出键停止。")

    while not app.need_exit():
        try:
            stream.write(cam.read())
        except Exception as exc:
            # 相机偶发读超时时保持 HTTP 服务存活，并重新初始化采集通道。
            print(f"camera read failed, reopening: {exc}", flush=True)
            close_camera(cam)
            cam = None
            time.sleep(1)
            try:
                cam = open_camera()
                print("camera reopened", flush=True)
            except Exception as open_exc:
                print(f"camera reopen failed: {open_exc}", flush=True)
                time.sleep(1)
                continue
        time.sleep(0.05)

    close_camera(cam)


if __name__ == "__main__":
    main()
