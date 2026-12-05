# LTM-Monitor – 面向嵌入式与电机控制的开放式监控调试平台

**面向嵌入式设备和电机控制场景的、可由人和 AI 共同扩展的开放式监控、调试与自动化平台。**

基于 **Qt 6** 开发，支持串口 / **网口（Ethernet TCP）** / CAN / CAN-FD / **LTM-over-CANFD** 通讯、
1000Hz 实时动态曲线（波形 / 频谱 / 波形+频谱 / XY / 四宫格）、最大支持 32 通道、在线 PID 调参、
**IAP/UDS 双通道烧录**、CSV 数据导出与**在线更新**。

## 安装包

当前版本 **v0.5.7**（2026-12-05），安装包见 [**安装包下载**](https://gitee.com/xiaopengyouGU/LTM_Monitor/releases/tag/LTM_Monitor_V0.5.7)（Windows 64 位，MIT 开源）。
V0.5.7 修复创芯科技高位置设备时间戳导致的曲线加速，并完善 CANable/CandleLight 的 USB 分片帧重组。
上位机配置、MCU 接入与二次开发可使用 [**Agent Skills**](documents/LTM-Agent.skills)。
源码仓库：[Gitee](https://gitee.com/xiaopengyouGU/LTM_Monitor) / [GitHub](https://github.com/xiaopengyouGU/LTM_Monitor)。

安装目录内自带维护工具 `maintenancetool.exe`：程序启动时会自动检查一次新版本，也可在
**关于… → 检查更新** 手动检查。确认后程序退出、更新器接管，只下载有变化的组件（通常 2MB 左右），
不需要重新下载完整安装包。

## 本版要点（V0.5.7）

- **创芯科技时间戳修复**：CAN-FD 设备微秒时间戳全程按无符号值处理，DataHub 只计算相对时间差；高位设备时间戳不再被误判为无效，也不会回退到 `2.5ms` 串口时基。
- **CANable/CandleLight 分片帧修复**：完整重组 Full-Speed USB 传输拆分的 80B CAN-FD 帧和 24B 经典 CAN 帧，避免将 16B 续片误报为异常帧。
- **回归覆盖**：加入创芯截图原始时间戳和 1kHz 连续帧注入测试，验证相邻时间差保持 `1ms`。

## V0.5.6 要点

- **安装包补齐 CAN-FD Controller**：修正发布脚本，完整打入智嵌物联、创芯科技、PEAK PCAN 与 CANable / CandleLight 插件及厂商 DLL。
- **CANable / CandleLight**：新增 gs_usb Controller，支持 CAN-FD 80B 时间戳帧和 32→64 位时间戳回绕。
- **PEAK PCAN**：新增 PCAN-Basic CAN-FD Controller，沿用现有仲裁段/数据段波特率配置。
- **统一 Controller 能力**：DLC、位时序与单次接收上限收敛到公共层；CANable/PCAN 每次最多接收 64 帧。
- **频谱分析**：FFT 曲线上叠加 H1～H13 柱谱，显示谐波占比、基频和 THD；频率轴按实际谐波自动缩放。
- **Agent 数据入口**：新增多样点时间轴注入 API，可直接向曲线和 API 消费者发布同步数据。
- **工程精简**：移除未进入运行路径的 `DataMap`、`ChartMap` 和 `MapTable`。

## V0.5.3 要点（CAN-FD 取数链路）

- **CAN-FD 取数策略**：普通采集使用 `20ms + CoarseTimer`；升级模式使用 `3ms + PreciseTimer`。
  每轮排空驱动接收缓存，1kHz 遥测仍保留完整的 1ms 样本间隔。
- **时间戳归一化**：智嵌实际返回主机 epoch 毫秒，转换为微秒；创芯返回设备相对微秒，
  由 Controller 基类校准显示用 epoch。
- **在线诊断**：约每 1s 检查一次设备在线状态和通道错误；不自动重连、不自动重启设备、
  不自动复位通道，恢复由用户重新打开设备完成。
- **跨厂商兼容**：`CanfdController` 是插件接口，`vendor` 选择对应 Controller
  插件；周立功与创芯适配分别直接调用自己的厂商运行库。

详情见 [Agent Skills · CAN-FD](documents/LTM-Agent.skills) 一节。

## 软件界面

<div align="center">
    <img src="documents/images/界面1.png" alt="主界面">
    <p><em>主界面 - 串口 / 网口 / CAN-FD 通讯、实时曲线显示、数据记录</em></p>
</div>

<div align="center">
    <img src="documents/images/界面2.png" alt="四宫格视图">
    <p><em>四宫格视图 - 同时显示四路通道，X 轴共用、Y 轴各自缩放</em></p>
</div>

<div align="center">
    <img src="documents/images/界面3.png" alt="CAN-FD 界面">
    <p><em>CAN-FD 界面 - CAN/CAN-FD通讯、数据记录、定时发送</em></p>
</div>

<div align="center">
    <img src="documents/images/界面4.png" alt="UDS 升级界面">
    <p><em>UDS 升级界面 - 支持串口IAP和CAN-FD UDS在线升级 </em></p>
</div>

> 以上截图来自实际运行环境，界面可能因版本更新略有差异。

---

## 核心特性

- **1000Hz / 32 通道**：传输层批量转发，数据线程集中解析，图表使用环形缓冲、M4 实时降采样和
  LTTB 数据分析降采样。
- **多介质统一协议**：串口、网口和 CAN-FD 共用 LTM；CAN-FD 通过 `0x100/0x101` 区分上下行。
  VOFA+ JustFloat 通过串口接入，控制台下发仍发送原始字节。
- **跨厂商 CAN-FD**：Controller 插件支持智嵌物联、创芯科技、PEAK PCAN 和 CANable / CandleLight。
- **CAN-FD 与升级**：支持原始帧抓包、收发过滤、串口 IAP 和 CAN-FD UDS。
- **调试与分析**：在线 PID 调参、动态小数位和 CSV 导出。
- **频谱谐波分析**：FFT 曲线叠加 H1～H13 柱谱，实时显示基频、谐波占比与 THD。
- **高频稳定性**：CAN-FD 积压帧限流并批量更新表格；表格不可见时暂停对应处理。
- **在线更新**：安装包拆为 6 个组件，只下载变化部分，并由 SHA1 校验。
- **AI 数据接口**：API 与图表并列消费同一批 `ChannelData`，默认通过
  `http://127.0.0.1:8787/api/v1/data` 提供游标增量查询和受限通道写入，操作契约见
  [LTM-Agent.skills](documents/LTM-Agent.skills)。
  `/api/v1/channels/samples` 支持一次提交带时间轴的多通道批量样本。
  回环模式还可通过 API 受控操作现有串口、CAN-FD、网口和 LTM 命令，结果与界面共享
  同一套 DataHub 状态和信号。

## 图表交互

- 支持波形、频谱、波形+频谱、XY、四宫格五种视图；所有视图由同一个 `ChartManager` 管理。
- 主界面“模式”下拉框控制当前视图的自动/手动模式；拖拽或缩放后自动切到手动。
- 每个视图独立维护 X 轴跟随和 Y 轴自动缩放，手动视图的时间范围不会影响其他自动视图。
- 双击图表恢复 X/Y 自动模式；右键可单独开关 Y 轴自动缩放或启用测量。
- 测量模式提供两条可拖动竖向测量杆，显示各曲线在两个位置上的 Y 值和 ΔY。
- 测量只冻结当前视图，DataHub、图表历史和 HTTP API 仍持续采集。

## 通讯协议移植

LTM 是面向上位机与嵌入式设备通信的轻量协议：9 种数据类型、单帧不超过 134B、CRC16 校验，
可承载于串口或 CAN-FD。协议使用纯 C 实现且无额外依赖，源码位于 `examples/protocol/`。

`examples/` 还提供 STM32 与 Renesas 移植工程，包含 UART、LTM-over-CANFD、用户回调及联调代码。
移植到其他平台时，可直接参考这些示例和源码注释。

需要由 Agent 一键完成上位机配置和新平台接入时，可直接使用
[LTM-Monitor 联调任务模板](documents/LTM-Agent.skills)。

## 项目架构

详细架构说明（分层 / 线程模型 / 数据流 / 代码约定）：[ARCHITECTURE.md](documents/ARCHITECTURE.md)

当前版本采用单向依赖的模块化单体：

```
application（AppRuntime 组合根）
    ├── services（DataHub / API / Record）
    ├── ui_widgets（MainWindow / ChartWorkspace / Widget）
    ├── components
    └── modules
```

`AppRuntime` 负责装配具体实现；`DataHub` 统一协议解析、通道数据与发送路由，API 和记录服务与其并列。
MainWindow 只依赖 DataHub 公共边界与 `IChartWorkspace`，不持有设备 Manager；
Components 与 Modules 提供可复用底层能力。

## 项目目录结构

```
LTM_Monitor/
├── examples/                  # 协议、BootLoader 与 MCU 移植示例
├── plugins/                   # 图片显示、J-Link、测功机等独立插件
├── sdk/                       # 插件 SDK、CMake 包、模板与构建脚本
├── src/
│   ├── application/           # AppRuntime 与程序入口
│   ├── services/              # DataHub、API、Record
│   ├── ui_widgets/            # 主窗口、图表与业务界面
│   ├── components/            # 协议、UDS、插件接口
│   └── modules/               # 串口、网口、CAN-FD、图表、记录
├── CMakeLists.txt
├── script.py                  # 构建辅助脚本
└── README.md
```

## 构建与测试

```powershell
python script.py -b   # Debug 构建
python script.py -t   # 构建并运行全部测试，自动配置 Qt DLL 环境
python script.py -i   # Release 构建与安装
```

## 许可证

本仓库分层授权，按目录区分：

| 路径 | 许可证 | 说明 |
| --- | --- | --- |
| `src/`、`CMakeLists.txt`、`script.py`、`documents/`、`plugins/` | **MIT** | 上位机与插件本体，全文见根目录 [`LICENSE`](LICENSE) |
| `examples/` | **MIT** | 协议本体与全部下位机侧示例（`protocol/`、`STM32/`、`Renesas/`、`BootLoader/`），全文见 [`examples/LICENSE`](examples/LICENSE) |
| 安装包工程（本仓库 `installer_project` 分支） | **MIT** | 安装器配置、组件定义与发布脚本；安装向导中的 `license.txt` 应与根目录 MIT 许可证一致 |
| `src/**/third_party/` | 各自许可 | QCustomPlot（GPLv3）、spdlog（MIT）、ZLG zcan 厂商 SDK（随厂商授权） |
