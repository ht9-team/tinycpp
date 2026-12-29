# TinyCPP

TinyCPP 是一个参考 TCC 设计的 C++ 编译器项目。当前原型从单个 `int main() { return 42; }` 形式的源文件生成 Linux x86-64 ELF64 可重定位目标文件。支持空白、行注释、块注释和可带负号的十进制整数，绝对值上限 2147483647，不支持多位前导零。尚不支持通用 C++、链接或自举。

## 使用 Linux CLI

从 [Actions](https://github.com/ht9-team/tinycpp/actions/workflows/ci.yml) 对应成功运行下载 `tinycpp-linux-x86_64`。压缩包的 `plain` 和 `passes` 分别包含普通版和带可选统计的版本。解压到独立使用目录后执行以下示例。

```sh
chmod +x plain/tcpp passes/tcpp
./plain/tcpp --version
printf 'int main() { return 42; }\n' > main.cpp
./plain/tcpp -c main.cpp
cc a.o -o hello
./hello
echo "$?"
./passes/tcpp -c main.cpp -o stats.o -d -color -fpass=stats
```

- `-c` 编译一个文件，`-o` 指定目标文件，默认 `a.o`。首次运行示例预期退出码为 42。链接程序需要单独的宿主工具链。
- `-h` 或 `--help` 查看参数，`--version` 和兼容拼写 `--verison` 输出相同版本。
- `-d` 开启详细日志，`-color` 独立控制颜色。两者默认关闭。日志写入标准错误，重定向、设置 `NO_COLOR` 或终端不支持时使用纯文本。
- `-fpass=stats` 在扩展版中输出函数数量和代码字节数，默认关闭。普通版明确拒绝此选项。
- 编译成功返回 0，源文件或输出失败返回 1，参数错误返回 2。

## 开发

本地仓库仅用于编辑和版本管理。构建、运行、内存检查和交叉编译统一由 GitHub Actions 执行。Windows x64 和 Android arm64 交付物为宿主静态内核库，当前输出目标与 Linux 版一致。图形应用尚在规划中。

## 嵌入和设计

各平台制品包含 `libtcpp.h` 和 `libtcpp.a`。使用 `tcpp_compile_buffer` 从内存编译，调用方负责输入与输出缓冲区。详见 [C 调用示例](tests/embed.c) 和 [架构与接口](docs/architecture.md)。自举、WebDAV、配置导入导出和 GUI 仍在规划中。

详见 [功能进度](features.md) 和 [CI 工作流](.github/workflows/ci.yml)。
