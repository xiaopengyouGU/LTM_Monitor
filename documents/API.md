# LTM_Monitor API V1

API 服务由 `ApiManager` 管理，默认只监听本机：

```text
http://127.0.0.1:8787
```

API 是只读数据消费者。它接收 DataHub 生成的最终 `ChannelData`，不参与协议
解析、图表绘制或设备控制。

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

`channels` 可选，使用逗号分隔的通道号。

## 增量查询

```http
GET /api/v1/data?after_seq=128&limit=100&channels=0,1
```

参数：

- `after_seq`：只返回序号大于该值的批次；不传时返回当前缓存窗口。
- `limit`：最多返回批次数，范围 `1..1000`，默认 `100`。
- `channels`：可选通道过滤。

响应包含：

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
  "received_ms": 1790000000000,
  "channels": [
    {
      "channel": 0,
      "times": [1.25],
      "values": [12.5]
    }
  ]
}
```

API Worker 使用有界缓存。AI 读取慢不会阻塞 DataHub 或图表；缓存溢出通过
`dropped_batches` 和 `data_gap` 明确暴露。
