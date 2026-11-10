# LC-6001 测功机插件

插件通过两个串口采集数据，并作为连续通道源接入 DataHub：

- LC-6001：RS232、Modbus RTU、`19200 / 8N1`、从站 `01`
- 编码器：私有二进制协议、`500000 / 8N1`

默认从 `CH10` 开始连续输出四个通道：

| 通道 | 数据 |
|---|---|
| `CH10` | 当前扭矩 |
| `CH11` | 当前转速 |
| `CH12` | 当前功率 |
| `CH13` | 输出轴位置 |

起始通道可在 `.ui` 中修改，所有通道始终连续。连接期间配置锁定。

## 文件结构

- `dynamo.h`：公共配置与 Manager 接口
- `dynamo_protocol.*`：测功机测量与编码器协议
- `dynamo.cpp`：Manager、Worker、Modbus 事务和串口控制
- `dynamo_widget.*`：插件界面
- `dynamo_plugin.*`：插件入口和宿主通道发布
- `src/ui/dynamo_widget.ui`：Qt Designer 界面

## 采集

- LC-6001 以约 33ms 周期读取扭矩、转速和功率
- 编码器以约 33ms 周期请求角度
- 四个最新值作为一拍批量发布
- Worker 每 30 个采集节拍请求 UI 刷新一次串口列表

## 控制

- 恒转矩：设置控制模式、PID 转速范围、目标扭矩并启用励磁输出
- 堵转：切换手动模式并写入设定电流
- 断开设备、串口异常和通讯超时时尽力写入停止命令

## Agent 通道写入

```http
POST /api/v1/channels/batch
Content-Type: application/json

{
  "first_channel": 10,
  "values": [12.5, 630.2, 1450.0, 87.4]
}
```

API 与图表消费同一批 `ChannelData`；Agent 操作与接口契约见
[`documents/LTM-Agent.skills`](../../documents/LTM-Agent.skills)。
