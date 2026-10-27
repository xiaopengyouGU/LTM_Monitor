# LTM Monitor 插件

插件项目放在本目录。每个插件编译为独立 DLL，运行时放入：

```text
<LTM_Monitor.exe 所在目录>/plugins/
```

主程序启动时扫描该目录，并通过 `ltm_plugin_interface.h` 加载插件。
新增插件不需要修改 `MainWindow`。

插件必须实现：

- `apiVersion()`：当前为 `LTM_PLUGIN_API_VERSION`
- `pluginId()`：进程内唯一 ID
- `displayName()`：顶部“插件”菜单显示名称
- `createWidget()`：重复调用返回同一个 `QWidget`
- `releasePlugin()`：关闭窗口并释放该插件创建的线程和资源

插件目录约定：

```text
plugins/
  image_display/
    CMakeLists.txt
    camera/
    include/
    src/
    tests/
    widget/
```

当前参考插件为 `image_display`，菜单名称“图片显示”。
