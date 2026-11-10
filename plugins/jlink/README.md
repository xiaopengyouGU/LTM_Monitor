# J-Link 调试插件

插件通过随插件部署的 `JLink_x64.dll` 连接调试器，不启动 J-Link Commander。
一个插件实例同时管理烧录、RTT 日志和 RTT 波形数据。

## 使用

1. 确认 `JLink_x64.dll` 与 `jlink.dll` 位于同一个 `plugins` 目录。
2. 填写 J-Link 支持的准确 Device 名称，例如 `STM32G474RB`。
3. 选择 SWD/JTAG 和接口速度。
4. 点击“连接并识别”，连接成功后显示 Device Name、IDCODE 和内核信息。
5. 选择 HEX 文件并点击“烧录 HEX”。

HEX 烧录流程为 `connect → download → reset → run`。

## RTT 调试

在“RTT 调试”页设置日志 Buffer、波形 Buffer、数据周期和起始通道：

- 日志 Buffer 默认 0，文本写入主控制台。
- 波形 Buffer 默认 1，按“通道数 × 4 字节”直接接收小端 float，
  不需要帧头或 JustFloat 帧尾。
- 通道数默认 4，必须与目标端每次写入的 float 数量一致。
- 数据周期用于生成波形时间戳，默认 1ms，可设置为 0.1ms 精度。
- RTT 每 15ms 使用 `Qt::CoarseTimer` 批量读取一次。
- 波形通过 `DataHub::publishChannelSamples()` 进入现有图表和 API。

“控制台收发”默认关闭。只有 RTT 启动成功且用户勾选后，插件才接管主控制台：

- RTT 日志写入主控制台。
- 控制台发送写入 RTT Down Buffer 0。
- 停止 RTT、取消勾选或释放插件后恢复串口/CAN-FD/网口发送路由。

目标端波形数据示例：

```c
float values[4] = {target, speed, current, position};

SEGGER_RTT_Write(1, values, sizeof(values));
```

RTT 会话会独占 J-Link，不应同时运行 J-Link RTT Viewer、Ozone 或 IDE 调试会话。
