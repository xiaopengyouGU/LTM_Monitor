# 图片显示插件

插件通过标准 HTTP MJPEG 接收图像：

```text
Content-Type: multipart/x-mixed-replace; boundary=...
```

默认 MaixCAM 地址：

```text
http://<MaixCAM_IP>:8000/stream
```

普通 IP 地址也可以直接输入；插件会自动补成
`http://<IP>:8000/stream`。

MaixPy 发送端示例：

```python
from maix import app, camera, http

cam = camera.Camera(640, 480)
stream = http.JpegStreamer()
stream.start()

print("http://{}:{}/stream".format(stream.host(), stream.port()))
while not app.need_exit():
    stream.write(cam.read().to_jpeg(80))
```

插件窗口支持：

- 鼠标滚轮缩放，双击恢复适应窗口。
- `导入图片`：读取本地 JPEG、PNG 或 BMP。
- `保存图片`：保存当前显示帧为 JPEG、PNG 或 BMP。

该方式不依赖 LTM 帧，也不需要自定义 `CAMJ` 头。其他设备只要提供
标准 MJPEG HTTP 地址，也可以在插件中直接填写完整 URL。
