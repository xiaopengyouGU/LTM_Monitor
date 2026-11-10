# LTM-Monitor 插件模板

先修改 `include/plugin.json`、`pluginId()` 和 `displayName()`，把插件 ID 与菜单名称换成项目自己的值。

构建示例：

```powershell
..\tools\build_plugin.ps1 -QtDir D:\Qt\6.5.11\mingw_64
```

构建成功后会输出：

```text
build\plugins\ltm_demo_plugin.dll
```

在主程序“插件 -> 导入”中选择该 DLL 即可加载。插件最多创建一个工作线程，并在
`releasePlugin()` 中停止线程、释放窗口和外部设备。
