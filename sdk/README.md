# LTM-Monitor Plugin SDK

这个目录随 `LTM_SDK` 组件安装，供 Agent 或开发者创建独立插件。

```text
plugin-template\   最小可加载插件
cmake\             LTM::PluginAPI CMake 配置
tools\             一键构建脚本
sdk-info.json      宿主 Qt/API 兼容信息
LTM-Agent.skills   完整开发和联调说明
```

插件必须使用与主程序一致的 Qt 和 MinGW ABI。SDK 不携带完整 Qt 开发环境，也不负责
主程序运行时 DLL；这些由用户的 Qt Kit、安装器运行时组件或 `windeployqt` 处理。
