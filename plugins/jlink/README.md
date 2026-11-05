# J-Link 烧录插件

插件通过随插件部署的 `JLink_x64.dll` 连接调试器，不启动
J-Link Commander，也不依赖 DataHub。

## 使用

1. 确认 `JLink_x64.dll` 与 `jlink.dll` 位于同一个 `plugins` 目录。
2. 填写 J-Link 支持的准确 Device 名称，例如 `STM32G474RB`。
3. 选择 SWD/JTAG 和接口速度。
4. 点击“连接并识别”，连接成功后显示 Device Name、IDCODE 和内核信息。
5. 选择 HEX 文件并点击“烧录 HEX”。

HEX 烧录流程为 `connect → download → reset → run`。
