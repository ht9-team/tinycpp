# 应用依赖评审

2026-12-29，Codex 核对上游源码仓库、公告和分发条件。编译内核、独立运行时、设置解析、存储与条件同步算法均自研。网络依赖只链接到 Linux 的 tcpp-config。没有为项目源码指定许可证。

| 上游 | 核对与选择 | 构建边界 |
|---|---|---|
| [curl](https://github.com/curl/curl) | GitHub 43,916 星，查询当日活跃。采用 [8.24.0](https://github.com/curl/curl/releases/tag/curl-8_24_0)，核对 [curl 许可](https://curl.se/docs/copyright.html) 与[该版本公告](https://curl.se/docs/vuln-8.24.0.html)。检索时上游该版本表列为 0 项，后续发布仍须复核 | tests/config/build-linux.sh 校验上游发布的 SHA-256，从源代码静态构建。关闭压缩、IDN、PSL、HTTP/2、HTTP/3、SSH 等可选依赖。应用只允许 HTTPS，关闭跳转，不启用 Cookie。制品附原始 COPYING |
| [OpenSSL](https://github.com/openssl/openssl) | GitHub 31,814 星，查询当日活跃。Apache-2.0。核对 [3.0 系列公告](https://openssl-library.org/news/vulnerabilities-3.0/) 和 [Ubuntu 修复跟踪](https://ubuntu.com/security/notices?package=openssl) | 采用 Ubuntu 24.04 安全仓库维护的 libssl-dev 3.0 系列，CI 每次更新并记录包修订号。静态链接 ssl、crypto 与系统 C/C++ 运行时，证书信任来自系统 CA 文件或指定测试 CA。附发行包版权说明与 Apache 许可文本 |

Apache httpd 和 openssl 命令仅在 Actions 中搭建本机临时测试服务。条件请求依据 [RFC 9110 第 13 节](https://www.rfc-editor.org/rfc/rfc9110.html#section-13) 和 [RFC 4918](https://www.rfc-editor.org/rfc/rfc4918.html)。第三方公告会变动，更新版本时应重新核对版本、校验值、依赖和公告。

Windows 应用只调用系统提供的 Win32、GDI、文件选择器和 WinHTTP，不随程序分发系统 DLL。编译工具采用公开源码的 [MinGW-w64](https://www.mingw-w64.org/) 与 GCC，工作流检查导入表以排除额外的编译器运行库 DLL。

Android 界面只使用系统 SDK 控件、系统文件选择器和 HTTPS API。NDK 以静态方式链接 [LLVM libc++](https://libcxx.llvm.org/)，采用 SDK 自带工具完成封装，不引入第三方 Gradle 插件或应用框架。测试签名只用于 Actions 测试 APK。

## 仅供测试的外部源码

- [Writing a C Compiler Test Suite](https://github.com/nlsandler/writing-a-c-compiler-tests/tree/ae12014d2dec14488f3f80d14df4b6d8e4634d7d) 采用 MIT 许可。Actions 按提交检出，读取前九章用例和 Linux x86-64 栈对齐检查。保留上游仓库许可文件。
- [GCC 14.2 testsuite](https://github.com/gcc-mirror/gcc/tree/04696df09633baf97cdbbdd6e9929b9d472161d3/gcc/testsuite/g++.dg) 属 GCC 源码树，许可见上游 COPYING3 及各文件声明。[基础对照](../tests/external/run.py) 选取六个运行样例。[专项脚本](../tests/external/cpp17.py) 另取 767 份源码进行语法调查，其中 355 份还会用四个编译器分别尝试构建和执行，参考编译器的拒绝与断言失败单列。CI 按固定提交下载并保留原文，需要入口或额外定义时使用独立驱动。cpp0x/constexpr-array17.C 覆盖未命名模板模板参数、成员别名和继承查找。原例的嵌套类构造函数只有声明，纳入语法门槛，运行时替换由自研 template-members.cpp 等样例覆盖。inherit/protected1.C 的驱动比较两个值初始化的对象，避开上游 check 中未初始化的指针读取。实际字段访问由自研 template-friends.cpp 验证。constexpr-virtual3.C 的驱动通过两种基类声明顺序下的动态转换检查常量对象的最终类型。constexpr-lambda27.C 的驱动检查表中存在与缺失的字符、编译期副本和运行期基类调用。[转换函数驱动](../tests/external/using-conversions.cpp) 为 using-variadic3.C 单独提供类外定义及运行入口。fold10.C 使用单独的入口调用原始 bar 和空序列特化。fold-lambda4.C 运行原入口。fold-mangle.C 缺少函数定义，保留语法检查，不验证 GCC 汇编符号。四种折叠方向由自研运行样例检查。nullptr23.C 运行原始入口。nullptr30.C 的驱动检查异构列表的字符串、浮点值、嵌套整数和空值。nontype-auto7.C 的驱动调用原始 foo 和第二个变量模板实例。nullptr40.C 和 nullptr41.C 用独立驱动定义 A::bar 并构造 A。noexcept-type24.C 保留全局对象初始化，另加入口调用零形参重载。nullptr44.C 的驱动调用显式实例和默认形参。constexpr-array-ptr8.C 仅检查语法，原例的字符扫描越过字符串终止符，运行时转发另用自研样例覆盖。variadic9.C 的驱动检查四个数组长度。decomp28.C 保留原入口，[驱动](../tests/external/tuple-driver.cpp) 补充 get 定义并在启动时检查 baz 中两次调用。decomp41.C 另检查两版 TinyCPP 的 GLOBAL 和 WEAK 符号。它和 nullptr01.C、nullptr02.C、nullptr05.C、nullptr29.C 均通过独立驱动补充运行入口。covariant9.C 与 typeid-complete1.C 使用原始入口。virtual4.C 缺少函数定义，thunk10.C 未释放分配的对象，两份仅做语法检查。另用 [栈对象](../tests/cxx17/qualified-types.cpp) 验证次基类虚调用。class-deduction3.C、class-deduction4.C 和 class-deduction12.C 的构造函数只有声明，原文件仅做语法检查，仓库另有完整构造函数的运行用例。init-statement6.C 使用仓库自研的 map、string、algorithm 和 stdio 接口，仅核对语法，执行测试使用已初始化指针的自研样例。忽略 DejaGNU 指令，不执行其中的额外命令，也不检查 GCC 专属警告与优化选项。

固定 GCC 样本中的 cpp1z/nontype-auto9.C 加入语法必过清单。该文件仅声明含有依赖初始化器的偏特化，另用自研样例检查实例化、递归求值和实际链接。

固定 GCC 样本中的 cpp0x/lambda/lambda-conv10.C 和 lambda-conv12.C 纳入语法必过清单。两份源码都省略了非 void 函数的返回值，执行测试使用独立编写的回调字段和闭包组合样例。

2027-01-01 核对 [AtCoder Library v1.6](https://github.com/atcoder/ac-library/tree/864245a00b00dd008d1abfdc239618fdb7d139da) 的源码、许可及 GitHub 公开安全公告。项目约 2,400 星，未归档，最近一次推送为 2025-05-01，查询时未见公开的仓库安全公告。采用 CC0-1.0。这里将 [并查集](https://github.com/atcoder/ac-library/blob/864245a00b00dd008d1abfdc239618fdb7d139da/atcoder/dsu.hpp) 和官方示例用作编译输入，未将该库作为 TinyCPP 依赖。[验证脚本](../tests/external/dsu.sh) 仅下载头文件、转发头及 dsu_practice.cpp，依赖 algorithm、cassert、vector 和 cstdio。源码保留在 CI 临时目录，不打入 SDK。

0.286.0 按相同提交核对 [scc.hpp](https://github.com/atcoder/ac-library/blob/864245a00b00dd008d1abfdc239618fdb7d139da/atcoder/scc.hpp)、[twosat.hpp](https://github.com/atcoder/ac-library/blob/864245a00b00dd008d1abfdc239618fdb7d139da/atcoder/twosat.hpp)、internal_scc.hpp、internal_csr.hpp 及两个官方练习程序。[测试](../tests/external/scc.sh) 只下载以上源码和对应转发头。直接及传递包含 algorithm、cassert、utility、vector、cstdio 和 iostream，不引入新的第三方依赖。与并查集相同，上游文件只用作 Actions 临时输入。

0.287.0 复核同一提交的 [maxflow.hpp](https://github.com/atcoder/ac-library/blob/864245a00b00dd008d1abfdc239618fdb7d139da/atcoder/maxflow.hpp)、internal_queue.hpp、对应转发头和 maxflow_practice.cpp。直接包含 algorithm、cassert、limits、queue、vector 和 iostream，广度优先搜索使用上游内部队列。沿用同一许可和测试隔离方式，未新增链接依赖。

0.288.0 复核同一固定提交的 [string.hpp](https://github.com/atcoder/ac-library/blob/864245a00b00dd008d1abfdc239618fdb7d139da/atcoder/string.hpp)、转发头、sa_practice.cpp 和 sa_usage.cpp。它们包含 algorithm、cassert、numeric、string、vector、iostream。两个原版程序与自研的后缀检查仅在 CI 临时目录编译，不将 ACL 链入编译器或随开发包分发。

GCC 的 cpp0x/initlist-eh1.C 使用原始入口验证含转换构造的临时列表在调用抛出后完全析构。保留 noipa 函数属性。TinyCPP 始终生成独立调用，无跨函数优化或函数合并。

不执行上游安装脚本。原始程序与其目标文件留在 Actions 临时目录，不进入 TinyCPP 可执行文件、静态库或发布包。报告只包含路径、结果及简短诊断。
