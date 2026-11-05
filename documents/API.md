# LTM_Monitor API V1

API 服务由 `ApiManager` 管理，默认只监听本机：

```text
http://127.0.0.1:8787
```

API 以查询 DataHub 生成的最终 `ChannelData` 为主，同时提供受控的通道批次
写入接口，供 Agent、仿真器或其他数据源提交连续通道数据。API 不解析设备
协议、不绘制图表，也不向测功机或下位机发送硬件控制命令。

## 健康检查

```http
GET /api/v1/health
```

```json
{
  "schema": "ltm.api.v1",
  "status": "ok",
  "port": 8787,
  "latest_cursor": 128,
  "buffered_batches": 128,
  "dropped_batches": 0
}
```

## 通道最新值

```http
GET /api/v1/channels
```

返回每个已接收通道的最新时间、数值和所属批次序号。

## 最新批次

```http
GET /api/v1/data/latest
GET /api/v1/data/latest?channels=0,1,20
```

`channels` 可选，使用逗号分隔的零起始通道号。

## 增量查询

```http
GET /api/v1/data?after_seq=128&limit=100&channels=0,1
```

参数：

- `after_seq`：只返回序号大于该值的批次；不传时返回当前缓存窗口。
- `limit`：最多返回批次数，范围 `1..1000`，默认 `100`。
- `channels`：可选通道过滤。

响应字段：

- `first_cursor`：服务当前缓存的最小序号。
- `latest_cursor`：DataHub 已发布的最新序号。
- `next_cursor`：下一次查询应使用的游标。
- `data_gap`：请求游标早于缓存范围时为 `true`。
- `has_more`：仍可继续增量读取时为 `true`。
- `batches`：按批次返回的完整 `ChannelData`。

批次示例：

```json
{
  "sequence": 128,
  "channels": [
    {
      "channel": 16,
      "times": [1.25],
      "values": [12.5]
    }
  ]
}
```

`sequence` 表示接收顺序；每个通道的 `times` 是 `ChannelData` 原始时间戳，
类型为 `double`，单位为秒。

## 写入通道批次

```http
POST /api/v1/channels/batch
Content-Type: application/json
```

请求体：

```json
{
  "first_channel": 16,
  "values": [12.5, 630.2, 1450.0, 87.4]
}
```

`values` 必须是一组连续通道值，通道号按以下方式分配：

```text
channel = first_channel + valueIndex
```

示例将依次写入 `CH16` 到 `CH19`。

约束：

- `first_channel` 必须是大于等于 `0` 的整数。
- `values` 不能为空。
- `first_channel + values.length` 不能超过 `32`。
- `values` 元素只能是数字或 `null`；`null` 会作为缺失值 `NaN` 注入。
- 同一批数据由 DataHub 生成一次共享时间戳。
- 写入批次随后同时进入图表和 API 读取链路。

成功返回 `202 Accepted`：

```json
{
  "accepted": true,
  "first_channel": 16,
  "count": 4
}
```

调用示例：

```bash
curl -X POST http://127.0.0.1:8787/api/v1/channels/batch \
  -H "Content-Type: application/json" \
  -d '{"first_channel":16,"values":[12.5,630.2,1450.0,87.4]}'
```

通道写入默认仅在 API 监听回环地址时可用。`ApiConfig.allowChannelWrite`
为 `false`，或 API 监听非回环地址时，接口返回 `403 Forbidden`。

真实设备插件和 Agent 不应同时写入同一组通道，否则两组数据会在图表中交织。
该接口只写入 `ChannelData`，不提供测功机输出控制能力。

## 缓存与并发

API Worker 使用有界缓存。API 读取较慢不会阻塞 DataHub 或图表；缓存溢出通过
`dropped_batches` 和 `data_gap` 明确暴露。
