# Features

## 项目目标

TinyCPP（命令名 `tcpp`）是一个参考 TCC 风格的小型自举 C++ 编译器。首个目标平台为 Linux x86-64。首个语言基线由编译器自身和回归用例实际使用的 C++ 子集定义。以 C++17 为语言基线，近期优先让常见 C++ 项目能够按原有写法构建并正确运行。精简标准库和外部依赖按项目需求补齐，完整标准兼容仍是长期方向。

优先级依次为正确生成可运行程序、编译自身、稳定复现自举结果、逐步移除外部构建依赖。可选代码生成模块和虚拟机均不作为自举前提。

## 状态规则

- `planned` 已规划，尚未开发。下文命令、文件名、接口均为设计目标。
- `in progress` 已开始开发，尚未通过验收。
- `implemented` 已通过对应验收，需记录实际实现和测试入口。
- `deferred` 暂缓，保留原因和重新评估条件。
- `dropped` 已放弃，保留决策原因。

## 当前能力

| 想做什么 | 已验证的范围 | 仍有限制的地方 |
|---|---|---|
| 在 Linux 上从源码编出编译器 | [三代自举](README.md#三代自举)会逐字节比较后两代。独立版在隔离环境中使用自带的链接器与运行时重建 | 目标格式仅 Linux x86-64 ELF |
| 编译多文件小项目 | [CMake 示例](examples/dispatch) 分开编译库与客户端，支持静态链接、异常、虚调用及运行 | 异常传播限单线程，不能跨越 G++ 或 Clang++ 生成的栈帧 |
| 移植 C++17 源码 | 已覆盖[模板推导](tests/cxx17/template-deduction.cpp)、[泛型 Lambda](tests/cxx17/visitor-generic.cpp)、[局部静态类数组及退出析构](tests/cxx17/static-array.cpp)等常见用法 | 复杂模板替换与重载选择仍有缺口，暂不支持 `long double` 和 `thread_local` |
| 使用标准库 | [自带头文件](libcxx/include)提供[精简控制台流](libcxx/include/iostream)、[独占指针](libcxx/include/memory)、`vector`、`string`、`map`、`tuple`、算法和类型特征等子集 | 缺少共享所有权、`<thread>` 和 `<filesystem>` 等能力 |
| 在 Windows 与 Android 上使用 | [应用](apps)可编译单份源码，支持 16 套配色、配置导入导出和 WebDAV 同步 | 暂不读外部头文件，不能生成本机 PE 或 ARM64 程序。macOS 仅预留接口 |

各项规模差异很大。下方状态只描述对应的验收范围。[外部测试](README.md#外部测试)分别统计语法接受、诊断和运行结果，未覆盖的语言规则不会进入分母。

M0 已通过 [GitHub Actions](https://github.com/ht9-team/tinycpp/actions/runs/52462321646)。[M1 首轮 CI](https://github.com/ht9-team/tinycpp/actions/runs/52464464562) 已验证整数表达式、局部与全局变量、控制流、递归、跨文件函数调用和 ELF64 重定位。Windows x64、Android arm64 静态内核已交叉编译并链接 C 调用程序。已验证完整编译器的三代重建和隔离环境独立自举。[M4 与多端验收](https://github.com/ht9-team/tinycpp/actions/runs/52479352951) 已覆盖精简库、Windows 原生控件与 Android 模拟器。

[架构设计](docs/architecture.md) 描述数据所有权、扩展接口、配置同步和平台边界。所有构建和测试只在 GitHub Actions 运行。

## 功能规划

### F01 原生编译最小闭环 · implemented

- **结果**　用 `tcpp -c main.cpp -o main.o` 编译 `int main() { return 42; }`，用宿主 `cc main.o -o main` 链接，运行后退出码为 42。
- **实现**　用受限 C++ 编写 `tcpp.cpp`、`tcpp.h`、`tcpplex.cpp`、`tcppparse.cpp`、`x86_64-gen.cpp` 和 `tcppelf.cpp`。手写词法和递归下降解析，直接输出 ELF64 可重定位目标文件，首版借用宿主启动代码和链接器。
- **验收**　`Makefile` 和 `tests/smoke/check.sh` 由 Actions 调用。检查 ELF 类型、架构、全局符号 `main` 和退出码。更换返回值仍然正确，非法输入报告文件、行、列并以非零状态退出。

### F02 前端、预处理和调用约定 · implemented

- **验证**　[类型与 ABI 检查](https://github.com/ht9-team/tinycpp/actions/runs/52465814118) 通过，覆盖整数与指针、参数跨栈传递、结构体布局和双向混合链接。后续加入整数类聚合参数、引用与可变参数。[平凡结构体的寄存器与隐藏指针返回](https://github.com/ht9-team/tinycpp/actions/runs/52511410292) 已覆盖三种编译器的九种组合。引用成员、局部聚合和结构化绑定别名见 tests/cxx17/reference-fields.cpp 与 GCC decomp19.C。GCC decomp52.C 暴露的局部类型名冲突已加入双向声明回归。类模板前置声明、同类型偏特化及整数形参见 tests/cxx17/class-patterns.cpp。GCC constexpr-if15.C 检查未实例化模板条件中的重载名。[整型 constexpr 变量模板与依赖整数形参](https://github.com/ht9-team/tinycpp/actions/runs/52514926468) 通过。[常量对象、临时聚合与 constexpr 成员求值](https://github.com/ht9-team/tinycpp/actions/runs/52515607899) 通过。[bool 和 int 转换函数](https://github.com/ht9-team/tinycpp/actions/runs/52516317169) 后，增加右值引用、引用折叠和显式移动构造，验收见 tests/cxx17/rvalue-main.cpp。
- **结果**　可编译包含头文件、结构体、指针、数组、控制流、递归和外部函数调用的多文件程序，支持 `-E`、`-c`。
- **实现**　预处理、类型、符号和生成分别由 tcpppp.cpp、tcpptype.cpp、tcppparse.cpp 和 x86_64-gen.cpp 负责。按 System V AMD64 ABI 处理整数和指针传参、栈对齐、返回值与寄存器保存。浮点与混合调用进度见 F13。
- **验收**　在 `tests/abi/` 中双向混合链接宿主编译器和 TinyCPP 生成的目标文件。覆盖超过六个整数参数、跨文件全局变量、外部重定位和错误诊断。优先维护小型自带头文件，避免早期依赖复杂系统头文件。

### F03 自举所需的 C++ 子集 · implemented

- **结果**　编译器自身的各源文件均可由 TinyCPP 编译。每引入一种自身使用的新语法，先提交独立的正例和反例。
- **实现**　支持引用参数、基础命名空间、类、成员函数、构造与析构、下标运算符、`extern "C"`。在 `tcppparse.cpp` 和 `tcppmangle.cpp` 中实现 Itanium C++ ABI 子集。类内函数体允许延迟到类定义结束后解析。
- **风险与验收**　重点检查同名符号、对象布局、提前返回时的析构和跨文件调用。编译器自身先不用 STL、模板、异常和 RTTI。若缺少某项语义，明确报错，避免静默生成错误代码。

### F04 自举与可复现构建 · implemented

- **结果**　提供 `make bootstrap` 和 `make bootstrap-check`。宿主辅助版与独立版分开验收。
- **实现**　宿主 C++ 编译器构建 stage0，stage0 编译同一份源码得到 stage1，依次生成 stage2 和 stage3。每代重编全部 11 个项目源文件。
- **验收**　固定源码、编译选项、输入顺序、路径处理和工具版本，关闭可选模块。stage2 与 stage3 逐字节比较，分别运行同一套测试。失败时保留产物和首个差异所在的 ELF 节。二进制一致性与程序正确性分开检查。

### F05 静态链接器和最小运行时 · implemented

- **结果**　独立版已脱离宿主链接器、libc、启动对象和编译器辅助库。
- **实现**　`tcpplink.cpp`、`tcppelf.cpp` 先支持 ELF64 静态链接、符号解析和所需重定位。`lib/linux-start.h` 提供进程入口及系统调用，`libc/linux.cpp` 提供内存、字符串、文件和格式化函数。
- **验收**　验证启动参数、退出状态、BSS 清零、构造与析构。检查最终可执行文件无动态解释器和共享库依赖。在无宿主编译器、汇编器、链接器与开发库的环境中重建并运行下一代编译器。启动代码也要能随源码重建。

### F06 实用 C++ 和精简标准库 · implemented

- **结果**　能编译并运行使用 `std::vector<std::string>` 的小程序。[通过 M4 验收](https://github.com/ht9-team/tinycpp/actions/runs/52479352951/job/162349802093)，范围见 README。
- **实现**　include 提供基础类型和可变参数头，libcxx/include 提供六个 C 包装头、new、type_traits 的基础 value 和 _v 查询、utility 的 pair、make_pair 和 swap、array、vector、string、map、iostream、functional、algorithm 和 numeric 子集。vector 只构造已插入的元素，array、vector 和 string 支持指针区间。
- **风险与验收**　容器测试覆盖扩容、拷贝、移动、析构次数和分配失败。[控制台流和有序映射](https://github.com/ht9-team/tinycpp/actions/runs/53090943638/job/164402088556) 由宿主编译器关闭系统 C++ 头文件后测试，使用 ASan、LSan 和 UBSan 核对多次扩容及析构。完整 iostream 和系统 libstdc++ 兼容暂缓。

### F07 可选代码生成扩展 · implemented

- **结果**　普通构建不加载扩展。显式启用后，同一个模块可以提供跨平台处理和目标平台处理，两层可分别测试。提供统计和显式索引的函数布局测试。
- **实现**　由 `TCPPState` 持有当前编译实例的选项。扩展接口放在 `tcpppass.h`，可选模块放在 `passes/`。采用编译期选配、运行时显式启用，先不引入动态库加载器、插件 ABI 或 LLVM 依赖。
- **进展**　`passes/stats.cpp` 已验证扩展未编入、编入未开启和开启统计时目标文件逐字节一致。布局实验通过 [tests/passes/check.sh 的远端验证](https://github.com/ht9-team/tinycpp/actions/runs/52480469036/job/162353510938)。接口和验收矩阵见下文。

### F08 固定字节码虚拟机 · deferred

- **用途**　作为可选执行后端，帮助验证表达式和控制流语义。只在原生后端和自举稳定后评估。
- **最小实验**　`vm/` 使用固定且有版本号的字节码，先覆盖整数、局部变量、分支和函数调用。以 `tcpp -run-vm test.cpp` 运行同一源码，与原生执行比较输出、退出码、耗时和产物体积。
- **边界**　每次构建重新生成指令集与解释器会扩大兼容性、调试、性能和测试成本，暂不纳入交付。固定字节码实验也不承诺抗反编译效果。

### F09 嵌入和子进程运行 · implemented

- **结果**　已提供 Linux 子进程 `-run`、`libtcpp.h` 和 `tcpp_compile_buffer`，通过 `tests/embed.c` 检查输出容量、诊断和目标字节。Windows 和 Android 是宿主库构建，目标仍为 x86-64 ELF。符号绑定、内存执行、ARM64 代码生成和 PE 输出暂缓。
- **后续 · deferred**　进程内执行与新目标平台待单独规划。现有 -run 只运行受信任代码，没有沙箱。

### F10 多端应用与配置 · implemented

- **结果**　Linux 采用现有 CLI。Windows 使用原生 Win32 C++ 界面，Android 使用系统 Activity 与 NDK，macOS 暂仅预留接口。GUI 顶部显示版本并提供 16 套可切换配色。
- **实现**　同仓库的 `apps/` 使用公共 C 接口。`shared/config/` 支持版本化导入导出，`shared/sync/` 负责可选 WebDAV 同步。配置不包含凭据和源码。
- **验收**　[七项 CI](https://github.com/ht9-team/tinycpp/actions/runs/52479352951) 覆盖导入、导出、回滚、主题切换、Apache WebDAV 条件写入、冲突和中断恢复。

### F11 静态构建与内存检查 · implemented

- **结果**　[工作流](.github/workflows/ci.yml) 交付纯静态 Linux CLI 和三个宿主平台的静态内核包。支持 `--version`、`--verison`、`-h`、`-d` 和 `-color`。
- **实现**　普通版和扩展版独立构建。Linux 发布型 CLI 超过 20 MiB 时才使用 UPX，随后执行校验和回归。检测构建独立启用 ASan、LeakSanitizer、UBSan。
- **验收与限制**　检查静态链接、真实目标文件执行和同进程 30 万次编译。另有 [110 类各 1,000 轮失败恢复测试](https://github.com/ht9-team/tinycpp/actions/runs/53090943638/job/164402088556)，包含未定义的静态函数模板、静态析构登记、静态类数组、默认化构造异常说明、数组部分构造清理、析构异常说明、虚析构覆盖、析构函数处理器、过对齐变参、带大小释放、回调前缀、函数签名前缀、源码位置、无效行控制、尾置返回类型、全局类纯右值、decltype 基类与成员指针、菱形继承中的普通构造与构造模板、直接继承构造与构造模板、引入成员函数模板的调用与取址、泛型访问者与回调目标、导入重载调用与取址、多值前缀、值包偏特化、显式值形参函数、回调字段初始化、回调重载、单项偏特化、偏特化歧义、双包长度错误、依赖形参替换失败、无效模板表达式、捕获包长度冲突、空包折叠失败、双包折叠及重复推导冲突。CI 另检查 ELF 重定位和关闭系统 C++ 头文件时的 utility、string 与 map。当前产物未触发压缩分支。Windows 原生测试和 Android 模拟器测试独立运行，有限轮次不能证明无限期运行无泄漏。

### F12 外部测试集与差分验证 · implemented

- **范围**　引入 Writing a C Compiler 前九章与 GCC 14.2 的六个 C++ 回归用例。记录正例、反例、参考编译器差异和不支持的输入。
- **验收**　tests/external/run.py 对照 GCC、Clang，比较普通版与独立版对象，运行并核对结果。上游源码仅供 CI 测试。[第一轮修复后的 Linux 验收](https://github.com/ht9-team/tinycpp/actions/runs/52485617863/job/162370727894) 对照通过 270 个正例与 186 个反例。后续增加 6 个 C++ 专属反例、64 个模板组合及布局版复验。
- **专项验证**　[固定版本 GCC 调查](tests/external/cpp17.py) 按文件检查 852 份源码，其中 413 份要求运行验证。两代 TinyCPP 必须分别通过全部运行样例，参考编译器的分歧单列。

### F13 自研 C++17 语法与构建 · in progress

- **字符串区间与后缀数组（0.288.0，已验证子集）**　[字符串操作](tests/libcxx/string-operations.cpp) 增加子串、查找、比较、调整长度和拼接，[独立后缀回归](tests/external/sa-groups.cpp) 只验证 ACL 的字符串重载。异常消息限窄字符，引用计数限单线程。

- **队列和数值边界（0.287.0，已验证子集）**　[队列及堆算法](tests/libcxx/queues.cpp) 与[数值范围](tests/libcxx/numeric-limits.cpp) 按常用接口实现。双端队列以单元素分配换取简单的稳定引用，完整迭代器和分配器暂缓。

- **列表实参与图算法（0.286.0，已验证子集）**　[嵌套花括号和引用重载](tests/libcxx/braced-overloads.cpp) 涵盖聚合、构造函数、标量返回及临时生命周期。[原版图算法](tests/external/scc.sh) 覆盖强连通分量和 2-SAT。不同类目标间的完整列表重载排序待补。

- **原版外部项目与输入（0.285.0，已验证子集）**　[并查集用例](tests/external/dsu.sh) 直接使用 AtCoder Library v1.6 的原始头和示例。验证 remove_if、remove、vector 的两种 erase、按值返回嵌套容器和完整运行时的整数及字符输入。此项仅覆盖并查集。
- **列表与排序（0.284.0，已验证子集）**　[投票排名](examples/ranking) 使用字符串字面量直接初始化 vector，按数量填充值，用 resize 调整索引个数，用捕获两个引用的 lambda 排序。支持非平凡元素局部列表和完整表达式末尾的临时数组析构。
- **任务队列与资源所有权（0.283.0，已验证子集）**　[队列示例](examples/queue) 跨静态库移动不可复制的任务。[精简 memory](libcxx/include/memory) 提供单对象和未知长度数组的 unique_ptr 与 make_unique。vector 支持原地构造、移动、按需析构及扩容异常回退。语言层补充未知长度数组偏特化、标量和同类构造的参数包展开及复制和移动查询。见[四组运行和拒绝测试](tests/libcxx/ownership.sh)、[偏特化和返回类对象的变参函数](tests/cxx17/class-patterns.cpp)与[指定缓冲区分配失败](tests/libcxx/vector-allocation.cpp)。[普通版与独立版](https://github.com/ht9-team/tinycpp/actions/runs/53096343301/job/164419078636) 均通过两套 CMake 生成器。自定义删除器及共享控制块暂缓。
- **常见项目构建与文本流（0.282.0，已验证子集）**　[词频工具](examples/wordcount) 用现有 CMake 工程和标准 C++ 源码验证多文件、静态归档、控制台输入输出和有序映射。[流用例](tests/libcxx/streams.cpp) 验证整数、词与行的读取、边界溢出、恢复与二进制输出。字符串按需扩容，旧版布局需要重编。内置链接器按引用补入 read、memcpy、memcmp、strlen。[普通版和打包独立版](https://github.com/ht9-team/tinycpp/actions/runs/53090943638/job/164402088562) 均通过 Ninja 与 Unix Makefiles，输出与 G++、Clang++ 一致。复杂格式、区域设置和完整标准库暂缓。
- **局部静态析构与类数组（0.281.0，已验证子集）**　登记完成构造的局部对象，在 ELF 终止表中与全局对象按序清理。[跨文件回归](tests/link/check.sh) 对照两套链接器、静态库、宿主提前退出、16 线程共享和独立登记。[数组用例](tests/cxx17/static-array.cpp) 检查异常重试、析构中的首次初始化、最终地址和常量读取。[静态库示例](examples/dispatch) 验证校准报告只输出一次。新增六份 GCC 14.2 源码。[首轮对照](https://github.com/ht9-team/tinycpp/actions/runs/53085967060) 发现命名空间作用域的 static 函数模板解析失败，已补充[链接属性与地址对照](tests/link/static-template-main.cpp)和未定义内部实例的失败恢复。[内存检测](https://github.com/ht9-team/tinycpp/actions/runs/53089070317/job/164396150335) 已通过新增的三组千轮错误恢复和受限栈测试。[两代编译器](https://github.com/ht9-team/tinycpp/actions/runs/53089070317/job/164396150632) 已通过全部新增原例和打包回归。混合宿主退出接口、静态引用成员和 thread_local 仍有限制。
- **默认化构造、赋值和部分构造清理（0.280.0，已验证子集）**　[构造和赋值](tests/cxx17/constructor-spec-main.cpp) 对照默认实参、默认成员初值、类外默认化、继承构造和复制移动选择。[嵌套默认实参](tests/cxx17/omitted-argument.cpp) 单独记录宿主分歧，要求 TinyCPP 捕获异常并检查求值次数。[跨库客户端](examples/dispatch) 从库中调用可能抛出的复制构造函数。[复制移动](tests/cxx17/transfer-unwind.cpp)和[数组聚合](tests/cxx17/aggregate-unwind.cpp) 检查抛出位置、对象地址、存活数及销毁和释放顺序。新增 13 份固定版本的 GCC 原例和两组失败恢复。[Linux 验收](https://github.com/ht9-team/tinycpp/actions/runs/53082592120/job/164375580393) 中，128 元素数组共生成 255 处析构重定位。跨文件运行、ASan、Ninja、Unix Makefiles 和打包后回归均通过。
- **析构异常说明与嵌套清理（0.279.0，已验证子集）**　[声明与定义](tests/cxx17/destructor-spec.h) 覆盖后声明成员、数组、模板、显式实例化和共享虚基。检查显式与隐式虚覆盖的异常约束、类外定义、终止和两组失败恢复。[作用域回归](tests/cxx17/cleanup-scope.cpp) 追踪提前返回、跳出循环和跳转时的处理器与析构顺序。[类型特征](tests/external/traits.py) 添加三类析构查询，[上游对照](tests/external/cpp17.py) 增加五份 GCC 原例。[CMake 示例](examples/dispatch) 验证静态库向客户代码传播析构异常。[Linux 验收](https://github.com/ht9-team/tinycpp/actions/runs/53078513895/job/164362441750) 已通过三方执行、ASan、两套 CMake 生成器和打包后回归。复杂友元的析构访问检查仍待完善。
- **析构函数 try 块（0.278.0，已验证子集）**　[跨单元用例](tests/cxx17/destructor-try-main.cpp) 区分体内抛出、成员与基类清理、处理器重抛和显式返回。另测处理器次序、异常展开期间再次抛出和失败恢复。[三方执行、静态库与 ASan](https://github.com/ht9-team/tinycpp/actions/runs/53074931361/job/164350916551) 均通过。
- **分配、异常与变参（0.278.0，已验证子集）**　[全局带大小释放](tests/cxx17/storage.sh) 核对替换、回退、最派生类型布局和静态库链接。[分配失败](tests/cxx17/new-handler.sh) 核对跨单元处理函数、原子替换、重试和异常。扩展[异常对象](tests/cxx17/exception-aligned-main.cpp)与[平凡聚合变参](tests/abi/va-arg-main.cpp)至 4096 字节对齐。接入八份 GCC 原例、两组错误恢复和 [CMake 客户端](examples/dispatch)。[首轮](https://github.com/ht9-team/tinycpp/actions/runs/53073687387) 的普通版通过分配、异常、变参与六份新增上游运行原例，发现全局运算符取址误要求形参列表，Android 启动器弹窗后编译按钮首次点击未生效。修复后通过限定与非限定取址、九种调用组合、并发读写和 [Android 35 模拟器](https://github.com/ht9-team/tinycpp/actions/runs/53074931361/job/164350916616) 验证。异常传播仍限单线程。
- **验收进度**　[0.288.0 四方对照](https://github.com/ht9-team/tinycpp/actions/runs/53284521513/artifacts/18460792256) 中，852 份 GCC 源码有 579 份共同接受、225 份共同拒绝、39 份参考分歧、9 份两套参考接受但 TinyCPP 拒绝。去掉 -w 后复查这 9 份，7 份被两套参考共同拒绝，nullptr22.C 仅 G++ 接受，含扩展汇编的 noexcept-type14.C 两套均接受。两代 TinyCPP 均接受全部 581 份必过项，分别通过 413 份运行样例。408 份四方均通过。详见 [报告说明](README.md#外部测试)，这些数量不能换算成标准覆盖率。
- **类和字段的扩展对齐（已验证子集）**　[首轮](https://github.com/ht9-team/tinycpp/actions/runs/52994740017) 的回调通过三方执行，align-query.cpp 暴露类布局的 16 字节限制。现将上限扩至 4096 字节，补充[混合调用](tests/cxx17/alignment-main.cpp)、[分配重载](tests/cxx17/allocation-aligned.cpp)、[独立运行时与页回收](tests/abi/aligned-alloc.cpp)及异常恢复。0.278.0 将该上限扩展到省略号中的平凡聚合和异常对象。
- **带固定形参的回调、对齐和变参（已验证子集）**　[推导](tests/cxx17/callback-prefix.cpp) 和[候选选择](tests/cxx17/callback-selection.cpp) 覆盖普通及成员回调，安装工程核对静态库的显式实例化。另有[对齐特征](tests/cxx17/align-query.cpp)、nullptr_t 省略号传参、14 份反例、两组失败恢复和 [GCC 扩展对照](tests/external/strict.py)。实现与边界见[架构](docs/architecture.md#回调参数包前的固定形参)。
- **预处理与源码定位（已验证子集）**　[多文件示例](tests/pp/locations/main.cpp) 覆盖行控制、文件名、时间宏和环境宏。[位置回归](tests/pp/locations.sh) 核对虚拟文件、真实依赖、词法和语法诊断。另有嵌入接口、两类错误恢复、GCC 原例首错行和安装后增量构建验证。实现与限制见[架构](docs/architecture.md#预处理与源码定位)。
- **尾置返回类型和全局纯右值（已验证子集）**　[前置声明](tests/cxx17/trailing-results.cpp)、[返回类型替换](tests/cxx17/trailing-overloads.cpp)、[全局对象](tests/cxx17/global-prvalues.cpp) 和[动态初值](tests/cxx17/global-effects.cpp) 覆盖模板候选、取址和初始化。安装客户端核对外部实例，GCC 两份反例增加首个错误前后的编译对照。另有 16 个反例与两组恢复循环。[首次验收](https://github.com/ht9-team/tinycpp/actions/runs/52981039780) 确认两份合法前缀已通过，另发现全局默认成员初值与省略号实参的类对象处理问题。修复后通过全局对象直接构造和[聚合变参九种交叉链接](tests/abi/check.sh)。实现和限制见[架构](docs/architecture.md#函数模板的尾置返回类型)。
- **decltype 类名与转换（已验证子集）**　[基类和构造](tests/cxx17/decltype-base.cpp)、[成员指针与转换](tests/cxx17/decltype-values.cpp)、[限定查找](tests/cxx17/decltype-lookup.cpp) 验证未求值工厂、虚基类、委托、依赖类型和成员模板调用。新增 18 个反例、两组恢复测试、安装客户端的成员指针调用和 24 份 GCC 原例。首轮发现 G++ 的花括号初始化差异，保留原例并单列圆括号对照。0.275.0 已修复 decltype2.C 和 decltype21.C 的提前报错。两代均在加入首个错误声明后分别报告重载歧义和非类限定名。0.276.0 将 decltype2.C 的首错从展开后第 35 行还原至原文第 47 行第 13 列。decltype21.C 在第 30 行第 14 列报告。规则与限制见[架构](docs/architecture.md#decltype-类名成员指针与转换)。
- **共享基类的继承构造（已验证子集）**　[菱形继承](tests/cxx17/inherited-diamond.cpp)、[模板路径](tests/cxx17/inherited-shared.cpp)、[复制](tests/cxx17/inherited-copy.cpp) 与[省略求值](tests/cxx17/inherited-omission.cpp) 覆盖共享子对象、异常清理与实参副作用。新增 15 个反例、两组失败恢复、静态库构造入口检查和 15 份 GCC cpp1z 原例。[首次验收](https://github.com/ht9-team/tinycpp/actions/runs/52967247363) 发现默认成员初值的访问判断问题，[第二轮对照](https://github.com/ht9-team/tinycpp/actions/runs/52968190267) 发现无参继承构造误拒绝，两处均已修复。参考分歧见[构造模板偏序](docs/architecture.md#虚基类构造模板的偏序差异)与[无参构造和重载排序](docs/architecture.md#从直接基类继承构造函数)。
- **继承构造函数（已验证子集）**　[普通构造](tests/cxx17/inherited-ctors.cpp)、[模板与基类包](tests/cxx17/inherited-templates.cpp) 和[生命周期](tests/cxx17/inherited-lifetime.cpp) 检查原始构造权限、默认实参、隐藏、异常清理与多层转发。新增 18 个反例、两组恢复循环、安装后 C2 符号检查和 13 份 GCC 原例。完整隐式异常说明与 C 风格变参转发仍有限制。
- **成员函数模板引入（已验证子集）**　[多层 using](tests/cxx17/using-templates.cpp)、[混合静态与非静态重载](tests/cxx17/mixed-templates.cpp) 和[运算符](tests/cxx17/using-template-ops.cpp) 覆盖权限、隐藏、模板偏序、取址与结构化绑定。另有 22 个反例、两组失败恢复和安装后静态库符号对照。[G++ 访问权限差异](docs/architecture.md#取址时的访问权限差异)单独记录。
- **泛型 Lambda 重载（已验证子集）**　[访问者](tests/cxx17/visitor-generic.cpp)、[指针参数](tests/cxx17/lambda-patterns.cpp) 和[函数指针目标](tests/cxx17/lambda-targets.cpp) 检查候选替换、偏序、混合捕获和重载回调。另有 18 个反例、两组恢复循环、重定位及安装后归档检查。
- **成员重载导入（已验证子集）**　[调用](tests/cxx17/using-mixed.cpp)、[取址](tests/cxx17/using-address.cpp) 和[闭包](tests/cxx17/visitor-packs.cpp) 覆盖多层引入、虚派发、静态与实例候选、混合捕获、空基类重叠、访问和对象限定。另有 15 个反例、两组失败恢复和安装后的归档导入检查。
- **多个固定值与非类型尾包（已验证子集）**　[实参转换](tests/cxx17/value-prefix.cpp)、[偏特化](tests/cxx17/value-patterns.cpp) 和[函数与变量](tests/cxx17/value-functions.cpp) 覆盖异构前缀、尾包、递归和实例区分。新增 GCC nontype-auto9.C 必过门槛、21 个反例、三组失败恢复和两份跨文件显式实例化。
- **回调字段和闭包重载（已验证子集）**　[直接初始化](tests/cxx17/callback-fields.cpp)、[函数指针重载](tests/cxx17/callback-overloads.cpp) 和[闭包组合](tests/cxx17/visitor-packs.cpp) 覆盖非泛型 Lambda 继承、单项偏特化、类型包后的默认类型和嵌套别名展开。另测静态库中构造并跨文件调用的回调、19 个反例和三组同进程恢复。
- **类模板类外定义（已验证子集）**　[构造与析构](tests/cxx17/outside-lifetime.cpp)、[重载运算符](tests/cxx17/outside-operators.cpp) 和[延迟推导](tests/cxx17/outside-return.cpp) 覆盖先使用后定义、类外默认化、尾置返回、按目标类型取地址和未选中重载的链接隔离。安装后客户端仅凭声明链接 Interval 的三个成员。
- **整类与静态数据实例化（已验证子集）**　[头文件](tests/cxx17/extern-class.h)声明由库提供的类、静态变量和特殊成员。[客户端](tests/cxx17/extern-class-main.cpp)核对共享存储、成员模板、转换和析构。另对照 [measure](examples/measure) 安装前后的 ELF 符号。
- **普通成员显式实例化（已验证子集）**　[提供方](tests/cxx17/explicit-lib.cpp)与[客户端](tests/cxx17/explicit-main.cpp) 分开编译，检查两个引用限定成员和一个 constexpr 静态成员的弱定义、导入、双向链接和常量求值。保留 GCC typeid3.C 非法类型操作数的拒绝门槛。
- **多类型函数模板（已验证子集）**　[多参数推导](tests/cxx17/function-types.cpp) 覆盖第三个和第四个类型形参、默认值、重复推导、按目标函数类型推导返回值和依赖成员分支。跟进 [首轮 GCC 与归档诊断](https://github.com/ht9-team/tinycpp/actions/runs/52925212664)。
- **一元模板模板参数（已验证子集）**　[模板传递与默认值](tests/cxx17/template-models.cpp)、[函数推导](tests/cxx17/template-deduction.cpp) 和[成员模板](tests/cxx17/template-members.cpp) 检查类型参数与模板参数的不同顺序、重复推导、别名转发和继承访问。用 [measure](examples/measure) 核对同一元素类型的两个模板实例在静态库及客户端中的符号。
- **类模板的成员函数模板和友元（已验证子集）**　[类外定义](tests/cxx17/nested-methods.cpp)、[参数包](tests/cxx17/nested-packs.cpp) 和[友元访问](tests/cxx17/template-friends.cpp) 覆盖主模板定义、调用次序、重载和特化权限。用 [measure](examples/measure) 检查归档导出和客户端导入同一个显式实例。
- **多态类常量构造（已验证子集）**　[次基类](tests/cxx17/constant-dispatch.cpp)、[对象数组](tests/cxx17/constant-layout.cpp) 和[静态库](examples/dispatch) 覆盖编译期构造与运行期虚调用、ELF 虚表重定位和跨文件调用。C++17 的虚基类、非平凡析构和常量表达式中的虚调用限制仍保留。
- **常量对象和类作用域（已验证子集）**　[静态成员查找](tests/cxx17/lambda-scope.cpp)、[常量查表](tests/cxx17/constant-table.cpp) 和[继承下的字段写回](tests/cxx17/constant-receivers.cpp) 验证闭包上下文、引用返回与复制。下转仅覆盖非虚基类。额外检查闭包内局部字段累加和修改后按值返回基类。另用 [adapters](examples/adapters) 检查静态库链接。
- **类模板按需实例化和直接初始化（已验证子集）**　[普通成员](tests/cxx17/member-instantiation.cpp)、[列表元素](tests/cxx17/list-elements.cpp)、[变量模板](tests/cxx17/direct-variables.cpp) 和[常量引用](tests/cxx17/constant-links.cpp) 覆盖声明与调用分离、按需替换函数默认值、闭包实例、列表初始化和嵌套常量成员的复制与更新。后续补充返回类型推导与非平凡列表元素。
- **成员函数指针模板实参（已验证子集）**　[默认值与重载](tests/cxx17/method-values.cpp)、[偏特化与推导](tests/cxx17/method-specializations.cpp) 和[静态库显式实例](examples/adapters) 检查依赖类型的成员指针。仍需扩展混合形参顺序和偏特化排序。
- **函数模板双包（已验证子集）**　[独立的值包和类型包](tests/cxx17/mixed-packs.cpp)、[两组类型包](tests/cxx17/paired-types.cpp)、[可变实参](tests/cxx17/ellipsis.cpp) 和[静态库](examples/weights) 覆盖显式前缀、按位置配对、重复推导、实例身份与 C 可变参数。更多非尾部形参包待补。
- **折叠表达式（已验证子集）**　[闭包配对](tests/cxx17/lambda-folds.cpp)、[折叠形参](tests/cxx17/fold-parameters.cpp) 和 [跨文件显式实例](examples/adapters) 覆盖等长展开、短路、整数折叠和列表初始化。后续补充更多层次的包与列表重载决议。
- **函数形参替换（已验证子集）**　[依赖类型](tests/cxx17/parameter-substitution.cpp)、[模板实参表达式](tests/cxx17/value-expressions.cpp)、[移动与转发](tests/cxx17/forwarding.cpp) 和[静态库](examples/adapters) 验证非推导上下文、候选淘汰、显式实例和跨文件链接。
- **嵌套偏特化和双包展开（已验证子集）**　[模式匹配](tests/cxx17/nested-types.cpp)、[成对展开](tests/cxx17/zip-types.cpp)、[自定义分解](tests/cxx17/tuple-pack.cpp) 和[跨文件实例](examples/weights) 覆盖整数索引、引用保留、重复类型、固定长度重载与空包。后续扩展多层模式和偏序。
- **限定绑定与静态库弱符号（已验证子集）**　[结构化绑定](tests/cxx17/binding-cv.cpp) 覆盖数组、位域、mutable 和引用成员。[首轮对照](https://github.com/ht9-team/tinycpp/actions/runs/52871444910) 发现按值分解数组丢失元素限定，已修正推导与断言并加入二维数组和非法写入用例。[返回类型查询](tests/cxx17/decltype-forward.cpp) 验证未完成类型。[静态库示例](examples/hooks) 验证可选函数和强定义覆盖。后续扩展条件表达式与复杂声明。
- **前置声明与限定名（已验证子集）**　[跨文件计价](examples/forward) 覆盖回调、按值参数和返回、九种交叉链接及静态库构建。[类型查询](tests/cxx17/pointer-query.cpp) 覆盖延迟展开和后续完整使用。已覆盖 decltype 直接查询不完整的按值结果。其他不求值表达式仍需逐项验证。
- **非类型实参和模板形参推导（已验证子集）**　[数组和嵌套类](tests/cxx17/deduction-values.cpp)、[双整数模板](tests/cxx17/deduction-pairs.cpp) 与[构造函数模板](tests/cxx17/deduction-models.cpp) 覆盖隐式和显式指引，后续扩展多个模板形参与复杂表达式。
- **有序映射和输入（精简版已验收）**　[AVL 树](libcxx/include/map) 提供有序查询、插入、删除和双向迭代。[集成示例](tests/libcxx/selection.cpp) 覆盖标准输入、字符串和捕获 Lambda 的短路查询。后续补充分配器与异构查询。
- **基类运算符导入（已验证子集）**　[使用示例](tests/cxx17/using-operators.cpp) 覆盖转换函数包、受保护成员、多个重载集和成员指针。后续扩展成员函数模板导入及嵌套包。
- **数组参数包（已验证子集）**　[聚合与指针数组](tests/cxx17/array-packs.cpp) 用整数序列构造常量表并对照求值顺序。后续扩展多维数组行及零长度 std::array。
- **可替换分配与释放函数（进行中）**　[跨单元替换](tests/cxx17/replace-main.cpp) 核对普通与数组分配、全局限定、多继承释放及链接次序。[类内重载](tests/cxx17/allocation-overloads.cpp) 验证带大小的释放与构造失败。[对齐回归](https://github.com/ht9-team/tinycpp/actions/runs/52998218117) 已通过对齐查询、跨工具链传参与两套运行时分配检查。[拆分检查](https://github.com/ht9-team/tinycpp/actions/runs/52999870212/job/164103122754) 确认该样例在 G++ 和 Clang++ 下均未调用带大小的对齐数组释放函数。TinyCPP 已核对调用次数、原始地址、大小、对齐和析构顺序。不带大小的对照三方均通过。[显式全局释放](tests/cxx17/delete-aligned-main.cpp) 通过两个链接顺序和异常析构检查。0.278.0 已验证 new_handler 与通常的全局带大小释放。仍需完善模板重载及具有复杂生存期的定位实参。
- **类模板静态回调与默认成员（已验证子集）**　[跨文件用例](tests/cxx17/lambda-members-main.cpp) 覆盖类外定义、按需实例化、静态数据共享、Lambda 入口和非平凡对象传递。后续扩展跨文件默认 Lambda 身份和依赖声明符。
- **volatile 限定（已验证子集）**　[跨文件用例](tests/cxx17/methods-cv-main.cpp) 检查变量、引用、指针、成员函数、类型变换、模板模式和虚调用。后续扩展结构化绑定、自动返回类型及更复杂的偏序。
- **成员函数指针的参数包推导（已验证子集）**　[运行示例](tests/cxx17/methods-packs.cpp) 分解所属类与返回类型，按成员限定选择重载。依赖的回调异常说明在候选替换时求值。后续扩展嵌套回调与复杂依赖表达式。
- **返回值的隐式移动（已验证子集）**　[类结果示例](tests/cxx17/conversion-return.cpp) 验证按值形参、间接传参、局部变量及只接受左值的回退。按替换后的签名筛选构造函数模板，支持一元偏特化的前置声明。后续扩展隐式特殊成员和异常对象的移动选择。
- **重载函数取址（已验证子集）**　[回调示例](tests/cxx17/methods-address.cpp) 从目标原型推导模板实参，覆盖普通静态与非静态成员的混合重载、成员指针推导、基类反向调整和跨文件实例化。后续扩展外层重载和嵌套返回类型推导。
- **限定转换与类模板成员（已验证子集）**　[运行示例](tests/cxx17/conversion-qualified.cpp) 覆盖连续固定类型形参、跨声明默认值、类外普通和静态成员、成员指针和基类限定调用。后续扩展复杂依赖签名与偏特化。
- **转换函数模板与类按值返回（已验证子集）**　[目标类型推导](tests/cxx17/conversion-templates.cpp) 复用函数模板实参和延迟实例化。类结果共用现有返回槽，后续扩展复杂结果模式及构造函数的竞争排序。
- **用户定义转换（已验证子集）**　[标量转换](tests/cxx17/conversion-main.cpp) 和[转换构造函数](tests/cxx17/conversion-arguments.cpp) 复用重载排序、调用和临时对象清理。验证类外定义、单次用户转换、实参生存期和跨编译器符号。已验证左右值引用返回和类模板移动构造。
- **运算符模板（已验证子集）**　[运行对照](tests/cxx17/operator-templates.cpp) 覆盖成员和非成员运算符、普通重载竞争、依赖返回值和双类型实参推导。复用实例缓存和转换排序。下一步扩展嵌套类型推导和关联查找。
- **静态常量对象与成员函数表（已验证子集）**　[类内回调表](tests/cxx17/methods-constant.cpp) 保存符号和接收者位移，复用现有常量求值和 ELF 重定位。[跨文件对照](tests/cxx17/methods-main.cpp) 检查次基类、虚方法及空指针。后续补齐嵌套聚合和联合体成员。
- **依赖返回类型与偏特化（已验证子集）**　[重载示例](tests/libcxx/sfinae.cpp) 在函数体实例化前检查返回类型。[双类型偏特化](tests/cxx17/class-patterns.cpp) 支持固定一端、另一端保留类型和引用。仍需扩展表达式替换及偏序。
- **动态分配异常（已验证子集）**　[跨文件构造失败](tests/cxx17/exception-allocation-main.cpp) 验证已构造前缀的逆序清理、嵌套分配和定位释放。[分配计数](tests/cxx17/allocation-failure.cpp) 区分资源耗尽与长度错误。后续补齐异常存储耗尽时的处理。
- **运行时类型异常（已验证子集）**　[跨文件捕获](tests/cxx17/exception-rtti-main.cpp) 验证无头文件的引用转换、空多态解引用、基类捕获、重抛与虚函数调用。加入 GCC typeid10.C，复用现有单线程异常实现。
- **类异常与函数 try 块（已验证子集）**　[对象生命周期](tests/cxx17/exception-objects-main.cpp) 检查不可复制对象、跨文件析构、按值捕获、失败回退及构造函数处理器。后续补齐数组及复杂临时对象的清理。
- **异常传播（已验证）**　[跨文件用例](tests/cxx17/exception-main.cpp) 覆盖单线程传播、嵌套重抛、按类型分派、逆序清理和静态初始化重试。采用自有调用约定。
- **显式析构与限定调用（已验证）**　[存储复用](tests/cxx17/virtual-destroy.cpp) 检查完整析构槽、直接析构、隐式成员清理、接收者求值和标量伪析构。GCC virtual8.C 复核对象边界，thunk7.C 覆盖多层基类限定调用。
- **虚继承（已验证子集）**　[跨文件菱形继承](tests/cxx17/virtual-base-main.cpp) 覆盖共享布局、构造阶段派发、唯一清理、虚基协变、RTTI 和非多态虚基。使用 TinyCPP 自有构造表约定，未支持与宿主的虚继承 ABI 混链。
- **多态多重继承（已验证子集）**　[跨文件虚调用](tests/cxx17/virtual-main.cpp)、[虚析构](tests/cxx17/virtual-delete.cpp) 和[动态转换](tests/cxx17/dynamic-main.cpp) 验证主基类重排、次表槽、this 调整、重复基类和非公开路径。
- **协变返回与静态库（已验证子集）**　每个虚槽单独累计固定返回偏移，支持接收者、栈参数和非空返回地址调整。[静态库示例](examples/dispatch/) 用两种 CMake 生成器检查横向转换、引用返回和虚析构。带省略号的非零返回调整待补。
- **成员函数指针（已验证子集）**　[方法调用](tests/cxx17/methods-main.cpp) 与[模板参数](tests/cxx17/methods-template.cpp) 覆盖双字表示、重载取址、判空、虚调用、签名限定、跨基类调整和按值传递。[首轮 CI](https://github.com/ht9-team/tinycpp/actions/runs/52753348977) 在局部声明处误判函数式转换，已修正并补上[非虚常量调用](tests/cxx17/methods-constant.cpp)、动态数组和 14 份 GCC 原例。验收包含九种交叉链接、独立链接、类型特征、GCC eval-order3.C 和 1,000 轮失败恢复。
- **后续验收**　优先跟踪成员函数指针的重载与常量求值、模板偏序和依赖名、异常展开与析构、虚继承及 long double。每项增加独立正反例、运行结果和自举检查。对照中的 GNU 扩展与 C++17 标准功能分开评估。
- **目标**　共享内核完成 C++17 标准语法、语义和可运行的代码生成，持续验证自举与常见构建系统。宿主 GCC 和 Clang 仅作开发和对照工具。
- **构建**　[包内 CMake 工具链](cmake/TinyCPP.cmake)、[多文件 Make](https://github.com/ht9-team/tinycpp/actions/runs/52492512503)、[CMake/Ninja 与 CTest](https://github.com/ht9-team/tinycpp/actions/runs/52494746891/job/162401507814)、普通 ar、-L/-l、-std=c++17、-fsyntax-only、@FILE 响应文件、顺序 -D/-U、[传递依赖和增量构建](https://github.com/ht9-team/tinycpp/actions/runs/52495730389/job/162404775979)。
- **语言**　LP64 整数、static_assert、基础 auto 与左值引用、static_cast、条件声明、if constexpr、64 位 switch、[范围循环与结构化绑定](https://github.com/ht9-team/tinycpp/actions/runs/52495251479/job/162403183472)、基础重载、[整数 constexpr 函数](https://github.com/ht9-team/tinycpp/actions/runs/52498760446/job/162414979560)、[inline、弱符号与属性](https://github.com/ht9-team/tinycpp/actions/runs/52499282703/job/162416733781)。[限定枚举与跨编译器 ABI](https://github.com/ht9-team/tinycpp/actions/runs/52499976786/job/162419091838) 后增加[单类型参数函数模板和 auto 返回推导](https://github.com/ht9-team/tinycpp/actions/runs/52500611560/job/162421265020)。[局部 Lambda、泛型参数和最小 abort 运行时](https://github.com/ht9-team/tinycpp/actions/runs/52501773980) 已通过自举和两份 GCC 原始运行样例。新增宏字符串化、拼接、可变参数、跨行调用与宏头名，见 [宏回归](https://github.com/ht9-team/tinycpp/actions/runs/52502697378)。增加引用返回、局部函数指针 typedef、匿名形参、左值和求值顺序测试，[7 份 GCC 运行样例通过](https://github.com/ht9-team/tinycpp/actions/runs/52503459427)。新增 [noexcept 声明、查询及单向函数指针转换](https://github.com/ht9-team/tinycpp/actions/runs/52503993150)。[decltype、decltype(auto)、左值引用别名与尾置返回](https://github.com/ht9-team/tinycpp/actions/runs/52504578417) 后，增加双类型推导、整数及 auto 非类型实参和未选中调用的延迟实例化。[修复 GCC decomp47 暴露的数组引用编码问题](https://github.com/ht9-team/tinycpp/actions/runs/52505875692)，将原始运行回归增至 10 份。[命名空间函数、变量、单名 using 与精简算法对照](https://github.com/ht9-team/tinycpp/actions/runs/52506470906) 后，接入[成员范围、auto&& 左值折叠和类型特征](https://github.com/ht9-team/tinycpp/actions/runs/52507191194)。[多维数组、行指针、行引用与省略花括号的数组初始化](https://github.com/ht9-team/tinycpp/actions/runs/52508503239) 后，扩展[函数式转换与平凡临时对象，并隔离类模板与函数模板定义环境](https://github.com/ht9-team/tinycpp/actions/runs/52509360818)。[静态成员、跨文件共享存储及常量求值](https://github.com/ht9-team/tinycpp/actions/runs/52510475928) 通过，GCC 原始运行回归扩至 11 份。
- **浮点**　支持 float、double 字面量、标量运算、数值转换、常量求值、局部函数指针直接声明及 x86-64 SysV 标量传参返回。增加自然对齐聚合体和混合可变参数 ABI。独立运行时支持十进制浮点格式化，待完善 long double、十六进制输出和浮点环境。
- **数据成员指针**　支持非类型模板实参、常量字段读取、类型特征、成员取址、判空、引用写回、公开基类和折叠。tests/cxx17/data-members-main.cpp 与 data-members-lib.cpp 验证按值传参和返回的跨编译器 ABI。
- **构造函数模板**　类内声明与定义、普通重载比较、显式与删除检查、单层限定类模板推导。普通类支持类外定义，类模板双层模板头和更广泛的偏序待补。
- **类模板实参推导**　从普通构造函数、同型初始化列表、默认类型、同模板对象及推导指引选择实例，复用已有模板推导和初始化。tests/cxx17/class-deduction.cpp 及 GCC deduction.json 记录进展。
- **局部类**　支持类内方法定义和同一函数不同块内的同名类，跨翻译单元身份与完整外层常量查找待完善。
- **成员函数模板**　支持普通类与类模板内的静态和非静态成员模板、限定对象选择、参数包及依赖调用。测试见 tests/cxx17/member-templates.cpp。
- **嵌套 Lambda**　内层闭包可按值或引用再捕获外层的字段，保留外层副本的只读性与原始引用的写回语义。
- **可写变量模板与值包**　按实例分配全局存储，支持跨文件修改和同址检查。固定非类型参数和尾部参数包分别校验转换。
- **函数模板前置声明**　支持声明与定义分离，保存提前调用所需的特化参数。测试覆盖改名、默认值、指针和参数包。
- **显式实例化**　类与函数支持显式实例化定义。函数及成员函数模板支持 extern template 声明，按函数类型推导并检查对象限定、形参和返回类型。
- **指针模板实参**　支持命名全局对象、数组衰减、普通函数、显式类型空指针及指针包。
- **模板默认值**　类、别名、变量及函数模板支持按需替换默认类型和整数，前置声明的默认值按位置合并。
- **参数包**　函数及类模板支持尾部类型和整数包、同一包转发、成员形参展开和四种折叠，精简 utility 提供 integer_sequence::size()、value_type、index_sequence 和序列生成器。多包展开与通用偏特化待补。
- **验证**　tests/cxx17、各代自举、539 组差分以及 [125 份 GCC cpp1z 专项输入](https://github.com/ht9-team/tinycpp/actions/runs/52496917330/job/162408772973)。[修复跳转限制](https://github.com/ht9-team/tinycpp/actions/runs/52497858906/job/162411928187) 后消除四个误接受。逐例要求共同接受与指定错误诊断，其余兼容性差距单列。
- **函数类型**　函数别名、全局回调表、函数引用、参数包、引用与 noexcept 进入模板类型匹配和 Itanium 参数编码。tests/cxx17/function-types-main.cpp 验证跨编译器调用。
- **类内默认值**　标量初值及绑定同一对象字段的引用支持局部、全局、动态分配、聚合与构造初始化。mutable 保留字段的可写性。
- **继承**　非虚基类按声明顺序初始化，支持多重继承、基类和初始化列表参数包展开、平凡对象切片、基类显式与默认构造、逆序析构和双入口符号。已接入非公开继承路径检查，非虚继承链可调用虚方法和虚析构函数，虚继承见上方独立验收项。
- **待办**　持续补齐类型推导、引用、表达式、重载、模板、常量表达式、浮点、类与继承、异常和 RTTI、预处理、标准库及链接能力。分别检查语法、诊断、ABI、运行行为和项目构建。

## 技术原则

### 保留直接生成机器码的路径

以函数为单位解析和生成代码。翻译单元保留符号、类型和延迟解析所需内容，函数级 Arena 在代码生成后释放。后端使用轻量值栈，首版不要求全程序 IR、SSA 或独立汇编器。跨阶段数据使用稳定的符号引用，避免保留指向已释放 AST 的指针。

### 可选模块的接入位置

| 层次 | 时机与输入 | 首个验证任务 | 必须保持 |
|---|---|---|---|
| 机器无关 | 函数语义检查后，接收带类型的函数 AST | 统计函数数量 | 类型、求值顺序、对象生命周期 |
| 机器相关 | 后端生成函数代码及重定位记录后，确定最终节偏移前 | 检查目标平台的对齐和重定位，试验普通函数的排列顺序 | ABI、符号绑定、对齐、重定位、初始化顺序 |

默认构建不编入模块。支持模块的构建也只有显式指定模块时才注册回调、分配额外缓冲区。若请求了未编入的模块或不支持的目标平台，明确报错。首版不要求两层同时修改代码。

布局实验只改变符合条件的普通函数在代码节中的位置。保留各函数的符号与重定位关系，不改动全局初始化顺序。默认路径仍按源文件顺序直接输出。为扩展额外保留的函数代码只在启用时计入内存预算。

下列命令用于远端 CI。

```sh
make WITH_PASSES=1
./tcpp -c sample.cpp -o plain.o
./tcpp -c sample.cpp -fpass=stats -o stats.o
./tcpp -c sample.cpp -fpass=layout -fseed=1234 -o layout.o
```

首版要求布局实验显式给出种子。若以后支持自动选择种子，必须把实际值输出到独立构建记录，便于复现。不同布局不等同于源码保密，也不能据此判断逆向难度。

| 场景 | 验收条件 |
|---|---|
| 模块未编入或已编入但未开启 | 同一输入的目标文件一致，默认自举不用扩展 |
| 只启用统计 | 报告可核对，`plain.o` 与 `stats.o` 一致 |
| 同一版本、目标、输入、选项和种子 | 两次布局构建的目标文件一致 |
| 多个种子、足够多的可排列函数 | 测试集中至少出现两种有效布局，所有程序行为相同。单函数允许无变化 |
| 跨文件调用、函数指针、局部构造析构 | 与默认路径的输出及初始化次序一致，记录额外编译时间、峰值内存和产物大小 |

## 交付顺序

| 里程碑 | 主线 | 通过条件 |
|---|---|---|
| M0 | F01 最小编译器 | 目标文件可检查、可链接、可运行，错误输入有诊断 |
| M1 | F02 语言基础与 ABI | 多文件、混合链接和回归测试通过 |
| M2 | F03、F04 宿主辅助自举 | stage2 与 stage3 一致且均通过测试 |
| M3 | F05 独立自举 | 不调用外部编译工具，不链接宿主运行库，可从源码重建 |
| M4 | F06 常用库 | 容器示例和对象生命周期测试通过 |

F07 的统计功能与 F09 的嵌入入口随 M0 提前验证。F08 暂缓，F10 独立于编译内核，F11 贯穿各阶段。每个阶段均保留 `make check` 作为统一测试入口。

**后续方向**　优先处理能阻止普通控制台工具、静态库或多文件项目构建的缺口。以同份源码在参考编译器和 TinyCPP 的编译、链接、运行结果为依据，同时保留自举、体积和内存回归。低频库接口与大型依赖按实际项目需要评估。

## 变更记录

- 2027-01-02　0.288.0 · implemented　[提交 b0aab5b 七项通过](https://github.com/ht9-team/tinycpp/actions/runs/53284521513)。补充字符串操作和区间错误处理。加入原版 sa_practice.cpp、sa_usage.cpp 以及覆盖朴素、倍增和 SA-IS 三种路径的独立对照。

  [Linux 验收](https://github.com/ht9-team/tinycpp/actions/runs/53284521513/job/165014682421) 四方通过两份原版示例和 36 组输入。stage2 与 stage3 逐字节相同，隔离自举的 seed、tcpp1 和 tcpp2 也相同。[开发包](https://github.com/ht9-team/tinycpp/actions/runs/53284521513/artifacts/18460123423) 普通静态版 1,536,200 字节，独立版 2,285,568 字节。[内存检查](https://github.com/ht9-team/tinycpp/actions/runs/53284521513/job/165014682357) 通过字符串分配追踪、30 万次同进程编译和 117 类各千轮失败恢复。

- 2027-01-02　0.287.0 · implemented　[提交 0d2c716 七项通过](https://github.com/ht9-team/tinycpp/actions/runs/53278289298)。增加轻量 deque、queue、priority_queue、四种堆算法和 numeric_limits。将原版最大流程序和[最小割枚举](tests/external/maxflow-groups.cpp)纳入两代编译器与两套参考编译器的对照。[首轮](https://github.com/ht9-team/tinycpp/actions/runs/53277525093/job/164992399044) 网格结果正确，64 位回归在输出 `%lld` 时只写出前缀。补充[整数格式](tests/abi/integer-format.cpp)的宽度、精度、进制、边界和缓冲区截断对照。

  [最终验收](https://github.com/ht9-team/tinycpp/actions/runs/53278289298/job/164994850661) 中四方均得到最大流 6,000,000,008。stage2 与 stage3 逐字节相同，隔离自举的 seed、tcpp1、tcpp2 也相同。[开发包](https://github.com/ht9-team/tinycpp/actions/runs/53278289298/artifacts/18457859664) 普通静态版 1,536,200 字节，独立版 2,285,568 字节。[内存检查](https://github.com/ht9-team/tinycpp/actions/runs/53278289298/job/164994850657) 通过队列分配追踪、30 万次同进程编译及 117 类各千轮失败恢复。

- 2027-01-01　0.286.0 · implemented　[提交 d78cf32 七项通过](https://github.com/ht9-team/tinycpp/actions/runs/53108025368)。增加花括号实参、标量列表返回、整数 abs 和两组各千轮失败恢复。[图算法验收](https://github.com/ht9-team/tinycpp/actions/runs/53108025368/job/164455479187) 用传递闭包核对分组，枚举 256 个公式得到 95 个有解、161 个无解，四方结果一致。stage2 与 stage3 逐字节相同，隔离环境的 seed、tcpp1 和 tcpp2 也相同。[开发包](https://github.com/ht9-team/tinycpp/actions/runs/53108025368/artifacts/18388888444) 普通静态版 1,536,200 字节，独立版 2,281,472 字节，均未压缩。[内存检查](https://github.com/ht9-team/tinycpp/actions/runs/53108025368/job/164455479385) 完成 30 万次同进程编译及 117 类各千轮失败恢复。

- 2027-01-01　0.285.0 · implemented　[提交 751412a 七项通过](https://github.com/ht9-team/tinycpp/actions/runs/53103429413)。[AtCoder 官方示例](tests/external/dsu.sh) 与 [分组回归](tests/external/dsu-groups.cpp) 覆盖嵌套 vector 和按条件删除。增加[整数及字符输入](tests/abi/scan-input.cpp)、[删除与异常恢复](tests/libcxx/erase-remove.cpp) 和 GCC initlist-eh1.C 原例。外部代码仅用作验证输入。[首轮回归](https://github.com/ht9-team/tinycpp/actions/runs/53102315740) 在空字符串输入上暴露了条件表达式左端窄整数截断 EOF 的问题，补充双向整数提升和编译失败恢复测试。[后续诊断](https://github.com/ht9-team/tinycpp/actions/runs/53102820692/job/164439386819) 确认格式化输入和并查集通过，位域表达式的符号问题单独按编译器跟踪。

  [最终验收](https://github.com/ht9-team/tinycpp/actions/runs/53103429413/job/164441248158) 中，G++、Clang++、普通版和独立版分别编译并运行未改动的 AtCoder 并查集示例及分组程序，8 次输出均与预期一致。G++ 对窄位域条件表达式给出无符号值，Clang++ 和各代 TinyCPP 均给出 int 的 -1。stage2 与 stage3 逐字节相同，隔离构建的 seed、tcpp1 与 tcpp2 也相同。[Linux 开发包](https://github.com/ht9-team/tinycpp/actions/runs/53103429413/artifacts/18387334643) 普通静态版 1,532,104 字节，独立版 2,277,376 字节，均未压缩。[内存检查](https://github.com/ht9-team/tinycpp/actions/runs/53103429413/job/164441248123) 完成 30 万次同进程编译、115 类各千轮失败恢复以及按条件删除的分配追踪。

- 2027-01-01　0.284.0 · implemented　[提交 9c7403e 七项通过](https://github.com/ht9-team/tinycpp/actions/runs/53100531806)。以[投票排名](examples/ranking) 验证跨文件字符串列表、计票和捕获比较器。增加[列表生命周期](tests/libcxx/list-lifetime.cpp)、[容器扩缩](tests/libcxx/vector-resize.cpp)、[字符串排序](tests/libcxx/list-strings.cpp) 及失败恢复测试。静态列表仍限常量标量和可重定位地址。[打包与自举](https://github.com/ht9-team/tinycpp/actions/runs/53100531806/job/164432314929) 核对了 Ninja 与 Unix Makefiles 下的静态库和客户程序。stage2 与 stage3 逐字节相同，隔离环境的 seed、tcpp1 和 tcpp2 也相同。[Linux 开发包](https://github.com/ht9-team/tinycpp/actions/runs/53100531806/artifacts/18386567392) 普通版 1,532,104 字节，独立版 2,269,184 字节，未压缩。[内存检查](https://github.com/ht9-team/tinycpp/actions/runs/53100531806/job/164432315126) 在同一进程中完成 30 万次编译和 114 类各千轮失败恢复。

- 2027-01-01　0.283.0 支持单对象与数组的独占指针及按需构造的 vector。[首次回归](https://github.com/ht9-team/tinycpp/actions/runs/53094143168) 发现变参工厂被当作全局初始化，修复模板实例化后又补齐[测试类型的复制赋值](https://github.com/ht9-team/tinycpp/actions/runs/53095681474)。[提交 `aa571af` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/53096343301)。任务队列以静态库和可执行文件分开构建，输出与 G++ 和 Clang++ 一致。stage2 与 stage3 逐字节一致，隔离环境中的 seed、tcpp1、tcpp2 也一致。[Linux 开发包](https://github.com/ht9-team/tinycpp/actions/runs/53096343301/artifacts/18385271222) 普通静态版 1,532,104 字节，独立版 2,260,992 字节，分别增加 4 KiB、8 KiB，未压缩。[四方报告](https://github.com/ht9-team/tinycpp/actions/runs/53096343301/artifacts/18384856603) 中两代 TinyCPP 均通过 580 份必过语法和 412 份运行用例。2,760 种类型每套编译器各 34,988 项断言通过。[内存检测](https://github.com/ht9-team/tinycpp/actions/runs/53096343301/job/164419078879) 覆盖 30 万次同进程编译、112 类各千轮失败恢复、数组析构、过对齐迁移、字符串分配失败和跨文件所有权转移。
- 2027-01-01　0.282.0 新增精简控制台流、字符串容量管理、按需链接的读入和字节操作，以及[多文件词频工具](examples/wordcount)。[提交 `0099405` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/53090943638)。打包后的独立编译器可直接运行词频工具，亦可用 CMake 构建静态库和客户端。stage2 与 stage3 逐字节一致，隔离环境下的 seed、tcpp1、tcpp2 也一致。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/53090943638/artifacts/18382561458) 普通静态版 1,528,008 字节，独立版 2,252,800 字节，均与上一版相同，未压缩。[四方报告](https://github.com/ht9-team/tinycpp/actions/runs/53090943638/artifacts/18383115558) 覆盖 851 份 GCC 源码，580 份必过语法和 412 份 TinyCPP 运行用例无回退。[内存检测](https://github.com/ht9-team/tinycpp/actions/runs/53090943638/job/164402088556) 覆盖长单词、多次扩容、30 万次编译和 110 类各千轮失败恢复。
- 2027-01-01　0.281.0 支持局部静态对象和类数组的退出析构。[首轮](https://github.com/ht9-team/tinycpp/actions/runs/53085967060) 发现 GCC lambda-generic-static2.C 未通过，补齐静态函数模板的内部链接。[提交 `6e37ca0` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/53089070317)。stage2 与 stage3 逐字节一致，隔离环境中的种子与两代重建也逐字节一致。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/53089070317/artifacts/18381119758) 普通静态版增加 4 KiB 至 1,528,008 字节，独立版增加 16 KiB 至 2,252,800 字节，均未压缩。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/53089070317/artifacts/18381987552) 含 851 份 GCC 原例，两代 TinyCPP 分别通过 580 份必过语法和 412 份运行样例。四方均运行通过 407 份。内存检测通过同进程 30 万次编译和 110 类各千轮恢复。
- 2027-01-01　0.280.0 推导默认化构造和赋值的异常说明，修复部分构造失败时的清理顺序。[首轮](https://github.com/ht9-team/tinycpp/actions/runs/53081899804) 发现恢复用例重名和嵌套默认实参的宿主差异。[修复提交 `c4bbd40` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/53082592120)。stage2 与 stage3 逐字节一致，隔离环境中的种子与两代重建也逐字节一致。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/53082592120/artifacts/18379391764) 普通静态版保持 1,523,912 字节，独立版增加 4 KiB 至 2,236,416 字节，均未压缩。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/53082592120/artifacts/18378587828) 包含 845 份 GCC 原例，两代均通过 575 份必过语法和 407 份运行样例。四方各通过 2,760 组类型的 34,988 条断言。[内存检测](https://github.com/ht9-team/tinycpp/actions/runs/53082592120/job/164375580411) 通过 30 万次编译和 107 类各千轮失败恢复。制品保留至 2027-04-01 UTC。
- 2027-01-01　0.279.0 推导析构异常说明，补齐三种析构特征并修正嵌套 try 提前退出时的清理范围。[提交 `43497a4` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/53078513895)。stage2 与 stage3 逐字节一致，隔离环境下的 seed、tcpp1、tcpp2 也逐字节一致。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/53078513895/artifacts/18377084240) 普通静态版保持 1,523,912 字节，独立版增加 8 KiB 至 2,232,320 字节，均未压缩。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/53078513895/artifacts/18377472764) 包含 832 份 GCC 原例，两代 TinyCPP 均通过 563 份必过语法和 396 份运行样例。四方各通过 2,760 组类型的 34,988 条断言，四份可移植对照均通过。[内存检测](https://github.com/ht9-team/tinycpp/actions/runs/53078513895/job/164362442011) 通过 30 万次编译和 105 类各千轮失败恢复。制品保留至 2027-04-01 UTC。
- 2027-01-01　0.278.0 支持带大小的全局释放、分配失败重试、析构函数 try 块、过对齐异常和变参。[提交 `410d0d2` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/53074931361)。stage2 与 stage3 逐字节一致，独立版 seed、tcpp1、tcpp2 也一致。Ninja 和 Unix Makefiles 均通过静态库跨文件多态释放。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/53074931361/artifacts/18376246842) 普通静态版 1,523,912 字节，独立版 2,224,128 字节，各增加约 8 KiB，均未压缩。[四方报告](https://github.com/ht9-team/tinycpp/actions/runs/53074931361/artifacts/18376596422) 中两代均通过 559 份必过语法和 392 份运行样例，未丢失任何必过项。四方各通过 2,728 组类型的 34,424 条断言和四份可移植对照。[内存检测](https://github.com/ht9-team/tinycpp/actions/runs/53074931361/job/164350916359) 完成 30 万次编译和 103 类各千轮失败恢复。制品保留至 2027-04-01 UTC。
- 2027-01-01　0.277.0 支持回调固定形参、对齐查询、nullptr_t 省略号传参和最高 4096 字节的类对齐。[提交 `3b9f6fb` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52999870212)。两条自举路径各自逐字节一致，Ninja 与 Unix Makefiles 均验证安装客户端引用静态库的 on_channel 实例。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52999870212/artifacts/18344487232) 普通静态版为 1,515,688 字节，独立版为 2,215,936 字节，较上版分别增加 8 KiB 和 32 KiB，均未压缩。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52999870212/artifacts/18344482368) 中两代均通过 552 份必过语法和 386 份运行样例，四方各通过 2,728 组类型的 34,424 条断言及四份可移植对照。[内存检测](https://github.com/ht9-team/tinycpp/actions/runs/52999870212/job/164103122754) 完成 30 万次编译和 100 类各千轮失败恢复。制品保留至 2027-03-31 UTC。
- 2026-12-31　0.276.0 支持行控制、预定义宏和源码位置恢复。[提交 `767417f` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52988349319)。[首次对照](https://github.com/ht9-team/tinycpp/actions/runs/52987258225) 发现 Android 月份查表编译告警及两处参考实现差异。修复后独立检查对齐宏类型和跨行指令，三方共同样例通过。常规自举的第二、三代逐字节一致，隔离自举的种子与两次重建也逐字节一致。安装包与两种 CMake 生成器均通过验证。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52988349319/artifacts/18338569527) 普通静态版增加 4 KiB 至 1,507,496 字节，独立版增加 20 KiB 至 2,183,168 字节，均未压缩。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52988349319/artifacts/18341110396) 保留 819 份原例，两代均通过 552 份必过语法和 386 份运行样例。[两份 decltype 反例的首错行](https://github.com/ht9-team/tinycpp/actions/runs/52988349319/job/164064366591) 与两套参考一致。[内存检测](https://github.com/ht9-team/tinycpp/actions/runs/52988349319/job/164064366512) 通过 30 万次编译和 98 类各千轮失败恢复。制品保留至 2027-03-31。
- 2026-12-31　0.275.0 支持函数模板尾置返回类型替换、全局类纯右值初始化和 SysV 聚合变参。[提交 `692137e` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52982428107)。四组运行用例在 TinyCPP、G++、Clang++ 下均通过，聚合变参九种跨编译器组合均通过。Ninja 和 Unix Makefiles 均验证安装客户端导入静态库中的 reading_value 实例。常规自举的第二、三代逐字节一致，隔离自举的种子和两次重建也逐字节一致。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52982428107/artifacts/18336778394) 普通静态版增加 8 KiB 至 1,503,400 字节，独立版增加 12 KiB 至 2,162,688 字节，均未压缩。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52982428107/artifacts/18336409988) 涵盖 819 份 GCC 原例。两代 TinyCPP 各通过 552 份必过语法和 386 份运行样例。两份反例的[合法前缀和首个错误声明](https://github.com/ht9-team/tinycpp/actions/runs/52982428107/job/164044603908) 均符合预期。内存检测通过 30 万次编译和 96 类各千轮失败恢复。制品保留至 2027-03-31。

- 2026-12-31　0.274.0 支持用 decltype 指定基类、构造初始化目标、成员指针所属类和显式转换类型。[提交 `a195786` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52976917396)。TinyCPP 和 Clang++ 通过花括号基类初始化原例，G++ 仅通过单列的圆括号对照。Ninja 与 Unix Makefiles 安装客户端均运行通过，未求值的工厂未产生重定位。常规自举的第二、三代逐字节一致，隔离自举的种子和两次重建也逐字节一致。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52976917396/artifacts/18335453002) 普通静态版保持 1,495,208 字节，独立版增加 4 KiB 至 2,150,400 字节，均未压缩。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52976917396/artifacts/18335916007) 新增 14 份四方运行通过的 GCC 正例和 10 份共同拒绝的反例。两代 TinyCPP 各通过 552 份必过语法和 386 份运行样例。内存检测通过 30 万次编译和 94 类各千轮失败恢复。制品保留至 2027-03-31。

- 2026-12-31　0.273.0 支持共享虚基类的继承构造、无参调用和省略实参求值。[提交 `6a8bdf4` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52970544403)。TinyCPP 和 Clang++ 通过重叠模板原例，G++ 拒绝原例后通过单独的 Root(long) 对照。Ninja 与 Unix Makefiles 安装后均验证普通及共享基类构造。两条自举路径分别逐字节一致。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52970544403/artifacts/18332218561) 普通静态版增加 4 KiB 至 1,495,208 字节，独立版增加 8 KiB 至 2,146,304 字节，均未压缩。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52970544403/artifacts/18332936902) 新增的 15 份 GCC 原例中，10 份共同接受（含 9 份四方运行通过）、4 份共同拒绝，inh-ctor30.C 单列参考分歧。两代 TinyCPP 各通过 538 份必过语法和 372 份运行样例。内存检测通过 30 万次编译和 92 类各千轮失败恢复。制品保留至 2027-03-31。

- 2026-12-31　0.272.0 增加直接基类构造函数继承、构造模板和基类包转发。[提交 `57a452c` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52963341572)。三个程序通过 TinyCPP、G++ 和 Clang++ 运行对照及独立版打包检查，18 个反例通过拒绝测试。Ninja 与 Unix Makefiles 均核对 Origin 基类构造入口的定义与客户端引用，完成安装后运行。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52963341572/artifacts/18329663022) 普通静态版增加 4 KiB 至 1,491,112 字节，独立版增加 16 KiB 至 2,138,112 字节，均未压缩。stage2 与 stage3 逐字节一致，独立种子及两代重建逐字节一致。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52963341572/artifacts/18330665171) 新增 8 份四方运行通过及 5 份共同拒绝的 GCC 继承构造用例。两代 TinyCPP 各通过 528 份必过语法和 363 份运行样例。内存检测通过 30 万次编译和 90 类各千轮失败恢复。制品保留至 2027-03-31。

- 2026-12-31　0.271.0 支持 using 引入基类成员函数模板、混合静态和非静态重载、目标指针推导及结构化绑定。[提交 `f054bc4` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52959818496)。TinyCPP 与 Clang++ 均通过三个程序和 22 个反例。G++ 在两份程序中拒绝公开引入的 protected 模板取址，公开基类对照运行通过，另接受两个私有引入反例。Ninja 与 Unix Makefiles 均核对两个 Threshold::normalize 弱定义和对应客户端导入，完成安装后运行。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52959818496/artifacts/18327428617) 普通静态版仍为 1,487,016 字节，独立版增加 12 KiB 至 2,121,728 字节，均未压缩。stage2 与 stage3 逐字节一致，独立种子及两代重建逐字节一致。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52959818496/artifacts/18328780333) 确认两版各通过 520 份必过语法和 355 份运行样例。内存检测通过 30 万次编译和 88 类各千轮失败恢复。制品保留至 2027-03-31。

- 2026-12-31　0.270.0 增加泛型 Lambda 的 using 重载、指针模式、尾置返回类型替换和回调目标推导。[提交 `f090662` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52955802958)。三个程序通过 TinyCPP、G++、Clang++ 对照和打包后运行，18 个反例均被拒绝，未选中实现没有留下辅助函数重定位。Ninja 与 Unix Makefiles 均核对 visit_sample 的弱定义和客户端导入，完成安装后运行。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52955802958/artifacts/18327235268) 普通静态版 1,487,016 字节，独立版 2,109,440 字节，各增加 4 KiB，均未压缩。stage2 与 stage3 逐字节一致，独立种子及两代重建逐字节一致。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52955802958/artifacts/18325887919) 确认两版各通过 520 份必过语法和 355 份运行样例。内存检测通过 30 万次编译和 86 类各千轮失败恢复。制品保留至 2027-03-31。

- 2026-12-31　0.269.0 支持用 using 合并静态与实例重载、多层导入取址，以及混合有捕获和无捕获的非泛型 Lambda。[首轮](https://github.com/ht9-team/tinycpp/actions/runs/52951289771) 暴露空基类复制覆盖前一个基类数据的问题。[修复提交 `fe4c69b` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52952028307)。三组程序通过三方运行与打包复测，另验 15 个反例。Ninja 和 Unix Makefiles 均验证安装后 Adjustment 的两个重载符号并运行客户端。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52952028307/artifacts/18324752212) 普通静态版保持 1,482,920 字节，独立版增加 4 KiB 至 2,105,344 字节，均未压缩。stage2 与 stage3 逐字节一致，独立种子与两代重建逐字节一致。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52952028307/artifacts/18325870235) 确认两版各通过 520 份必过语法和 355 份运行样例。内存检测通过 30 万次编译和 84 类各千轮失败恢复。制品保留至 2027-03-31。

- 2026-12-31　0.268.0 支持多个固定非类型参数、尾包及按位置匹配的值包偏特化。[提交 `596e823` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52947318573)。三组新程序通过打包后运行，TinyCPP 和 G++ 均拒绝 21 个反例。Clang++ 将 long 匹配到 int 偏特化的差异分别在运行与诊断测试中记录，见[规则与首轮对照](docs/architecture.md#多个非类型参数和尾包)。Ninja 和 Unix Makefiles 均核对 weighted 的两份弱定义和导入并运行客户端。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52947318573/artifacts/18323685622) 普通静态版增加 8 KiB 至 1,482,920 字节，独立版增加 16 KiB 至 2,101,248 字节，均未压缩。stage2 与 stage3 逐字节一致，独立种子及两代重建逐字节一致。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52947318573/artifacts/18323422586) 确认两版各通过 520 份必过语法和 355 份运行样例，GCC nontype-auto9.C 已通过四方语法检查。内存检测通过 30 万次编译和 82 类各千轮失败恢复。制品保留至 2027-03-31。

- 2026-12-31　0.267.0 增加回调字段初始化、闭包重载、参数包后的默认类型和聚合展开。[提交 `869f059` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52943139289)。[首轮](https://github.com/ht9-team/tinycpp/actions/runs/52942461766) 暴露了构造初值中 Lambda 语句的分号和聚合中的实参展开问题。修复后，三个新增程序通过三编译器对照及打包后运行，19 个反例被拒绝，Ninja 与 Unix Makefiles 均通过安装后回调测试。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52943139289/artifacts/18319869256) 普通静态版保持 1,474,728 字节，独立版增加 8 KiB 至 2,084,864 字节，均未压缩。stage2 与 stage3 逐字节一致，独立种子与两代重建逐字节一致。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52943139289/artifacts/18322305157) 确认两版各通过 519 份必过语法和 355 份运行样例，GCC lambda-conv10.C、lambda-conv12.C 均通过语法检查。内存检查通过同进程 30 万次编译与 79 类各千轮失败恢复。制品保留至 2027-03-31。

- 2026-12-31　0.266.0 增加类模板的类外构造、析构、默认化和运算符定义，按需推导普通成员的返回类型。[提交 `a2a8efe` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52938879157)。新增三组运行样例和 18 个反例。根据[首轮对照](https://github.com/ht9-team/tinycpp/actions/runs/52937978696)修正对重载集取地址时漏查候选返回表达式的问题。ELF 验证 14 个跨文件导入以及未选中重载的链接隔离，Ninja 和 Unix Makefiles 均验证安装后 Interval 的三个成员。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52938879157/artifacts/18319067032) 普通静态版 1,474,728 字节，独立版 2,076,672 字节，均未压缩。stage2 与 stage3 逐字节一致，独立种子与两代重建逐字节一致。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52938879157/artifacts/18319701405) 确认两版各通过 517 份必过语法和 355 份运行样例。内存检查通过同进程 30 万次编译与 76 类各千轮失败恢复。制品保留至 2027-03-31。

- 2026-12-31　0.265.0 支持整类 extern template、静态数据、构造、析构、转换和调用运算符的显式实例化。[提交 `4fc3fb0` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52934575804)。双文件测试核对 10 个导入、缺失静态数据定义、双向链接和本地成员模板。10 个反例由 TinyCPP 与 G++ 拒绝，Clang++ 接受其中一项类型不匹配声明。Ninja 和 Unix Makefiles 均验证安装后共享存储。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52934575804/artifacts/18317604022) 普通版 1,470,632 字节，独立版 2,072,576 字节，均未压缩。stage2 与 stage3 逐字节一致，独立种子与两代重建逐字节一致。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52934575804/artifacts/18317612711) 记录两版各通过 517 项必过语法与 355 项运行测试。内存检测通过同进程 30 万次编译和 73 类各千轮错误恢复。制品保留至 2027-03-31。
- 2026-12-31　0.264.0 增加一元模板模板参数、函数模板多类型推导及普通成员显式实例化。[提交 `2893a3e` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52929403183)。四组新例通过三编译器对照及打包后运行，25 个新增非法程序被拒绝。Ninja 和 Unix Makefiles 均验证安装归档中两种模板实参的独立导出，双文件回归核对 15 个导入及两种链接顺序。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52929403183/artifacts/18315402139) 普通静态版 1,470,632 字节，独立版 2,068,480 字节，均未压缩。stage2 与 stage3 逐字节一致，独立种子和两代重建逐字节一致。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52929403183/artifacts/18316250647) 确认四方接受 constexpr-array17.C、拒绝 typeid3.C。两版各通过 517 份语法必过项和 355 份运行样例。内存检测通过同进程 30 万次编译与 71 类各千轮错误恢复。制品链接受 Actions 保留期限制。

- 2026-12-31　0.263.0 增加主类模板的类外成员模板定义与类模板友元。[提交 `3fa881b` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52921862509)。新增三组样例通过三编译器对照和打包后运行，新增 12 个拒绝用例。Ninja 与 Unix Makefiles 均验证了 Range 的成员模板实例从安装后静态库导入。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52921862509/artifacts/18312257154) 中普通静态版 1,466,536 字节，独立版 2,048,000 字节，均未压缩。stage2 与 stage3 逐字节一致，独立种子和两代重建逐字节一致。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52921862509/artifacts/18312332396) 记录两版各通过 516 份语法必过项和 355 份运行样例，含 GCC inherit/protected1.C。内存检测通过同进程 30 万次编译与 67 类各千轮错误恢复。制品链接受 Actions 保留期限制。

- 2026-12-31　0.262.0 增加多态字面类的常量构造与静态虚表重定位。[提交 `1ec26f9` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52918172210)。两个测试文件分别生成 4 条与 6 条虚表重定位，无动态启动项。三套编译器的 9 种虚调用交叉链接组合均通过，Ninja 和 Unix Makefiles 也已验证静态库客户端。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52918172210/artifacts/18310893464) 中普通静态版 1,462,440 字节，独立版 2,031,616 字节，均未压缩。stage2 与 stage3 逐字节一致，独立种子和两代重建逐字节一致。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52918172210/artifacts/18310724839) 记录两版各通过 515 份语法必过项和 354 份运行样例，含 GCC constexpr-virtual3.C。内存检测通过同进程 30 万次编译与 65 类各千轮错误恢复。制品链接受 Actions 保留期限制。

- 2026-12-31　0.261.0 支持类内静态初始化的 Lambda 查找、常量查表、临时对象与次基类字段写回，以及非虚基类下转。GCC constexpr-lambda27.C 原例和运行驱动通过。[提交 `fe1899a` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52914571047)。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52914571047/artifacts/18309865521) 中普通静态版 1,462,440 字节，独立版 2,027,520 字节，均未压缩。stage2 与 stage3 逐字节一致，独立种子和两代重建逐字节一致。Ninja 与 Unix Makefiles 均通过静态库和增量客户端验证。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52914571047/artifacts/18308918186) 记录两版各通过 514 份语法必过项和 353 份运行样例。同进程 30 万次编译与 64 类各千轮错误恢复通过。制品链接受 Actions 保留期限制。

- 2026-12-31　0.260.0 增加类模板成员按需实例化、函数模板默认值按需替换、变量模板直接初始化、嵌套列表元素构造和常量子对象复制。GCC nontype-auto7.C、nullptr23.C 与 nullptr30.C 均通过语法和运行验证。[提交 `00c494c` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52911339090)。[Linux 制品](https://github.com/ht9-team/tinycpp/actions/runs/52911339090/artifacts/18307663626) 中普通静态版 1,458,344 字节，独立版 2,019,328 字节，均未压缩。stage2 与 stage3 逐字节一致，独立种子和两代重建逐字节一致。Ninja 与 Unix Makefiles 均通过静态库和客户端验证。[对照报告](https://github.com/ht9-team/tinycpp/actions/runs/52911339090/artifacts/18307448058) 记录两版各通过 513 份语法必过项和 352 份运行样例。同进程 30 万次编译与 62 类各千轮错误恢复通过。制品链接受 Actions 保留期限制。

- 2026-12-31　0.259.0 增加依赖类型的成员函数指针实参、默认值、偏特化和无参成员函数推导。GCC nullptr40.C、nullptr41.C 与 noexcept-type24.C 均通过语法和运行检查。[提交 `32e33a6` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52905424947)。未压缩普通静态版 1,458,344 字节，独立版 2,011,136 字节。stage2 与 stage3 逐字节一致，独立种子和两代重建逐字节一致。Ninja 与 Unix Makefiles 均通过静态库和客户端验证。两版各通过 510 份语法必过项和 349 份运行样例，同进程 30 万次编译与 60 类各千轮错误恢复通过。

- 2026-12-31　0.258.0 增加函数模板双包、类型列表和数组按位置展开，以及省略逗号的 C 可变参数。新增 GCC fold10.C 的语法和执行对照，以及两组错误恢复。[提交 `bc7fd40` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52902300431)。未压缩普通静态版 1,450,152 字节，独立版 1,990,656 字节。stage2 与 stage3 逐字节一致，独立种子和两代重建逐字节一致。Ninja 与 Unix Makefiles 均通过静态库和客户端验证。两版各通过 507 份语法必过项和 346 份运行样例，同进程 30 万次编译与 58 类各千轮错误恢复通过。

- 2026-12-31　0.257.0 新增泛型 Lambda 捕获包同步展开、整数折叠形参替换和显式模板调用的类列表实参。将 GCC fold-lambda4.C、fold-mangle.C 纳入必过清单，新增两类同进程失败恢复。[提交 `8cc1a2c` 七项验收通过](https://github.com/ht9-team/tinycpp/actions/runs/52898902424)。未压缩的普通静态版 1,446,056 字节，独立版 1,982,464 字节。stage2 与 stage3 逐字节一致，独立种子和两代重建逐字节一致。Ninja 与 Unix Makefiles 的静态库和客户端测试通过。两版各通过 506 份语法必过项与 345 份运行样例，同进程 30 万次编译及 56 类各千轮恢复通过。

- 2026-12-31　0.256.0 补充函数模板非推导上下文、非类型实参表达式、移动与转发。新增两组失败恢复和 GCC nullptr44.C、constexpr-array-ptr8.C。[首轮对照](https://github.com/ht9-team/tinycpp/actions/runs/52895321787) 发现三方均拒绝的歧义重载以及宿主对类型内建函数的依赖，已把歧义用例列为反例并拆出引用特征。[提交 `d84093d` 七项复验通过](https://github.com/ht9-team/tinycpp/actions/runs/52895898947)。普通版 1,446,056 字节，独立版 1,978,368 字节，均为未压缩静态文件。stage2 与 stage3 一致，独立种子和两代重建也逐字节一致。Ninja 和 Unix Makefiles 均完成了静态库显式实例化及客户端链接。两版各通过 504 份语法必过项和 344 份运行用例。同进程 30 万次编译、54 类各千轮恢复以及精简库转发和容器内存检查通过。

- 2026-12-31　0.255.0 增加嵌套模板类型推导、索引加类型包和成对展开，纳入 GCC variadic9.C 与 decomp28.C。[首轮](https://github.com/ht9-team/tinycpp/actions/runs/52875458245) 在后者的 tuple<T> 函数形参处失败，补充固定长度匹配与重载偏序后，[七项复验全部通过](https://github.com/ht9-team/tinycpp/actions/runs/52877725491)。提交 `74b44cf` 的普通版为 1,441,960 字节，独立版为 1,970,176 字节，均未使用 UPX。stage2 与 stage3 一致，独立种子与两代重建结果也逐字节一致。Ninja 和 Unix Makefiles 验证了跨静态库的实例共享与隔离，同进程 30 万次编译和 52 类各千轮恢复通过。两版均通过 502 份必过语法样例及 343 份运行样例，调查中尚不支持的样例从 29 份降至 27 份。

- 2026-12-31　[0.254.0 结构化绑定限定、未完成返回类型和 ELF 弱符号验收](https://github.com/ht9-team/tinycpp/actions/runs/52871817989) 七项通过。提交 `0afb337` 的静态 CLI 为 1,437,864 字节，独立版为 1,949,696 字节。独立种子和两代重建结果逐字节一致。两个 CMake 生成器、三编译器语言对照、强弱符号顺序和可选引用、30 万次编译及 50 类各千轮恢复通过。两版均通过 500 份 GCC 必过源码和 341 份运行样例。767 份调查中四方共同接受 498 份、共同拒绝 202 份，参考分歧 38 份，尚不支持 29 份。

- 2026-12-31　[0.253.0 前置声明、全局限定名和类模板指针查询验收](https://github.com/ht9-team/tinycpp/actions/runs/52868630772) 七项通过。提交 `d271171` 的静态 CLI 为 1,437,864 字节，独立版为 1,945,600 字节，各比上一版增加 4 KiB。独立种子和两代重建结果逐字节一致。九种交叉链接、两种 CMake 生成器、八个反例、30 万次编译及 48 类各千轮恢复通过。两版均通过 GCC 495 份必过语法样例和 336 份运行样例。767 份调查中四方共同接受 493 份、共同拒绝 202 份，参考分歧 38 份，尚不支持 34 份。

- 2026-12-31　[0.252.0 非类型实参与模板形参推导验收](https://github.com/ht9-team/tinycpp/actions/runs/52865281618) 七项通过。提交 `3f8cc12` 的静态 CLI 为 1,433,768 字节，独立版为 1,941,504 字节。独立种子和两代重建结果逐字节一致，Ninja 和 Unix Makefiles 均通过增量构建和迁移检查。三个新程序、七个编译反例、30 万次编译及 1,000 轮模板身份失败恢复通过。普通版和独立版各通过 491 份必过语法样例和 334 份运行样例。767 份 GCC 调查中四方共同接受 489 份、共同拒绝 202 份，参考编译器存在分歧 38 份，尚不支持 38 份。

- 2026-12-31　[0.251.0 精简 map、谓词和行输入验收](https://github.com/ht9-team/tinycpp/actions/runs/52862541535) 七项通过。提交 `1cd8f25` 的静态 CLI 为 1,429,672 字节，独立版为 1,921,024 字节，独立种子和两代重建结果逐字节一致。普通版和独立版各通过 488 份必过语法样例及 334 份运行样例。767 份 GCC 调查中四方共同接受 486 份、共同拒绝 202 份，参考编译器存在分歧 38 份，尚不支持 41 份。宿主容器内存检测和 30 万次编译通过。
  - 增加五个运行程序、四个编译反例、宿主内存检测以及独立版检查。将 init-statement6.C 加入必过语法清单，门槛提高至 488。[首轮检查](https://github.com/ht9-team/tinycpp/actions/runs/52860581252) 的谓词和行输入通过，三个容器程序均在 std::swap 处失败。修正直接成员与命名空间同名时的解析，增加独立的名字查找用例和交换非空树与空树的回归。[第二轮检查](https://github.com/ht9-team/tinycpp/actions/runs/52861820570) 通过成员查找、树顺序、综合输入和宿主容器内存检测。补充 constexpr 引用与指针参数、命名空间混合声明列表和四个拒绝用例。
- 2026-12-31　[0.250.0 运算符导入验收](https://github.com/ht9-team/tinycpp/actions/runs/52857360667) 七项通过。静态 CLI 1,429,672 字节，独立版 1,916,928 字节。两代各通过 334 份运行样例，30 万次编译和 46 类各 1,000 轮失败恢复通过。

- 2026-12-31　[0.250.0 首轮](https://github.com/ht9-team/tinycpp/actions/runs/52856744754) 新增自研程序和 GCC 驱动在普通版、G++、Clang++ 上均运行通过。既有反例发现 auto 取址过早排除静态函数。改为只在目标为成员函数指针时排除，另加两组导入重载的歧义反例。

- 2026-12-31　基类运算符与转换函数（in progress，0.250.0）。支持转换函数包、普通运算符导入、成员取址和类模板转换函数类外定义。增加 13 个反例及第 46 类恢复检查。GCC using-variadic3.C 加入语法及运行清单，门槛升至 487 和 334。
- 2026-12-31　[0.249.0 数组参数包验收](https://github.com/ht9-team/tinycpp/actions/runs/52853754155) 七项通过。静态 CLI 1,425,576 字节，独立版 1,908,736 字节。两代各通过 333 份运行样例，30 万次编译和 45 类各 1,000 轮失败恢复通过。

- 2026-12-31　[0.249.0 首轮](https://github.com/ht9-team/tinycpp/actions/runs/52852992404) GCC 原例独立运行通过。自研用例发现常量求值仅允许返回标量引用。扩展到非联合记录左值引用，增加地址、越界与局部对象生命周期检查。

- 2026-12-31　数组参数包（in progress，0.249.0）。扩展聚合对象、指针及推导界限，增加 5 个拒绝用例和第 45 类恢复检查。将 GCC constexpr-initlist9.C 纳入语法、运行清单，门槛分别提高到 486 和 333。
- 2026-12-31　[0.248.0 分配函数验收](https://github.com/ht9-team/tinycpp/actions/runs/52849708483) 七项通过。静态 CLI 1,421,480 字节，独立版 1,908,736 字节。两代各通过 332 份运行样例，30 万次编译和 44 类各 1,000 轮失败恢复通过。

- 2026-12-31　[0.248.0 首轮](https://github.com/ht9-team/tinycpp/actions/runs/52847923284) 自举、跨文件替换和内存检查通过。GCC delete4.C 发现平凡默认初始化遗漏私有释放函数检查。分离查找与清理生成，补充四个访问反例及显式全局限定运行验证。

- 2026-12-31　动态分配重载与替换（in progress，0.248.0）。拆分单对象和数组存储，新增定位数组、nothrow、类内带大小释放及第 44 类恢复检查。GCC init/new5.C、new11.C、delete2.C 纳入语法和运行清单，门槛分别为 485 份和 332 份。
- 2026-12-31　[0.247.0 静态回调验收](https://github.com/ht9-team/tinycpp/actions/runs/52844510260) 七项通过。静态 CLI 1,421,480 字节，独立版 1,888,256 字节。两代均通过 329 份 GCC 运行样例，完成 30 万次编译及 43 类各 1,000 轮失败恢复。

- 2026-12-31　类模板静态回调和默认成员（in progress，0.247.0）。新增跨文件运行用例、11 个拒绝用例及第 43 类恢复检查。将 GCC lambda-conv7.C 和 lambda-conv13.C 纳入语法与运行门槛，分别增至 482 份和 329 份。
- 2026-12-31　[0.246.0 volatile 限定验收](https://github.com/ht9-team/tinycpp/actions/runs/52840805341) 七项通过。静态 CLI 1,417,384 字节，独立版 1,880,064 字节。四方各通过 31,544 条类型断言，完成 30 万次编译及 42 类各 1,000 轮失败恢复。

- 2026-12-31　volatile 对象和成员函数（in progress，0.246.0）。增加 21 个拒绝用例、九种混合链接、第 42 类恢复检查和 480 组类型组合。GCC covariant7.C、covariant21.C 纳入必过与运行清单，门槛分别为 480 和 327 份。
- 2026-12-31　[0.245.0 成员指针推导验收](https://github.com/ht9-team/tinycpp/actions/runs/52837178894) 七项通过。静态 CLI 1,413,288 字节，独立版 1,867,776 字节。四方各通过 29,048 条类型断言，完成 30 万次编译及 41 类各 1,000 轮失败恢复。
- 2026-12-31　[0.245.0 第二轮](https://github.com/ht9-team/tinycpp/actions/runs/52834618768) 自举和 325 份 GCC 运行样例通过。新增分解用例中的函数类型别名经 G++ 13.3 组合为成员指针后丢失引用限定，改为直接声明成员指针，保留全部 144 组和 720 条断言。
- 2026-12-31　[0.245.0 首轮](https://github.com/ht9-team/tinycpp/actions/runs/52834060220) 的成员指针调用通过，G++ 在语法检查中接受了后续声明才指定删除的函数模板。按 C++17 [dcl.fct.def.delete] 保留 TinyCPP 和 Clang 的拒绝要求，单列这一项 G++ 差异。
- 2026-12-31　成员函数指针的参数包推导（in progress，0.245.0）。新增 11 个拒绝用例、144 组签名分解和第 41 类恢复检查。将 GCC ref-qual14.C 及 noexcept-type26.C 纳入必过与执行清单，门槛增至 478 份和 325 份。
- 2026-12-31　[0.244.0 隐式移动验收](https://github.com/ht9-team/tinycpp/actions/runs/52829365337) 七项通过。Linux 静态 CLI 1,409,192 字节，独立自举版 1,855,488 字节。30 万次编译及 40 类各 1,000 轮失败恢复通过。Clang 对 move-return3.C 选择 const 复制的差异单列。
- 2026-12-31　[隐式移动首轮](https://github.com/ht9-team/tinycpp/actions/runs/52828573036) 中普通版和 G++ 通过，Clang 在复制回退和模板转发的合并检查中返回 8。拆分退出码，并对 Clang 的 move-return3.C 单独记录是否选中 const 引用构造函数。两代 TinyCPP 均须原样链接并正常退出。
- 2026-12-31　返回值的隐式移动（in progress，0.244.0）。增加 9 个拒绝用例，第 40 类失败恢复，GCC move-return1 至 5 及 elision_conv.C，补齐 ref-qual19、20 的 utility 路径。语法调查 767 份，必过 476 份，运行门槛 323 份。
- 2026-12-31　[0.243.0 重载取址验收](https://github.com/ht9-team/tinycpp/actions/runs/52825316110) 七项通过。overload5.C 及其余新驱动均通过，独立自举文件 1,851,392 字节。30 万次编译和 39 类各 1,000 轮失败恢复通过。
- 2026-12-31　静态与非静态普通成员重载（in progress，0.243.0）。[首轮对照](https://github.com/ht9-team/tinycpp/actions/runs/52821993407) 在 GCC template/overload5.C 的异参声明处失败。按显式参数匹配类外定义，复用调用排序与目标类型取址。增加 7 个拒绝用例，覆盖同参声明、缺少对象、歧义和访问权限。保留原必过项，并为 overload5.C 增加运行驱动，门槛升至 318 份。
- 2026-12-31　重载函数取址（in progress，0.243.0）。普通和成员函数模板实例名编码返回类型。增加 19 个拒绝用例、第 39 类失败恢复和五份 GCC 原例，语法调查 761 份，必过清单 469 份，运行门槛 317 份。
- 2026-12-31　[限定转换和类模板成员验收](https://github.com/ht9-team/tinycpp/actions/runs/52817402823) 通过七项作业，自举一致，两代均通过 313 份 GCC 运行用例。
- 2026-12-31　限定转换及类模板成员（in progress，0.242.0）。增加类外成员按需实例化、转换函数取址和基类限定调用。外部语法调查 756 份，必过 462 份，运行门槛 313 份。增加 13 个拒绝用例与第 38 类失败恢复。
- 2026-12-31　[转换模板和类按值返回验收](https://github.com/ht9-team/tinycpp/actions/runs/52813728417) 通过七项作业，elide7.C 按预期被拒绝，三阶段和独立自举逐字节一致。
- 2026-12-31　[转换模板首轮对照](https://github.com/ht9-team/tinycpp/actions/runs/52811586972) 通过自举、三方样例和 37 类错误恢复。外部 elide7.C 暴露直接初始化误选构造函数的问题。统一比较源对象的绑定代价，增加只读和可写路径的运行对照、删除与歧义反例。
- 2026-12-31　转换函数模板与类按值返回（in progress）。新增 11 份 GCC template 原例、17 个拒绝用例和第 37 类失败恢复。语法调查扩展到 755 份，必过清单 456 份，运行门槛 309 份。
- 2026-12-31　引用转换（implemented，CI 52807808454）。复用普通引用返回的值类别和符号编码，测试跨文件写回、重载、显式转换与类模板移动，加入九个反例和第 36 类失败恢复。新增 GCC cpp1z/elide3.C 语法门槛，共 452 份，运行门槛仍为 307 份。
- 2026-12-31　[指针转换对照](https://github.com/ht9-team/tinycpp/actions/runs/52803303115) 的 ABI 和构造析构计数通过。G++ 接受返回 nullptr_t 的转换函数隐式传给 bool 的代码，按 N4659 将传参和直接初始化分别验收，保留 TinyCPP 的传参诊断。
- 2026-12-31　[用户转换首轮](https://github.com/ht9-team/tinycpp/actions/runs/52802583329) 通过九种混合链接与两个 GCC 原例的独立运行。修正测试对普通包装对象的错误解引用，保留对应拒绝用例，另用隐式指针转换验证解引用、索引写回和指针运算。
- 2026-12-31　用户定义转换和转换构造函数（implemented，CI 52804208285）。增加九种链接组合、14 个反例及第 35 类失败恢复。把上轮额外通过的 decomp50.C 和本轮 nullptr33.C、nullptr34.C 加入固定清单，语法门槛为 451 份，运行门槛为 307 份。
- 2026-12-31　[运算符模板首轮对照](https://github.com/ht9-team/tinycpp/actions/runs/52798935778) 的三方运行示例通过。G++ 接受仅声明的错误后置自增模板。保留 TinyCPP 的声明诊断，增加调用反例和合法后置自增运行检查。
- 2026-12-31　运算符模板与双类型推导（implemented，CI 52799479773）。增加第 34 类错误恢复、九个拒绝用例、开发包运行对照和 GCC fold8.C 的补充驱动。语法清单增至 448 份，运行门槛增至 305 份。
- 2026-12-31　修正 constexpr 构造函数对遗漏成员指针的诊断。[首轮对照](https://github.com/ht9-team/tinycpp/actions/runs/52794440760) 的混合链接和三份 GCC 语法探针通过，反例发现生成的空值掩盖了源码遗漏。保留原反例，补充数据成员指针、类内默认值和显式空初始化。
- 2026-12-31　静态常量记录、类外冗余声明和成员函数指针字段（implemented，CI 52795413840）。新增第 33 类恢复测试、九个拒绝用例和跨编译器调用。加入上轮通过的 alignas3.C 和 constexpr-initlist.C，以及 constexpr-ptrmem2.C 至 4.C。验收要求 447 份语法输入和 304 份运行样例。
- 2026-12-31　依赖返回类型、条件重载和双类型偏特化（implemented，CI 52790879899）。加入第 32 类错误恢复。将 GCC nullptr14、16、18、39 加入语法和运行门槛，分别要求 442 和 301 份。
- 2026-12-31　模板定义时的类型别名可见性（implemented，CI 52786714574）。[首次分配异常验证](https://github.com/ht9-team/tinycpp/actions/runs/52785622387) 通过新增分配用例，随后在 nested.cpp 中发现较晚声明的 std::size_t 遮蔽了 array 定义时的全局类型。保留原包含顺序，增加不同宽度类型的[独立对照](tests/cxx17/using-list.cpp)。
- 2026-12-30　动态分配和定位构造异常清理（implemented，CI 52786714574）。复用回退链和逆序析构循环，加入第 31 类失败恢复。将 typeid10.C 纳入 438 份语法必过清单。
- 2026-12-30　类型检查失败时抛出标准异常（implemented，[CI 52781889386](https://github.com/ht9-team/tinycpp/actions/runs/52781889386)）。增加第 30 类错误恢复及静态库和制品测试。将已通过的 elide1.C 纳入 437 份必过清单。
- 2026-12-30　类异常对象与函数 try 块（implemented，[CI 52777734266](https://github.com/ht9-team/tinycpp/actions/runs/52777734266)）。加入第 29 类错误恢复、GCC noexcept-type8 和 elide1 运行用例。[首次对照](https://github.com/ht9-team/tinycpp/actions/runs/52777046151) 中 G++ 接受空 try 块后的已删除复制构造捕获，仅单列这条参考分歧，保留 TinyCPP 和 Clang 的拒绝要求。将上一批新增的七份共同接受项纳入 436 份必过清单。
- 2026-12-30　首批原生异常处理（implemented，CI 52774159896）。加入 GCC nullptr21、nullptr35、covariant5、6、8、11 六份运行用例，加入第 28 类错误恢复及异常分配释放检查。将 thunk7 和 virtual8 纳入 429 份语法必过清单。
- 2026-12-30　显式析构与多级基类限定调用（implemented，CI 52769725418）。新增四份 GCC 运行样例、八个负例和第 27 类恢复检查。将上批新增的 23 份共同接受项纳入 427 份语法必过清单。虚继承扩展类型矩阵至 1,528 组。CI 52767736831 的四方类型断言通过，汇总时发现预期总数少计 48 条。改为每个类组合 15 条、总计 28,328 条，类型矩阵和 GCC 调查独立报告。
- 2026-12-30　虚继承（implemented，CI 52764907376）。新增八份 GCC 运行样例、十个负例和第 26 类失败恢复检查。将上批新增的五份共同接受项纳入 404 份语法必过清单。
- 2026-12-30　固定偏移协变返回（implemented，CI 52760387058）。增加 33 份 GCC inherit 输入、两个运行入口、CMake 静态库示例与次表生成后的错误恢复。前一批新增的七份源码已纳入 399 份必过清单。
- 2026-12-30　多态多重继承（implemented，CI 52758350895）。引入独立主次虚表、地址调整入口和基类路径描述符，增加四份 GCC 原例运行要求。将上一批新增通过的五份源码纳入 392 份必过清单。
- 2026-12-30　成员函数指针子集（implemented，CI 52754704240）。九组交叉链接、常量调用、模板实参、自举与失败恢复均通过。
- 2026-12-30　Linux 静态包新增空指针、using 和缓冲区示例，CI 从包内运行三组示例并核对格式化输出。
- 2026-12-30　显式 constexpr nullptr_t（implemented，CI 52747767384）。修复 GCC nullptr38.C 中全局空值经 void* 模板参数传递的声明检查，补充同类型函数返回和 GCC nullptr32.C 的构造函数运行验证。
- 2026-12-30　全局 using 声明和内存格式化（implemented，CI 52747767384）。支持从全局域导入并重新导出重载与类型，复用独立 printf 实现 sprintf、snprintf 与 va_list 版本。增加逐容量截断对照和 GCC nullptr20.C 的原入口。
- 2026-12-30　GCC 空指针专项（implemented，CI 52747767384）。加入全部 46 份编号样例和四份原入口执行，区分整数零字面量、字符零与 bool，增加失败后重新编译的内存检测。
- 2026-12-30　独立 nullptr_t 类型（implemented，CI 52744538135）。覆盖类型推导、重载、常量与非类型实参、转换副作用和 Itanium Dn 编码。新增九组跨编译器链接及四方类型断言。
- 2026-12-30　数组维数、长度与元素类型变换（implemented，CI 52742302498）。实现 rank、extent、remove_extent、remove_all_extents，新增 180 条四方静态断言，覆盖未知长度、常量元素和引用。
- 2026-12-30　按对象推导数组别名长度（implemented，CI 52741409774）。using 和 typedef 可声明未知边界数组，由每个对象的初值补全，保留原别名和其他声明的类型。
- 2026-12-30　类型类别与未知长度数组（implemented，CI 52741409774）。补充有符号、无符号、对象、数组和 void 判断，区分类型查询与完整存储要求，四方对照扩展到 1,390 组、每方 19,990 条静态断言。
- 2026-12-30　自引用重定位和动态数组错误恢复（implemented，CI 52741409774）。核对两代编译器生成的 1,765 条自引用重定位，新增越界和窄化失败恢复测试。
- 2026-12-30　动态数组列表初始化与不完整类的释放（implemented，CI 52738623599）。检查长度、初值顺序、窄化、参数包和尾部零值，接入 GCC init/delete1.C。
- 2026-12-30　静态常量对象自引用（implemented，CI 52737923411）。在最终地址初始化基类，保存 this 的行内位置并生成重定位，支持不同 const 限定的同类型元素指针相减，新增 GCC constexpr-array27.C 与指针生命周期反例。
- 2026-12-30　四方运行汇总（implemented，CI 52736476273）。在 Actions 和 gcc-execution-summary.json 分别列出成功运行数和参考分歧，逐项要求两代 TinyCPP 执行成功。
- 2026-12-30　已安装静态库中的成员模板实例（implemented，CI 52735055125）。CMake 独立客户端分别导入两个弱定义并本地实例化第三个重载，检查归档提取和增量编译。
- 2026-12-30　分配表达式的纯右值语义（implemented，CI 52735055125）。隐藏指针槽只供初始化使用，验证普通指针重载、引用模板、数组和非法左值绑定。
- 2026-12-30　成员函数模板偏序与实例隔离（implemented，CI 52735055125）。统一按对象和实参选择不同参数模式的成员模板，检查跨翻译单元 12 个显式实例符号。
- 2026-12-30　成员函数与同名模板重载（implemented，CI 52735055125）。处理对象限定、静态成员、显式模板实参和调用运算符，接入 GCC init/new9.C。
- 2026-12-30　decltype(auto) 非类型模板实参（implemented，CI 52733033053）。按实参区分常量值、静态对象与函数引用，涵盖依赖的默认实参和混合参数包，扩展类内成员返回值和函数引用调用。混合包单独核对 Clang++ 诊断。
- 2026-12-30　从类模板推导整数实参（implemented，CI 52731060202）。处理一元类模板的函数参数、decltype(I) 和 typename T::type，接入 GCC nontype-auto14.C 和 nontype-auto18.C。
- 2026-12-30　函数引用非类型模板参数（implemented，CI 52730227580）。支持函数引用声明、auto& 推导、函数类型别名、引用包和 noexcept 检查。
- 2026-12-30　成员调用运算符模板（implemented，CI 52729336329）。支持函数对象隐式调用、显式模板实参及按对象限定选择重载，接入 GCC nontype-auto22.C。
- 2026-12-30　对象引用非类型模板参数（implemented，CI 52728878634）。按静态存储对象的身份绑定固定引用、auto& 与 const auto&，支持类、函数和引用参数包，修复 auto 引用返回值被按值推导的问题。
- 2026-12-30　按函数签名推导显式特化（implemented，CI 52727062839）。按声明参数类型补齐省略的模板实参，筛选精确匹配并在可比的主模板模式间选择更特化者。
- 2026-12-30　自由函数模板显式特化（implemented，CI 52725474727）。按显式实参建立签名，分离特化声明与主模板实例，验证独立 constexpr、前置声明、地址和普通调用。
- 2026-12-30　数字字面量模板（implemented，CI 52724753231）。将原始拼写传给 char 非类型参数包，复用普通函数模板推导、实例缓存和常量求值。
- 2026-12-30　整数声明说明符顺序（implemented，CI 52723572487）。允许交换符号、宽度和基本类型的次序，补入 GCC udlit-namespace-using-directive.C 和八份非法字面量用例。
- 2026-12-30　自定义字面量（implemented，CI 52723572487）。实现整数、字符、字符串和原始数字拼写的后缀查找与调用，补入命名空间指令和指定运算符的 using 声明，加入 GCC udlit 用例及双向 ABI 验证。
- 2026-12-30　宽字符类型特征与解析状态恢复（implemented，CI 52721941634）。按指针层次、引用和枚举底层类型扩充到 1,054 个组合，每个编译器检查 9,512 项。另对无效代理码点和未闭合的多行原始字符串各反复恢复 1,000 次。
- 2026-12-30　宽字符、UTF-16 与 UTF-32（implemented，CI 52721941634）。加入独立类型、码元编码、整型提升、模板身份、Itanium 名称和只读段对齐，增加 GCC utf8-2.C、跨编译器链接及无效编码测试。
- 2026-12-30　CI 52718637145 中 G++ 接受了下一条语句读取已销毁临时对象的数组。将该反例加入生命周期差异组，仍要求两代 TinyCPP 和 Clang++ 拒绝。
- 2026-12-30　CI 52716833063 暴露临时对象的数组成员缺少存储身份。增加构造结果和函数返回值的同一完整表达式读取、越界及过期拒绝。CI 52718091942 中 G++ 接受超出 Unicode 范围的转义，单列其状态并保持 TinyCPP 和 Clang++ 的拒绝要求。
- 2026-12-30　UTF-8 字面量与原始字符串（implemented，CI 52718907360）。增加原始记号和续行恢复、Unicode 与十六进制转义、预处理前后 ELF 比较及两份 GCC 原例。精简实验性类型头复用自研 type_traits。
- 2026-12-30　常量变参调用与构造期间的对象复制捕获（implemented，CI 52718907360）。支持省略号函数及构造函数的常量调用，验证匿名实参副作用与非恒定参数拒绝，接入 GCC constexpr-initlist10.C 和 lambda-this3.C。
- 2026-12-30　常量闭包的局部对象借用与数组写回（implemented，CI 52716212496）。增加按引用捕获的常量模板实参、丢弃类返回值的调用、二维数组和字符成员写入、越界恢复，纳入 GCC constexpr-lambda24.C 和 constexpr-lambda28.C。
- 2026-12-30　静态数据成员对齐与字段属性（implemented，CI 52714738478）。传递类外定义和 inline 成员的对齐要求，交叉验证数据地址，并对 GCC alignas5.C 增加不同模板实参的布局驱动。
- 2026-12-30　独立匿名联合体和标量成员包展开（implemented，CI 52713699323）。支持块内和命名空间内部链接的共享存储，加入 GCC variadic-value1.C 及空包、单项、多项初始化回归。
- 2026-12-30　CI 52711119735 和 52712146522 发现无捕获 Lambda 按值复制回退及 new 头多余堆函数声明。恢复空闭包常量语义，按使用方拆分头文件依赖，新增独立制品定位构造及两组各 1,000 次错误恢复测试。
- 2026-12-30　单对象定位 new（implemented，CI 52712762290）。精简 new 头提供标准 void* 定位形式，支持类内定位重载、限定全局查找和分配失败跳过构造。增加 placement.cpp 及四份 GCC init 原例。
- 2026-12-30　静态类对象的常量指针与 void 条件表达式（implemented，CI 52712762290）。新增可写对象取址与读值检查、链式访问和越界反例。将 GCC constexpr-nullptr-1.C 和上轮新增通过的 variadic-init2.C 纳入运行矩阵。
- 2026-12-30　类模板静态数组重声明和包推导委托（implemented，CI 52710042888）。用 GCC constexpr-delegating2.C 和 constant-constructors.cpp 比较数组引用与类模板对象两条构造路径，验证多实例隔离、地址一致及运行期读取。
- 2026-12-30　CI 52708779333 中 Clang++ 将模板内推断长度的静态数组视为未知边界。pack-bound.cpp 保留原断言，class-packs.cpp 另用显式长度供三方测试。
- 2026-12-30　局部静态数组与参数包展开（implemented，CI 52709129350）。标量数组按包长推断元素数，支持成员模板与外层类模板同步展开。新增 GCC 两份变参初始化调查及跨翻译单元静态数组写回检查。
- 2026-12-30　CI 52702686299 中 G++ 拒绝了只初始化部分标量的非平凡默认化构造函数。保留该输入作反例，给正例的全部字段提供默认值。
- 2026-12-30　CI 52706916142 中 G++ 接受了函数返回已离开作用域的局部数组并静态断言等于空指针。加入已有的生命周期差异组，要求 TinyCPP 和 Clang++ 拒绝，保留 G++ 实际状态。
- 2026-12-30　空指针常量传播（implemented，CI 52707953168）。在函数参数、赋值、返回和布尔条件中区分空值与未知地址。扩展八份 GCC 专项文件及两组各 1,000 次重定位和栈帧错误恢复。
- 2026-12-30　常量指针成员（implemented，CI 52706102546）。支持指向静态存储的标量指针成员、构造期重新赋值及嵌套对象复制。加入 GCC constexpr-array28.C 的运行驱动，检查四个元素的字符串地址。
- 2026-12-30　静态数组地址与常量指针表（implemented，CI 52705356168）。允许对可写全局数组的地址求值，禁止读取内容。按元素保留行范围、空指针和 ELF 重定位，加入 GCC constexpr-array-ptr9.C 的四方测试。
- 2026-12-30　自动对象扩展对齐（implemented，CI 52704216188）。x86-64 按函数内最强请求对齐到最高 4096 字节，保留原栈参数地址。接入 GCC alignas17.C、递归和返回大对象的交叉链接及 va_start 回归。
- 2026-12-30　默认构造目标的值初始化（implemented，CI 52703406687）。区分空括号值初始化和无初值的默认初始化，接入 GCC 的三份 constexpr-delegating 专项用例。新增委托环和嵌套数组跨行下标两组各 1,000 次失败恢复及 ELF 逐字节对比。
- 2026-12-30　委托构造函数（implemented，CI 52702020788）。在同一个 this 上按重载规则调用目标构造函数，只初始化一次成员，检查重复初始化和委托环。
- 2026-12-30　CI 52700939717 中数组元素类型与常量 get 通过，结构化绑定报 missing get。改为从类模板的原始声明查找自由 get，使用独立命名空间和逆序取值回归。
- 2026-12-30　if constexpr 舍弃分支中的依赖下标和调用（implemented，CI 52701524629）。按形参槽判断依赖性，仍解析下标和实参并检查非依赖名称。
- 2026-12-30　CI 52700632169 的 tuple.cpp 在丢弃的模板分支仍解析数组下标，报告 unknown member。改由 tuple_element 的特化选择读取函数，同时保留数组与元组回归。
- 2026-12-30　类模板偏特化中的类型与长度推导（implemented，CI 52701524629）。支持从 Box<T, N> 及 const 限定的同类实参提取类型和整数长度，同时保留外层索引，接入精简 std::array 的元组协议。
- 2026-12-30　CI 52699408692 的数组测试在 main 中重复声明 local。更名为 constructed，保留原有指针和新增的对象构造断言。
- 2026-12-30　嵌套类定义与类数组字段（implemented，CI 52699849880）。支持类定义后直接声明数组和指针，在常量求值及静态数据中逐层保留子数组的对象与偏移。
- 2026-12-30　常量类对象数组（implemented，CI 52698885161）。复用聚合与构造函数的初始化过程，按行保存元素身份，检查嵌套字段和省略元素的初值。
- 2026-12-30　CI 52697375963 中静态 std::array 的下标和迭代器通过，范围循环没有绑定实际类对象，total_fixed 断言失败。扩展循环隐藏引用的绑定并保留原断言。
- 2026-12-30　局部常量聚合与按值传参的数组身份（implemented，CI 52697868303）。在每次执行局部声明及创建参数副本时保留独立对象，拒绝对悬空成员指针和引用的读取。
- 2026-12-30　静态常量对象中的标量数组（implemented，CI 52697868303）。支持类的直接数组成员、构造时数组值初始化、标量引用返回及精简 std::array 读取，补齐目标 size_t 和 ptrdiff_t 预定义宏。
- 2026-12-30　两个固定非类型模板参数（implemented，CI 52696582692）。分别检查实参和类型，支持函数、类及依赖首项的尾项默认值，通过枚举下标和 GCC constexpr-array20.C 验证。
- 2026-12-30　类型、值、类型排列的函数模板（implemented，CI 52695922877）。从数组引用及谓词推导独立类型和长度，覆盖显式实参、前置声明、回调和不匹配的界限。
- 2026-12-30　字符串与静态标量子对象的常量地址（implemented，CI 52695435007）。在常量表达式中读取普通窄字符串，静态常量标量及其类成员按单元素对象计算地址与差值，通过 GCC constexpr-ptrsub.C 和自研用例验证。
- 2026-12-30　常量函数中的局部初始化列表与迭代器寿命（implemented，CI 52694484312）。具名列表与循环绑定延长后备数组寿命，列表副本共享元素。完整表达式结束后拒绝读取已销毁临时列表。
- 2026-12-30　CI 52693718474 中 G++ 将第一行尾后指针解引用为下一行首项。单列跨行指针运算的参考结果，TinyCPP 和 Clang++ 均须拒绝。
- 2026-12-30　多维常量数组（implemented，CI 52694046619）。按行校验边界和生命周期，支持定长数组 typedef、行内指针重定位及二维、三维下标，通过编译期和运行期交叉检查。
- 2026-12-30　静态数组与列表的常量指针（implemented，CI 52692851218）。ConstantAddress 保存符号及下标，测试读取、传参、尾后位置、ELF 加数及两种链接器的地址一致性。将新增的 6 份四方接受用例列入基线，另加 3 个 GCC 执行驱动。
- 2026-12-30　CI 52691761270 中 Clang++ 将类模板内推导长度的数组视为未知长度。三方共同运行显式长度版本，GCC constexpr-array14.C 保留原文，并在标记参考分歧前复查 Clang++ 的具体诊断。
- 2026-12-30　类模板静态常量数组和初始化顺序（implemented，CI 52692148475）。按顺序读取全局数组已有元素，类内静态数组使用内联数据。检查多文件地址、弱符号、继承与 GCC constexpr-array14.C。
- 2026-12-30　原生数组常量迭代器和 GCC 数组调查（implemented，CI 52691373734）。iterator 头的五种取址函数支持常量调用，tests/libcxx/array-bound.cpp 复验。新增 39 份上游输入，语法调查共 612 份，constexpr-array-ptr3.C 加入四方运行。
- 2026-12-30　常量初始化列表迭代（implemented，CI 52690815491）。用真实 begin 和 end 函数体统一原生数组与列表的位置运算，tests/libcxx/initializer-list.cpp 和 static-list.cpp 验证正反遍历、空列表、返回迭代器和临时对象，加入独立包复测。
- 2026-12-30　常量函数返回数组指针（implemented，CI 52690429456）。通过独立的数组身份和元素下标传递结果，在退出求值帧前检查生存期。tests/cxx17/constexpr-array.cpp 测试条件返回、嵌套调用和查找，拒绝读取过期及尾后位置。
- 2026-12-30　CI 52689497092 中 G++ 接受离开 if 作用域后读取数组。将普通退出、break 退出和先越界再回退共三项作为独立指针对照，要求 TinyCPP 与 Clang++ 一致拒绝。
- 2026-12-30　常量数组生存期和指针自增（implemented，CI 52689830215）。标记源码作用域，离开时使内部数组失效，保留外部对象。tests/cxx17/constexpr-array.cpp 验证前后置步进、引用迭代和 continue，check.sh 拒绝离开作用域后读取。
- 2026-12-30　数组参数的 Itanium 编码（implemented，CI 52689120622）。CI 52688816814 在矩阵跨编译器链接时发现 const 被重复编码。在 tcppmangle.cpp 仅编码元素限定，用 nm 和双向链接核对指针与引用。
- 2026-12-30　CI 52688560403 通过常量数组正例，G++ 接受越界后再回退的指针表达式。该项单独记录参考结果，TinyCPP 和 Clang++ 仍须拒绝。
- 2026-12-30　数组引用的 const 一致性（implemented，CI 52689120622）。CI 52688243227 发现常量数组无法绑定同类型只读数组引用。统一 bounded_array 与 qualified_type 的限定，补充可写引用反例和 1,000 轮越界后恢复。
- 2026-12-30　只读数组常量求值（implemented，CI 52689120622）。在 tcppparse.cpp 保留数组身份、下标和边界，支持函数传参、范围循环与 Lambda 引用捕获。tests/cxx17/constexpr-array.cpp 与 GCC constexpr-lambda22.C 同时检查编译期和运行时。
- 2026-12-30　CMake 静态库安装与迁移（implemented，CI 52687658557）。examples/measure 提供可导入目标及独立消费工程，tests/cxx17/toolchain.sh 验证安装目录移动、头文件依赖和增量链接。GCC class-deduction25.C 在两次 CI 中共同通过，升为第 297 个语法必过输入。
- 2026-12-30　全局与命名空间的普通枚举（implemented，CI 52686251529）。移除按 int 解析的旧分支。tests/cxx17/enum* 验证跨文件的枚举重载、宽值返回与匿名枚举。tests/external/traits.py 加入 72 个包装组合，四方各执行 7,700 条断言。tests/abi/check.sh 将过时的 32 位溢出反例改为 64 位无符号最大值后的自动递增。
- 2026-12-30　类内与局部普通枚举推导（implemented，CI 52685725530）。保留具名及匿名枚举类型身份，按值域分别推导存储与提升类型。新增 tests/cxx17/enum-inferred.cpp，GCC forw_enum5 和 constexpr-lambda21 加入执行矩阵。
- 2026-12-30　类和类模板的固定底层枚举（implemented，CI 52684706941）。tests/cxx17/enum-member.cpp 覆盖嵌套类外定义、继承、访问控制与对象副作用。GCC enum5、forw_enum2、11、14 加入运行矩阵，forw_enum8、10 要求诊断底层类型冲突。CI 52684324173 发现 Clang++ 严格模式在类内重复声明上的分歧，将该变体保留为 TinyCPP 和 G++ 的独立执行测试。
- 2026-12-30　块作用域枚举（implemented，CI 52683443955）。支持局部限定枚举和有固定底层类型的普通枚举，见 tests/cxx17/enum-local.cpp。GCC enum8.C 加入语法必过清单，补充独立包分配与释放检查，以及 1,000 轮变参和局部枚举错误恢复。
- 2026-12-30　SysV 变参读取与复制（implemented，CI 52682635360）。在 stdarg.h 和 cstdarg 中提供两种 va_list 拼写。运行库改用 va_arg，tests/abi/va-arg*.cpp 交叉链接三种编译器的调用方和接收方。加入 GCC enum12、13 原入口，语法必过清单增至 289 份，运行门槛增至 192 份。
- 2026-12-30　指定底层类型的普通枚举（implemented，CI 52682635360）。保留独立类型，支持两种枚举项名称、整数提升和重载排序。核对 bool 显式转换、784 组类型、GCC forw_enum1 与 forw_enum3 的链接和运行。CI 52681514932 两个驱动均通过，另将 forw_enum10 的 Clang++ 接受结果单列。
- 2026-12-30　命名空间限定枚举、模板实参与类型特征（implemented，CI 52680352808）。跨文件验证前置声明、别名、同名类型重载与 Itanium 前缀替换。tests/external/traits.py 增加 72 个类型组合和 300 条断言，Linux 静态包复验多文件示例。
- 2026-12-30　全局限定枚举的前置声明、直接列表初始化与枚举项属性（implemented，CI 52678779604）。通过 tests/cxx17/enum* 检查不同底层类型、重复声明、窄化和跨编译器链接，tests/repeat.cpp 增加 1,000 轮枚举失败恢复。GCC 新增 18 份，含 CWG 2374 诊断检查。CI 52678546638 通过混合链接，G++ 默认将运行时窄化降为警告，反例统一使用严格模式。
- 2026-12-30　成员初值中的 Lambda（implemented，CI 52678779604 修复并验证空包触发未选分支实例化的问题）。静态常量闭包复用同一初值，聚合在立即调用期间允许借用 this 读写前面声明的标量成员。验收见 tests/cxx17/constexpr-lambda.cpp、GCC lambda-this4、lambda-this6 和 constexpr-lambda19，另将函数组合 constexpr-if27 纳入运行测试。
- 2026-12-30　连续调用、递归闭包及整数模板常量转换（implemented，CI 52676120498）。tests/cxx17/constexpr-lambda.cpp 检查求值顺序、独立副本、递归和转换。tests/repeat.cpp 增加 1,000 轮失败恢复。GCC constexpr-lambda12.C 在保留参考分歧的同时复查严格模式诊断。
- 2026-12-30　C++17 常量 Lambda（implemented，CI 52676120498）。按实例保存显式和隐式 constexpr 函数体，支持标量捕获、局部写回及间接调用。验收见 tests/cxx17/constexpr-lambda.cpp、GCC constexpr-lambda 系列及 lambda-conv5、lambda-conv9 的执行驱动。
- 2026-12-30　Lambda 回调的显式转换、解引用与变参（implemented，CI 52674166641）。tests/cxx17/lambda-pointer.cpp 覆盖显式类型、求值次数、变参直接与间接调用。GCC 增加 cpp0x/lambda 下 15 份原例，按嵌套路径保存语法及运行结果。
- 2026-12-30　空捕获 Lambda 到函数指针的转换（implemented，CI 52673211591）。支持按目标签名推导、普通一元加号、条件表达式、引用返回和 noexcept 校验。验收见 tests/cxx17/lambda-pointer.cpp、lambda-pointer-lib.cpp 的九种交叉链接及 GCC noexcept-type27.C。
- 2026-12-30　嵌套泛型 Lambda 的类型参数包展开（implemented，CI 52672477594）。支持不同作用域参数包的分段展开、未捕获参数的类型查询和向省略号传递平凡空类。验收见 tests/cxx17/packs.cpp 及 GCC constexpr-if24.C、constexpr-if35.C。
- 2026-12-30　字符串替换与所有权（implemented，CI 52671460236）。精简 string 增加 find、replace、比较、追加、深拷贝及移动。tests/libcxx/string.cpp 验证自引用、内嵌零和链式调用，内存任务直接检测该头文件。GCC eval-order2.C 加入双代编译器运行集。
- 2026-12-30　局部静态类的线程安全初始化（implemented，CI 52670990706）。直接构造、平凡聚合和默认虚表共用首次进入守卫。tests/cxx17/static-local.cpp、static-thread.cpp 和 GCC eval-order9.C 验证对象地址、16 线程发布和赋值顺序。
- 2026-12-30　结构化绑定的 Itanium 名称及匿名命名空间（implemented，CI 52670410856）。GCC decomp13.C 逐项检查 16 个目标文件符号和附加驱动，tests/cxx17/unnamed-main.cpp、unnamed-lib.cpp 核对跨文件隔离与重开。
- 2026-12-30　命名空间自定义结构化绑定（implemented，CI 52669760726）。以有序初始化保存元素地址或算术临时值，保留声明类型，覆盖后续引用、指针与静态变量。验收见 tests/cxx17/tuple-global.cpp、符号检查和 GCC decomp58.C。
- 2026-12-30　自定义结构化绑定（implemented，CI 52669297365）。局部和范围声明按 tuple_size 和 tuple_element 实例化，调用成员或关联命名空间的 get。tests/cxx17/tuple-custom.cpp 核对引用、访问顺序和副本，GCC decomp9.C 加入语法与运行门槛。
- 2026-12-30　固定第二个类型参数的偏特化（implemented，CI 52668171059）。支持整数下标和固定类型、引用的匹配，允许为自定义类型特化 tuple_element。tests/cxx17/indexed-specialization.cpp 和 check.sh 核对优先级及冲突诊断。
- 2026-12-30　静态库数据符号与增量构建（implemented，CI 52666687771）。examples/records 的 Policy::limit 引用库私有字段。tests/cxx17/toolchain.sh 用 Ninja 和 Unix Makefiles 修改阈值并验证只重编译 limits.cpp，检查静态链接程序的新输出。
- 2026-12-30　静态引用的跨文件声明和定义（implemented，CI 52666001527）。支持类外定义、命名空间 extern 引用和常量引用。tests/cxx17/unions.h、unions-lib.cpp、unions-main.cpp、check.sh 通过九种混合链接及内置链接器验证地址、写回、声明类型与错误诊断。
- 2026-12-30　GCC 逐文件回归清单与类成员错误恢复（implemented，CI 52665565805）。tests/external/gcc-required.txt 锁定 244 个必需用例，在 gcc-summary.json 中单列丢失和新增。tests/repeat.cpp 增加 1,000 轮经静态引用读取非活动类成员后的编译恢复，逐字节比较 ELF。
- 2026-12-30　联合体类成员的常量构造（implemented，CI 52664922005）。支持平凡复制和析构的类成员，独立记录活动分支。tests/cxx17/unions-main.cpp、check.sh 和 GCC constexpr-union7.C、constexpr-union7a.C 核验基类默认初值、成员偏移、常量读取和非法别名访问。
- 2026-12-30　嵌套匿名联合体（implemented，CI 52664563348）。递归检查名字冲突，用最内层成员身份选择活动分支。tests/cxx17/unions-nested.cpp、check.sh 独立检查三层构造、实际存储、成员指针、位域和跨层错误。
- 2026-12-30　类内静态左值引用（implemented，CI 52663586901）。支持 inline static 和 static constexpr 引用绑定静态对象及固定偏移子对象，保留常量读取、取址、声明类型和写回语义。验收见 tests/cxx17/unions-main.cpp、check.sh、GCC constexpr-union6.C。
- 2026-12-30　位域布局对照和联合体错误恢复（implemented，CI 52662678685）。tests/external/bitfields.py 生成 4,160 种布局并核对实际内存，tests/repeat.cpp 增加 1,000 轮非活动字段读取失败与恢复。
- 2026-12-30　类内匿名联合体和联合体模板（implemented，CI 52662025153）。支持共享偏移的名字查找、成员指针和构造函数初始化，以及联合体模板的声明、实例化和特化。验收见 tests/cxx17/unions-main.cpp、check.sh、GCC constexpr-union4.C。
- 2026-12-30　具名联合体（implemented，CI 52661359410）。支持重叠布局、包含非活动数组时的标量常量求值、平凡复制、位域、构造和 is_union。验收见 tests/cxx17/unions-*.cpp、check.sh、GCC constexpr-union 和 tests/external/traits.py。
- 2026-12-30　扩展位域布局（implemented，CI 52660162628）。支持最多 127 位的声明宽度，按底层类型保留有效位。允许在不同位域和普通变量中选择左值并写回。验收见 tests/cxx17/bitfields-conditional.cpp、bitfields-main.cpp 和 bitfields-lib.cpp。
- 2026-12-30　数组类型查询（implemented，CI 52659110384）。独立保存数组维度，在 typeid 中保留未知外层长度及不完整元素类的身份。验收使用 tests/cxx17/typeid-*.cpp、check.sh、GCC typeid5.C。
- 2026-12-30　局部静态常量类对象（implemented，CI 52658568986）。复用全局常量构造和序列化路径。支持通过结构化引用读取常量字段，按具名成员识别参与分解的基类。验收见 tests/cxx17/static-local.cpp、check.sh 和 GCC decomp36.C。
- 2026-12-30　C++17 位域（implemented，CI 52658171444）。增加 SysV x86-64 布局、带符号读写、按位更新、常量对象、结构化绑定和非法取址诊断。验收见 tests/cxx17/bitfields-*.cpp、check.sh、GCC typeid12.C。超出类型宽度的声明和异构条件左值写回待补。
- 2026-12-30　依赖类字段的构造函数按需实例化（implemented，CI 52655572647）。首个模板类型参数直接用作类字段时，显式初始化可绕过无效的依赖初值，选中默认构造或显式实例化时仍须检查。另加单一列表实参 T({a,b})。验收见 tests/cxx17/runtime-members.cpp、check.sh、GCC nsdmi-defer3 与 nsdmi13。
- 2026-12-30　[引用成员表达式](https://github.com/ht9-team/tinycpp/actions/runs/52653795398)（implemented）支持静态字段、基类、数组、已有引用和返回引用的函数。runtime-members.cpp 检查绑定次数、写回与复制，GCC nsdmi7.C 增加共享静态数据的执行驱动。0.139.0 调查发现 nsdmi10.C 误接受和 nsdmi-const1.C 误拒绝，本次加入嵌套类完整性检查与后置 const。
- 2026-12-30　[类和数组字段初值及动态嵌套对象](https://github.com/ht9-team/tinycpp/actions/runs/52653795398)（implemented）。tests/cxx17/runtime-members.cpp 检查常量构造、成员指针地址、数组覆盖和嵌套析构顺序。GCC 运行门槛增至 133 份。
- 2026-12-30　[完整类作用域内的标量成员初值](https://github.com/ht9-team/tinycpp/actions/runs/52653795398)（implemented）。延迟名字查找，支持后声明的成员、引用目标和类大小。tests/cxx17/runtime-members.cpp 与 GCC members.json 检查执行顺序、字段分隔、递归初值和作用域遮蔽。[上一轮类型查询](https://github.com/ht9-team/tinycpp/actions/runs/52650913118) 七项通过，466 份语法调查及 126 份两代运行。
- 2026-12-30　[运行时成员初值](https://github.com/ht9-team/tinycpp/actions/runs/52651423280)（implemented）增加按实际对象求值、显式初始化覆盖、抽象基类空初始化和删除状态校验。GCC nsdmi-virtual2.C 只要求编译，执行顺序由 runtime-members.cpp 验证。
- 2026-12-30　增加 typeid 的函数与函数指针区别、多维数组 const 归一化，接入 12 份 GCC 类型查询原例。此前的[虚析构、协变返回和指针动态转换验收](https://github.com/ht9-team/tinycpp/actions/runs/52649725547) 七项全过，454 份语法样例，124 份两代运行通过。
- 2026-12-30　[typeid 与精简 type_info](https://github.com/ht9-team/tinycpp/actions/runs/52650323069)（implemented）复用动态类描述符，实现普通类型身份、跨翻译单元比较及多态表达式查询，保留异常处理限制。
- 2026-12-30　[虚析构数组修复验收](https://github.com/ht9-team/tinycpp/actions/runs/52648408934) 通过各代运行，GCC 调查在 constexpr-virtual5.C 暴露参考差异。保留 G++ 的实际结果，并校验两代 TinyCPP 的诊断。补充 GCC rtti 的 8 份原例和两个运行驱动。
- 2026-12-30　指针 dynamic_cast（implemented）增加单继承类描述符和运行时公开路径检查，覆盖跨翻译单元、交换链接次序、空指针、侧支和非零偏移向上转换。
- 2026-12-30　协变返回与类模板 final（implemented）支持零偏移的指针和引用返回，检查重复间接、限定符、访问权限与不完整类。类型矩阵新增 96 个组合与 480 条断言。
- 2026-12-30　[虚析构首轮](https://github.com/ht9-team/tinycpp/actions/runs/52648092794) 在数组断言返回 7。保留 delete[] 的方括号标记，按元素编号检查逆序析构，并覆盖空数组指针。
- 2026-12-30　虚析构与隐式覆盖（implemented）增加完整和释放析构入口、纯虚析构、派生类缺省覆盖、has_virtual_destructor 及赋值覆盖。新增 GCC cpp0x 与 inherit 的 31 份原例，要求其中四份通过四方编译及执行。
- 2026-12-30　[单继承虚函数](https://github.com/ht9-team/tinycpp/actions/runs/52647223009)（implemented）接入虚表重定位、构造析构期间分派、纯虚检查和三个类型特征。tests/cxx17/check.sh 增加三种编译器的九组交叉链接、独立链接与非法声明检查。
- 2026-12-30　[嵌套对齐参数包验收](https://github.com/ht9-team/tinycpp/actions/runs/52644924761) 七项通过，包含 415 份 GCC 语法调查、118 份两代运行及独立自举。
- 2026-12-30　修复 [GCC alignas10.C 误接受](https://github.com/ht9-team/tinycpp/actions/runs/52643979226)，在重放对齐表达式之前检查内外两层包的长度。增加两包同空、等长及三种不等长回归，保留 alignof 表达式扩展的参考差异。
- 2026-12-30　统一大小和对齐查询的类型解析，增加行指针别名、数组引用、函数指针和非法数组用例。tests/cxx17/type-queries.cpp 检查类型宽度、地址及跨行写入。
- 2026-12-30　[对齐参数包首轮](https://github.com/ht9-team/tinycpp/actions/runs/52643392763) 发现 G++ 对两组末项较弱的类型包取 4 和 4。单独记录这一差异，TinyCPP 和 Clang++ 仍须得到 8 和 16。把对齐与范围示例纳入开发包验证。
- 2026-12-30　增加类模板和成员对齐参数包、最外层长度未知的数组的 alignof 及严格的类型操作数检查。接入 GCC cpp0x 的全部 28 份 alignas 和 alignof 用例，五份进入运行矩阵。
- 2026-12-30　[静态对象](https://github.com/ht9-team/tinycpp/actions/runs/52641947712) 和 [类与字段对齐](https://github.com/ht9-team/tinycpp/actions/runs/52642500122) 七项通过。
- 2026-12-30　小型空类的按值参数省略传输槽，保留表达式求值及形参存储，扩展跨编译器寄存器与栈参数互操作测试。
- 2026-12-30　类及非静态字段支持最高 16 字节对齐，区分数据和尾部填充占用的传参寄存器，校正栈参数及返回值槽对齐。alignment.h 增加跨编译器按值调用。
- 2026-12-30　[括号表达式](https://github.com/ht9-team/tinycpp/actions/runs/52641097944) 与 [局部对齐](https://github.com/ht9-team/tinycpp/actions/runs/52641594232) 七项通过。
- 2026-12-30　将 alignas 扩展到全局变量、按值结构化绑定及静态局部标量。ELF 按最高 4096 字节对齐数据节，alignment-lib.cpp 与 alignment-main.cpp 验证多单元链接和宿主对象互换。
- 2026-12-30　[局部对齐首次回归](https://github.com/ht9-team/tinycpp/actions/runs/52641443102) 发现 G++ 接受函数对齐扩展，改为单独断言 TinyCPP 必须拒绝。
- 2026-12-30　增加局部对象与按值结构化绑定的 alignas，最高 16 字节。tests/cxx17/range.cpp 检查地址、不可复制对象和析构次数，加入 GCC decomp15.C 语法和运行回归。
- 2026-12-30　修复 [首次括号复制回归](https://github.com/ht9-team/tinycpp/actions/runs/52640703047) 中 Pair(*slice) 被误判为分组指针声明的问题。[多维数组回归](https://github.com/ht9-team/tinycpp/actions/runs/52640194441) 七项通过。
- 2026-12-30　补齐聚合类单对象括号复制、基类切片和动态对象默认引用的目标地址。GCC new10.C 检查语法，allocation.cpp 检查条件求值次数、字段和引用身份。
- 2026-12-30　[模板序列反推](https://github.com/ht9-team/tinycpp/actions/runs/52639276888) 与 [noexcept 反推](https://github.com/ht9-team/tinycpp/actions/runs/52639683608) 七项通过，后者 112 份 GCC 运行用例中 109 份四方通过。
- 2026-12-30　多维动态类数组按行分配，按元素构造并逆序析构。tests/cxx17/allocation.cpp 覆盖三维数组、行别名、零行、空指针和默认成员值。GCC new15.C 加入语法验收。
- 2026-12-30　[模板模板参数包](https://github.com/ht9-team/tinycpp/actions/runs/52638827988) 七项通过，110 份 GCC 原例在两代 TinyCPP 上运行通过，107 份四方通过。
- 2026-12-30　支持从带参数包的函数类型偏特化推导 noexcept(B)，重建成员函数类型别名。tests/cxx17/callback-packs.cpp 及 GCC cpp1z/using8.C 检查异常说明和运行结果。
- 2026-12-30　支持从 M<T>... 推导公共类型与模板序列，前置声明实例可用作模板实参和指针目标。tests/cxx17/class-packs.cpp 与 GCC variadic19.C 检验。
- 2026-12-30　新增类模板和别名模板的一元模板模板参数包、包计数、转发及依赖类型展开。tests/cxx17/class-packs.cpp、GCC variadic18、variadic-sizeof1 验证。
- 2026-12-30　[函数地址偏特化验收](https://github.com/ht9-team/tinycpp/actions/runs/52638362658) 七项通过。两代 TinyCPP 均通过 108 份 GCC 运行用例，105 份四方通过。
- 2026-12-30　增加从单个函数地址推导类偏特化的返回类型、参数包和目标符号。tests/cxx17/template-addresses.cpp、GCC nontype-auto13 验证调用与身份。
- 2026-12-30　[函数类型偏特化](https://github.com/ht9-team/tinycpp/actions/runs/52636813196) 和 [构建预载头文件](https://github.com/ht9-team/tinycpp/actions/runs/52636239764) 各通过七项检查。前者每个编译器执行 6,152 条类型断言。
- 2026-12-30　支持函数类型、函数指针和函数引用的类模板偏特化。tests/external/traits.py 增加 480 条选择及类型重建断言，GCC ref-qual13 加入编译执行检查。
- 2026-12-30　Linux 编译驱动新增 -include、-imacros，接入命令行宏、响应文件、依赖扫描和头文件保护。tests/pp/check.sh 与 tests/cxx17/toolchain.sh 覆盖多文件编译及 CMake 定向重建。
- 2026-12-30　[嵌套类型包验收](https://github.com/ht9-team/tinycpp/actions/runs/52635586482) 七项通过。两代 TinyCPP 均通过 106 份 GCC 运行用例，103 份四方通过。
- 2026-12-30　支持一层嵌套类型包的类模板偏特化及重复包比较。扩展 tests/cxx17/class-packs.cpp、歧义反例与 GCC variadic12、13 的编译执行检查。
- 2026-12-30　[可变参数回调验收](https://github.com/ht9-team/tinycpp/actions/runs/52634946584) 七项通过。104 份 GCC 用例均在两代 TinyCPP 运行通过，101 份四方通过。
- 2026-12-30　扩展函数模板回调的返回类型、参数包和 noexcept(B) 联合推导。新增 tests/cxx17/callback-packs.cpp、冲突反例和 GCC noexcept-type4、12 检查。
- 2026-12-30　[异常说明推导验收](https://github.com/ht9-team/tinycpp/actions/runs/52633842043) 七项通过。两代 TinyCPP 均通过 103 份 GCC 运行用例，100 份四方通过。
- 2026-12-30　新增从函数签名推导 noexcept(B)、类模板偏特化和常量求值中的回调传参。用 tests/cxx17/exception-deduction.cpp 及 GCC noexcept-type15、18、25 验证。
- 2026-12-30　[常量函数指针验收](https://github.com/ht9-team/tinycpp/actions/runs/52632132127) 通过七项检查，两代 TinyCPP 均通过 100 份 GCC 运行用例。
- 2026-12-30　支持全局、局部和静态局部常量函数指针，扩展 tests/cxx17/template-addresses.cpp 及 GCC noexcept-type2、5、13 的执行检查。
- 2026-12-30　[依赖扫描与响应文件验收](https://github.com/ht9-team/tinycpp/actions/runs/52631281470) 和 [泛型 Lambda 签名验收](https://github.com/ht9-team/tinycpp/actions/runs/52630580082) 均通过七项检查。
- 2026-12-30　修复响应文件把选项参数误当作嵌套文件名的问题。测试覆盖以 @ 开头且含空格的 Make 目标。
- 2026-12-30　新增 Linux CLI 的 -M、-MM、-MQ、重复目标及 -MF -，通过 tests/cxx17/check.sh 对照两套参考工具链并检查真实 Make 增量重建。
- 2026-12-30　泛型 Lambda 支持依赖异常说明和尾置结果。支持 throw()、限定函数类型与函数别名声明。扩展 GCC noexcept-type 调查和 tests/cxx17/lambda-signatures.cpp。
- 2026-12-30　[函数原型与成员查询验收](https://github.com/ht9-team/tinycpp/actions/runs/52629108930) 通过七项检查。两代 TinyCPP 均运行通过 94 份 GCC 用例，91 份四方通过。
- 2026-12-30　扩展未求值的成员查询、形参作用域、类内函数指针 typedef及引用返回。tests/cxx17/type-queries.cpp 与 GCC using7.C 对照类型和运行结果。
- 2026-12-30　[命名空间别名验收](https://github.com/ht9-team/tinycpp/actions/runs/52627309877) 通过七项检查，两代 TinyCPP 均通过 93 份 GCC 运行用例。
- 2026-12-30　支持命名空间作用域的别名和连续别名。tests/cxx17/using-list.cpp 验证重新打开原命名空间后的新成员、重复声明和地址一致性。
- 2026-12-30　[嵌套命名空间验收](https://github.com/ht9-team/tinycpp/actions/runs/52625666438) 通过七项检查，两代 TinyCPP 均运行通过 91 份 GCC 原例。
- 2026-12-30　[using 声明列表验收](https://github.com/ht9-team/tinycpp/actions/runs/52626431317) 通过，361 份语法样例中 173 份共同接受、94 份共同拒绝、19 份参考分歧、75 份未支持。两代 TinyCPP 均通过 92 份运行用例。后续加入 using4.C 运行驱动。
- 2026-12-30　加入命名空间与块内 using 声明列表，支持通过具名命名空间再次导出原声明。tests/cxx17/using-list.cpp 和 18 份 GCC 原例覆盖相关语法，汇总记录见 gcc-summary.json。
- 2026-12-30　[静态绑定验收](https://github.com/ht9-team/tinycpp/actions/runs/52624958430) 七项通过，包括两代编译器的 90 份 GCC 运行用例。
- 2026-12-30　支持嵌套命名空间与 C++17 连续限定定义。tests/cxx17/namespaces.cpp 和 namespaces-lib.cpp 验证跨编译器链接与多级限定查找。补充 GCC decomp34.C 的读写驱动，拒绝将 const auto&& 结构化绑定到左值。
- 2026-12-30　增加命名空间的数组与平凡对象结构化绑定、全局子对象引用与块内静态左值引用。tests/cxx17/global-bindings.cpp 核对地址与写回，GCC decomp31.C 和 decomp57.C 进入运行对照。
- 2026-12-30　[一元封装类型推导验收](https://github.com/ht9-team/tinycpp/actions/runs/52623864774) 完成，两个 TinyCPP 版本均运行通过 88 份 GCC 原例。
- 2026-12-30　扩展自由函数形参中一元类模板的引用推导和重载排序。tests/cxx17/template-overload.cpp 验证闭包写回，GCC lambda-init12.C 增加运行检查，lambda-init13.C 增加语法检查。
- 2026-12-30　增加普通类构造函数模板的类外定义、非常量默认实参、引用临时对象和省略号指引。新增 tests/cxx17/default-expressions.cpp 和 GCC class-deduction21 至 30。
- 2026-12-30　[包内 CMake 工具链](https://github.com/ht9-team/tinycpp/actions/runs/52620246903) 通过。增加类内构造函数模板与嵌套类推导，tests/cxx17/constructor-templates.cpp 和 GCC class-deduction2、13 覆盖。
- 2026-12-30　新增 Linux 包内的 CMake 工具链和 examples/records，使用 Ninja、Unix Makefiles 验证静态库、可执行文件、CTest 和间接头文件增量重建。入口为 tests/cxx17/toolchain.sh。
- 2026-12-30　新增局部类方法、构造、析构和作用域隔离，见 tests/cxx17/local-classes.cpp。GCC class-deduction20.C 加入语法和运行检查。
- 2026-12-30　[元组与结构化绑定](https://github.com/ht9-team/tinycpp/actions/runs/52617903854) 通过。扩展类模板推导的默认类型与列表优先选择，增加 class-deduction17.C 语法检查和三编译器正反例。
- 2026-12-30　[类模板实参推导](https://github.com/ht9-team/tinycpp/actions/runs/52616850821) 通过。增加递归 tuple、下标访问、别名字段引用折叠和元组解构，自研用例见 tests/cxx17/tuple.cpp，接入四份上游运行检查。
- 2026-12-30　[成员模板类外定义](https://github.com/ht9-team/tinycpp/actions/runs/52614688232) 通过。接入构造函数、复制候选与用户推导指引，扩展 utility 的 pair 和 GCC class-deduction1 至 20。
- 2026-12-30　新增普通类成员函数模板的前置声明、类外定义与一元嵌套类模板实参推导。tests/cxx17/member-templates.cpp 覆盖先调用后定义及 cv/ref 选择，GCC ref-qual12.C 和 inherit/using8.C 纳入运行检查。
- 2026-12-30　[类内 using 和间接调用](https://github.com/ht9-team/tinycpp/actions/runs/52613041316) 通过。扩展类内 using 到模板基类包、逐层公开与嵌套类型模板，保留模板身份和原声明位置。tests/cxx17/member-using.cpp 核对重载、指针互用和别名引用，check.sh 拒绝越权与错误展开。
- 2026-12-30　[非公开继承](https://github.com/ht9-team/tinycpp/actions/runs/52610710169) 通过。新增类内 using 基类成员、类型、静态成员取址和指针调用、调用与下标运算符、重载合并和直接基类包展开。tests/cxx17/member-using.cpp 配合访问冲突反例，GCC inherit 加入 18 份语法调查和 5 份运行样例。
- 2026-12-30　[全局静态成员与动态数组](https://github.com/ht9-team/tinycpp/actions/runs/52609168978) 通过。新增 class 默认私有继承、protected 与 private 路径检查，扩展 inheritance 跨编译器回归和 GCC decomp38.C 语法验收。
- 2026-12-30　扩展全局静态成员的动态初始化，以及带括号的分配类型、const 对象和平凡多维数组。tests/cxx17/allocation.cpp 增加跨类同名指针、运行期行数与错误边界检查。GCC init 增加 21 份语法对照和两份运行驱动。
- 2026-12-30　[受保护成员和 64 份上游运行用例](https://github.com/ht9-team/tinycpp/actions/runs/52607017888) 通过。新增无需包含头文件的普通动态分配、按需链接的静态分配器与 tests/cxx17/allocation.cpp。加入 GCC constexpr-initlist5.C 及宿主链接泄漏检查。
- 2026-12-30　新增 protected 成员访问、同类单元素列表初始化与 tests/cxx17/protected.cpp。加入 GCC constexpr-initlist4.C 和 constexpr-variadic.C 运行检查，保留 eval-order11.C 的求值顺序回归。当前继承仍限公开非虚基类。
- 2026-12-30　[标量常量构造和 60 份上游运行用例](https://github.com/ht9-team/tinycpp/actions/runs/52603205307) 通过。新增嵌套类常量构造、类参数和返回对象、临时 initializer_list 按值传递。tests/cxx17/constant-constructors.cpp 和 tests/libcxx/initializer-list.cpp 核对编译期与运行期结果，GCC 运行矩阵加入 elide6.C 和 constexpr-initlist3.C。
- 2026-12-30　[聚合延寿与 59 份上游运行用例](https://github.com/ht9-team/tinycpp/actions/runs/52602162414) 通过。扩展 constexpr 构造、常量对象字段写回和无动态初始化的全局存储。增加 tests/cxx17/constant-constructors.cpp、错误用例及 GCC constexpr-initlist6.C 的赋值运行驱动。
- 2026-12-30　拆分直接列表与纯右值延寿的运行对照，分别记录 Clang++ 提前析构和默认 G++ 拒绝经临时对象调用静态函数的情况。交叉链接优先选用 G++ 14。
- 2026-12-30　[非平凡类返回和九种交叉链接](https://github.com/ht9-team/tinycpp/actions/runs/52599913256) 通过。增加逗号及静态成员调用的结果存储、局部聚合右值引用成员与临时对象延寿。GCC 调查加入 elide1.C 到 elide8.C，运行矩阵加入第 2、5、8 例。验收见 tests/cxx17/reference-fields.cpp、result-abi-main.cpp 和 tests/external/cpp17.py。
- 2026-12-30　[独立版示例和逐项运行报告](https://github.com/ht9-team/tinycpp/actions/runs/52597938226) 通过。新增非平凡类的返回存储、纯右值直接构造、返回形参时的隐式移动及九种交叉链接，见 tests/cxx17/result-abi-* 和打包示例。
- 2026-12-30　Linux 制品加入四组自研 C++17 可运行示例及打包后验证。tinycpp-comparison 新增 gcc-runtime.json，逐次记录 56 个上游样例在四种编译器配置下的执行情况，单列参考编译器拒绝及超时。
- 2026-12-30　[按值参数跨编译器调用和 GCC decomp27.C](https://github.com/ht9-team/tinycpp/actions/runs/52596440057) 通过。新增临时范围延寿、每轮副本清理、非平凡对象结构化绑定和定长数组捕获，验收见 tests/cxx17/range-lifetime.cpp。
- 2026-12-30　[显式默认、删除定义与闭包复制](https://github.com/ht9-team/tinycpp/actions/runs/52594861592) 通过。新增类对象按值参数的隐式指针传输、调用方清理和非平凡临时对象，见 tests/cxx17/value-abi-*、GCC decomp27.C 和三种编译器的九种对象组合。
- 2026-12-30　[异类型哨兵、嵌套类与隐藏友元](https://github.com/ht9-team/tinycpp/actions/runs/52592779071) 通过。新增显式默认与删除定义、成员逐项复制移动和闭包对象生存期。验收见 tests/cxx17/special-members.cpp、GCC lambda-init8.C 和 lambda-this2.C。
- 2026-12-30　[成员与非成员运算符及 GCC ref-qual6.C](https://github.com/ht9-team/tinycpp/actions/runs/52591541899) 通过。新增嵌套类、隐藏友元、范围自由函数、自定义迭代器和不同类型哨兵，见 tests/cxx17/iterators.cpp、GCC range-for1.C 与 eval-order10.C。
- 2026-12-30　[显式构造与成员运算符](https://github.com/ht9-team/tinycpp/actions/runs/52589895136) 通过。扩展一元与二元运算符、成员和非成员共同选择、单层命名空间查找、运算符求值顺序与 Itanium 编码，验收见 tests/cxx17/operators-main.cpp、operator-lookup.cpp 和 GCC ref-qual6.C。
- 2026-12-30　[固定数组与成员生命周期](https://github.com/ht9-team/tinycpp/actions/runs/52588894347) 通过。增加 explicit 构造选择、花括号实参顺序和窄化检查，以及成员调用、下标和自增自减运算符的混合链接与 GCC eval-order11.C 回归。
- 2026-12-30　[全局对象正常退出清理](https://github.com/ht9-team/tinycpp/actions/runs/52587342424) 通过。新增全局和局部固定数组、嵌套成员、构造函数成员初始化列表与逆序清理。验收见 tests/cpp/subobjects.cpp、tests/libcxx/nested.cpp 和 tests/link/lifetime-lib.cpp。
- 2026-12-30　[全局动态初始化与 ELF 启动互操作](https://github.com/ht9-team/tinycpp/actions/runs/52586416913) 通过。新增全局类对象构造与正常退出时的逆序析构，验证跨翻译单元和两套链接器的输出、退出码、仅析构对象及 GCC lambda-init10.C。
- 2026-12-30　[嵌套类模板和三份指针及成员模板回归](https://github.com/ht9-team/tinycpp/actions/runs/52585306588) 通过。加入全局动态初始化、非局部初始化捕获、ELF 初始化表、两套链接器交叉运行及 GCC lambda-init3.C 和 lambda-init4.C。
- 2026-12-30　[数组引用推导和 iterator 自举](https://github.com/ht9-team/tinycpp/actions/runs/52583733675) 通过。新增嵌套类模板、成员别名模板、外层作用域与实例隔离，以及 auto 指针非类型形参和偏特化。增加 GCC nontype-auto5、10、11 的实例化驱动。
- 2026-12-30　[嵌套值推导、静态 auto 成员与 266 份 GCC 调查](https://github.com/ht9-team/tinycpp/actions/runs/52582282791) 通过。补充函数模板的数组引用推导、原生数组 iterator 操作、常量长度和 GCC nontype-auto4.C 四方运行驱动。单列 G++ 与 TinyCPP 对 auto 界限类型的差异，所有编译器仍执行同一组取值与写回检查。
- 2026-12-30　[条件重载和 5,672 条类型特征断言](https://github.com/ht9-team/tinycpp/actions/runs/52580250193) 通过。新增嵌套模板值和数组长度的类型推导、单值包偏特化、定长数组类型别名及非类型形参返回类型。GCC 调查增加 24 份 nontype-auto 原例，合计 266 份。首轮 CI 发现静态 auto 成员未走类型推导路径，补充 constexpr 和 inline 静态标量成员及反例。G++ 接受混合推导的类内声明，专项检查单列两套参考结果。
- 2026-12-30　[自由函数模板重载、独立自举与 GCC auto1.C](https://github.com/ht9-team/tinycpp/actions/runs/52578872927) 通过。新增值在前的混合模板、固定整数偏特化、依赖别名参数、enable_if 和 void_t，以及 532 种类型的 5,672 条断言。
- 2026-12-30　[静态列表、常量下标和 242 份 GCC 调查](https://github.com/ht9-team/tinycpp/actions/runs/52576981006) 通过。扩展自由函数模板重载、部分形参偏序、默认模板实参替换失败、函数模板地址和跨翻译单元显式实例化。加入 GCC auto1.C 的四方编译和运行检查。
- 2026-12-30　[首轮 GCC 列表对照](https://github.com/ht9-team/tinycpp/actions/runs/52575813219) 发现未实例化模板误接受普通形参作为常量初值，增加定义阶段诊断。空自动存储列表直接清零，补充 constexpr-initlist11.C 运行和 7、11a 反例。
- 2026-12-30　[局部静态标量与 16 线程初始化](https://github.com/ht9-team/tinycpp/actions/runs/52574283216) 通过。增加静态列表存储、常量长度和索引、双链接器检查及 GCC constexpr-initlist 系列 12 份原例。四份依赖 <tuple> 的 decomp12、17、23、29 仍待实现，其中 12、29 还需要类模板实参推导。
- 2026-12-30　[局部初始化列表与花括号范围](https://github.com/ht9-team/tinycpp/actions/runs/52572294386) 通过。新增局部静态标量和指针、跨调用共享、Lambda 词法查找、16 线程初始化回归以及 GCC lambda-init1.C 原例运行。
- 2026-12-30　[Windows 原生 C 接口和全平台构建](https://github.com/ht9-team/tinycpp/actions/runs/52571514324) 通过。新增局部 std::initializer_list、auto 列表、只读元素数组、花括号范围及 GCC lambda-init5.C 运行回归。
- 2026-12-30　Windows 静态内核移至 Windows 运行器，消除 Ubuntu 下载 MinGW 超时的依赖。增加 C11 嵌入程序运行、二进制输出与目标文件类型检查。
- 2026-12-30　[初始化捕获和 22 份 GCC 专项调查](https://github.com/ht9-team/tinycpp/actions/runs/52569681122) 通过。增加 this 和 *this 捕获、嵌套访问、私有成员权限、8 份 lambda-this 调查及 lambda-this7.C 执行驱动。
- 2026-12-30　[无名 Lambda 形参与逐项展开](https://github.com/ht9-team/tinycpp/actions/runs/52567183191) 通过。新增按值与按引用的初始化捕获、相同别名重复声明、22 份 GCC cpp1y 调查和 5 份四方运行回归。lambda-init20.C 的原始类型断言单列。
- 2026-12-30　[无名类和依赖分支修复](https://github.com/ht9-team/tinycpp/actions/runs/52566295560) 通过。增加无名 Lambda 形参、逐项展开绑定和 GCC fold-lambda.C、constexpr-if26.C 运行回归。
- 2026-12-30　[成员指针常量求值与 532 种类型特征](https://github.com/ht9-team/tinycpp/actions/runs/52564741031) 通过。增加无名类和舍弃分支中的依赖成员查找与解引用返回，接入 GCC constexpr-if22.C 与 constexpr-if33.C 的运行验证。
- 2026-12-30　[数据成员指针 ABI 和 GCC 折叠语法](https://github.com/ht9-team/tinycpp/actions/runs/52563080455) 通过。新增依赖类名、成员指针值包、常量求值和 36 组类型特征。
- 2026-12-30　[显式成员实例化和 GCC ref-qual18.C](https://github.com/ht9-team/tinycpp/actions/runs/52561850628) 通过。新增数据成员指针、折叠及九种交叉链接组合。
- 2026-12-30　[成员函数模板和 GCC decomp56.C](https://github.com/ht9-team/tinycpp/actions/runs/52560765473) 通过。新增成员函数模板显式实例化、引用限定重载及 GCC ref-qual18.C 回归。
- 2026-12-30　[嵌套 Lambda 与 GCC constexpr-if25.C](https://github.com/ht9-team/tinycpp/actions/runs/52558776663) 通过。新增类内成员函数模板和 GCC decomp56.C 运行回归。
- 2026-12-30　[变量模板共享状态与值包](https://github.com/ht9-team/tinycpp/actions/runs/52557742361) 通过。新增 Lambda 嵌套再捕获、静态成员常量条件和 GCC constexpr-if25.C 的独立调用入口。
- 2026-12-29　[函数模板前置声明](https://github.com/ht9-team/tinycpp/actions/runs/52556273224) 通过。新增可写变量模板、固定值与尾包、跨文件状态验证及 GCC ref-qual9.C、fold-ice1.C 回归。
- 2026-12-29　[显式实例化与跨文件符号](https://github.com/ht9-team/tinycpp/actions/runs/52555030659) 通过。新增函数模板前置声明、延迟生成、纯声明头文件及 GCC ref-qual21.C 回归。
- 2026-12-29　[指针模板实参与 GCC constexpr-if37.C](https://github.com/ht9-team/tinycpp/actions/runs/52553707583) 通过。新增类和函数显式实例化、函数 extern template、双文件 ELF 验证及 GCC constexpr-if38.C 语法回归。
- 2026-12-29　[模板默认值和递归调用](https://github.com/ht9-team/tinycpp/actions/runs/52552200652) 通过。新增对象和函数地址模板实参、指针包及 GCC constexpr-if37.C 运行对照。
- 2026-12-29　[回调表及 496 组类型特征](https://github.com/ht9-team/tinycpp/actions/runs/52550468407) 通过。新增模板参数默认值、依赖默认值、声明合并和 GCC constexpr-if1.C 递归展开运行测试。
- 2026-12-29　[默认成员初值及 GCC decomp11.C](https://github.com/ht9-team/tinycpp/actions/runs/52549013976) 通过。新增全局回调表、函数引用形参、静态指针初始化与 160 组函数类型变体。
- 2026-12-29　[函数类型及 GCC variadic14 至 variadic17](https://github.com/ht9-team/tinycpp/actions/runs/52547136304) 通过。增加类内默认值、mutable、数据段地址重定位和 GCC decomp11.C 回归。
- 2026-12-29　[基类参数包和模板初始化](https://github.com/ht9-team/tinycpp/actions/runs/52546035431) 通过。增加函数类型、回调 ABI、精简 is_function 与 GCC variadic14.C 至 variadic17.C 回归。
- 2026-12-29　[基类生命周期和 GCC decomp49.C](https://github.com/ht9-team/tinycpp/actions/runs/52544367673) 通过。新增基类参数包展开、模板基类初始化与三编译器正反例。
- 2026-12-29　[非虚继承及 GCC variadic6 至 variadic8](https://github.com/ht9-team/tinycpp/actions/runs/52543059594) 通过。增加基类构造与析构、C2/D2 符号和混合链接测试，将 decomp49.C 提升至运行回归。
- 2026-12-29　[类型组合四方验证](https://github.com/ht9-team/tinycpp/actions/runs/52540006364) 通过。F13 增加公开非虚继承、基类子对象布局与地址调整、成员查找、结构化绑定和 is_base_of，加入跨编译器 ABI 与 GCC 变参模板回归。
- 2026-12-29　[一元偏特化与精简类型特征](https://github.com/ht9-team/tinycpp/actions/runs/52539394821) 通过。新增 336 种类型的 type_traits 组合测试，独立检查每层 const、引用和指针移除后的类型。
- 2026-12-29　[整型与 auto 尾包及浮点常量约束](https://github.com/ht9-team/tinycpp/actions/runs/52538139699) 通过。增加一元指针、引用、const 偏特化和 type_traits 判断、移除操作。
- 2026-12-29　[头文件探测与替代记号](https://github.com/ht9-team/tinycpp/actions/runs/52537222353) 通过。扩展类型参数后的整型与 auto 实参及尾包，加入 GCC variadic-sizeof4a.C 验收，区分浮点 const 与 constexpr 的常量可用性。
- 2026-12-29　[独立运行时与整数复合赋值](https://github.com/ht9-team/tinycpp/actions/runs/52535992573) 通过。新增 __has_include、替代运算符、双字符记号与 64 位预处理条件测试，验证依赖文件和嵌入接口隔离。
- 2026-12-29　修复独立运行时暴露的跨类型整数复合赋值错误，增加常量与运行时的带符号除法和单次求址测试。
- 2026-12-29　[浮点位模式与 15 份 GCC 原始运行样例](https://github.com/ht9-team/tinycpp/actions/runs/52534127378) 通过。F13 增加独立运行时浮点输出，并与宿主 libc 逐字节比较。
- 2026-12-29　F13 增加两种浮点宽度的字面量与运行时按位对照、精确中点和次正规数测试，GCC 原始运行验收增加 decomp1.C、decomp7.C。
- 2026-12-29　[浮点标量、局部函数指针和混合调用](https://github.com/ht9-team/tinycpp/actions/runs/52532554414) 已通过。固定 GCC 新增的 6 个语法正例，加入 SSE 聚合体分块、整对象回退和可变参数集成回归。
- 2026-12-29　[索引序列与嵌套推导](https://github.com/ht9-team/tinycpp/actions/runs/52529897282) 通过。F13 扩展二进制浮点标量和 SSE2 生成，新增三编译器混合调用与浮点诊断回归。
- 2026-12-29　[别名模板与类内类型](https://github.com/ht9-team/tinycpp/actions/runs/52528887012) 通过，GCC variadic-sizeof3.C 转为共同接受。加入序列生成、类模板实参包推导及 GCC variadic-explicit2.C 回归。
- 2026-12-29　[类模板全特化和递归计数](https://github.com/ht9-team/tinycpp/actions/runs/52527887427) 通过，包含 GCC variadic11.C。新增别名模板、类内类型、整型默认实参与索引序列对照。
- 2026-12-29　[类模板包和成员展开](https://github.com/ht9-team/tinycpp/actions/runs/52526867971) 通过各代自举。加入类模板全特化、非空类型列表偏特化、静态 const 整数和 30 份 GCC 变参模板调查。
- 2026-12-29　[共享模板头增量构建和断言](https://github.com/ht9-team/tinycpp/actions/runs/52525133408) 验证通过。新增类模板包、依赖类型整数包、成员函数展开及 tests/cxx17/class-packs.cpp 对照回归。
- 2026-12-29　[Lambda 包与 constexpr 地址](https://github.com/ht9-team/tinycpp/actions/runs/52524507369) 通过。扩展 examples/cxx17 为跨文件变参模板实例化示例，核对 Make 与 Ninja 对共享头的增量重建，并验证断言开关、求值次数与 SIGABRT。
- 2026-12-29　[函数参数包和四种折叠](https://github.com/ht9-team/tinycpp/actions/runs/52523248702) 通过自举与 GCC fold1.C 的原始运行测试。扩展泛型 Lambda 参数包、捕获展开及 constexpr 整数指针、引用和 void 返回，新增 fold4.C 验收。
- 2026-12-29　F13 加入函数模板尾部参数包、整型非类型包、调用展开与左右折叠，接入 tests/cxx17/packs.cpp 和 19 份 GCC fold 样例。待完善类模板包、嵌套展开与成员指针。
- 2026-12-29　GCC ref-qual17.C 暴露无指令源文件跳过内置宏展开，修复共享入口并加入无头文件直接编译、预处理重编和宏覆盖对照。
- 2026-12-29　[成员函数引用限定和 26 份 GCC 引用样例](https://github.com/ht9-team/tinycpp/actions/runs/52519167088) 已通过首轮检查，5 份共同接受、8 份共同拒绝、13 份待支持。针对 ref-qual17.C 增加对象地址转换、const_cast 和目标指针整数宏。
- 2026-12-29　[右值引用、转发和显式移动构造](https://github.com/ht9-team/tinycpp/actions/runs/52518078936) 通过。扩展 F13 的成员函数引用限定和 this 值类别，加入 26 份 GCC 引用样例，保持原有 125 份调查独立统计。
- 2026-12-29　隔离父 Make 的宿主编译参数，独立运行目标项目的 C++17 编译规则。
- 2026-12-29　明确自研 C++17 为首个完整目标，新增 64 位整数、静态断言、语言模式及 Make 工程测试。
- 2026-12-29　固定 C 与 C++ 差异清单，增加模板、引用、窄整数与析构组合。修复 for 最外层遮蔽和 Android 模拟器启动器弹窗遮挡。
- 2026-12-29　首轮 475 组外部测试发现跳转、块级函数声明和窄整数等差异。增加控制流、宏栈、逗号表达式、复合移位与有符号窄整数支持，补充宿主双向 ABI 用例。
- 2026-12-29　增加固定版本的外部用例，建立差分测试基线。
- 2026-12-29　[0.7.0 七项验收](https://github.com/ht9-team/tinycpp/actions/runs/52480469036) 通过，独立版 290816 字节。增加真实条件写竞争、写确认丢失、弱 ETag、无效远端配置与共享设置内存检查。
- 2026-12-29　M4 与双端应用验证通过。增加显式布局测试、嵌套构造诊断、Win32 系统主题跟随与打包后示例回归。
- 2026-12-29　[容器与独立自举](https://github.com/ht9-team/tinycpp/actions/runs/52478994863/job/162348616140) 通过。增加 array、pair、第二模板参数、C 包装头和引用 ABI 双向用例。
- 2026-12-29　动态数组正反向生命周期通过。修复类内声明的 const 自引用未刷新完整字段列表，增加前后字段及 sizeof 回归。
- 2026-12-29　支持逗号分隔的全局声明。Android 显式统一 AVD 路径，启动前验证列表，进程提前退出时立即报告。
- 2026-12-29　接入引用参数、下标、动态对象和最小 string 与 vector，增加扩容、深拷贝、移动、逆序析构和超限分配回归。
- 2026-12-29　类型模板通过 Linux 独立自举，按 Clang 严格诊断改为显式下标取址并限制模拟器日志采集时间。
- 2026-12-29　引入非嵌套命名空间与单类型参数类模板，验证同名记录隔离、参数替换和特化复用。
- 2026-12-29　APK 构建和签名验证通过。GitHub runner 未在 PATH 中提供 sdkmanager，显式使用 SDK 命令行工具目录。
- 2026-12-29　[Windows 原生控件](https://github.com/ht9-team/tinycpp/actions/runs/52476809026/job/162341436180) 测试通过。调整 Android Java 8 编译类路径，保留 JDK Lambda 编译支持。
- 2026-12-29　[WebDAV 实机服务测试](https://github.com/ht9-team/tinycpp/actions/runs/52476311106/job/162339798029) 通过。修复 Win32 更换源码后旧产物未失效的问题，接入 Android NDK 应用与模拟器测试。
- 2026-12-29　接入 Win32 原生编辑器、目标文件保存、配置与 WebDAV，增加 Windows 实际控件测试。Apache 测试隔离至回环端口。
- 2026-12-29　离线设置和配置版自举通过。首次真实 WebDAV 写后校验失败，增加弱 ETag 重读及脱敏响应诊断。
- 2026-12-29　[M3 独立自举](https://github.com/ht9-team/tinycpp/actions/runs/52474549642) 全部通过，隔离重建三份产物均为 258048 字节且字节一致。新增共享配置、Linux 静态工具、真实 HTTPS WebDAV 回归和依赖评审。
- 2026-12-29　[M2 三代自举](https://github.com/ht9-team/tinycpp/actions/runs/52473977196) 全部通过，stage2、stage3 的对象和整机一致。接入独立 Linux 单线程运行时与无工具链 chroot 验收。
- 2026-12-29　[自产链接器](https://github.com/ht9-team/tinycpp/actions/runs/52473544738) 的 Linux 检查通过。接入 Linux 驱动、可变参数、三代重建与 stage2/3 比较。
- 2026-12-29　[全部九个共享内核源文件](https://github.com/ht9-team/tinycpp/actions/runs/52473213615) 通过重编比较。加入 unsigned short、相邻字符串拼接及 ELF 链接器重编。
- 2026-12-29　[八模块自举](https://github.com/ht9-team/tinycpp/actions/runs/52472984075) 的 Linux 检查通过。加入 do 循环、初始化列表长度推导与解析器重编。
- 2026-12-29　[聚合 ABI](https://github.com/ht9-team/tinycpp/actions/runs/52472555822) 全部通过。接入结构体函数指针、条件表达式转换及预处理和 C 接口的重编检查。
- 2026-12-29　[六模块重编](https://github.com/ht9-team/tinycpp/actions/runs/52472145983) 的 Linux 检查通过。增加平凡结构体按值传参和四种宿主交叉组合。
- 2026-12-29　修正 const 结构体指针的 ABI 替换顺序，增加同类型限定与非限定指针混合链接检查。
- 2026-12-29　[生命周期测试](https://github.com/ht9-team/tinycpp/actions/runs/52471598655) 通过。接入 32 位 switch 语义、嵌套跳转和 x86-64 生成器自举。
- 2026-12-29　[五模块静态自举](https://github.com/ht9-team/tinycpp/actions/runs/52471207525) 通过，加入局部对象生命周期、成员初始化、提前返回与循环清理测试。

- 2026-12-29　[三模块静态自举](https://github.com/ht9-team/tinycpp/actions/runs/52470882480) 通过。新增十六进制、八进制转义、字符数组长度推导、位复合赋值及名称修饰和 ELF 模块探针。

- 2026-12-29　静态内存模块探针复现启动崩溃，新增 ELF 未定义符号与静态启动检查。

- 2026-12-29　[指针转换和 libc 调用](https://github.com/ht9-team/tinycpp/actions/runs/52469255296) 通过。接入类内外成员、隐式 this、访问控制和 const 方法，扩展局部自举到内存模块。
- 2026-12-29　[双模块自举 CI](https://github.com/ht9-team/tinycpp/actions/runs/52468667230) 通过。补充无符号类型、基础显式转换、最小 stdint.h、stdlib.h 与 string.h 声明，供内存模块使用。
- 2026-12-29　[运行模式 CI](https://github.com/ht9-team/tinycpp/actions/runs/52467946030) 通过。将局部自举扩大到词法模块，加入 LP64 整数、结构体复制、内部链接与常量默认参数。
- 2026-12-29　[静态链接 CI](https://github.com/ht9-team/tinycpp/actions/runs/52467623230) 通过，覆盖宿主只读 NOTE、BSS、入口与可执行文件权限。新增 main 参数和子进程 -run 路径。
- 2026-12-29　[类型模块局部自举](https://github.com/ht9-team/tinycpp/actions/runs/52466790034) 通过。开始实现静态 ELF 链接、进程入口和最小输出运行时。
- 2026-12-29　[初始化与多文件示例 CI](https://github.com/ht9-team/tinycpp/actions/runs/52466328520) 通过。加入 bool、非限定枚举、类型别名和 tcpptype.cpp 局部自举检查。
- 2026-12-29　F02 基础验收通过。加入全局和局部聚合初始化、只读字符串、字符常量与 examples/totals 多文件示例。
- 2026-12-29　[预处理 CI](https://github.com/ht9-team/tinycpp/actions/runs/52465082507) 通过。加入 char、指针、一维数组和自引用结构体，扩展双向混合链接用例。
- 2026-12-29　新增 -E、-D、-I，支持基础宏、条件编译和嵌套包含。tests/pp/ 对照宿主和两条预处理路径。
- 2026-12-29　F02 首批整数前端与后端接入，新增 tests/abi 双向混合链接、递归和控制流用例。
- 2026-12-29　M0、统计扩展、跨平台静态内核、公共 C 接口与内存检查通过远端 CI。补充应用层和配置同步边界。
- 2026-12-29　建立 TinyCPP 初始规划，区分宿主辅助自举和独立自举。增加默认关闭的两层代码生成扩展，暂缓虚拟机和多平台支持。
