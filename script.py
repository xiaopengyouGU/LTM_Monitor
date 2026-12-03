import subprocess
import sys
import os
import shutil
import argparse

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(errors="replace")
if hasattr(sys.stderr, "reconfigure"):
    sys.stderr.reconfigure(errors="replace")

#使用Qt自带的gcc编译器，否则可能出现版本不一致导致的奇怪问题：
#如：Debug模式下，程序不运行，但是Release模式下程序正常运行
# 项目配置
PROJECT_NAME = "LTM_Monitor"                           #可执行文件名
QT_PREFIX_PATH = "D:/Qt/6.5.11/mingw_64"           #Qt文件路径
INSTALL_DIR = os.environ.get("LTM_INSTALL_DIR", "D:/LTM_Project")
QT_BIN_PATH = os.path.join(QT_PREFIX_PATH, "bin")
BUILD_DIR = os.environ.get("LTM_BUILD_DIR", "build")

def run_cmake_configure(build_type="Debug", with_tests=False):
    compile_cmd = [
        "cmake",
        "-G", "MinGW Makefiles",
        "-B", BUILD_DIR,
        "-S", ".",
        f"-DCMAKE_PREFIX_PATH={QT_PREFIX_PATH}",
        f"-DCMAKE_BUILD_TYPE={build_type}",
        f"-DCMAKE_INSTALL_PREFIX={INSTALL_DIR}"
    ]
    print(f">>> 配置 CMake (Build type: {build_type}) ...")
    if with_tests:
        compile_cmd.extend([
            "-DAPP_BUILD_TESTS=ON",
            "-DDATA_HUB_BUILD_TESTS=ON",
            "-DAPI_BUILD_TESTS=ON",
            "-DCHART_BUILD_TESTS=ON",
            "-DCANFD_BUILD_TESTS=ON",
            "-DCHART_DIALOG_BUILD_TESTS=ON",
            "-DIMAGE_DISPLAY_BUILD_TESTS=ON",
            "-DJLINK_BUILD_TESTS=ON",
            "-DFAT_FISH_BUILD_TESTS=ON",
            "-DDYNAMO_BUILD_TESTS=ON",
            "-DFAT_FISH_BUILD_IMPORT_SAMPLE=ON",
            "-DMAIN_WINDOW_BUILD_TESTS=ON",
        ])
    result = subprocess.run(compile_cmd, check=False)
    return result.returncode == 0

def run_cmake_build():
    build_cmd = ["cmake", "--build", BUILD_DIR]
    print(">>> 构建项目 ...")
    result = subprocess.run(build_cmd, check=False)
    return result.returncode == 0

def run_executable(build_type):
    exe_path = os.path.join(BUILD_DIR, "output", build_type, f"{PROJECT_NAME}.exe")
    if not os.path.exists(exe_path):
        print(f"❌ 找不到可执行文件: {exe_path}")
        return False

    env = os.environ.copy()
    env["PATH"] = QT_BIN_PATH + os.pathsep + env.get("PATH", "")
    qt_plugins_path = os.path.join(QT_PREFIX_PATH, "plugins")
    if os.path.exists(qt_plugins_path):
        env["QT_PLUGIN_PATH"] = qt_plugins_path

    print(f">>> 运行 {exe_path} ...")
    subprocess.run([exe_path], env=env)
    return True

def run_install():
    """安装项目"""
    # 清理旧的 include 目录
    include_dir = os.path.join(INSTALL_DIR, "include")
    if os.path.exists(include_dir):
        print(f">>> 清理旧的 include 目录: {include_dir}")
        shutil.rmtree(include_dir, ignore_errors=True)
    
    # 执行 CMake 安装
    install_cmd = ["cmake", "--install", BUILD_DIR]
    print(">>> 安装项目到:", INSTALL_DIR)
    result = subprocess.run(install_cmd, check=False)
    
    if result.returncode != 0:
        return False
    
    # 手动复制所有需要的 Qt DLL（跳过 windeployqt）
    bin_dir = os.path.join(INSTALL_DIR, "bin")
    
    # 需要复制的 DLL 列表（根据你的实际需求）
    required_dlls = [
        "Qt6Core.dll",
        "Qt6Gui.dll",
        "Qt6Widgets.dll",
        "Qt6Network.dll",
        "Qt6HttpServer.dll",
        "Qt6WebSockets.dll",
        "Qt6Svg.dll",
        "Qt6Concurrent.dll",
        "Qt6SerialPort.dll",
        "Qt6Sql.dll",
        "Qt6PrintSupport.dll", 
    ]
    
    print(">>> 手动复制 Qt DLL...")
    for dll in required_dlls:
        src = os.path.join(QT_BIN_PATH, dll)
        if os.path.exists(src):
            shutil.copy2(src, bin_dir)
            print(f"  复制: {dll}")
        else:
            print(f"  跳过（不存在）: {dll}")

    # zlgcan.dll 依赖 MSVC 运行库。
    system32 = os.path.join(os.environ.get("SystemRoot", "C:/Windows"), "System32")
    for dll in ["MSVCP140.dll", "VCRUNTIME140.dll", "VCRUNTIME140_1.dll"]:
        src = os.path.join(system32, dll)
        if os.path.exists(src):
            shutil.copy2(src, bin_dir)
            print(f"  复制 MSVC 运行库: {dll}")
    
    # 复制 Qt 插件到前缀目录，qt.conf 的 Prefix=.. 指向这里。
    qt_plugins = os.path.join(QT_PREFIX_PATH, "plugins")
    install_plugins = os.path.join(INSTALL_DIR, "plugins")
    for kind in [
        "generic", "iconengines", "imageformats", "networkinformation",
        "platforms", "styles", "tls"
    ]:
        src = os.path.join(qt_plugins, kind)
        if not os.path.isdir(src):
            continue
        dst = os.path.join(install_plugins, kind)
        shutil.copytree(src, dst, dirs_exist_ok=True)
        print(f"  复制插件类型: {kind}")
    
    print(f"安装成功！程序位置: {os.path.join(bin_dir, f'{PROJECT_NAME}.exe')}")
    return True

def run_tests():
    """在统一的 Qt 运行环境中执行全部 CTest 用例。"""
    env = os.environ.copy()
    env["PATH"] = QT_BIN_PATH + os.pathsep + env.get("PATH", "")
    env["QT_PLUGIN_PATH"] = os.path.join(QT_PREFIX_PATH, "plugins")
    print(">>> Running tests ...")
    result = subprocess.run(
        ["ctest", "--test-dir", BUILD_DIR, "--output-on-failure"],
        check=False,
        env=env
    )
    return result.returncode == 0


def clean_build():
    if os.path.exists(BUILD_DIR):
        print(f">>> 删除构建目录 {BUILD_DIR} ...")
        shutil.rmtree(BUILD_DIR, ignore_errors=True)
    else:
        print(">>> 构建目录不存在，无需清理。")

def main():
    parser = argparse.ArgumentParser(description="UIM_Project 项目构建与运行脚本")
    group = parser.add_mutually_exclusive_group()   #使用了互斥组，所以最多只能有一个选项
    group.add_argument("-b", "--build-only", action="store_true", help="仅构建 Debug 版本（不运行）")
    group.add_argument("-D", "--debug-run", action="store_true", help="构建并运行 Debug 版本")
    group.add_argument("-R", "--release-run", action="store_true", help="构建并运行 Release 版本")
    group.add_argument("-i", "--install", action="store_true", help="构建并安装项目")
    group.add_argument("-c", "--clean", action="store_true", help="仅清理构建目录")
    group.add_argument("-t", "--test", action="store_true",
                       help="构建并运行全部测试")
    args = parser.parse_args()

    # 无参数：显示帮助, -h时也显示帮助，系统自带的
    if not any(vars(args).values()):
        parser.print_help()
        sys.exit(0)

    if args.clean:
        clean_build()
        return

    # 确定构建类型
# 确定构建类型
    if args.release_run or args.install:
        build_type = "Release"
    else:  # 包括 -b, -D 以及默认（但默认无参数时会提前显示帮助，所以不会走到这里）
        build_type = "Debug"
    run_needed = args.debug_run or args.release_run
    install_needed = args.install
    build_only = args.build_only
    test_needed = args.test

    # 执行配置和构建（除非只是清理）
    if build_only or run_needed or install_needed or test_needed:
        if not run_cmake_configure(build_type, with_tests=test_needed):
            print("❌ CMake 配置失败")
            sys.exit(1)
        if not run_cmake_build():
            print("❌ 构建失败")
            sys.exit(1)

    # 根据选项执行后续操作
    if run_needed:
        run_executable(build_type)
    elif install_needed:
        run_install()
    elif test_needed:
        if not run_tests():
            sys.exit(1)
    elif build_only:
        print("构建完成 (Debug)")
    # 其他情况已被互斥组覆盖

if __name__ == "__main__":
    main()
