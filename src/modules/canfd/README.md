# CAN-FD 模块

CAN-FD 是独立 Qt Core 模块，对外入口为 `CanfdManager`。宿主只需提供 Controller
插件目录，不需要依赖 LTM-Monitor、DataHub 或应用插件体系。

## 结构

```text
include/
  canfd.h
  canfd_manager.h
  canfd_controller.h
src/
  canfd_manager.cpp
  canfd_worker.cpp
plugins/
  zqwl/
    zqwl_controller.cpp
    lib/
      zlgcan.h
      config.h
      zlgcan.dll
  cxkj/
    cxkj_controller.cpp
    lib/
      ControlCANFD.h
      config.h
      ControlCANFD.dll
```

`vendor` 是 Controller 插件标识。Manager 扫描插件后按 `CanfdConfig::vendor`
选择实现；`CanfdWorker` 是唯一工作线程和状态源。

## 独立接入

```cpp
CanfdManager manager;
manager.setPluginDirectory("D:/MyApp/canfd/plugins");
manager.start();

CanfdConfig config;
config.vendor = manager.controllers().first().vendor;
config.channels = 2;
manager.open(config);
```

LTM-Monitor 的默认目录是：

```text
<LTM_Monitor.exe>/canfd/plugins
```

该目录与顶层应用插件目录 `<LTM_Monitor.exe>/plugins` 完全独立。

## Controller 契约

Controller 插件实现 `CanfdController`。方法全部在工作线程同步调用：

- `QString open(const CanfdConfig &config)`
- `QString close()`
- `QString transmit(const CanfdFrame &frame)`
- `QString receive(int channel, QList<CanfdFrame> &frames)`

返回空字符串表示成功，非空字符串表示错误。Controller 不发送状态信号；打开、关闭、
错误、在线状态和数据信号统一由 `CanfdWorker` 产生。

`CanfdController` 基类统一封装插件加载、接口版本、vendor 和插件包目录；厂商实现
只负责自己的设备打开、关闭和收发逻辑，不重复实现插件生命周期。

## 新增 Controller

1. 在 `plugins/` 下建立独立目录。
2. 实现 `CanfdController` 并声明唯一的 `vendor`。
3. 使用 `Q_PLUGIN_METADATA(IID CanfdController_iid FILE "...json")`。
4. 将厂商头文件和运行时 DLL 放在插件自己的 `lib/` 目录。
5. 编译为由 `CanfdManager` 扫描的独立 DLL。

新增实现不需要修改 `CanfdManager`、`CanfdWorker` 或 DataHub。
