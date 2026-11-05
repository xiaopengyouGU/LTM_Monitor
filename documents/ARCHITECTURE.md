# LTM_Monitor 架构说明

本文描述 V0.5.0 的分层、对象所有权、线程边界和数据流。

## 1. 分层

```text
application
├── AppRuntime          组合根：创建、连接、启停全部具体实现
└── main.cpp            只负责启动 QApplication 和 AppRuntime

services
├── data_hub            应用级数据与命令服务，依赖 Components / Modules
└── api                 只读 getData 服务，与图表并列消费 ChannelData

ui_widgets
├── MainWindow          表现层：布局、导航、状态展示、发出服务命令
├── ChartWorkspace      图表表现层：拥有 ChartManager、ChartDialog 和 QCustomPlot
├── status_bar          UI 组件
└── 其它业务 Widget

components
├── protocol            LTM、Modbus、VOFA+ JustFloat 等协议能力
├── data_map            DBC / JSON 位解析
├── chart_map           数据源信号到图表通道的映射
├── uds_server          UDS 升级协议引擎
└── plugin              插件接口与宿主

modules
├── serial
├── ethernet
├── canfd
├── chart
└── record
```

依赖方向只能自上而下：

```text
application → services / ui_widgets
services    → components → modules
ui_widgets  → 服务抽象 + 同层 UI 抽象
```

具体对象只能由 `AppRuntime` 创建。MainWindow 不得直接创建或持有
SerialManager、CanfdManager、EthernetManager、RecordManager、ChartManager、
DataHub、ModbusMaster 或 PluginHost。

## 2. 应用装配

`AppRuntime` 是唯一组合根，负责：

1. 创建 Serial、CAN-FD、Ethernet、Record 等 Manager。
2. 创建 DataHub，并移动到独立数据线程。
3. 创建 ChartWorkspace、业务 Widget、状态栏和插件菜单。
4. 连接 Manager、DataHub、ChartWorkspace 与 MainWindow。
5. 按 Record → Serial → CAN-FD → Ethernet → DataHub 的顺序启动工作线程。
6. 退出时按反向依赖顺序停止并释放对象。

`MainWindowDependencies` 只传递服务接口、UI 控件和日志回调。MainWindow
不接收任何具体 Manager。

## 3. 线程模型

| 执行上下文 | 所有者 | 职责 |
| --- | --- | --- |
| UI 主线程 | MainWindow、ChartWorkspace、QWidget、QCustomPlot | 布局、绘图、用户交互、服务事件展示 |
| DataHub 线程 | DataHub、ModbusMaster | 协议解析、数据分发、统一发送路由、最终 ChannelData 生成 |
| Serial 线程 | SerialWorker | 串口读写 |
| Ethernet 线程 | EthernetWorker | TCP 连接和字节收发 |
| CAN-FD 线程 | CanfdWorker | CAN / CAN-FD 轮询和收发 |
| Record 线程 | RecordWorker / LogWorker | 日志和数据库异步落盘 |
| Chart 线程池 | ChartManager | 图表取数、降采样、FFT 等并行计算 |

跨线程数据只通过 queued signal/slot 传递。QWidget 和 QCustomPlot 只能在
UI 主线程访问。DataHub 的命令入口会在调用线程与所属工作线程不同时，自动
排队到工作线程执行。

## 4. 数据流

```text
SerialWorker ─┐
EthernetWorker ├→ DataHub（解析 LTM 并生成 QList<ChannelData>）
CanfdWorker ──┘   CAN-FD 普通帧用于表格，LTM-over-CANFD 用于通道数据
                         │
                         ├→ channelDataReady → ChartWorkspace → ChartManager
                         ├→ channelActualChanged → ChartDialog / PidWidget
                         ├→ canfdRowsReceived → CanfdWidget
                         ├→ canfdRawReceived → UdsWidget
                         └→ ApiManager → getData HTTP → AI
```

`ChannelData` 是 ChartManager 模块公开的数据契约。DataHub 生成一批完整的
`QList<ChannelData>` 后，同一批数据由图表和其它消费者分别消费。消费者不能
重复解析协议，也不能修改批次内的数据语义。

## 5. DataHub 服务接口

`IDataHubService` 是 UI 与后续 ApiManager 共同依赖的服务抽象，提供：

- 设备打开、关闭和状态事件
- 统一发送、周期发送和协议选择
- UDS 升级模式
- `ChannelData` 批次、通道最新值和 PID 数据
- 文本、启停命令和错误事件

DataHub 不包含 QWidget，不引用 ChartManager，也不了解具体消费者。

## 5.1 API 服务

`ApiManager` 位于 `services/api`，与 DataHub 并列。它通过 DataHub 的
`channelDataReady` 信号接收同一批 `ChannelData`，再由自己的 Worker 线程维护
有界批次缓存并提供只读 HTTP 查询：

```text
GET /api/v1/health
GET /api/v1/channels
GET /api/v1/data/latest
GET /api/v1/data?after_seq=10&limit=100&channels=0,1
```

默认只监听 `127.0.0.1:8787`。ApiManager 最多拥有一个线程，不读取 QWidget，
不修改图表或 DataHub 状态。接口详情见 [API.md](API.md)。

## 6. 图表表现层

`ChartWorkspace` 位于 UI 层，负责：

- 创建 ChartManager 和五类图表视图
- 创建并管理 ChartDialog
- 加载和保存 `chart_dialog.json`
- 接收 DataHub 的 `ChannelData`
- 向 MainWindow 暴露 `IChartWorkspace`

MainWindow 只负责把 `ChartWorkspace::widget()` 放入主页面栈，并转发表格导出、
清空、停止显示等用户命令。

## 7. UI 命令和事件

MainWindow 的职责是表现层适配：

- 校验控件输入并调用 `IDataHubService` 命令
- 将 DataHub 状态事件转换为按钮、指示灯、状态栏和消息框变化
- 管理页面、菜单、对话框和 UI 编排
- 处理窗口、编码、更新检查等表现层逻辑

MainWindow 不负责业务命令的实际执行，也不拥有业务线程。

## 8. 插件

插件公共接口与宿主位于 `components/plugin`，安装目录为：

```text
<LTM_Monitor.exe>/plugins
```

图片显示插件位于 `plugins/image_display`，使用标准 HTTP MJPEG，不经过
DataHub。插件首次打开时才创建窗口和线程，重复打开复用同一实例。

## 9. 构建和测试

项目统一使用项目目录下的脚本：

```powershell
python script.py -b       # Debug 构建
python script.py -t       # 构建并运行全部测试
python script.py -i       # Release 构建与安装
python script.py -D       # Debug 构建并运行
python script.py -R       # Release 构建并运行
```

`script.py -t` 自动配置全部测试，并注入 Qt DLL、Qt 插件和 MinGW 运行环境。

## 10. 版本

产品版本唯一来源：

```text
src/ui_widgets/status_bar/include/status_bar.h
```

当前版本为 `0.5.0`。状态栏、在线更新与发布说明必须使用同一版本号。
