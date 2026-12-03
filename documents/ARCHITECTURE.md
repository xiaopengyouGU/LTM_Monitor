# LTM_Monitor 架构说明

本文描述 V0.5.2 的分层、依赖方向、对象所有权、线程边界和核心数据流。

## 1. 设计目标

LTM_Monitor 是设备通讯、实时监控、数据分析与升级调试一体化上位机。架构重点：

- UI 只负责表现和用户交互，不直接管理硬件线程
- DataHub 统一隔离传输、协议解析、通道数据生成和设备命令路由
- 图表、HTTP API、Agent、记录服务并行消费同一批 ChannelData
- Modules 与 Components 可独立复用、测试
- 插件通过稳定接口独立编译和动态加载
- 高频路径有界、可聚合、可观测

## 2. 分层

```text
src/
├── application
│   ├── AppRuntime        唯一组合根
│   └── main.cpp           启动 QApplication 与 AppRuntime
│
├── services
│   ├── data_hub           设备控制、协议解析、通道数据分发
│   ├── api                查询服务、Agent 通道数据入口
│   └── record             日志与记录服务边界
│
├── ui_widgets
│   ├── main_window        主窗口、设备配置、控制台、PID 页面
│   ├── chart_workspace    图表表现层适配器
│   ├── chart_dialog       图表控制与通道设置
│   ├── canfd_widget       CAN-FD 表格与发送界面
│   ├── uds_widget         UDS/IAP 升级界面
│   ├── log_analysis       日志与数据库分析界面
│   ├── map_table          图表映射编辑器
│   └── status_bar         公共状态栏
│
├── components
│   ├── protocol           LTM、Modbus、VOFA+ JustFloat、RingBuffer
│   ├── data_map           DBC/JSON 位解析能力
│   ├── chart_map          信号到图表通道的映射能力
│   ├── uds_server         UDS 升级协议引擎
│   └── plugin             插件接口与 PluginHost
│
└── modules
    ├── serial
    ├── ethernet
    ├── canfd
    ├── chart
    └── record
```

`plugins/` 不属于核心程序，当前包含：

```text
plugins/
├── image_display
├── jlink
├── dynamo
└── fat_fish
```

## 3. 依赖方向

允许的依赖方向：

```text
application → services / ui_widgets
ui_widgets  → services 公共接口 + IChartWorkspace
services    → components + modules
plugins     → plugin 接口 + 插件自身需要的 components/modules
```

约束：

- Components 和 Modules 不依赖 UI、DataHub 或插件实现。
- MainWindow 不直接创建 SerialManager、CanfdManager、EthernetManager 或 DataHub。
- DataHub 不包含 QWidget，不绘制图表。
- ApiManager 不读取 UI 状态，不直接操作设备传输。
- 第三方库限制在所属 Module/Component 内。

当前统一通道契约 `ChannelData` 由 chart 模块公开，通过
`data_hub_types` 提供给 DataHub、ApiManager 和插件接口。图表、记录和 Agent
消费的是同一数据语义，不重复解析设备协议。

DataMap 与 ChartMap 作为独立 Components 保留，但当前没有进入 DataHub 热路径。
因此普通 CAN-FD 帧只进入原始帧/表格路径，不会被自动映射成图表通道。

## 4. 应用装配

`AppRuntime` 是唯一组合根，负责：

1. 创建 `RecordService`、`DataHub`、`ApiManager`。
2. 将 DataHub 的 `channelDataReady` 直接交给 ApiManager。
3. 将 ApiManager 的 Agent 通道写入信号交给 DataHub。
4. 创建 MainWindow，并只传入 DataHub 与 RecordService。
5. 启动 RecordService、DataHub、ApiManager。
6. 退出时按 UI、API、DataHub、Record 的顺序停止和释放。

MainWindow 自己拥有主窗口内的 ChartWorkspace、业务 Widget 和 PluginHost，
但不拥有设备 Manager。

## 5. 线程模型

| 执行上下文 | 所有者 | 职责 |
| --- | --- | --- |
| UI 主线程 | MainWindow、ChartWorkspace、QWidget、QCustomPlot | 布局、交互、绘图和状态展示 |
| DataHub 线程 | DataHub、DHubWorker | 协议解析、15ms 通道聚合、发送路由、CAN-FD 缓冲 |
| Serial 线程 | SerialManager / SerialWorker | 串口打开、读写和端口枚举 |
| Ethernet 线程 | EthernetManager / EthernetWorker | TCP 连接和字节收发 |
| CAN-FD 线程 | CanfdManager / CanfdWorker / Controller 插件 | CAN/CAN-FD 打开、轮询和收发 |
| API Worker 线程 | ApiManager / ApiWorker | HTTP 服务、缓存和游标查询 |
| Record 工作线程 | RecordService / RecordManager | 日志、数据库异步落盘和日志解析 |
| Chart 数据线程与 QtConcurrent 线程池 | ChartManager | 导入导出、降采样、FFT 等后台计算 |

跨对象调用通过 Qt queued signal/slot 投递。QWidget 和 QCustomPlot 只能在
UI 主线程访问。DataHub 的命令入口会自动判断是否需要投递到其工作线程。

插件遵守“单实例、至多一个工作线程”的约束。重复点击插件只复用已有 Widget，
不会重复创建 Worker。

## 6. DataHub

DataHub 是应用唯一的数据服务边界，公开配置类型统一使用 `DHub` 前缀：

```cpp
DHubSerialConfig
DHubCanfdConfig
DHubEthernetConfig
DHubCanfdFrame
DHubCanfdFrameRow
DHubMessageType
```

DataHub 对外提供：

- 串口、CAN-FD、网口打开/关闭
- LTM 命令、原始串口和 CAN-FD 批量发送
- 周期发送与协议选择
- UDS 升级模式
- 通道批次发布
- 插件控制台文本转发
- 插件控制台输入 sink 注册与串口路由回退
- 设备状态、CAN-FD 表格、通道数据和错误事件

### 6.1 串口协议

串口模式：

```text
Prot_LTM       LTM 帧解析
Prot_Common    原始文本/字节
Prot_VOFA      VOFA+ JustFloat
```

VOFA+ 上行采用小端 float 数组和固定帧尾：

```text
00 00 80 7F  // +Infinity，JustFloat 帧尾
```

`JustFloatProtocol` 复用 `RingBuffer` 处理拆包、粘包和错误前缀重同步。
VOFA+ 模式下控制台下发仍为原始串口字节，不添加 LTM 或 Modbus 封装。

### 6.2 CAN-FD

- 普通 CAN-FD 帧进入原始帧与表格路径
- LTM-over-CANFD 的上行 `0x101` 载荷进入 LTM 解析和通道数据路径
- 接收帧使用固定 256 槽环形缓冲
- 缓冲满时覆盖最旧帧，保留最新数据
- 达到 128 帧或 32ms 时排水
- Rx/Tx 表格共用 32ms 排水节拍
- 表格不可见或暂停时不生成表格字符串
- 图表/API 数据处理先于表格格式化

#### Controller 插件层（`src/modules/canfd`）

`CanfdController` 是同步抽象接口；`CanfdManager` 按配置中的 `vendor` 选择插件，
`CanfdController::create()` 封装 DLL 加载和卸载，`CanfdWorker` 只持有一个
`CanfdController` 实例。DataHub 及以上不感知 Controller DLL 或厂商运行库：

- **取数**：每轮无条件 `ZCAN_Receive / ZCAN_ReceiveFD`（单批上限 512 帧）。
  智嵌 `zlgcan.dll` 的 `ZCAN_GetReceiveNum` 恒返回 0，不能作为“有没有帧”的判据。
- **轮询**：普通采集默认 20ms + `Qt::CoarseTimer`；升级模式切换为 3ms + `Qt::PreciseTimer`。
  每轮排空驱动缓存，批大小由实际积压帧数决定。
- **时间戳**：智嵌实际返回主机 epoch 毫秒，转换为微秒；创芯返回设备相对微秒，
  并用公共基类校准显示用 epoch。
- **插件契约**：`open/close/transmit/receive` 返回 `QString`，空字符串表示成功；
  Controller 不发状态信号，所有状态由 `CanfdWorker` 统一上报。
- **插件目录**：`<应用目录>/canfd/plugins`，不会和顶层应用插件 `plugins` 混用。
- **厂商隔离**：`plugins/zqwl` 直接使用 `lib/zlgcan.dll`；
  `plugins/cxkj` 直接使用 `lib/ControlCANFD.dll`，核心模块不再保留公共驱动适配层。
- **诊断**：约每 1s 查询一次在线状态和通道错误；不自动重连、重启或复位设备。

### 6.3 时间与聚合

所有主机侧数据源共享 DataHub 的同一个单调时钟基准：

- 外部分批写入直接使用 DataHub 基准
- 带时间戳的插件批次保留源采样间隔，首拍对齐后映射到 DataHub 时间轴；
  时间回退或长间隔后自动重锚
- 串口/网口保留最小时间增量，避免同刻多帧重叠
- CAN-FD 设备微秒时间轴在首次接入时对齐到 DataHub 基准

最终 `ChannelData.times` 单位始终为秒，且同通道单调递增。

通道聚合规则：

- 首批数据立即发布
- 后续新数据到达且距上次发布达到 15ms 时发布
- 发布前按通道合并为多点 `ChannelData.times/values`
- 图表和 API 接收完整采样点，减少跨线程事件和容器分配
- `channelActualChanged` 最多每 47ms 更新一次 UI 实际值

## 7. 数据流

```text
串口 / 网口 / CAN-FD
        │
        ▼
     DHubWorker
        ├─ LTM 解析
        ├─ VOFA+ JustFloat 解析
        ├─ CAN-FD 原始帧与表格
        └─ 15ms 多通道聚合
                │
                ├─ channelDataReady
                │      ├─ ApiManager → HTTP 查询
                │      └─ ChartWorkspace → ChartManager
                │
                ├─ channelActualChanged → ChartDialog / PID UI
                ├─ canfdRowsReceived/Sent → CAN-FD 表格
                └─ canfdRawFramesReceived → UDS 界面
```

Agent 通过通道写入 API 提交的数据走：

```text
HTTP → ApiManager → DataHub → 同一 ChannelData 聚合与分发路径
```

因此 Agent、图表和 API 观察到的是同一种通道数据，不需要重复实现设备协议。

## 8. HTTP API 与 Agent

ApiManager 默认监听：

```text
http://127.0.0.1:8787
```

只读查询：

```text
GET /api/v1/health
GET /api/v1/channels
GET /api/v1/data/latest
GET /api/v1/data?after_seq=10&limit=100&channels=0,1
```

通道数据写入：

```text
POST /api/v1/channels/batch
```

API 使用有界 deque 缓存：

- 缓存满时 O(1) 淘汰最旧批次
- 增量查询使用 batch sequence 二分定位
- 响应使用 `sequence` 表示顺序，`times` 表示 double 秒

API 是监听与缓存消费者，不直接读取 QWidget，也不会自行解析设备协议。
Agent 的完整操作与接口契约见 [LTM-Agent.skills](LTM-Agent.skills)。

回环模式下，`ApiConfig.allowTransportControl` 还会开放受控的串口、CAN-FD、网口和
LTM 命令入口。所有控制请求只转换为 `ApiManager` 信号，再由组合根接到现有
`DataHub` slots；打开结果、在线状态、错误和收发事件继续由 DataHub 原信号返回，因此
主界面与 API 观察到的是同一套状态，不存在第二条设备控制链。

## 9. 图表表现层

`ChartWorkspace` 位于 UI 层，负责：

- 创建唯一 `ChartManager` 和五种图表视图
- 管理 ChartDialog
- 持久化图表功能、通道名和通道可见性
- 接收 DataHub 的批量 ChannelData
- 导出、清空、停止显示

MainWindow 只通过 `IChartWorkspace` 操作图表表现层，不直接接触
ChartManager 或 QCustomPlot。

图表模块采用“一个 Manager + 多个 Controller”的结构：

- `ChartManager` 负责视图集合、数据取数、异步降采样、FFT、导入导出和统一广播。
- `ChartController` 负责单个视图的 QCustomPlot 状态、通道曲线、X/Y 轴模式和测量交互。
- `View_QuadGrid` 仍是一个 Controller 和一个视图，内部使用四个 `QCPAxisRect` 子图。
- X 轴自动跟随和 Y 轴自动缩放按视图独立保存；手动视图只扩大共享取数并集，不改变自动视图的显示范围。
- 右键菜单提供 Y 轴自动缩放和双测量杆；测量期间只暂停当前视图的数据投递，采集与 API 不中断。
- 双击恢复当前视图的 X/Y 自动模式。

高频刷新路径遵循以下约束：

- QCustomPlot 只在 UI 线程访问，跨通道取数、M4/LTTB 降采样和 FFT 在线程池执行。
- 同一批通道先完成全部 `setData()`，再对每个视图统一执行一次 Y 轴自适应。
- `DataStorage::latestTime()` 直接读取环形索引，不复制 `ChannelData`。
- 轴范围或外观变化使用完整重绘，稳定帧只重绘缓冲曲线层。
- 测量暂停视图跳过取数和结果广播，但通道存储、图表历史和其他消费者继续运行。

## 10. UI 职责

MainWindow 负责：

- 主窗口布局、菜单、页面切换和状态展示
- 校验设备参数并调用 DataHub 命令
- 将状态事件转换为按钮、状态栏和提示
- 创建并托管业务 Widget
- 启动、复用和释放插件窗口

MainWindow 不负责协议解析、设备线程、通道缓存和发送事务。

## 11. 插件体系

插件公共契约和宿主位于 `components/plugin`，安装目录：

```text
<LTM_Monitor.exe>/plugins
```

当前插件：

| 插件 | 说明 | 线程 |
| --- | --- | --- |
| 图片显示 | MJPEG 图像接收与显示，不经过 DataHub | 最多一个 |
| J-Link | 连接、型号/IDCODE、HEX 烧录、RTT 日志与波形 | 最多一个 |
| LC-6001 测功机 | 双串口采集、Modbus 控制、通道发布 | 最多一个 |
| 大肥鱼 | 纯图片展示验证插件 | 无线程 |

插件由 PluginHost 扫描和动态加载，重复打开复用同一实例；释放时先停止插件
线程并销毁 Widget，再卸载 DLL。

## 12. 日志与记录

RecordService 位于 services 层，封装 record 模块：

- `LOG_DEBUG / LOG_INFO / LOG_WARN / LOG_ERROR` 统一记录入口
- 文本日志和数据库日志异步落盘
- API 启停、丢批等关键运行事件进入日志
- LogAnalysis 界面支持 `.log` 与数据库日志分析

高频数据路径不逐帧写日志，避免日志反过来阻塞数据管线。

## 13. 构建与测试

统一构建脚本：

```powershell
python script.py -b       # Debug 构建
python script.py -t       # 构建并运行全部测试
python script.py -i       # Release 构建与安装
python script.py -D       # Debug 构建并运行
python script.py -R       # Release 构建并运行
```

CMake/CTest 会注入 Qt DLL、Qt 插件和 MinGW 运行环境。核心测试覆盖：

- 协议拆包、粘包、CRC 与 VOFA+ 帧尾
- DataHub 通道聚合、时间单调性和 CAN-FD 环形缓冲
- API 游标、缓存压力、Agent 数据入口
- 应用插件加载、单实例、导入删除和线程生命周期
- CAN-FD Controller 插件扫描、接口版本、vendor 匹配和独立模块加载

## 14. 版本

产品版本唯一来源：

```text
src/ui_widgets/status_bar/include/status_bar.h
```

当前版本为 `0.5.4`。状态栏、在线更新、安装器和 SDK 元数据必须使用同一版本号。
