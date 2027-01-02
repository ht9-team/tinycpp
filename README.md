# TinyCPP

TinyCPP 是一个参考 TCC 设计的小型 C++ 编译器。可以从源码重建自身，内置 x86-64 代码生成器、ELF 静态链接器和最小 Linux 运行时。所有宿主目前都生成 **Linux x86-64 ELF**。仅 Linux CLI 支持链接和直接运行。

[下载与选择](#下载与选择) · [Linux CLI](#使用-linux-cli) · [语言范围](#语言范围) · [外部测试](#外部测试) · [当前能力与限制](features.md#当前能力) · [架构](docs/architecture.md) · [依赖评审](docs/dependencies.md)

**兼容性**　当前面向常见 C++17 工程，语言和自带库均为子集。异常处理、虚继承、成员函数指针、long double、模板和标准库仍有缺口。0.243.0 在函数模板实例的内部符号中加入返回类型模式，升级时请重新编译引用或定义这些实例的目标文件与静态库。

## 从一个小项目开始

优先支持常见 C++17 项目的编译、链接与运行。自带库按项目实际用到的接口扩展。Linux 开发包里有一个[词频工具](examples/wordcount)，主程序从标准输入读取单词，静态库负责按键输出计数。[0.282.0 验收](https://github.com/ht9-team/tinycpp/actions/runs/53090943638/job/164402088562) 中，TinyCPP、G++ 和 Clang++ 编译同一份源码，结果逐字节一致。

在解压目录中直接运行，输入 `pear apple pear` 会依次输出 `apple 1` 和 `pear 2`。

```sh
printf 'pear apple pear\n' | ./tcpp-standalone -std=c++17 -I include -I libcxx/include \
  examples/wordcount/wordcount.cpp -run examples/wordcount/main.cpp
```

也可以用工程自带的 CMakeLists.txt 生成静态库和可执行文件。

```sh
cmake -G Ninja -S examples/wordcount -B out-words -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/TinyCPP.cmake"
cmake --build out-words
ctest --test-dir out-words --output-on-failure
```

[任务队列](examples/queue) 用 `std::vector<std::unique_ptr<Job>>` 保存不能复制的任务。主程序把所有权交给静态库，再逐个取回。[0.283.0 验收](https://github.com/ht9-team/tinycpp/actions/runs/53096343301/job/164419078636) 在 Ninja 和 Unix Makefiles 下通过。运行结果为 `6 jobs, 42 units`。

[下载 Linux x86-64 开发包](https://github.com/ht9-team/tinycpp/actions/runs/53284521513/artifacts/18460123423)。其中普通静态编译器约 1.47 MiB，独立版约 2.18 MiB，均未压缩。

```sh
cmake -G Ninja -S examples/queue -B out-queue -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/TinyCPP.cmake"
cmake --build out-queue
ctest --test-dir out-queue --output-on-failure
```

[投票排名](examples/ranking) 把候选人姓名写成 `std::vector<std::string> labels{"Pine", "Elm", "Ash", "Oak", "Fir"};`。主程序用 `std::vector<int> votes(labels.size(), 0);` 计票。静态库调整索引数组长度，用捕获票数和姓名的 lambda 排序。得票最多的 Oak 和 Pine 同为 3 票，按名字排出先后。[0.284.0 验收](https://github.com/ht9-team/tinycpp/actions/runs/53100531806/job/164432314929) 已在 Ninja 与 Unix Makefiles 下通过。可以用下面的命令构建，再用 CTest 核对[完整结果](examples/ranking/expected.txt)。

```sh
cmake -G Ninja -S examples/ranking -B out-ranking -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/TinyCPP.cmake"
cmake --build out-ranking
ctest --test-dir out-ranking --output-on-failure
```

**升级提示**　0.283.0 改变了 vector 内部存储和析构方式，使用过旧版 vector 的源码和静态库需要一起重编。0.282.0 的精简 `std::string` 新增容量字段。请重新编译用过旧版字符串的目标文件和静态库，包括间接使用字符串的容器。

[容器测试](tests/libcxx/vector-resize.cpp) 演示 `vector(n)`、`vector(n, value)` 和两种 `resize`。圆括号指定数量，花括号优先表示元素。例如 `vector<int>(3, 5)` 有三个 5，`vector<int>{3, 5}` 有两个不同元素。[字符串排序](tests/libcxx/list-strings.cpp) 演示默认顺序和自定义比较器。

[双端队列与优先队列](tests/libcxx/queues.cpp) 支持两端原地构造、按先进先出取值和自定义优先级。`std::priority_queue<int>` 默认先取最大值。用 `std::priority_queue<int, std::vector<int>, std::greater<int>>` 可先取最小值。[数值范围](tests/libcxx/numeric-limits.cpp) 提供 `std::numeric_limits<T>::max()` 等常用接口。双端队列当前没有迭代器和中间插入，详情见[架构说明](docs/architecture.md)。

[字符串示例](tests/libcxx/string-operations.cpp) 覆盖 `substr`、`find`、`rfind`、`compare`、`erase`、`resize` 和双向拼接。`std::string bytes("a\0b", 3);` 保留中间的零字节，`bytes.substr(1, 2)` 的长度为 2。按位置截取、删除或比较时允许位置等于长度，更大的位置抛出 `std::out_of_range`。

## 语言特性示例

[花括号实参](tests/libcxx/braced-overloads.cpp) 演示 `edges.push_back({from, {to}})`。当两个重载分别接收 `const Edge&` 和 `Edge&&` 时，嵌套列表构造一个临时对象，`{e}` 中已有的同类左值则保留原地址。标量函数可以写 `return {};` 或 `return {n + 1};`。暂不处理需要分别尝试多个不同类目标的列表重载。

[固定前缀回调](tests/cxx17/callback-prefix.cpp) 可以把通道号留给库来填。对于 `R (*fn)(int, A...)`，传入 `long read(int, long, int)` 时，R 为 long，A 仅包含 long 和 int。运行 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/callback-selection.cpp` 验证重载、取址和偏特化。[静态库示例](examples/adapters) 在库内实例化 on_channel，客户端通过 extern template 引用同一实例。

[对齐查询](tests/cxx17/align-query.cpp) 演示如何使用 `std::alignment_of_v<T>` 和 `decltype(alignof(T))`。精简的 `<type_traits>` 也支持常量对象的值转换和调用。向省略号传入 `nullptr` 或 `decltype(nullptr)` 对象时，接收方可用 `va_arg(ap, void *)` 取值，见[跨文件示例](tests/abi/va-arg.cpp)。

对齐超过 16 字节的类可以按值跨文件传递，也可用 `new` 或 `new[]` 分配。运行 `tcpp -std=c++17 -I include -I libcxx/include -run tests/cxx17/allocation-aligned.cpp` 检查普通分配、`std::nothrow`、定位构造和构造失败后的释放。两套 Linux 运行时均提供 [aligned_alloc](tests/abi/aligned-alloc.cpp)，对齐须为不超过 4096 的正二次幂，大小须为对齐值的整数倍。[多继承示例](tests/cxx17/delete-aligned-main.cpp) 展示如何通过带虚析构的基类指针调用 `::delete`，按最派生对象的大小和对齐释放。也可参考 [CMake 静态库示例](examples/dispatch)。

用 `tcpp -std=c++17 -run tests/pp/locations/main.cpp` 运行[源码定位示例](tests/pp/locations/main.cpp)。代码生成器可以插入 `#line 42 "sensor.schema"`，让下一行的 `__LINE__`、`__FILE__` 和语法诊断指向原始输入。相对包含和依赖文件继续使用实际路径。当前目标提供 `__STDC_HOSTED__=0` 和 `__STDCPP_DEFAULT_NEW_ALIGNMENT__=16UL`。

CLI 每次启动时为 `__DATE__`、`__TIME__` 取一次时间，独立版使用 UTC。内存编译接口默认文件名为 `<buffer>`，未提供时间时使用 `Jan  1 1970` 和 `00:00:00`。直接编译可保留源码位置，单独导出的 `-E` 文本没有行标记。

函数模板可以先声明 `template<class T> auto field(T &x) -> decltype((x.value));`，在定义前调用，再用不同的形参名定义。[尾置返回类型](tests/cxx17/trailing-results.cpp) 演示如何保留引用和 noexcept，[重载选择](tests/cxx17/trailing-overloads.cpp) 演示怎样移除返回类型替换失败的候选。运行 `tcpp -std=c++17 -run tests/cxx17/trailing-results.cpp`。仍有限制，详见[架构](docs/architecture.md#函数模板的尾置返回类型)。

普通全局对象支持 `Pair p = Pair{40, 2};` 和空类的值初始化。可直接写入目标文件的字段无需启动函数，含有运行时调用的初值按声明次序执行。[静态初值](tests/cxx17/global-prvalues.cpp) 和[动态初值](tests/cxx17/global-effects.cpp) 分别检查地址重定位和副作用次数。

[用 decltype 指定基类](tests/cxx17/decltype-base.cpp) 时，可以在类头和构造初始化列表中使用同一个未求值表达式。例如声明 `Root origin(int);` 后可写 `struct View : decltype(origin(0)) { View(int n) : decltype(origin(0))(n) {} };`。运行 `tcpp -std=c++17 -run tests/cxx17/decltype-base.cpp` 检查虚基类、委托构造和模板实例。工厂只需声明。运行 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/decltype-values.cpp` 检查 `decltype(a){42}`、引用转换、数据和函数成员指针。另见[限定名与模板调用](tests/cxx17/decltype-lookup.cpp)。仍不支持任意依赖声明符或完整表达式替换失败规则。部分 G++ 版本拒绝花括号初始化后紧跟另一成员的写法，见[对照说明](docs/architecture.md#decltype-类名成员指针与转换)。

[菱形继承](tests/cxx17/inherited-diamond.cpp) 中，两个分支都通过 `using` 引入同一个虚基类的构造函数。最派生类只构造一次共享子对象，各分支仍按声明顺序初始化。运行 `tcpp -std=c++17 -run tests/cxx17/inherited-shared.cpp` 检查构造模板、虚调用和多层转发。[省略求值](tests/cxx17/inherited-omission.cpp) 检查中间分支不负责初始化虚基类时，相关实参不产生副作用。[复制选择](tests/cxx17/inherited-copy.cpp) 区分派生类复制和显式传入附加参数的基类构造。G++ 对重叠模板的处理见[虚基类构造对照](docs/architecture.md#虚基类构造模板的偏序差异)。

[继承构造函数](tests/cxx17/inherited-ctors.cpp) 支持 `struct View : Source { using Source::Source; int extra = value + 1; };`。初始化 `View v(40);` 时先按 Source 的声明检查权限并补齐默认参数，构造 Source 后再计算 extra。另见[构造模板与基类包](tests/cxx17/inherited-templates.cpp)。运行 `tcpp -std=c++17 -run tests/cxx17/inherited-lifetime.cpp` 检查参数求值、成员初始化、异常清理和虚调用。继承的 C 风格变参构造暂不支持额外的省略号参数，完整的隐式异常说明、全部委托构造场景和跨编译器虚继承 ABI 仍有缺口。

用 `using Base::f;` 可把基类的成员函数模板和普通函数引入派生类。[多层引入](tests/cxx17/using-templates.cpp) 演示显式实参、同签名隐藏和访问权限。[静态与实例重载](tests/cxx17/mixed-templates.cpp) 展示如何通过函数指针和成员函数指针选择实现。运行 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/using-template-ops.cpp` 检查运算符与结构化绑定的 `get<I>()`。成员函数指针保留原声明类。G++ 对改变权限后取址的处理见[对照说明](docs/architecture.md#取址时的访问权限差异)。模板偏序和继承构造函数仍有缺口。

[泛型访问者](tests/cxx17/visitor-generic.cpp) 可将 `[](int x) { return x + 2; }` 和 `[bias](auto x) { return x + bias; }` 放在同一重载集中。传入 int 时普通重载优先，传入 long 时泛型重载能避免缩窄转换。运行 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/visitor-generic.cpp` 检查推导指引、返回类型替换和多层引入。[指针参数](tests/cxx17/lambda-patterns.cpp) 支持 `auto *`、`auto *&` 和 `const auto *... p`。[回调重载](tests/cxx17/lambda-targets.cpp) 演示按多个候选目标推导无捕获泛型 Lambda。暂不支持显式指定 Lambda 调用运算符的模板实参、取泛型闭包的成员函数指针或任意层次的指针声明符。

[多个非类型参数](tests/cxx17/value-prefix.cpp) 可以有不同的声明类型。例如 `template<int Base, auto Scale, long Bias, auto... Inputs>` 会把第一和第三项分别转成 int 和 long，其他项各自推导。[值包偏特化](tests/cxx17/value-patterns.cpp) 可以取出前两项，再把剩余项传给另一个模板。运行 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/value-patterns.cpp` 检查递归和特化选择。[函数与变量模板](tests/cxx17/value-functions.cpp) 支持显式写出固定参数及尾包，一个固定值加尾包也支持用一次展开填完。多个固定值后的默认实参和任意表达式偏特化还有缺口。首项类型不匹配时的 Clang++ 差异见[说明](docs/architecture.md#多个非类型参数和尾包)。

[回调字段](tests/cxx17/callback-fields.cpp) 可以在构造函数里用重载函数或无捕获 Lambda 初始化。运行 `tcpp -std=c++17 -run tests/cxx17/callback-overloads.cpp` 检查按函数签名选择重载。可再运行 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/visitor-packs.cpp` 查看如何用 `using F::operator()...;` 合并多个 Lambda 的调用运算符。聚合表达式 `Pair{xs...}` 可展开不同类型的实参，缺少的尾部字段使用默认值。可以混合有捕获和无捕获的 Lambda。聚合初始化中的空基类允许与先前的基类共享地址，初始化表达式仍会求值一次。对 const 访问者，mutable 闭包的调用运算符不可用。

[类模板的类外定义](tests/cxx17/outside-lifetime.cpp) 支持构造、析构、委托构造、部分默认化特殊成员和[重载运算符](tests/cxx17/outside-operators.cpp)。可把 `template<class U> Parcel<U>::Parcel(U n, U *p) : data(n), output(p) {}` 放进静态库的源文件。运行 `tcpp -std=c++17 tests/cxx17/extern-class-lib.cpp -run tests/cxx17/extern-class-main.cpp` 检查构造、下标写入和析构回写。[返回类型示例](tests/cxx17/outside-return.cpp) 覆盖尾置类型、auto、auto& 和 decltype(auto)。对重载集取地址时，所有候选的占位返回都必须可以推导，只有选中的函数需要提供运行时代码。

[多类型函数模板](tests/cxx17/function-types.cpp) 支持继续推导第三个及后续固定类型形参，包括重复出现的类型、指针、引用和依赖于前面类型的默认值。运行 `tcpp -std=c++17 -run tests/cxx17/function-types.cpp` 验证显式前缀、按函数指针目标推导返回类型和成员模板调用。

[模板模板参数](tests/cxx17/template-models.cpp) 允许把一元类模板或别名模板作为参数，例如 `template<class T, template<class> class C> using Apply = C<T>;`。模板参数可以放在首位或第二位，可指定默认模板。运行 `tcpp -std=c++17 -run tests/cxx17/template-deduction.cpp` 检查怎样从 `const C<T>&` 推导 C 和 T。另见[同名成员别名模板、继承和转发](tests/cxx17/template-members.cpp)。本轮只覆盖单个恰有一个类型形参的模板，不含多个独立模板参数或放宽形参数量的匹配。

[类模板的成员函数模板](tests/cxx17/nested-methods.cpp) 可以在类外用两层 `template<...>` 定义。运行 `tcpp -std=c++17 -run tests/cxx17/nested-methods.cpp` 检查构造、重载和先调用后定义。另见[内外参数包](tests/cxx17/nested-packs.cpp)和[类模板友元](tests/cxx17/template-friends.cpp)。当前类外定义以主模板为限。

[多态常量对象](tests/cxx17/constant-dispatch.cpp) 可以在编译时构造并读取普通成员，运行时通过不同的基类调用虚函数。运行 `tcpp -std=c++17 -run tests/cxx17/constant-dispatch.cpp`。另见[嵌套对象数组](tests/cxx17/constant-layout.cpp)和 [CMake 静态库示例](examples/dispatch)。C++17 下仍要求平凡析构，禁止常量求值中的虚调用以及带虚基类的常量构造。

[静态查表](tests/cxx17/constant-table.cpp) 用类内的无捕获 Lambda 读取静态键数组，在局部对象上累加总数并通过返回引用的下标运算符分别计数，最后把结果存为常量。运行 `tcpp -std=c++17 -run tests/cxx17/constant-table.cpp`。[多继承示例](tests/cxx17/constant-receivers.cpp) 展示基类模板怎样修改字段并返回派生类引用，供同一表达式继续调用。

[类模板成员](tests/cxx17/member-instantiation.cpp) 可以等到实际调用或取地址时再实例化。这样 `Pointer<Item>` 能在 Item 的定义里声明，等 Item 布局完成后再计算 `ptr + 1`。显式实例化整个类仍检查已有的成员定义。函数模板调用只替换实际使用的形参默认值。运行 `tcpp -std=c++17 -run tests/cxx17/member-instantiation.cpp`。

[变量模板](tests/cxx17/direct-variables.cpp) 支持 `template<auto N> auto add([](auto x) { return N + x; });`。圆括号和直接花括号初始化的 auto 只接受一个初值。`std::initializer_list<T>` 可用嵌套花括号逐个构造类元素，见[列表样例](tests/cxx17/list-elements.cpp)。[常量构造样例](tests/cxx17/constant-links.cpp) 演示嵌套成员的复制和更新。

[成员函数指针模板实参](tests/cxx17/method-values.cpp) 可以使用前面的类和返回类型，例如 `template<class C, class R, R(C::*M)(int) const = nullptr>`。实例化时按完整签名选择重载。运行 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/method-specializations.cpp` 可检查同名方法在不同签名下的[偏特化选择](tests/cxx17/method-specializations.cpp)。仍有限制，见[成员指针声明](docs/architecture.md#成员指针声明)。

[整数包和类型包](tests/cxx17/mixed-packs.cpp) 可以由同一次调用分别推导。例如 `dot(Order<2,3>{}, 6, 10L)` 将两个系数和两个实参相乘再相加，结果为 42。支持显式给出前缀，从 std::index_sequence 推导下标，或将[两组类型](tests/cxx17/paired-types.cpp)逐项组合。只有同一个展开式同时使用两个包时才要求长度相等。运行 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/mixed-packs.cpp`。

[可变参数](tests/cxx17/ellipsis.cpp) 支持 C++17 省略逗号的写法。如果 T 是普通类型参数，`f(T...)` 的第一个参数用于推导 T，其余实参按 C 可变参数传递。如果 T 本身是类型包，`f(T...)` 展开为相应数量的定型参数。

[泛型 Lambda](tests/cxx17/lambda-folds.cpp) 可以把外层函数的参数包和自身形参包按位置配对。例如 `[&](auto&... ys) { ((ys += xs), ...); }` 把每个 xs 加到对应的 ys 上。同时展开的包必须等长，单独用 sizeof... 查询长度时没有这个要求。运行 `tcpp -std=c++17 -run tests/cxx17/lambda-folds.cpp`。

[非类型参数包](tests/cxx17/fold-parameters.cpp) 可以在函数形参类型里折叠。例如 [静态库](examples/adapters) 中 `available<16, 32>({6})` 先得到 Capacity<48>，再用 6 初始化已用容量，结果为 42。当前支持单个整数实参的类模板。首个实参为花括号列表时，需要唯一的函数模板候选，并能从显式模板实参和默认值确定形参类型。

[函数模板形参替换](tests/cxx17/parameter-substitution.cpp) 支持从其他实参推导 T，再检查 `typename T::type`、`decltype(T::flag)` 或 `std::enable_if_t<条件, int>`。即使调用方省略了带默认值的形参，也会检查其类型。尚不支持任意依赖声明符和完整的表达式 SFINAE。

[非类型模板实参](tests/cxx17/value-expressions.cpp) 支持相等、位运算、左移和条件表达式。大于和右移需要括号，例如 `Value<(84 >> 1)>`。精简 utility 的 [move 和 forward](tests/cxx17/forwarding.cpp) 支持显式转发临时对象。分发精简头文件时请保留内部头文件 `__tc_reference`。升级后请用同版头文件重编译依赖 utility 的库和程序。

[跨文件实例化示例](examples/adapters) 将带依赖形参的函数模板定义放在静态库里，调用方通过 extern template 和函数指针使用同一实例。运行 `tcpp -std=c++17 -I libcxx/include examples/adapters/adapter.cpp -run examples/adapters/main.cpp`。

[嵌套类模板偏特化](tests/cxx17/nested-types.cpp) 支持从 `Trait<Pair<T,T>>` 检查重复类型，从 `Select<0,Types<H,T...>>` 取出首项。函数重载可以按类型数量区分 `Types<T>`、`Types<A,B>` 和 `Types<T...>`。[双包展开](tests/cxx17/zip-types.cpp) 用 `List<Link<A,B>...>` 按位置配对两个等长类型包。[自定义结构化绑定](tests/cxx17/tuple-pack.cpp) 使用带整数索引和类型包的 get。当前仅支持一层这样的依赖类模板模式、最多两个独立类型形参和一个尾包。

[静态库累加示例](examples/weights) 在库和主程序中分别推导和显式指定模板实参。相同实例共享局部静态变量，不同整数或类型序列分别累加。运行 `tcpp -std=c++17 examples/weights/weights.cpp -run examples/weights/main.cpp`。

[结构化绑定与限定符](tests/cxx17/binding-cv.cpp) 支持 volatile 和 const volatile 修饰的数组、类对象、位域和范围循环。数组按值分解也保留元素的 const 和 volatile。mutable 成员保留 volatile，引用成员保持原来的引用类型。运行 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/binding-cv.cpp`。精简 std::tuple 没有 volatile get。

[尚未定义的返回类型](tests/cxx17/decltype-forward.cpp) 可用于 `decltype(fetch(7))`，包括函数指针和成员调用。用在中间表达式、sizeof 或实际调用时仍需完整类型。

[可覆盖的静态库默认实现](examples/hooks) 使用 GNU 扩展 `#pragma weak 名字`。名字按 ELF 链接名匹配，未定义的弱引用允许为空，不支持别名赋值。运行 `tcpp examples/hooks/defaults.cpp -run examples/hooks/main.cpp`，或用 `tcpp -DCUSTOM_HOOKS examples/hooks/defaults.cpp examples/hooks/override.cpp -run examples/hooks/main.cpp` 启用应用实现。另支持 [GNU 空指针常量与受限形参](tests/cxx17/null-extensions.cpp)，不据此做别名优化。

[前置声明与静态库](examples/forward) 允许在头文件里先声明类、按值传递它的函数和回调，再写出类定义。运行 `tcpp -std=c++17 examples/forward/pricing.cpp -run examples/forward/main.cpp`。定义或调用函数时仍须提供完整的按值类型。[全局限定名](tests/cxx17/qualified-types.cpp) 可通过前导 :: 绕过同名成员或局部变量。[指针查询](tests/cxx17/pointer-query.cpp) 中的 sizeof、alignof 和 typeid 可直接查询类模板指针，无需先展开类体。复杂嵌套声明和其他模板上下文仍有限制。

[从数组和类模板推导整数](tests/cxx17/deduction-values.cpp) 支持 `Slice(T (&data)[N])` 和非类型推导指引。[两个整数实参](tests/cxx17/deduction-pairs.cpp) 可按位置交换、重复或固定其中一个值。[模板作为参数](tests/cxx17/deduction-models.cpp) 支持 `template<template<int> class Model>` 及形如 `template<class U, template<U> class Key>` 的函数与构造函数。运行 `tcpp -std=c++17 -run tests/cxx17/deduction-models.cpp`。当前只支持一个带单个整型参数的模板形参。

[同一条声明中的多个函数](tests/cxx17/prototypes.cpp) 支持在命名空间中写 `extern int total, *address(), &current(), read(int);`。每个函数保留自己的返回方式和参数列表。C++17 的 constexpr 函数可以通过指针或引用接收具有非平凡析构函数的对象。运行 `tcpp -std=c++17 -run tests/cxx17/prototypes.cpp`。

[类成员与同名自由函数](tests/cxx17/member-spelling.cpp) 可以共存。例如类内的 `swap(other)` 调用成员，`std::swap(a, b)` 调用命名空间函数。运行 `tcpp -std=c++17 -run tests/cxx17/member-spelling.cpp`。

[用 using 导入运算符](tests/cxx17/using-operators.cpp) 支持从多个基类导入转换函数，例如 `using Source<T>::operator T...;`，也支持按目标类型选择 `&Arithmetic::operator+`。有多个可见重载时，不能单靠 auto 推导函数地址。派生类可以公开基类的受保护运算符，其他成员和继承关系的访问权限保持不变。类模板的普通转换函数可以在类外定义。运行 `tcpp -std=c++17 -run tests/cxx17/using-operators.cpp`。尚未覆盖导入成员函数模板、多个嵌套参数包同步展开及任意复杂转换类型。

[数组参数包](tests/cxx17/array-packs.cpp) 支持用 `Cell{I, 2 * I}...` 构造对象数组，也可以写 `{I, I + 1}...` 或展开指针表达式。省略数组长度时会计入展开前后的固定元素。常量表达式可以通过下标和首尾引用读取结构体成员。精简 `<array>` 增加 front、back、empty、max_size、cbegin 和 cend。运行 `tcpp -std=c++17 -I include -I libcxx/include -run tests/cxx17/array-packs.cpp`。当前 std::array 仍要求长度为正，暂未覆盖整行多维数组展开。

[替换动态分配函数](tests/cxx17/replace-main.cpp) 支持全局和类内的 `operator new`、`operator new[]`、`operator delete`、`operator delete[]`，以及全局和类内带大小的释放函数。可跨文件提供全局替换定义。运行 `tcpp -std=c++17 tests/cxx17/replace-lib.cpp -run tests/cxx17/replace-main.cpp`。单对象不再带 TinyCPP 的数组头，**升级到 0.248.0 时须重新编译参与分配和释放的目标文件与静态库**。数组仍使用 TinyCPP 专用布局。

[分配重载示例](tests/cxx17/allocation-overloads.cpp) 覆盖构造失败、私有释放函数的访问检查、显式 `::new` 与 `::delete`、`new(std::nothrow)` 和异常回退。运行 `tcpp -std=c++17 -I include -I libcxx/include -run tests/cxx17/allocation-overloads.cpp`。默认分配失败时查找 `std::get_new_handler()`，处理函数正常返回后重试，未安装时抛出 `std::bad_alloc`。见[跨文件重试示例](tests/cxx17/new-handler-main.cpp)。

[全局带大小释放](tests/cxx17/sized-release-main.cpp) 适用于完整单对象和具有非平凡析构函数的数组。类内同时有匹配的两种形式时，优先使用不带大小的重载。运行 `tcpp -std=c++17 -I include -I libcxx/include tests/cxx17/sized-release-lib.cpp -run tests/cxx17/sized-release-main.cpp`。升级到 0.278.0 后，请重编参与跨文件多态释放和异常传播的目标文件与静态库。

[类模板静态回调与默认成员](tests/cxx17/lambda-members-main.cpp) 支持用无捕获 Lambda 初始化函数指针。形如 `template<class T> T (*Pipeline<T>::apply)(T) = [](T n) { return n + n; };` 的定义可以放在头文件里。相同特化在不同源文件中共享可写的回调槽。单个翻译单元内，同一默认成员初始化器的 Lambda 在多个对象间共享函数地址和函数内静态变量。运行 `tcpp -std=c++17 tests/cxx17/lambda-members-lib.cpp -run tests/cxx17/lambda-members-main.cpp`。暂未覆盖跨文件默认 Lambda 身份、类模板静态引用和带参数包的类外定义。

[volatile 与 const volatile](tests/cxx17/methods-cv-main.cpp) 支持限定对象、数组、指针、引用、成员函数和成员函数指针。按值形参的顶层限定不区分重载，函数体内保留形参的声明类型。`auto copy = v;` 去掉顶层限定，`auto &ref = v;` 保留限定。精简 `<type_traits>` 提供 is_volatile、remove_volatile、remove_cv 及其简写。运行 `tcpp -std=c++17 -I libcxx/include tests/cxx17/methods-cv-lib.cpp -run tests/cxx17/methods-cv-main.cpp`。部分 auto 返回类型和复杂嵌套声明符尚未覆盖。volatile 不提供原子性和线程同步。

[成员函数指针的参数包推导](tests/cxx17/methods-packs.cpp) 支持从 `R(C::*)(A...) const & noexcept(B)` 提取所属类、返回类型、参数列表和异常说明。可以按左值与右值限定重载、通过返回引用修改对象，也可以声明 `template<class X, class Y, class... P>`。回调参数中的 `noexcept(T::value)` 在选择候选时检查，缺少成员或值不是常量时可以选用备用重载。运行 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/methods-packs.cpp`。当前模式支持至多两个固定类型后接一个类型包，尚未覆盖任意嵌套声明符与完整表达式替换规则。

[返回时的隐式移动](tests/cxx17/conversion-return.cpp) 支持从局部变量和按值参数返回不同类型的类对象。若 `R` 同时提供 `R(Input &)` 和 `R(Input &&)`，则 `R f(Input in) { return in; }` 优先使用后者。引用参数、静态对象和成员表达式保留左值语义。测试还覆盖只接受左值的转换函数和先声明、后定义的引用类型偏特化。运行 `tcpp -std=c++17 -run tests/cxx17/conversion-return.cpp`。当前未覆盖全部隐式特殊成员规则和可选的具名返回值优化。

[运算符模板](tests/cxx17/operator-templates.cpp) 支持成员和非成员模板、普通重载竞争、按实参命名空间查找、链式引用返回及显式调用。例如 `sink << 20 << 22L` 可分别推导 int 和 long，`operator+<int>(m, 22)` 指定模板实参。还可从 `Pair<A,B>` 或 `Pair<B,A>` 推导两个类型。运行 `tcpp -std=c++17 -run tests/cxx17/operator-templates.cpp`。当前未覆盖分配运算符模板、任意嵌套推导和完整的偏序规则。模板实例采用 TinyCPP 内部符号。后置自增和自减的占位形参必须为 int，TinyCPP 会在声明时拒绝明确写成 long 的形参。

[跨文件异常示例](tests/cxx17/exception-main.cpp) 演示 `throw`、按值或引用捕获、`catch (...)`、重抛、局部对象逆序析构和静态初始化失败后重试。运行 `tcpp -std=c++17 tests/cxx17/exception-lib.cpp -run tests/cxx17/exception-main.cpp`。异常传播使用 TinyCPP 自有的单线程实现。参与传播的所有函数和静态库都要用同版 TinyCPP 重编译，异常不能跨越 GCC 或 Clang 生成的栈帧。暂不支持并发异常。

[运行时类型异常](tests/cxx17/exception-rtti-main.cpp) 可按具体类型或 `const std::exception &` 捕获，支持虚函数 `what()` 和重抛。抛出端使用引用 `dynamic_cast` 无需头文件。使用 `<typeinfo>` 声明两种具体异常，或仅包含 `<exception>` 使用基类。运行 `tcpp -std=c++17 -I libcxx/include tests/cxx17/exception-rtti-lib.cpp -run tests/cxx17/exception-rtti-main.cpp`。精简头文件依赖 TinyCPP 内建类型，异常传播只适用于同一套 TinyCPP 调用约定。

[类异常对象](tests/cxx17/exception-objects-main.cpp) 支持直接构造不可复制的异常、按值复制和通过基类捕获。普通函数、成员函数、构造函数和析构函数可以使用函数 try 块。用 `tcpp -std=c++17 tests/cxx17/exception-objects-lib.cpp -run tests/cxx17/exception-objects-main.cpp` 观察构造失败时的成员析构顺序及构造函数处理器的隐式重抛。0.233.0 扩展了异常对象的内部布局，请重编译相关目标文件。[过对齐异常](tests/cxx17/exception-aligned-main.cpp) 支持最高 4096 字节的对象、按值捕获与嵌套重抛。构造实参中复杂临时对象的清理仍有缺口。

0.280.0 从实际选中的初始化和赋值操作推导类内首次声明为 `= default` 的构造函数与赋值运算符的异常说明。默认成员初值参与默认构造，复制和移动不重新求值这些初值。显式指定的 `noexcept` 优先。参考[构造与赋值对照](tests/cxx17/constructor-spec-main.cpp)和[静态库客户端](examples/dispatch/main.cpp)。

即使成员的构造函数声明为 `noexcept`，调用它时省略的实参也可能抛出。TinyCPP 把这种情况计入外层默认构造函数的异常说明。见[独立用例](tests/cxx17/omitted-argument.cpp)及[宿主编译器差异](docs/architecture.md#默认化特殊成员和部分构造清理)。

[复制与移动](tests/cxx17/transfer-unwind.cpp)或[数组与聚合对象](tests/cxx17/aggregate-unwind.cpp)初始化中途抛出时，先按逆序销毁已完成的子对象，再回收动态存储。已存在的对象在赋值失败后继续存活。涉及这些路径时，请同步重编静态库和客户端。

[析构函数的 try 块](tests/cxx17/destructor-try-lib.cpp) 还能捕获成员和基类在销毁时抛出的异常。处理器执行到末尾会重抛，显式 `return;` 可以结束处理。如果只有析构函数体可能抛出异常，需要显式写 `noexcept(false)` 才能向外传播。用 `tcpp -std=c++17 tests/cxx17/destructor-try-lib.cpp -run tests/cxx17/destructor-try-main.cpp` 检查。

从 0.279.0 起，省略异常说明时，析构函数的 `noexcept` 取决于按值成员、数组元素和基类的析构函数。成员可以写在析构声明之后。显式 `noexcept` 仍会阻止异常逸出。使用 `<type_traits>` 中的 `is_destructible`、`is_nothrow_destructible` 和 `is_trivially_destructible` 或对应的 `_v` 查询。请用同一版本重编可能传播析构异常的静态库和调用方。见[跨文件示例](tests/cxx17/destructor-spec-main.cpp)和[嵌套 try 退出测试](tests/cxx17/cleanup-scope.cpp)。

[虚继承示例](tests/cxx17/virtual-base-main.cpp) 让两个分支共享一个 Root。最派生类决定 Root 的初值，每个构造和析构阶段都通过 Root 指针核对当前覆盖函数。还检查共享地址、协变返回、横向转换、复制和非多态虚基类。运行命令为 `tcpp -std=c++17 -I libcxx/include tests/cxx17/virtual-base-lib.cpp -run tests/cxx17/virtual-base-main.cpp`。0.230.0 的虚基类布局和构造入口为 TinyCPP 专用。含虚继承的所有翻译单元和静态库须用同版 TinyCPP 重编译，不能与宿主编译器生成的这类对象混链。

[静态常量回调表](tests/cxx17/methods-constant.cpp) 支持在类内用 `static constexpr` 定义字面类对象和对象数组。记录可以包含字符串指针及成员函数指针。在常量表达式中可复制记录、比较回调和调用已知的非虚 constexpr 方法。类外可重复声明相同类型及省略最外层数组长度，不能再次提供初值。C++17 的 constexpr 构造函数必须在成员初始化列表或类内默认值中初始化成员指针。用聚合列表初始化时，省略的成员指针取空值。多层聚合建议显式写出每层花括号。当前仅为简单标量字段构成的记录识别部分省略花括号的写法。

同一个类中，`static int f(int)` 和 `int f() const` 可共用函数名。用 `int (*p)(int) = C::f;` 选择静态函数，用 `int (C::*q)() const = &C::f;` 选择实例方法。调用 `get().f(40)` 时即使选中静态函数也会执行一次 `get()`。用 `using C::f;` 可在派生类中保留这组重载，再增加新签名。[多层导入](tests/cxx17/using-mixed.cpp) 包含虚调用和显式限定调用。[取址示例](tests/cxx17/using-address.cpp) 展示如何用目标指针类型选择不同基类的实现。

[重载函数取址](tests/cxx17/methods-address.cpp) 使用目标回调的参数和返回类型选择普通函数或函数模板。例如 `template<class T> T create(); long (*p)() = create;` 会选中 `create<long>`。成员函数指针还会检查 const 和引用限定，支持 `&C::read<int>`、从 `R C::*` 推导成员与所属类型，以及对非虚基类的显式反向转换。无明确目标且候选不唯一时需要补充指针类型或显式转换。暂未支持所有嵌套依赖类型和多个外层重载同时提供不同回调目标的情形。

[成员函数指针](tests/cxx17/methods-main.cpp) 支持 `int (Counter::*op)(int) = &Counter::add;`、`(c.*op)(22)` 和 `(ptr->*op)(22)`。可以调用虚函数，按值传递、返回或比较指针，也可把基类方法绑定到有唯一可访问基类的派生类。支持 const、引用限定、noexcept 和 `std::is_member_function_pointer_v`。用 [模板示例](tests/cxx17/methods-template.cpp) 查看目标类型如何选择重载。[常量求值](tests/cxx17/methods-constant.cpp) 支持按值传递、选择、返回并调用已知的非虚 constexpr 方法。局部声明和动态数组同样支持成员函数指针。暂未覆盖依赖类名的全部组合和通过虚基类转换成员函数指针。旧版目标文件未保证成员函数地址为偶数，使用此功能前需重编译涉及的类。

```sh
tcpp -std=c++17 -I libcxx/include tests/cxx17/methods-lib.cpp -run tests/cxx17/methods-main.cpp
tcpp -std=c++17 -I libcxx/include -run tests/cxx17/methods-template.cpp
tcpp -std=c++17 -run tests/cxx17/methods-constant.cpp
tcpp -std=c++17 -run tests/cxx17/methods-address.cpp
```

[全局 using 声明](tests/cxx17/using-list.cpp) 支持在命名空间中用 `using ::name;` 导入全局函数、类型和变量。模板中非依赖的类型别名按定义时的可见范围查找，稍后重开命名空间声明同名别名不会改变已定义模板的字段类型。精简的 `<cstdio>` 和 `<cstring>` 通过这些声明公开已有 C 符号。独立运行时可用 `std::snprintf(buf, sizeof(buf), "%s/%d", "row", 42)`，返回未截断的字符数。容量为零时可传入空指针。另提供 sprintf、vsprintf 和 vsnprintf，支持 %p 和[整数格式](tests/abi/integer-format.cpp) `%lld`、`%llu`、`%#llx` 等，含 hh、h、l、ll、z、动态宽度和精度。sprintf 和 vsprintf 由调用方保证容量足够。参见[缓冲区对照](tests/abi/buffer-format.cpp)。

[空指针类型与重载](tests/cxx17/nullptr-main.cpp) 支持 `std::nullptr_t`、`decltype(nullptr)`、`auto n = nullptr;` 和 `template<auto V>`。调用 `select_null(nullptr)` 时优先匹配 nullptr_t 形参，调用 `select_null(0)` 时优先匹配 int。提供 is_null_pointer、is_scalar、is_fundamental、is_compound 及其 _v 形式。运行 `tcpp -std=c++17 -I include -I libcxx/include tests/cxx17/nullptr-lib.cpp -run tests/cxx17/nullptr-main.cpp`。

[类型特征](tests/libcxx/traits.cpp) 新增 `is_signed`、`is_unsigned`、`is_object`、`is_void`、`is_array` 和对应的 `_v` 写法。支持 `using Rows = const int[][3];` 和 `std::is_array_v<int[]>`。对 Rows，`rank_v` 为 2，`extent_v` 在第 0 维为 0，在第 1 维为 3。去掉一层的 `remove_extent_t` 得到 `const int[3]`，去掉全部维度的 `remove_all_extents_t` 得到 `const int`。未知外层长度可用于类型判断，不能直接用于 sizeof 或无初值的 new。定义对象时可用初值确定长度，例如 `using Row = int[]; Row a{42}, b{19, 23};`。两个数组分别有一个和两个元素，Row 仍为未知长度。执行 `tcpp -std=c++17 -I libcxx/include -run tests/libcxx/traits.cpp`。

[构造失败清理](tests/cxx17/exception-allocation-main.cpp) 覆盖普通对象、嵌套分配和多维动态数组。构造抛出时只逆序析构已完成的元素，然后释放存储。普通分配失败抛出 `std::bad_alloc`。用 `tcpp -std=c++17 -I include -I libcxx/include tests/cxx17/exception-allocation-lib.cpp -run tests/cxx17/exception-allocation-main.cpp` 验证。若连异常对象也无法分配，当前运行时会终止。

[动态数组](tests/cxx17/allocation.cpp) 支持 `new int[n]{19, 23}`、指针和浮点元素及参数包展开。初值按顺序执行，未列出的元素清零。常量长度不足时编译报错，动态长度不足、为负或超出对象上限时抛出 `std::bad_array_new_length`，不会执行列表初值。暂不支持带非空列表的多维数组或类数组。运行 `tcpp -std=c++17 -run tests/cxx17/allocation.cpp`。

[静态对象里的自引用](tests/cxx17/constexpr-array.cpp) 支持在默认成员初值或构造函数中直接保存 `this`。例如 `struct A { A *p = this; }; constexpr A a[2][3] = {};`，每个元素都指向自己。复制对象时，指针仍指向原对象。同一行内可对指向可写和只读元素的指针求差，结果类型为 long。运行 `tcpp -std=c++17 -run tests/cxx17/constexpr-array.cpp` 可检查静态和自动存储对象。尚未支持所有间接返回或转换后的自引用。

[引用非类型模板参数](tests/cxx17/template-references.cpp) 支持 `template<int &N>`、`template<auto &Object>` 和 `template<const auto &Object>`。具名全局对象与局部静态对象按存储身份区分，支持通过非 const 引用写回。函数和静态成员的 `auto &` 返回值保留左值属性，`const auto &` 保留只读限制。运行 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/template-references.cpp`。`template<decltype(auto) V>` 根据每个实参独立推导，`Exact<base>` 保存常量值，`Exact<(base)>` 保留对原对象的引用。[混合参数包](tests/cxx17/decltype-pack.cpp) 在写入前后读取同一个引用，CI 单独记录 Clang++ 对该例的常量表达式诊断。类内定义的静态和普通成员函数也支持 `decltype(auto)` 返回值，返回函数引用后可继续调用或取址。具名函数可绑定到固定签名、函数类型别名和 `auto &` 引用参数或引用包，保留 noexcept 类型信息。暂限可直接解析的静态目标，尚未完整支持重载集和间接引用表达式。成员模板 `operator()` 支持 `reader()`、`reader.operator()<long>()` 和按对象的 const 与引用限定选择方法。GCC nontype-auto22 使用原入口，nontype-auto16 和两份 constexpr-template 原例验证空类静态对象，constexpr-specialization 检查前后不一致的特化声明。

[自由函数模板显式特化](tests/cxx17/literals-main.cpp) 支持完整、部分或省略模板实参的写法。例如 `template<> constexpr int offset<int>(int n) { return n + 2; }` 可被 `offset(40)`、`offset<int>(40)` 和取址表达式选中。也支持字面量运算符对特定字符包的特化。[按签名推导的示例](tests/cxx17/function-specializations.cpp) 覆盖参数类型相同、指针模式、const 引用和 noexcept 的匹配，运行 `tcpp -std=c++17 -run tests/cxx17/function-specializations.cpp` 可验证。暂不支持仅靠返回类型推导模板参数、自动推导主模板返回类型的特化和完整的模板偏序。

[自定义字面量示例](tests/cxx17/literals-main.cpp) 可用 `tcpp -std=c++17 tests/cxx17/literals-lib.cpp -run tests/cxx17/literals-main.cpp` 运行。整型说明符支持 `long long unsigned`、`int unsigned short` 等不同次序。支持下划线开头的用户后缀、unsigned long long 整数、四种字符、字符串与长度、接收 const char * 的数字原始拼写。长度按码元计算，保留内嵌零。可用 `using namespace units;` 或 `using ticks::operator"" _ticks;` 引入后缀。数字字面量模板支持 `template<char... C>`，例如 `1.0e+3_digits` 将六个字符传给模板。暂不支持 long double 形参。GCC udlit 的十份运行原例验证常量数组长度、字符串长度、符号、重载、名字导入、函数地址、原始拼写、模板声明和显式特化，另有十份拒绝用例，结果见 user-literals.json。

[宽字符跨文件示例](tests/cxx17/unicode-main.cpp) 可用 `tcpp -std=c++17 -I libcxx/include tests/cxx17/unicode-lib.cpp -run tests/cxx17/unicode-main.cpp` 运行。目标为 Linux x86-64，`wchar_t` 是 32 位有符号独立类型，`char16_t` 和 `char32_t` 分别使用 UTF-16 和 UTF-32 码元。支持 L、u、U 前缀的字符、字符串和原始字符串。一个补充平面的字符在 UTF-16 字符串中占两个码元，不能写成单个 char16_t 字符。相邻的无前缀片段采用整组字符串的编码，不同的显式编码不能混用。

[UTF-8 与原始字符串](tests/cxx17/utf8.cpp) 可用 `tcpp -std=c++17 -run tests/cxx17/utf8.cpp` 运行。C++17 中 `u8'x'` 的类型是 char。普通和 u8 字符串支持十六进制、八进制及 Unicode 转义，支持 `R"(a\nb)"` 和 `u8R"tag(中)tag"` 等原始字符串。原始内容不展开宏，也不删除反斜杠换行。精简 `<experimental/type_traits>` 只提供 is_same_v，供 GCC utf8.C 核对类型，utf8-2.C 要求 G++ 和两代 TinyCPP 报告 __cpp_unicode_characters 为 201411，Clang++ 对此值的诊断单列为参考差异，utf8-neg.C 检查拒绝非法字符，报告见 utf8.json。

[常量构造示例](tests/cxx17/constant-constructors.cpp) 中的 `Snapshot` 在构造函数体中用 `[*this]` 复制已经初始化的字段。`count_effects` 演示带省略号的 constexpr 函数和匿名实参的副作用。可以在同一完整表达式中读取临时对象的数组字段，如 [ShortRow 示例](tests/cxx17/constexpr-array.cpp) 所示。在 C++17 常量表达式里不能使用 `va_start` 遍历实参。运行 `tcpp -std=c++17 -run tests/cxx17/constant-constructors.cpp` 可比较编译期断言与运行期结果。

[常量 Lambda 示例](tests/cxx17/constexpr-lambda.cpp) 中的 `use_bound` 通过引用捕获的局部常量对象计算模板实参。`edit_buffer` 和 `fill_values` 展示常量求值期间修改局部聚合的数组字段和二维标量数组。可运行 `tcpp -std=c++17 -run tests/cxx17/constexpr-lambda.cpp`。写入仅支持本次求值内有花括号初值的可写数组及聚合中的标量数组，不能带出局部地址。

[具名联合体示例](tests/cxx17/unions-main.cpp) 覆盖共享存储、初始化、平凡复制、构造函数、位域和跨文件参数返回。运行 `tcpp -std=c++17 -I libcxx/include tests/cxx17/unions-lib.cpp -run tests/cxx17/unions-main.cpp`。支持 `std::is_union_v`，常量求值跟踪活动标量和类成员，允许其他成员是标量数组。`Pair` 与 `Envelope` 展示如何在具名和匿名联合体中构造类成员并读取常量。支持联合体模板、指针偏特化、显式特化和类内嵌套匿名联合体。[单独的扩展用例](tests/cxx17/unions-nested.cpp) 中的 `Nested` 检查三层匿名联合体的常量构造、位域与成员指针。类和联合体可在定义内用 `static constexpr const int &ref = Source::value;` 或 `inline static int &ref = counter;` 绑定静态对象及固定偏移子对象。还支持 `struct Shared { static long &left; };` 配合类外定义 `long &Shared::left = data.x;`，以及命名空间作用域的 `extern`、`constexpr` 和 `inline` 左值引用。普通命名空间引用可读取先前初始化的引用地址。块作用域支持自动和静态匿名联合体，命名空间作用域支持 `static union { int n; unsigned char raw[4]; };`。这些匿名联合体可包含公开的普通标量和标量数组。暂不支持静态引用绑定临时对象、任意运行时计算地址，以及需要非平凡复制或析构的联合体成员。

[局部静态常量示例](tests/cxx17/static-local.cpp) 展示函数内 `static constexpr` 聚合和常量构造，支持用静态常量对象的结构化引用绑定做整数断言。只含匿名位域的基类不占绑定名。GCC 原例 `decomp36.C` 同时覆盖这三项。需要运行时构造的局部静态对象见下方示例。

[位域示例](tests/cxx17/bitfields-main.cpp) 覆盖有符号和无符号整数、布尔值、匿名填充、零宽分隔、结构化绑定和常量构造。用 `tcpp -std=c++17 tests/cxx17/bitfields-lib.cpp -run tests/cxx17/bitfields-main.cpp` 运行。布局以 Linux x86-64 SysV 为准。宽于底层类型的位域保留填充位，声明宽度上限为 127 位，有效数据最多 64 位。[条件位域](tests/cxx17/bitfields-conditional.cpp) 可在不同宽度的字段或普通变量中选择写入目标。

[类型查询示例](tests/cxx17/typeid-main.cpp) 使用精简的 `<typeinfo>`。支持 `typeid(T)`、`typeid(expr)`、类型比较、`name()`、`before()` 和 `hash_code()`。运行 `tcpp -std=c++17 -I libcxx/include tests/cxx17/typeid-lib.cpp -run tests/cxx17/typeid-main.cpp`。查询时区分函数与函数指针，忽略数组元素的顶层 const。可查询外层长度未知的数组和元素类仅有前置声明的数组。即使另一翻译单元已定义元素类，类型仍按元素名和每一维的长度匹配。类型名使用 TinyCPP 内部编码，类型描述符只适用于本编译器。查询空指针解引用的多态类型会抛出 `std::bad_typeid`，非多态表达式保持不求值。

[dynamic_cast 示例](tests/cxx17/dynamic-main.cpp) 覆盖非虚继承的向上、向下和横向转换，以及从次基类转为 `void *`。指针转换失败返回空指针。引用支持类左值和已有的亡值，运行时匹配失败会抛出 `std::bad_cast`。用 `tcpp -std=c++17 tests/cxx17/dynamic-lib.cpp -run tests/cxx17/dynamic-main.cpp` 运行。TinyCPP 自有的类型描述符在 0.228.0 更新。请重编译使用 RTTI 的所有翻译单元，不能混用宿主 RTTI。

[虚函数示例](tests/cxx17/virtual-main.cpp) 覆盖非虚单继承和多重继承、主次虚表、成员指针、纯虚函数、隐式覆盖、`override`、`final` 和显式基类调用。在仓库或 Linux 开发包根目录运行 `tcpp -std=c++17 -I libcxx/include tests/cxx17/virtual-lib.cpp -run tests/cxx17/virtual-main.cpp`。[虚析构示例](tests/cxx17/virtual-delete.cpp) 验证经基类指针释放、纯虚析构的类外定义、隐式派生析构、数组逆序清理和空指针删除。用 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/virtual-delete.cpp` 运行。分配与释放须使用同一套 TinyCPP 运行时。覆盖方法支持返回指向派生类的指针或引用，要求基类可访问且唯一。非零偏移的协变返回保留空指针，并支持跨多层覆盖的累积偏移。支持类模板的 `final`。暂不支持虚基类、需要调整返回地址的 C 式变参方法或完整 RTTI。

[异常说明推导](tests/cxx17/exception-deduction.cpp) 支持从 `int (*fn)(int) noexcept(B)` 推导布尔模板参数 B，并按函数类型或函数指针类型选择类模板偏特化。常量求值可传递、比较、改写并调用普通函数指针。异常说明可直接使用布尔模板参数。

[函数类型偏特化](tests/cxx17/callback-packs.cpp) 可从 `R(A...) const &`、`R(A...) const && noexcept`、函数指针和函数引用中提取结果与参数包。函数自身的引用限定和指向函数的引用分别匹配。支持固定异常说明、直接推导的 `noexcept(B)` 及末尾 C 风格变参。可用 `using signature = R(A...) noexcept(B);` 重建签名。支持方法的 const 与 volatile 组合。尚不支持任意嵌套模式。

[可变参数回调](tests/cxx17/callback-packs.cpp) 支持 `R (*fn)(A...) noexcept(B)` 和函数引用形式。用 `tcpp -I libcxx/include -run tests/cxx17/callback-packs.cpp` 检查空参数包、重载选择、常量调用及引用返回写回。固定前缀可使用具体类型、直接类型参数和简单指针或引用，尚不支持任意嵌套的依赖声明符。

[函数地址偏特化](tests/cxx17/template-addresses.cpp) 支持 `template<class R, class... A, R (*F)(A...)> struct Dispatch<F>`。由 `Dispatch<&func>` 推导返回类型和参数包，并在静态成员里调用 `(*F)(args...)`。仅覆盖单个自动推导的函数指针值和固定异常说明。用 `tcpp -I libcxx/include -run tests/cxx17/template-addresses.cpp` 检查调用结果和引用写回。

[常量函数指针](tests/cxx17/template-addresses.cpp) 支持用函数名、取地址、已有常量回调或空指针初始化。例如 `constexpr int (*p)(int) noexcept = plus_one;`。支持以回调作为非类型模板实参，以及在常量表达式中调用已定义的 constexpr 函数。可从指向 noexcept 函数的指针转换为普通函数指针，反向转换报错。目前仅覆盖静态可确定的普通函数地址。

[泛型 Lambda 的函数签名](tests/cxx17/lambda-signatures.cpp) 支持按实参推导异常说明和尾置返回类型，例如 `[](auto &x) noexcept(noexcept(++x)) -> decltype((x)) { return x; }`。支持用函数类型别名声明普通函数、以 `const` 和引用限定区分函数类型。C++17 的 `throw()` 等价于 `noexcept(true)`。

[命名空间结构化绑定](tests/cxx17/global-bindings.cpp) 支持在函数外用 `auto [x,y] = point;` 复制平凡对象或定长数组，或用 `auto &[x,y] = frame.position;` 直接修改原字段。支持静态对象及其子对象的全局左值引用和函数内的静态左值引用。按值拆分暂用启动函数初始化，尚未覆盖常量初始化、非平凡复制、引用字段及跨翻译单元的分解声明 ABI。

[函数默认实参](tests/cxx17/default-expressions.cpp) 支持在调用时执行函数、绑定全局变量的引用和创建临时对象，如 `int use(const Tick &tick = Tick());`。传入显式实参时不会计算对应的默认表达式。推导指引可以使用省略号作为后备候选。

[构造函数模板示例](tests/cxx17/constructor-templates.cpp) 支持类内定义、普通构造函数与模板的重载选择、显式构造、参数包和引用折叠。可从 `template<class U> Entry(T, U)` 推导类的 T 和构造函数的 U，也支持 `Outer<int>::Inner row(20, 5.5, 22L);`。隐式推导指引当前支持一个外层类型参数和一个构造函数类型参数或尾部类型包。普通类支持构造函数模板的类外定义，类模板的双层模板头和完整偏序仍待实现。

[嵌套类模板偏特化](tests/cxx17/indexed-specialization.cpp) 支持从 `Box<T, N>` 或 `const Box<T, N>` 同时推导类型和定长整数参数，也可保留外层索引 `I`。精简 `<array>` 提供 `tuple_size`、`tuple_element`、按值类别转发的 `std::get<I>(a)` 和结构化绑定。示例为 `std::array<int, 2> a = {{19, 23}}; auto &[x,y] = a; ++x;`。暂不支持任意模板偏序。

[按类型偏特化](tests/cxx17/indexed-specialization.cpp) 支持 `template<int I> struct Index<I, Sample>`，包括固定的 const、左值引用和右值引用类型。固定下标与固定类型同时命中时需要更具体的显式特化。精简库允许为自定义类型特化 `std::tuple_size` 和 `std::tuple_element`。

[数组迭代器示例](tests/libcxx/array-bound.cpp) 在编译期通过 `<iterator>` 的 `std::begin`、`std::end`、`std::cbegin`、`std::cend` 和 `std::data` 访问原生数组。运行 `tcpp -std=c++17 -I include -I libcxx/include -run tests/libcxx/array-bound.cpp`。

[常量类对象数组](tests/cxx17/constexpr-array.cpp) 支持局部聚合、全局多维聚合、嵌套字段取址和常量默认构造。类体中可以在嵌套类型定义后声明多个字段，如 `struct Data { struct Entry { int n; } rows[2], last; };`。例如 `struct A { int value = 42; }; constexpr A a[2] = {}; static_assert(a[1].value == 42);`。静态类数组序列化暂限 4096 个元素，每一维一次补齐的带默认初始化的元素最多 1024 个。

[静态常量数组成员](tests/libcxx/array.cpp) 支持标量数组字段、构造时的 `words()` 清零，以及通过精简 `std::array` 的 `size()`、`data()`、`begin()`、`end()` 和只读下标进行常量求值。例如 `constexpr std::array<int, 2> a = {{19, 23}}; static_assert(a[0] + a[1] == 42);`。支持局部常量聚合、按值复制和通过引用借用数组成员。常量指针只能在所属对象的生命周期内读取。暂不支持常量求值中修改数组或零长度 std::array。预处理器按目标 LP64 提供 `__SIZE_TYPE__` 和 `__PTRDIFF_TYPE__`。

[双非类型模板参数](tests/cxx17/constexpr-array.cpp) 支持 `template<int R, int C = R + 1>`、`template<auto A, auto B>` 和两个枚举实参。函数及类模板的两个值独立参与实例化，第二个默认值可引用第一个参数。暂不支持从两个数组分别推导两个长度或对双值参数做通用偏特化。

[数组与谓词推导](tests/libcxx/array-bound.cpp) 支持 `template<class T, int N, class Pred>` 形式的函数模板。可以通过 `locate(data, pred)` 一起推导三项，也可以显式指定前缀或全部实参。第三个类型参数还可用于返回类型。暂不支持这个排列下的第三参数默认值及类模板。

[常量数组示例](tests/cxx17/constexpr-array.cpp) 可用 `tcpp -std=c++17 -run tests/cxx17/constexpr-array.cpp` 执行。标量元素的一维和多维 `constexpr` 数组支持全局、局部和类内静态定义。全局数组可从已经初始化的元素计算后续值。支持下标、指针传参、数组引用和 Lambda 引用捕获。例如 `constexpr int a[3] = {19, 23}; static_assert(a[0] + a[1] + a[2] == 42);`。可使用前后置自增、自减和按引用的范围循环。对于静态存储期的常量数组或列表，可用 `constexpr auto p = weights + 1;` 或 `constexpr auto p = fixed.begin() + 1;` 保存指针并用于静态断言。constexpr 函数可以返回全局或调用方数组中的指针，例如 `constexpr const int *offset(const int *p, int i) { return p + i; }`。允许指向末项后一位，读取该位置或已离开作用域的局部数组会使常量求值失败。多维数组按各维度独立校验范围，例如 `constexpr int m[][2] = {{1}, {42}}; constexpr const int *p = m[1]; static_assert(*p == 42);`。支持定长数组 typedef。可在常量表达式中读取窄字符串字面量、静态常量标量及静态常量对象的直接标量成员，例如 `constexpr const char *p = "tinycpp" + 4; static_assert(p[0] == 'c');`。命名空间作用域的一维常量指针表可以引用静态标量数组、行内元素和尾后位置，例如 `int a[2]; constexpr int *p[] = {a, a+2, nullptr}; static_assert(p[1]-p[0]==2);`。表内允许空指针，比较空指针时不会读取目标内容。标量指针支持在常量函数内传入、返回或重置为空，通过 `!p` 或 `p == nullptr` 检查。空指针加减零仍为空，非零偏移与解引用会导致常量求值失败。可写静态数组的元素只能在运行期读取。[类中的常量指针](tests/cxx17/constant-constructors.cpp) 可保存字符串字面量、静态数组及其行内元素的地址，支持委托构造中重新赋值和聚合复制。暂不支持任意多级指针表和指向自身的持久化指针。

[编译期 Lambda 示例](tests/cxx17/constexpr-lambda.cpp) 用 `tcpp -std=c++17 -run tests/cxx17/constexpr-lambda.cpp` 执行。支持显式和隐式 `constexpr`、标量按值捕获、修改局部副本、在同一次常量求值中通过引用写回局部变量，以及通过函数指针调用。还支持 `combine(20, 22)()` 等链式调用、递归泛型闭包和返回对象后访问成员。整数非类型模板实参可通过隐式常量转换得到，见示例中的 `Number<index_value>`。引用捕获不能跨求值帧保存。静态局部变量会阻止编译期调用。

[Lambda 回调示例](tests/cxx17/lambda-pointer.cpp) 支持将空捕获列表的 Lambda 赋给函数指针，泛型参数由目标签名推导，例如 `int (*f)(int) noexcept = [](auto n) noexcept { return n + 1; };`。普通无捕获 Lambda 可用一元 `+` 取得地址，或用 `(*f)(42)` 调用。支持显式转换 `static_cast<int (*)(int)>(f)`、C 风格转换和省略号参数。运行 `tcpp -std=c++17 -DVARIADIC_CALLBACK -I libcxx/include tests/cxx17/lambda-pointer-lib.cpp -run tests/cxx17/lambda-pointer.cpp`。尚未实现多个函数指针重载间的完整转换排序。

[嵌套泛型 Lambda](tests/cxx17/packs.cpp) 可在模板实参中分别展开外层类型包与内层参数的声明类型，例如 `bytes<Prefix..., decltype(args)...>`。未捕获的参数可用于 `sizeof` 和 `decltype`，实际读取值仍要求捕获。暂不支持在同一展开模式里同时遍历多个独立作用域的包。

[匿名命名空间示例](tests/cxx17/unnamed-main.cpp) 验证同一翻译单元中重新打开命名空间、跨文件同名变量隔离和嵌套名称查找。运行 `tcpp -std=c++17 tests/cxx17/unnamed-lib.cpp -run tests/cxx17/unnamed-main.cpp`。完整的 using 指令和跨命名空间重载集合仍待实现。

[自定义结构化绑定](tests/cxx17/tuple-custom.cpp) 演示如何用成员模板或关联命名空间的 `get<I>` 改变元素次序和共享引用。支持局部变量、范围循环及[命名空间作用域的绑定](tests/cxx17/tuple-global.cpp)。全局绑定可保存返回的引用和按值返回的算术元素。隐藏对象按 Itanium ABI 生成名称，GCC `decomp13.C` 检查 16 个符号。const 类型目前需显式提供特化。运行 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/tuple-custom.cpp`。

[精简 tuple 示例](tests/cxx17/tuple.cpp) 使用 `std::tuple row{19, 20L, 3.0};`、`auto &[x,y,z] = row;` 和 `std::get<1>(row)`。提供 tuple_size、tuple_element、make_tuple 与按下标访问可写左值。自研库使用递归存储，暂不支持与其他标准库的 tuple 二进制混用、任意用户定义类的 tuple 协议或全部 get 重载。

[类模板实参推导](tests/cxx17/class-deduction.cpp) 支持从普通构造函数、复制候选和用户声明的推导指引选择类模板实例，例如 `Box b(42);` 和 `std::pair p{20, 22L};`。支持局部与全局对象和临时表达式。无实参时可以使用模板默认类型。对同类型元素的花括号列表，优先考虑形如 `Series(std::initializer_list<T>)` 的构造函数。C++17 聚合类不能直接从字段推导。暂不支持多个可行列表构造函数之间的排序、任意嵌套的非类型表达式推导及别名模板推导。

[可变参数模板示例](tests/cxx17/packs.cpp) 展示了类型参数包、整数参数包、`sizeof...`、调用参数展开及四种 C++17 折叠形式。例如 `template<class... T> constexpr auto sum(T... xs) { return (0 + ... + xs); }` 对空包返回 0。当前支持单个尾部包，函数参数包前可有固定参数。泛型 Lambda 支持尾部 `auto... xs`、`auto &... xs`、`auto &&... xs`，可以用 `[xs...]` 或 `[&xs...]` 捕获已有的函数参数包。

[从类型列表推导模板](tests/cxx17/class-packs.cpp) 支持 `List<M<T>...>` 形式的偏特化，例如从 `List<A<int>, B<int>>` 提取模板 A、B 和公共类型 int。空列表无法推导 T，类型或引用类别不一致时回退。前置声明的类模板实例可以作为模板实参或指针目标。定义可见后再次使用相同模板标识即可完成布局。

[模板模板参数包](tests/cxx17/class-packs.cpp) 支持 `template<class T, template<class> class... F>` 以及只有模板包的形式。可将一元类模板或别名模板按顺序传入，展开 `F<T>...`、`typename F<T>::type...` 或把 `F...` 转发到另一个模板。当前只接受形参表中恰有一个类型参数的模板。

[嵌套类型包偏特化](tests/cxx17/class-packs.cpp) 支持 `Extend<T, Tags<A...>>`、左右对调及 `Align<Tags<A...>, Other<A...>>`。重复的包要求参数顺序、类型及引用类别一致。可用 `tcpp -I libcxx/include -run tests/cxx17/class-packs.cpp` 运行示例。当前仅覆盖一层嵌套和同一组类型参数包。

标量数组初始化支持参数包展开，例如 `template<int... I> struct Lookup { static constexpr int data[] = {0, (2 * I)...}; };`。空包贡献零项，同一模式内的多个包必须等长。

[类模板参数包示例](tests/cxx17/class-packs.cpp) 展示类型包、整型包、`auto...`、`template<class T, T... N>` 和成员函数形参展开。可把一个包转发给另一个可变参数模板，例如 `Layout<T...>::bytes`。精简 `<utility>` 提供 `std::integer_sequence<T, N...>::size()`、`value_type`、`std::index_sequence`、`make_integer_sequence`、`make_index_sequence` 和 `index_sequence_for`。序列生成上限是 256 项。可从形如 `List<Head, Rest...>` 和 `std::index_sequence<I...>` 的函数实参推导尾部包。暂不支持多包同步展开。

[数组引用推导示例](tests/libcxx/array-bound.cpp) 展示形如 `template<class T, size_t N> T *begin(T (&a)[N])` 的函数。自研 `<iterator>` 为原生定长数组提供 `begin`、`end`、`cbegin`、`cend`、`data`、`size` 和 `empty`。对具名数组，后两者可用于静态断言。当前未提供容器重载，返回指针的接口仅支持运行时调用。单独记录各编译器从数组长度推导 `auto N` 的类型，TinyCPP 按 C++17 要求使用 `size_t`。

[函数模板参数推导](tests/cxx17/nontype-auto.cpp) 支持从 `Box<N>`、`const Box<N>&` 和 `Box<N>*` 取得一元类模板中的整数实参。支持 `template<auto I, decltype(I) N>` 和 `template<class T, typename T::type N>` 的类型检查，重复出现的参数必须具有一致的类型和值。可运行 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/nontype-auto.cpp`。暂不推导 `Box<N+1>` 这样的表达式。

[非类型模板实参](tests/cxx17/nontype-auto.cpp) 支持从形如 `Extract<Number<N>>` 和 `Extract<int[N]>` 的类偏特化中推导 `T` 和 `N`。前者取内层模板转换后的参数类型，后者取目标平台的 `size_t`。支持单元素值包偏特化、定长数组及其引用的类型别名和函数模板返回类型 `decltype(V)`。还可用 `static constexpr auto value = V;` 或 `inline static auto x = 1;` 声明标量成员。同一声明中多个成员的 auto 推导结果须一致，CI 单列参考编译器的处理差异。

[数据成员指针](tests/cxx17/data-members-main.cpp) 支持 `int Point::*p = &Point::x;`、`obj.*p`、`ptr->*p`、空成员指针及折叠表达式。支持通过可访问的非虚继承路径访问基类字段。可用 `constexpr` 成员指针读取常量聚合对象的标量字段。精简 <type_traits> 提供 `is_member_pointer` 和 `is_member_object_pointer` 及其 `_v` 形式。数据成员指针的一般继承转换仍待补齐。

[嵌套模板示例](tests/cxx17/nested-templates.cpp) 支持类内类模板与别名模板、外层实参捕获、默认类型、继承查找和 `typename O::template Rebind<long>`。不同外层实例各自拥有独立的成员类型。支持 `template<auto *P>` 和多级指针值偏特化，匹配时优先选择指针层数更多的可用定义。普通类和[类模板的成员函数模板](tests/cxx17/nested-methods.cpp) 均可在类外定义。

[无名类与成员模板](tests/cxx17/member-templates.cpp) 支持 `struct { int n; } a, b;` 和 `typedef struct { int n; } Number;`。在函数模板的 `if constexpr` 舍弃分支中，可跳过依赖形参类型的字段查找和成员调用，例如 `if constexpr (sizeof(T) == 8) return p; else return p.clone();`。对依赖形参及其解引用结果也可跳过未选分支中的下标和调用运算符查找，仍会检查下标和实参中的非依赖名称。

[静态对象地址](tests/cxx17/constexpr-array.cpp) 支持 `constexpr const Item *q = &item;` 与 `constexpr const int *p = &q->value;`。普通静态对象可以取地址，读取字段值仍要求目标可用于常量表达式。指向同类型非联合类对象的指针可沿常量指针成员访问下一对象。支持 `ok ? (void)0 : handle_error()` 这种两支均为 void 的条件表达式。

[局部静态变量](tests/cxx17/static-local.cpp) 支持标量、指针、左值引用、类和定长类数组。动态初值只在控制流首次到达时执行，其他线程等待初始化完成。0.281.0 起，带析构的局部静态对象在初始化成功后登记，正常退出时按构造完成的逆序销毁。构造抛出时，已经完成的数组元素和成员先逆序析构，下次进入可以重试。见[类数组验收](tests/cxx17/static-array.cpp)与[跨文件示例](tests/link/static-exit-main.cpp)。普通标量数组仍要求零初始化或常量初值。暂不支持 thread_local、静态引用成员的通用列表初始化和多线程并发抛出。

在头文件中写 `template<class T> static int next(T n) { static int count; return count += n; }` 时，两个源文件各有自己的 `next<int>` 和计数器。去掉函数前的 `static` 后，两处调用共享计数器。可用 `tcpp -std=c++17 tests/link/static-template-lib.cpp -run tests/link/static-template-main.cpp` 验证[函数地址和状态](tests/link/static-template.h)，成功退出码为 42。前置声明写过 `static` 时，定义可以省略它。

[静态库客户端](examples/dispatch)和库函数通过同一个 inline 函数访问局部静态校准报告，结束时输出一行。涉及全局与局部静态对象混合销毁顺序时，请用同版 TinyCPP 重编全部源文件。详见[退出顺序和宿主限制](docs/architecture.md#局部静态对象与退出顺序)。

[初始化列表示例](tests/libcxx/initializer-list.cpp) 使用精简 `<initializer_list>`，支持函数内的 `std::initializer_list<int> a{20,22};`、`auto b = {20,22};`、`for (int x : {20,22})` 和按值传参。副本共享只读元素数组，不能将局部数组的地址带出其生命周期。[静态列表示例](tests/libcxx/static-list.cpp) 支持全局和函数内 static 列表，元素限常量标量及可重定位地址。对 `constexpr auto xs = {20, 22};` 可在编译期读取 `xs.size()`、`xs.begin()[0]` 和 `xs.end()[-1]`。函数内的空列表可声明为 `constexpr`。常量函数可以声明局部列表、复制描述符并遍历列表参数或临时列表。可以立即读取临时列表实参返回的迭代器，不能保留到下一条语句。可用 `*--p` 反向读取。执行 `tcpp -std=c++17 -I libcxx/include -run tests/libcxx/initializer-list.cpp` 验证。函数模板定义时会诊断直接以固定类型标量形参初始化外层 constexpr 标量或数组的常见写法。[类元素列表](tests/libcxx/list-lifetime.cpp) 支持按值和常量引用传参、作用域结束时逆序析构及构造失败回滚。临时列表在完整表达式结束后销毁。暂不支持静态列表的动态初值、通用 constexpr 迭代器和多个可行列表构造函数之间的排序。

[委托构造函数](tests/cxx17/constant-constructors.cpp) 支持 `A() : A(42) {}` 和花括号委托。目标构造函数初始化当前对象，返回后再执行外层构造函数体。可从 `Series<Values...>` 推导构造模板的整数参数包，再委托给接收数组引用的构造模板。类内已初始化的静态常量数组允许在类外用 `template<int... I> constexpr int Series<I...>::data[];` 重声明。支持普通重载及多级常量委托，空括号委托给首次声明即默认化的构造函数时先进行零初始化。非平凡默认构造用于常量求值时须初始化所有标量。拒绝与其他成员初值混用、直接自调用和同一翻译单元内可见的委托环。

[默认成员初值示例](tests/cxx17/member-defaults.cpp) 覆盖标量常量初值、引用成员的绑定与复制、`mutable`、构造函数覆盖、嵌套数组和静态存储。支持数组和类类型字段的默认初值，包括多维数组、字符数组、聚合列表以及直接和复制初始化。支持在构造函数初始化列表中用花括号覆盖数组默认值。成员为 std::initializer_list 时暂不支持保存其底层数组。[运行时标量初值](tests/cxx17/runtime-members.cpp) 在类布局确定后查找名字，可调用后声明的方法、使用 sizeof(当前类) 或绑定后声明字段的地址及引用。引用还可绑定静态成员、基类字段、数组元素和返回引用的方法结果。非变参类模板的首个类型参数直接用作类类型字段时，按选中的构造函数实例化该字段的默认初值。初始化仍按声明顺序执行，不应读取尚未初始化的字段。显式初始化跳过对应默认表达式，复制时保留原有指针值。用 `tcpp -std=c++17 -run tests/cxx17/runtime-members.cpp` 运行。

[继承示例](tests/cxx17/inheritance-main.cpp) 使用 public、protected 和 private 非虚单继承与多重继承。class 默认私有继承，struct 默认公开继承。基类路径的可访问性不会改变 is_base_of 的结果。支持[基类构造与析构](tests/cxx17/base-life-main.cpp)、模板基类、空基类布局、继承成员、按值切片、指针与引用转换、显式向下转换，以及所有数据成员来自同一类时的结构化绑定。精简 type_traits 提供 `is_base_of` 和 `is_base_of_v`。基类按声明顺序构造、逆序析构。[受保护成员示例](tests/cxx17/protected.cpp) 展示派生类通过自身和下级派生对象访问 protected 成员，包含基类限定调用、友元、Lambda 和数据成员指针。[基类参数包示例](tests/cxx17/base-packs.cpp) 展示 `T...`、`Box<T>...`、`Index<N>...` 及构造函数初始化列表中的 `Box<T>(values)...`。[类内 using 示例](tests/cxx17/member-using.cpp) 支持单独公开基类字段、类型、静态成员与普通成员函数，支持逗号分隔的声明和 `using Bases::operator()...;` 等重载合并，也可引入返回引用的 `operator[]`。支持 `using Handler<T>::operator()...;`、逐层重新引入基类成员和公开嵌套类模板与别名模板。静态成员函数取址后可用普通函数指针调用，指针调用须显式传递原声明中有默认值的参数。继承构造函数和虚基类的适用范围见上方示例，非平凡派生对象的按值传递仍有限制。

## 下载与选择

打开 [GitHub Actions](https://github.com/ht9-team/tinycpp/actions/workflows/ci.yml?query=branch%3Amain)，选择 main 上最近一次成功运行，在 Artifacts 区域下载。GitHub 可能要求登录，制品有保留期限。各端版本取自 [version.h](version.h)。

| 制品 | 内容 |
|---|---|
| `tinycpp-linux-x86_64` | 四个静态编译器、静态库、头文件、运行时源码、示例与 SHA256SUMS |
| `tinycpp-settings-linux-x86_64` | 静态配置工具和第三方声明，按需单独下载 |
| `tinycpp-windows-x64` | Win32 原生编辑器 TinyCPP.exe，使用系统 DLL |
| `tinycpp-android` | 双 ABI 测试签名 APK 和模拟器截图，JNI 由系统加载 |
| `tinycpp-core-windows-x86_64`、`tinycpp-core-android-arm64` | 可嵌入的静态内核和 C 接口头文件 |

Linux 制品附带可直接运行的 C++17 示例。解压后在制品根目录执行以下命令，各示例成功时都返回 0。GitHub 制品解压后可能需要恢复可执行位。

```sh
chmod +x tcpp-standalone
./tcpp-standalone -std=c++17 -I include -I libcxx/include tests/cxx17/nullptr-lib.cpp -run tests/cxx17/nullptr-main.cpp
./tcpp-standalone -std=c++17 -run tests/cxx17/using-list.cpp
./tcpp-standalone -std=c++17 -I include -I libcxx/include -DTCPP_FREESTANDING libc/linux.cpp -run tests/abi/buffer-format.cpp
./tcpp-standalone -std=c++17 -run tests/cxx17/special-members.cpp
./tcpp-standalone -std=c++17 -run tests/cxx17/constant-constructors.cpp
./tcpp-standalone -std=c++17 -run tests/cxx17/range-lifetime.cpp
./tcpp-standalone -std=c++17 -run tests/cxx17/iterators.cpp
./tcpp-standalone -std=c++17 -run tests/cxx17/range.cpp
./tcpp-standalone -std=c++17 -run tests/cxx17/implicit-storage.cpp
./tcpp-standalone -std=c++17 tests/cxx17/destructor-try-lib.cpp -run tests/cxx17/destructor-try-main.cpp
./tcpp-standalone -std=c++17 -I libcxx/include tests/cxx17/destructor-spec-lib.cpp -run tests/cxx17/destructor-spec-main.cpp
./tcpp-standalone -std=c++17 -run tests/cxx17/cleanup-scope.cpp
./tcpp-standalone -std=c++17 tests/cxx17/constructor-spec-lib.cpp -run tests/cxx17/constructor-spec-main.cpp
./tcpp-standalone -std=c++17 -run tests/cxx17/omitted-argument.cpp
./tcpp-standalone -std=c++17 -run tests/cxx17/transfer-unwind.cpp
./tcpp-standalone -std=c++17 -run tests/cxx17/aggregate-unwind.cpp
./tcpp-standalone -std=c++17 -run tests/cxx17/static-array.cpp
./tcpp-standalone -std=c++17 -I include -I libcxx/include -DTCPP_TRACK_NEW_HANDLER tests/cxx17/new-handler-lib.cpp -run tests/cxx17/new-handler-main.cpp
./tcpp-standalone -std=c++17 -DTCPP_CHECK_EXCEPTION_ALIGNMENT tests/cxx17/exception-aligned-lib.cpp -run tests/cxx17/exception-aligned-main.cpp
./tcpp-standalone -std=c++17 -run tests/cxx17/alignment-pack.cpp
./tcpp-standalone -std=c++17 tests/cxx17/alignment-lib.cpp -run tests/cxx17/alignment-main.cpp
./tcpp-standalone -std=c++17 tests/cxx17/value-abi-lib.cpp -run tests/cxx17/value-abi-main.cpp
./tcpp-standalone -std=c++17 tests/cxx17/result-abi-lib.cpp -run tests/cxx17/result-abi-main.cpp
```

## 语言范围

[C 风格变参](tests/abi/va-arg-main.cpp) 可用 `tcpp -std=c++17 -I include -I libcxx/include tests/abi/va-arg.cpp -run tests/abi/va-arg-main.cpp` 运行。提供 `<stdarg.h>`、`<cstdarg>`、`va_start`、`va_arg`、`va_copy` 和 `va_end`。Linux x86-64 SysV 下可将 va_list 转发给其他编译器生成的函数。按默认提升后的类型读取，float 用 double，窄整数用 int。限定枚举保留类型。普通函数和 Lambda 的具名参数可以是类对象。省略号允许按值传递最高 4096 字节对齐的平凡聚合，包括整数和浮点混合布局。暂不支持读取非平凡拷贝或析构的类、引用、long double 或未提升的普通枚举。

[普通枚举的类型推导](tests/cxx17/enum-inferred.cpp) 适用于全局、命名空间、类和代码块中的具名或匿名定义。按枚举值范围选择 32 位或 64 位存储，另行决定运算时的整数提升。例子中 `Limits::Count` 的底层类型为 unsigned，重载选择会优先匹配 int。没有固定底层类型时不能用整数直接列表初始化。运行 `tcpp -std=c++17 -run tests/cxx17/enum-inferred.cpp`。跨文件示例还会把普通枚举传给 G++ 生成的重载函数。

[类内枚举](tests/cxx17/enum-member.cpp) 支持限定枚举、指定底层整数类型的普通枚举、前置声明及嵌套类的类外定义。类模板可以用 `enum class Key : T` 或 `enum E : typename T::type`。实例化时检查重复声明的底层类型。普通枚举项可通过类名、对象和枚举名访问。运行 `tcpp -std=c++17 -run tests/cxx17/enum-member.cpp`。暂未覆盖类模板枚举的类外定义。

[局部枚举](tests/cxx17/enum-local.cpp) 支持函数和嵌套代码块内的 `enum class`、`enum struct` 和指定底层类型的普通枚举。可以先声明再定义，并使用模板类型参数指定底层整数类型。内层同名枚举与外层类型不同，退出代码块后恢复原名。运行 `tcpp -std=c++17 -run tests/cxx17/enum-local.cpp`。GCC enum8.C 原例分配后未释放，只做语法检查，项目示例配对执行 new 和 delete。

[限定枚举](tests/cxx17/enum-main.cpp) 支持全局与命名空间内的前置声明、重复声明、bool 底层类型及枚举项属性。声明 `enum class Code : unsigned char;` 后即可使用 `constexpr Code ok{250};`。复制列表 `Code c = {250};`、超范围的 `Code{256}` 和其他限定枚举作为整数输入都会报错。限定枚举可用作有类型或 auto 非类型模板实参。自研 `<type_traits>` 提供 `std::is_enum_v` 和 `std::underlying_type_t`。指定底层类型的普通枚举也支持上述特性。例如 `enum Mode : unsigned char { read = 1 };` 既能写 `Mode::read`，也能直接用 `read`。重载保留 Mode 身份，整数运算按底层类型提升。未指定底层类型的普通枚举也保留独立类型。

当前内核从 C++17 子集生成 Linux x86-64 ELF64 可重定位目标文件。支持 float、double、int、unsigned int、short、unsigned short、long、unsigned long、long long、unsigned long long、char、signed char、unsigned char、bool、非限定枚举、[enum class 与 enum struct](tests/cxx17/enum.h)、typedef 和 using 别名、指针、[多维定长数组和行引用](tests/cxx17/matrix.cpp)、命名结构体、sizeof、alignof、多函数、递归、函数声明、逗号分隔的全局和局部变量、算术与位运算、比较、短路逻辑、条件表达式、赋值、自增自减、逗号表达式、复合移位、块内函数原型、函数内 goto、分支、32/64 位整数 switch、while、do…while 和 for 循环。支持显式 C 函数链接与基础 C++ 标量和指针参数名修饰。int 为 32 位，long 为 64 位，支持十进制、十六进制、八进制和二进制整数字面量、数字分隔符、U/L/LL 后缀，以及最多 64 位的整数常量计算。内置 Linux x86-64 静态链接器，可直接输出可执行文件。已通过独立自举，语言范围仍是受限 C++ 子集。

[浮点示例](tests/cxx17/float-main.cpp) 展示十进制与十六进制字面量、混合运算、转换、constexpr、负零和无序比较。Linux x86-64 按 SysV ABI 传递和返回 float 与 double 标量。整数复合赋值按运算类型计算后写回，支持不同宽度的操作数。局部函数指针可以直接声明为 `double (*fp)(double) = identity;`。自然对齐的平凡聚合体可混合浮点和整数字段，支持按值传参和返回。需要在 static_assert 中读取浮点变量时应声明为 constexpr。尚不支持 long double 或浮点环境控制。字面量有固定精度工作区，超出范围会诊断。

[局部对齐示例](tests/cxx17/range.cpp) 支持 `alignas(16) char buffer[8];`、`alignas(long) auto x = 42;` 和按值结构化绑定。可指定完整对象类型或整数常量，重复指定取最大值，0 不改变对齐。自动对象最大对齐为 4096 字节。超过 16 字节时，x86-64 后端按函数内最强要求重新对齐栈帧，例如 `alignas(128) int x;`。[全局变量和局部静态标量](tests/cxx17/alignment-lib.cpp) 可要求最高 4096 字节对齐，如 `alignas(64) int counter;`。显式减弱自然对齐会报错。[类及非静态字段](tests/cxx17/alignment.h) 支持最高 4096 字节对齐，例如 `struct alignas(64) Row { int x; };`。字段上的对齐只影响布局，不改变字段类型。按值传递没有数据成员的空类时保留实参求值和形参对象，普通空类不占用参数寄存器或栈参数位置。静态数据成员可声明为 `alignas(256) static int number;`，对应的类外定义重复同一对齐。静态存储最高 4096 字节，不影响所属类的大小。引用暂不支持显式对齐。支持 `alignas(Ts...)` 和 `alignas(alignof(Ts)...)` 的类型包展开，空包不附加要求。嵌套成员类模板允许将外层与内层两个等长类型包同步展开，不等长时拒绝。[非单调顺序用例](tests/cxx17/alignment-pack.cpp) 单独记录 G++ 对较弱末项的处理差异。`alignof(int[])` 取元素对齐，标准 `alignof` 仅接受括号包围的类型。[复合类型查询](tests/cxx17/type-queries.cpp) 支持 `sizeof(int (*)[3])`、`alignof(int (&&)[3])` 和函数指针类型。局部声明前也接受 GNU `__attribute__((unused))` 与 `__attribute__((aligned(128)))`。字段类型前后可以指定 GNU aligned，支持使用从基类引入的常量。

[范围循环对象生存期](tests/cxx17/range-lifetime.cpp) 区分临时范围与每轮的值副本。按值结构化绑定会调用对象或数组元素的复制构造，按引用绑定直接访问原对象。Lambda 可按值捕获定长数组，非 mutable 闭包中的元素保持只读。可以运行 `tcpp -run tests/cxx17/range-lifetime.cpp` 验证。

[按值传递类对象](tests/cxx17/value-abi-main.cpp) 支持在调用者的栈上构造具有非平凡复制、移动或析构操作的参数。使用普通函数、函数指针和 Lambda 时保留源码中的值类型。用 `tcpp tests/cxx17/value-abi-main.cpp tests/cxx17/value-abi-lib.cpp -o demo` 构建示例。跨编译器验证限 Linux x86-64。

[引用成员](tests/cxx17/reference-fields.cpp) 支持局部聚合对象的 `T&&` 字段和花括号绑定的临时对象延寿。访问该成员得到左值，`decltype(obj.member)` 保留声明的引用类型。暂不支持静态聚合内引用临时量的存储。

[非平凡类返回值](tests/cxx17/result-abi-main.cpp) 支持由被调函数在调用方提供的存储中直接构造对象，适用于普通函数、成员函数、函数指针和 Lambda。即使复制与移动构造都被删除，仍可使用 `Anchor a = build(42);`。支持返回同类型纯右值、按值参数隐式移动和从常量引用复制。内置逗号表达式及通过对象访问静态成员函数时也可保留纯右值的最终存储。尚未实现可选的具名返回值优化、异常展开和任意嵌套表达式中所有临时对象的精确生存期。

[特殊成员函数](tests/cxx17/special-members.cpp) 支持显式默认的构造、析构、复制和移动操作。删除函数保留在重载集中，调用或取址时诊断。局部 Lambda 可以按值捕获有复制构造或析构函数的对象，也可复制闭包。用 `tcpp -run tests/cxx17/special-members.cpp` 查看运行结果，成功退出码为 0。暂未完整实现隐式删除、聚合资格、异常说明推导和复杂表达式中临时对象的生存期。

[C++17 语法示例](tests/cxx17/deduction.cpp) 演示整数 const 与 constexpr、局部 auto、左值引用、标量 static_cast、if constexpr 和带初始化语句的 if/switch。支持 [if、while 和 switch 的标量条件声明](tests/cxx17/conditions.cpp)，检查跳入 if constexpr 分支的非法控制流。允许只含预处理指令或完全为空的翻译单元。[整数 constexpr 函数](tests/cxx17/constant.cpp) 支持递归、局部整数、分支和循环。常量求值上限为 64 层调用、10 万步，支持[含整数字段的平凡常量对象](tests/cxx17/constant-members.cpp)、临时聚合读取、整型 constexpr 成员函数和成员 auto 返回推导。常量求值支持整数指针及引用形参、调用方局部整数的读写和 constexpr void 函数。[constexpr 构造函数](tests/cxx17/constant-constructors.cpp) 支持嵌套类和标量成员、默认成员值、构造期间读写当前对象、循环和分支。类对象可以作为常量函数的值参数、常量引用或按值结果，支持递归返回、局部与全局 `constexpr auto` 和临时对象。临时 `std::initializer_list<int>` 可在常量调用中按值传入并读取首尾元素。暂不支持通用指针算术、任意对象写入和引用成员的常量存储。预处理支持反斜线续行。[范围循环与结构化绑定](tests/cxx17/range.cpp) 支持遍历内建定长数组，按值或按左值引用拆分数组和聚合对象。[成员范围](tests/cxx17/member-range.cpp) 支持 begin/end 返回同类型指针的左值对象和临时对象和绑定到左值的 auto&&，也支持[自定义迭代器和不同类型的哨兵](tests/cxx17/iterators.cpp)，可以运行 `tcpp -run tests/cxx17/iterators.cpp`。支持普通嵌套类、友元函数、成员或关联命名空间中的 begin/end。迭代器及哨兵目前限指针和可平凡复制的值，暂不支持完整 ADL 和 tuple 协议。

[求值顺序与引用返回](tests/cxx17/order.cpp) 展示函数和成员返回左值引用、匿名形参、局部函数指针别名与间接调用。暂不支持全局引用对象。

[用户定义转换](tests/cxx17/conversions.cpp) 可在类内声明、类外定义标量转换函数，如 `operator long() const &`、`operator double() &&`、`operator int *()` 和 `operator decltype(nullptr)()`。支持直接调用转换函数。explicit operator bool 可用于条件、逻辑运算和显式转换。[跨文件示例](tests/cxx17/conversion-main.cpp) 核对重载选择、指针转换和调用次数。转换函数返回 nullptr_t 时，[直接初始化 bool 和布尔条件](tests/cxx17/conversion-bool.cpp) 得到 false，隐式传给 bool 形参会报错。只有一个可用隐式指针转换时，支持解引用、下标访问和指针算术。类声明了下标运算符时先查找该成员。

[引用转换](tests/cxx17/conversion-main.cpp) 支持 `operator int &() &`、`operator const int &() const &` 和 `operator Item &() const`。例如 `Cell c{41}; int &n = c; ++n;` 会把 c.n 改为 42。类模板也可通过 `operator Packet<T> &&()` 向移动构造函数交付原对象。用 `tcpp -std=c++17 tests/cxx17/conversion-lib.cpp -run tests/cxx17/conversion-main.cpp` 核对别名和写回。

[转换函数模板](tests/cxx17/conversion-templates.cpp) 可从初始化或调用处的目标类型推导参数。例如 `template<class T> operator T() const` 可分别转换成 int 和 long，也支持指针、引用、`Box<T>`、`Pair<Y, X>` 及类外定义。转换等级相同时优先普通函数。用 `tcpp -std=c++17 -run tests/cxx17/conversion-templates.cpp` 检查推导、显式调用及未选中模板的函数体。模板实例的符号供 TinyCPP 内部使用。

[类模板与限定转换](tests/cxx17/conversion-qualified.cpp) 支持连续的固定类型形参、依赖前序实参的默认值和主模板的普通成员类外定义。例如 `template<class A, class B, class C = B> struct Table` 允许 `Table<int, short>`。可以用 `Base::operator int()` 调用基类实现，或用 `int (Box<int>::*p)() const = &Box<int>::operator int;` 取得转换函数地址。多个固定类型形参的扩展限于类和别名模板，复杂偏特化和通用函数模板推导仍有限制。

[转换构造函数](tests/cxx17/conversion-arguments.cpp) 可将实参隐式转换为按值或按引用传递的类对象。普通转换优先于用户定义转换，后者优先于省略号。一次隐式转换最多调用一个转换函数或转换构造函数。转换函数可按值返回类对象，支持在目标位置直接构造禁止复制的结果。构造函数和转换函数同时可用时会比较源对象的引用限定，若最佳匹配已被删除则报错。复杂模板偏序、内建运算符候选和多重继承尚未覆盖完整。

```sh
tcpp -std=c++17 tests/cxx17/conversion-lib.cpp -run tests/cxx17/conversion-main.cpp
tcpp -std=c++17 -run tests/cxx17/conversion-arguments.cpp
tcpp -std=c++17 -run tests/cxx17/conversion-qualified.cpp
```

[引用成员示例](tests/cxx17/reference-fields.cpp) 演示聚合与构造函数中的左值引用绑定、按值复制后的引用关系、结构化绑定与仅包含数据的局部类。同一块内结构化绑定与类名冲突时报告错误。尚不支持引用字段的静态存储初始化。

[局部类示例](tests/cxx17/local-classes.cpp) 在函数体中定义构造函数、析构函数、普通方法、静态方法和调用运算符。局部类可用外层类型别名、局部静态变量和部分整型常量。需要访问外层自动对象时，可显式传入引用。局部类类型的跨编译器名称编码尚未实现。

[静态成员示例](tests/cxx17/static-main.cpp) 演示 static constexpr 整数与静态函数、inline static 数据、类外定义及跨文件共享。静态函数可用类名或对象调用。静态与非静态函数可用不同的形参列表重载。

[临时对象示例](tests/cxx17/temporary.cpp) 演示标量函数式转换、局部直接初始化、平凡聚合的 T{} 与 T()、成员访问、常引用和结构化绑定。

[decltype 示例](tests/cxx17/decltype.cpp) 展示未加括号的名字、成员访问、结构化绑定、引用别名、decltype(auto) 和尾置返回类型。[右值引用和转发](tests/cxx17/rvalue-main.cpp) 演示引用折叠、具名右值引用作为左值、static_cast<T&&>、重载、转发引用、移动构造函数的直接初始化。成员函数支持 `&`、`&&`、`const &` 和 `const &&` 限定，可按调用对象的值类别选择重载。尚未覆盖全部值类别传播和隐式移动规则。

同一示例还演示了对象指针通过 `__UINTPTR_TYPE__` 往返转换、`reinterpret_cast` 后立即调用成员，以及通过 `const_cast` 恢复原本可写对象的访问权限。目标采用 LP64。即使源文件没有包含头文件，编译器也会预定义 `__INTPTR_TYPE__` 和 `__UINTPTR_TYPE__`。请勿通过去除 const 的指针或引用修改原本定义为常量的对象。

[函数类型和未求值操作数](tests/cxx17/type-queries.cpp) 支持在 `decltype`、`sizeof` 与 `noexcept` 中查询非静态字段，在函数类型中用前面的形参名构造后续参数类型或异常说明。例如 `using F = int &(int &p) noexcept(noexcept(++p));`。支持类内函数指针 typedef、嵌套回调参数和返回引用的函数指针。尚未覆盖任意层次的括号声明符和完整异常规范实例化。

[noexcept 示例](tests/cxx17/noexcept.cpp) 覆盖函数、成员、Lambda 和函数指针的异常说明，支持常量条件和不执行操作数的 noexcept 查询。异常传播和栈展开见[跨文件异常示例](tests/cxx17/exception-main.cpp)。

[重载示例](tests/cxx17/overload-main.cpp) 覆盖普通函数、构造函数、const 成员、整数提升、指针与引用。支持成员 `operator()`、`operator[]` 和前后置 `operator++`、`operator--` 的类内声明及类外定义。可按目标类型从重载集合取地址，多候选重载调用中的无类型花括号实参仍有限制。

[运算符示例](tests/cxx17/operators-main.cpp) 覆盖成员与非成员算术、比较、位运算、复合赋值、取址与解引用、递归箭头、前后置自增自减和重载选择。可用 `tcpp tests/cxx17/operators.cpp -run tests/cxx17/operators-main.cpp`。支持在操作数所属的单层命名空间查找普通非成员运算符。支持按参与运算的类查找隐藏友元。尚未覆盖运算符模板、完整 ADL 和所有内置候选的比较。

[构造与列表求值](tests/cxx17/construct.cpp) 演示 `explicit` 构造函数、从单个表达式转换和列表初始化。花括号中的实参从左向右求值。可运行 `tcpp -run tests/cxx17/construct.cpp`。暂不支持完整的 initializer_list 构造优先级和通用隐式复制。

[内联与属性示例](tests/cxx17/inline-main.cpp) 展示多个翻译单元共享 inline 变量、函数与类内定义，支持检查紧邻 case/default 的 [[fallthrough]]，能解析 [[maybe_unused]] 等属性，当前没有完整的属性警告系统。

[函数模板示例](tests/cxx17/functions.cpp) 支持一到两个类型参数、按值或按引用及指针推导、显式指定类型、递归与 auto 返回类型。[非类型参数示例](tests/cxx17/template-values.cpp) 包含整数、布尔、auto 常量、类型加整数参数组合和 if constexpr 递归。嵌套实例化允许不同模板使用同名类型形参。定义时检查简单布尔条件中无目标类型的重载函数名。普通隐式实例使用内部链接，显式实例化可跨文件共享。

[自由函数模板重载](tests/cxx17/template-overload.cpp) 支持按参数数量、固定类型、指针、引用、重复类型和尾部包选择候选。对形如 `Cell<T>`、`Cell<T>*` 和 `const Other<U>&` 的形参，可以从一元类模板提取第一或第二个类型参数，保留内部引用。普通函数和模板可以同名，转换同样好时优先普通函数。可用 `f<>(x)` 只考虑模板。默认类型参数中缺少依赖别名、默认非类型参数中函数地址有歧义时，可通过 SFINAE 淘汰候选。当前仅覆盖部分形参偏序和替换规则，尚未覆盖任意依赖表达式、复杂嵌套包和按目标类型选择重载函数地址。

[依赖返回类型](tests/libcxx/sfinae.cpp) 支持 `template<class T> typename T::value_type read_tag(T *);` 和以 `std::enable_if_t` 为返回类型的条件重载。推导出 T 后，若返回类型不存在，可继续匹配其余候选。选中函数的函数体出错仍会产生诊断。用 `tcpp -std=c++17 -I libcxx/include -run tests/libcxx/sfinae.cpp` 运行。

[双类型偏特化](tests/cxx17/class-patterns.cpp) 可固定任一位置，例如 `Pair<int, T>` 和 `Pair<T, const long &>`。多个模式同时匹配且没有显式全特化时会报告歧义。暂不支持任意嵌套类型的偏序。

[条件重载示例](tests/libcxx/sfinae.cpp) 使用自研 `<type_traits>` 中的 `std::enable_if_t`、`std::void_t`、`is_integral`、`is_floating_point` 和 `is_arithmetic`。例如 `template<class T, std::enable_if_t<std::is_integral_v<T>, int> = 0> int f(T);` 可限制候选只接受整数。支持形如 `template<int N, class T = int>` 的类、别名和函数模板，并允许对固定整数值偏特化类模板。暂不支持任意多个混合参数及完整表达式 SFINAE。

[函数内 Lambda 示例](tests/cxx17/lambda.cpp) 支持普通与泛型参数、无名形参和尾部无名参数包、局部值和引用捕获、嵌套 Lambda 再捕获、mutable、显式返回类型与立即调用。可在折叠中逐项创建 Lambda，例如 `([i]{ return T(i); }() + ...)`。支持 `[x = expression, &alias = object]`、单项圆括号与花括号初始化捕获。[成员函数中的 Lambda](tests/cxx17/lambda-this.cpp) 可用 `[this]` 访问原对象，或用 `[*this]` 通过复制构造保存对象副本。前者要求对象在调用时仍然存活。后者默认只读，可以在非 const 成员中用 `[*this]() mutable` 修改副本。[成员初值中的 Lambda](tests/cxx17/constexpr-lambda.cpp) 支持通过 `[this]` 或默认捕获读写前面声明的标量成员，也支持 `static constexpr auto` 闭包。

示例见 [控制流](tests/abi/flow.cpp) 和 [多文件调用](tests/abi/caller.cpp)。[结构体与指针](tests/abi/record-main.cpp) 展示自引用类型、数组参数和字段访问。支持含整数、浮点数和指针的平凡结构体按值传参和[按值返回](tests/cxx17/return-main.cpp)，包括返回值推导、结构化绑定与成员调用。非平凡类对象返回遵循上文所列限制。可以传入多个源文件或先用 `-c` 分别生成目标文件。

## 使用 Linux CLI

从 [Actions](https://github.com/ht9-team/tinycpp/actions/workflows/ci.yml) 对应成功运行下载 `tinycpp-linux-x86_64`。压缩包的 `plain` 和 `passes` 分别包含普通版和带可选统计的版本。解压到独立使用目录后执行以下示例。

```sh
chmod +x plain/tcpp passes/tcpp tcpp-stage3 tcpp-standalone
sha256sum -c SHA256SUMS
./plain/tcpp --version
printf 'int main() { return 42; }\n' > main.cpp
./plain/tcpp -c main.cpp
./plain/tcpp -E main.cpp -I include -DDEBUG=1 -o main.ii
./plain/tcpp a.o -o hello
./hello
echo "$?"
./passes/tcpp -c main.cpp -o stats.o -d -color -fpass=stats
```

- 默认语言模式为 C++17，可显式传入 -std=c++17，预定义 __cplusplus 为 201703L。当前实现为子集。-fsyntax-only 检查一个或多个翻译单元，不写入目标文件。支持整数 static_assert。参见 [多文件 Make 示例](examples/cxx17/)，该示例在主程序和库中实例化同一份变参模板，在解压目录使用 make -C examples/cxx17 CXX="$PWD/plain/tcpp" 构建。
- `-run FILE [ARGS...]` 直接编译运行受信任程序，后续参数原样传给程序。可在 `-run` 前放置其他输入文件和编译选项。程序可使用 `int main(int argc, char **argv)`。此模式需要可执行的 /tmp，使用独立子进程，无沙箱隔离。
- 解压 Linux 包后可直接用 [CMake 工具链](cmake/TinyCPP.cmake) 和 [静态库示例](examples/records/) 构建。执行 `cmake -S examples/records -B out-records -G Ninja -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/TinyCPP.cmake"`，然后执行 `cmake --build out-records && ctest --test-dir out-records --output-on-failure`。运行 `./out-records/report` 时，示例从静态库读取阈值，默认合计 42 小于阈值 50，输出 `within limit`。将 [defaults.h](examples/records/defaults.h) 中的阈值改成 40 并增量构建后，输出 `over limit`。支持 CMake 3.20 及以上版本，生成器也可选 `"Unix Makefiles"`。工具链选择同包的 tcpp-standalone、libcxx/include 和 include，保留 ABI 探测。可用绝对路径设置 CMAKE_CXX_COMPILER。`cxx_std_17` 仅表示选择语言模式，语法和库覆盖范围见上文。
- [多态接口静态库](examples/dispatch/) 用两个公开接口读数和校准。客户端从库中取得次基类指针，横向转换、校准并经该指针释放对象。解压 Linux 包后执行以下命令，`monitor` 应输出 `calibrated to 42`。

```sh
cmake -S examples/dispatch -B out-dispatch -G Ninja -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/TinyCPP.cmake"
cmake --build out-dispatch
ctest --test-dir out-dispatch --output-on-failure
./out-dispatch/monitor
```

- [可安装的静态库](examples/measure/) 把公共头和归档一起导出为 `TinyMeasure::measure`。独立客户端通过 `find_package(TinyMeasure CONFIG REQUIRED)` 获取头文件目录和语言要求，检查变参转发、枚举重载与 64 位返回值。`Threshold::above(int)` 和指针重载由静态库显式实例化，客户端从安装的归档解析两者，`long` 版本由客户端生成。`Range<int>::allows<long>` 在另一个源文件中定义并显式实例化，客户端只需声明。`adjusted` 用同一个 int 类型和两个不同的类模板生成两份独立实例。解压 Linux 包后执行以下命令，最后一行默认输出 `calibrated`。

```sh
toolchain="$PWD/cmake/TinyCPP.cmake"
cmake -S examples/measure -B out-lib -G Ninja -DCMAKE_TOOLCHAIN_FILE="$toolchain"
cmake --build out-lib
cmake --install out-lib --prefix "$PWD/sdk"
cmake -S examples/measure/client -B out-app -G Ninja -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DCMAKE_PREFIX_PATH="$PWD/sdk"
cmake --build out-app
ctest --test-dir out-app --output-on-failure
./out-app/reader
```

- [CMake 示例](examples/cxx17/CMakeLists.txt) 用 `cmake -S examples/cxx17 -B out -G Ninja -DCMAKE_CXX_COMPILER="$PWD/plain/tcpp"` 配置，执行 `cmake --build out && ctest --test-dir out` 构建并运行。需要 CMake、Ninja、ar 和 ranlib。CMake 将编译器标为 unknown，可探测目标指针宽度。TinyCPP 负责源码编译和可执行文件链接。
- `-static` 显式选择静态链接，最多接受 64 个输入文件。内置启动代码，按需提供 read、write、puts、abort、memcpy、memcmp 和 strlen，支持 GNU/LLVM 普通静态归档。用 `tcpp main.o -Llib -lwide -o demo` 按顺序链接，库只在显式 `-L` 目录中查找。指定 `-nostdlib` 时需要输入提供 `_start`。
- `-E` 只预处理，默认输出到标准输出。`-I DIR` 增加头文件目录，`-D NAME[=VALUE]` 预定义宏。支持对象宏、函数宏、条件编译、文件包含、[C++17 头文件探测](tests/pp/availability.cpp)、[替代运算符与双字符记号](tests/pp/alternatives.cpp)、#pragma once 和 push_macro/pop_macro。[宏示例](tests/pp/macros.cpp) 覆盖字符串化、记号拼接、可变参数、嵌套展开、跨行调用和由宏指定的头文件。`#if __has_include(<value.h>)` 使用与包含指令相同的搜索目录，只探测的文件不会写入依赖清单。预处理条件的整数字面量使用 64 位有符号或无符号类型，浮点字面量会报错。暂不支持 GNU 省略逗号扩展和完整递归重扫描规则。
- `tcpp -imacros build-flags.h -include prefix.h -c main.cpp -o main.o` 在每个翻译单元前加载构建配置。先处理全部 `-D` 和 `-U`，再依次读取只保留宏的 `-imacros` 文件和保留声明的 `-include` 文件。文件名作为独立参数，两组选项总计最多 64 项。相对路径先查工作目录，再查 `-I`。两组文件和传递包含均计入依赖。
- @FILE 展开响应文件中的编译或链接参数，支持单双引号、反斜线转义和嵌套。相对路径基于当前工作目录。选项单独接收的值以 @ 开头时按字面量处理。-D 与 -U 按传入顺序定义或取消宏。例如 tcpp @flags.rsp -UDEBUG -c main.cpp -o main.o。-run 后的参数原样传给程序。
- `tcpp -MM src/main.cpp -MQ "build dir/main.o" -MF main.d` 只预处理并生成 Make 依赖，不编译或链接。每次读取一个源文件，默认目标为 `main.o`，默认输出到标准输出。可用 `-MF` 或 `-o` 选择输出文件。
- `tcpp -c main.cpp -MMD -MP -o main.o` 同时写入 main.d。`-MF -` 将规则写到标准输出。`-MT` 原样输出目标，`-MQ` 为 Make 转义空格、井号和美元号，二者可按顺序重复，共计最多 64 个。`-MP` 为头文件补空规则。没有隐式系统搜索路径，`-M` 与 `-MM`、`-MD` 与 `-MMD` 各自追踪相同的头文件。
- `-c` 编译一个文件，`-o` 指定目标文件，默认 `a.o`。首次运行示例预期退出码为 42。直接传入源文件或目标文件时，默认静态链接到 `a.out`。
- `-h` 或 `--help` 查看参数，`--version` 和兼容拼写 `--verison` 输出相同版本。
- `-d` 开启详细日志，`-color` 独立控制颜色。两者默认关闭。日志写入标准错误，重定向、设置 `NO_COLOR` 或终端不支持时使用纯文本。
- `-fpass=stats` 在扩展版中输出函数数量和代码字节数，默认关闭。普通版明确拒绝此选项。
- `./passes/tcpp -c tests/abi/library.cpp -fpass=layout -fseed=1 -o layout.o` 用于测试链接器对不同函数位置的处理。索引范围 0 到 2147483647，0 保留原布局。只调整完整函数的顺序，保留符号和函数内容。两种扩展互斥，均须显式选择。
- 编译成功返回 0，源文件或输出失败返回 1，参数错误返回 2。运行模式返回子程序退出码，被信号终止时返回 128 加信号编号。

## C++ 成员函数

支持简单 class 和 struct、public/protected/private、this、类内定义、类外定义及 const 方法。[Counter 示例](tests/cpp/counter.h) 展示了如何声明成员与默认参数。支持跨文件传递重复的 const 结构体指针，支持非虚基类的单继承与多重继承虚函数。

## 最小目标头文件

通过 `-I include` 可使用项目提供的 stddef.h、stdint.h、stdlib.h、string.h 子集。[内存示例](tests/abi/storage.cpp) 展示指针转换、无符号整数和缓冲区操作。可链接自研 libc/linux.cpp 或选择宿主 libc，头文件只提供声明。

## 自举进度

Actions 的 `bootstrap-probe` 阶段用 TinyCPP 编译正式的 `tcpptype.cpp`、`tcpplex.cpp`、`tcppmem.cpp`、`tcppmangle.cpp`、`tcppelf.cpp`、`x86_64-gen.cpp`、`tcpppp.cpp`、`libtcpp.cpp`、`tcppparse.cpp` 和 `tcpplink.cpp`，替换宿主生成的同名目标文件，再用混合编译器重编这些模块并逐字节比较，随后复跑语言与 ABI 测试。后续三代自举与独立自举再替换 CLI 驱动和最终链接。

## 开发

本地仓库仅用于编辑和版本管理。构建、运行、内存检查和交叉编译统一由 GitHub Actions 执行。Windows 静态内核使用 Windows 运行器预装的 MinGW-w64 编译，CI 还会运行 [C 接口示例](tests/embed.c) 并检查输出的 ELF 类型和目标架构。Windows 和 Android 应用通过 C 接口编译单份源码，暂不读取外部头文件。macOS 仅预留 C 接口。

## 多文件示例

[totals](examples/totals/) 将样本存入结构体，用数组遍历求和，并通过内置的 puts 输出结果。使用示例目录里的两个源文件和同目录头文件。

```sh
./plain/tcpp -c examples/totals/main.cpp -o main.o
./plain/tcpp -c examples/totals/totals.cpp -o totals.o
./plain/tcpp main.o totals.o -o totals
./totals
./plain/tcpp examples/totals/totals.cpp -run examples/totals/main.cpp
```

预期输出两行 `Total: 42` 和 `Done`。支持定长数组与命名结构体嵌套初始化、字符与字符串字面量、const int 和 const char。全局常量和静态地址直接写入数据节，部分非常量初值在 main 前计算。

## 嵌入和设计

各平台内核包包含 `libtcpp.h` 和 `libtcpp.a`。使用 `tcpp_compile_buffer` 从内存编译，调用方负责输入与输出缓冲区。详见 [C 调用示例](tests/embed.c) 和 [架构与接口](docs/architecture.md)。各平台使用相同的编译目标与配置模型。

详见 [功能进度](features.md) 和 [CI 工作流](.github/workflows/ci.yml)。[0.7.0 验收记录](https://github.com/ht9-team/tinycpp/actions/runs/52480469036) 包括自举、30 万次同进程编译、跨平台静态库、Windows 窗口、Android 模拟器与 HTTPS WebDAV。[内存回归](tests/repeat.cpp) 另对构造模板特化、联合体非活动成员读取、常量对象自引用、动态数组初值、成员函数指针、次表、RTTI、虚基类构造、显式析构、类模板静态回调、分配函数替换、数组参数包、运算符导入、模板身份、前置声明、decltype 和弱符号等 50 类输入各做 1,000 轮失败与恢复，每次核对错误状态、空输出和成功后生成的 ELF 字节。ASan、LeakSanitizer 和 UBSan 只能覆盖实际执行的路径。

自举探针还检查生成的 ELF 未定义符号，并用静态宿主单独运行内存模块的分配、扩容与析构用例。

[全局动态初始化](tests/link/init-lib.cpp) 支持命名空间作用域的函数调用、普通全局变量读取、立即调用的 Lambda 和保存的简单闭包。支持显式初始化捕获，禁止非局部捕获默认值。普通全局对象在各翻译单元内按声明顺序初始化，内置链接器按目标文件顺序处理各单元。可运行 `tcpp tests/link/init-lib.cpp -run tests/link/init-main.cpp Alpha Beta`。带初始化表的目标文件需要启动代码，不能与 `-nostdlib` 一起使用。暂不处理动态 inline 变量和初始化优先级。

[全局对象生命周期](tests/link/lifetime-lib.cpp) 支持普通全局类对象的默认、圆括号和花括号构造，以及从 main 正常返回后的逆序析构。链接 G++ 的全局析构对象时需使用 `-fno-use-cxa-atexit -fno-exceptions -fno-pie` 生成初始化表和终止表。内置运行时尚无 `__cxa_atexit`，不支持提前退出清理及动态 inline 对象。

[固定数组与类成员](tests/cpp/subobjects.cpp) 按下标和声明顺序构造，离开作用域时逆序析构。支持局部和全局对象、多维数组、缺省元素补齐、成员初始化列表，例如 `Part grid[2][2] = {{{1}, 2}, {{4}}};`。可运行 `tcpp -run tests/cpp/subobjects.cpp`。每层非平凡数组最多 1024 个元素，暂不支持含非平凡成员的动态分配和异常清理。

[生命周期示例](tests/cpp/lifetime.cpp) 覆盖局部对象的直接构造、标量成员初始化列表和逆序析构，包含提前返回、break、continue 与析构型成员数组。参见[构造失败清理](tests/cxx17/exception-allocation-main.cpp)与[特殊成员函数](tests/cxx17/special-members.cpp)。

[函数类型示例](tests/cxx17/function-types-main.cpp) 使用 `typedef int Unary(int)`、`using Safe = int(int) noexcept` 和模板中的 `R(const T &...)`。支持全局回调表、显式取址、函数引用形参、函数类型和函数指针作为模板实参、函数参数调整、引用及省略号回调、`std::is_function_v`。尚未覆盖所有嵌套声明符。

[回调示例](tests/cpp/callback.cpp) 使用结构体内的函数指针字段，支持标量参数、赋值时的签名检查与间接调用。自举使用目标头文件和显式的 C++ 预处理宏。

### 三代自举

Actions 的 `make bootstrap` 依次编译全部 11 个源文件生成 stage1、stage2 和 stage3，宿主 cc 仅负责链接启动对象和静态 libc。`make bootstrap-check` 比较后两代的每个目标文件与编译器本身，再分别运行七组回归。独立版还在没有宿主工具链和系统库的 chroot 中重建两次，与种子逐字节比较。制品中的 `tcpp-stage3` 是自举版本，`include/` 包含目标头文件。可变参数调用支持整数、指针和按默认规则提升到 double 的 float。独立运行时的 printf、fprintf、vfprintf 支持 [浮点格式](tests/abi/float-format.cpp) `%f`、`%e`、`%g` 及其大写形式，支持动态宽度和精度。宽度上限 4096，精度上限 1024，超限返回 -1。暂不支持十六进制浮点输出和 long double。

### 独立运行时

`libc/linux.cpp` 提供 Linux x86-64 单线程、无外部依赖的编译器运行时。独立版使用 UTC 日志，只实现有限的文件模式、格式化和时间格式。示例可显式链接该源码。

```sh
./tcpp-standalone -I include -DTCPP_FREESTANDING libc/linux.cpp -run tests/abi/storage.cpp
```

## Linux 配置与同步

从 Actions 下载独立的 `tinycpp-settings-linux-x86_64`。解压后执行 `chmod +x tcpp-config`。配置工具用静态 libcurl 和 OpenSSL，编译器不会隐式联网。[依赖评审](docs/dependencies.md)

```sh
./tcpp-config settings.json --themes
./tcpp-config settings.json --theme midnight
./tcpp-config settings.json --debug-log on
./tcpp-config settings.json --export backup.json
./tcpp-config settings.json --import backup.json
./plain/tcpp --config settings.json -c main.cpp
./tcpp-config settings.json --push https://example.org/dav/tinycpp.json
./tcpp-config settings.json --pull https://example.org/dav/tinycpp.json
./tcpp-config settings.json --rollback
```

使用 TCPP_DAV_USER、TCPP_DAV_PASSWORD 环境变量提供临时凭据，TCPP_DAV_CA 可指定受信任的 CA 文件。URL 必须是 HTTPS 文件地址，不能含账号、查询串或片段。弱 ETag 会重读一次，仍无强 ETag 则停止。推送发生版本冲突时退出 3，将有效的远端版本保存为 .remote。若已跟踪的远端文件被删除，也返回 3，此时没有新副本。写入后丢失响应时，可再次推送，客户端会先读取远端确认结果。主动拉取会替换当前值并保留 .bak。只导出主题和两项诊断配置，配置上限 4096 字节。CLI 默认不读配置，着色仍需显式 -color、配置允许且终端支持。

## Windows 原生应用

下载 Actions 的 `tinycpp-windows-x64`，运行 TinyCPP.exe。编辑或打开单份 UTF-8 源码，选择 Compile 后用 Save .o 保存 Linux x86-64 ELF 目标文件。顶部可切换 16 套主题。Import、Export 和 Rollback 管理独立配置，数据保存在本机 LocalAppData 下的 TinyCPP 目录。下方依次输入 HTTPS 文件地址、用户名和密码，再手动 Pull 或 Push。认证信息仅在本次进程内使用。

## Android

从 Actions 的 `tinycpp-android` 下载 TinyCPP.apk。支持 API 24 及以上 arm64-v8a、x86_64 设备。顶部显示版本，支持源码编辑、系统文件选择、保存 ELF、16 套主题、JSON 进出和 WebDAV 手动拉取与推送。此包使用每次运行独立生成的测试密钥签名，跨构建升级需先导出配置并卸载旧包。没有使用正式发布签名。

[可写变量模板](tests/cxx17/state.h) 支持零初始化、静态初始化和跨文件共享状态。例如 `template<class T> T cell;` 为每个 T 保留独立对象。固定非类型形参后可接另一种类型的值包，如 `template<int Start, unsigned char... Tail>`。

[成员函数模板](tests/cxx17/member-templates.cpp) 支持普通类和类模板内的定义、静态调用、参数推导与显式实参，也可写 `obj.template add<int>(2)` 和 `T::template width<long>()`。支持按对象的 const、& 和 && 限定区分相同参数模式的成员。普通类可以先声明成员函数模板再在类外定义，也可以从 `Cell<T>&` 推导类型，包含由 using 引入的嵌套类模板。非模板成员和同名成员模板可以一起参加重载决议，例如 `dispatcher.choose(0)` 选择同样匹配的普通成员，`dispatcher.choose<int>(0)` 仅考虑模板。也支持静态重载和调用运算符。同名成员模板可以按形参数量、指针模式和对象限定选择，例如 `rank(n)` 与 `rank(&n)`。静态和非静态成员模板可以用不同的显式形参列表重载，模板偏序仍限于已实现的形参模式。双层模板头见[类外定义](tests/cxx17/nested-methods.cpp)。成员模板实例符号已纳入参数模式，旧版目标文件需要重新编译。

[函数模板前置声明](tests/cxx17/template-forward.cpp) 支持先调用后定义。调用方也可以只包含[声明头文件](tests/cxx17/explicit.h)，把定义和显式实例化集中在独立的源文件里。暂不支持只有占位返回类型的前置声明。

[显式实例化](tests/cxx17/explicit-lib.cpp) 支持 `template struct Box<int>;` 和函数实例化定义。可在[调用方](tests/cxx17/explicit-main.cpp) 用 `extern template int twice(int);` 引用另一翻译单元的定义。成员函数模板也可用 `extern template int Select<int>::pick<int>(const int &) &;`。普通成员也可分别写 `extern template int Select<int>::get() const &;` 和 `template int Select<int>::get() const &;`。显式定义会立即检查函数体，即使当前源文件没有调用。声明与定义需要匹配对象限定。跨文件模板符号目前只适用于 TinyCPP 自身，尚不兼容 GCC 或 Clang 的模板名称编码。

[整类显式实例化](tests/cxx17/extern-class.h) 允许公共头写 `extern template struct Ledger<int>;`，由[库](tests/cxx17/extern-class-lib.cpp)在需要的类外定义之后写 `template struct Ledger<int>;`。成员模板和其他类型参数仍可在[调用方](tests/cxx17/extern-class-main.cpp)实例化。也可单独指定静态数据、构造函数、析构函数、转换函数或重载运算符。运行 `tcpp -std=c++17 tests/cxx17/extern-class-lib.cpp -run tests/cxx17/extern-class-main.cpp` 验证跨文件写回和析构次数。

[指针模板参数](tests/cxx17/template-addresses.cpp) 支持全局对象地址、数组名、函数地址、指针包和显式指针类型的 `nullptr` 默认值。可写 `template<class T, T *P>` 或 `template<int (*F)(int)>`。数据成员指针支持 `template<auto M>`、`template<class C, int C::*M>`、默认空值和参数包。同一声明类的成员函数地址可用作显式或自动推导的模板实参。暂不支持通用地址常量表达式。

[模板参数默认值](tests/cxx17/template-defaults.cpp) 支持类模板、别名模板、变量模板和函数模板。可写 `template<class T = int, class U = T>` 和 `template<class T, unsigned N = sizeof(T)>`。函数先推导实参，缺少的参数再取默认值。前置声明和定义可分别提供不同位置的默认值。

[类型模板示例](tests/cpp/generic.cpp) 展示命名空间、类模板和按需实例化。[命名空间示例](tests/cxx17/namespaces.cpp) 包含重复打开命名空间、函数重载、全局对象、类型别名和 [using 声明列表](tests/cxx17/using-list.cpp)。可用 `using lib::value, lib::sum;` 一次引入多个名字。具名命名空间可再导出这些声明。支持在命名空间作用域声明 `namespace api = lib::detail;`，可通过别名访问之后新增的成员。暂不合并来自不同命名空间的同名重载集。支持 C++17 的 `namespace calc::detail { ... }` 和逐层嵌套写法，普通函数与变量可跨 TinyCPP 和 G++ 目标文件链接。支持匿名命名空间的重开和内部链接。暂不支持内联命名空间、using namespace 和完整的名字隐藏规则。支持一个类型参数，另可带第二个类型、整型或 auto 参数及其尾部参数包，也支持单个整型或 auto 非类型形参。支持整型 constexpr 变量模板以及 template<class T, T N> 依赖整数形参。[类模板匹配示例](tests/cxx17/class-patterns.cpp) 覆盖匿名参数、前置声明和 X<T,T>、X<T *>、X<T *const>、X<const T>、X<T &>、X<T &&> 形式的偏特化。[递归类型列表](tests/cxx17/class-packs.cpp) 通过 `X<Head, Tail...>` 分离首项，以 `template<> struct X<>` 终止递归。类内可以为静态 const 整数指定常量初值，取地址仍须提供类外定义。支持命名空间级别名模板、类内 using 和 typedef、`typename T::value_type` 及依赖包长度的整型默认实参。尚不支持一般偏序或完整的依赖名查找。

[定位 new 示例](tests/libcxx/placement.cpp) 使用 `#include <new>` 和 `new (p) T(args...)` 在调用方提供的内存中构造单个对象。用 `::new (p) T` 可指定全局分配函数。精简 `<new>` 通过 `<cstddef>` 提供大小类型，单用定位分配不会引入堆分配函数。调用方负责提供足够大小、正确对齐的存储并管理对象生命周期。构造失败时，匹配的定位释放函数会收到原地址和已求值的定位参数。标准数组定位写法 `::new (p) int[4]{19,23}` 从 p 开始构造，不预留数组头。暂不支持需要延长非平凡临时对象生命周期的定位实参。

[显式析构示例](tests/cxx17/virtual-destroy.cpp) 在同一缓冲区内复用存储。p->~Base() 保留虚派发，p->Base::~Base() 只调用指定基类的析构函数，两者都由调用方管理存储。也支持别名形式的标量伪析构和通过中间基类限定函数。运行示例可用以下命令。

~~~sh
tcpp -std=c++17 -I include -I libcxx/include -run tests/cxx17/virtual-destroy.cpp
~~~

## 精简 C++ 库

[控制台输入输出](libcxx/include/iostream) 支持常见的 `std::cin >> n`、`std::getline(std::cin, line)`、`std::cout << word << ' ' << count << '\n'` 和 `std::cerr << message << std::endl`。输入支持窄字符、字符串和十进制整数。可以检查 eof、fail、bad、good，用 clear 清除错误状态。UTF-8 按字节处理，只按 ASCII 空白分词。暂不支持浮点格式化、文件流、宽字符及区域设置。读取同一输入时请避免混用 cin 和 C 的输入函数。

[精简字符串](libcxx/include/string) 支持带显式长度的构造、length、reserve、capacity、push_back 和单字符追加。clear 保留已分配的缓冲区。按长度构造和输出可以保留中间的零字节。

[有序映射](tests/libcxx/map.cpp) 支持 `std::map<int, std::string>`、只读键、下标、insert、find、count、lower_bound、upper_bound、erase、clear、swap、复制和移动。按键有序遍历，支持自定义比较器和 `std::greater<int>`。当前不提供分配器参数、节点句柄、透明查找、emplace 或迭代器与常量迭代器之间的隐式转换。字符串可按字典序比较。

[输入与条件语句](tests/libcxx/selection.cpp) 用 if 初始化语句读取真实标准输入，再用 std::any_of 检索关键词。运行 `printf 'while\n' | tcpp -std=c++17 -I include -I libcxx/include -DTCPP_FREESTANDING libc/linux.cpp -run tests/libcxx/selection.cpp`。精简 cstdio 新增 fgets、fgetc、getchar，独立运行时按字节读取，保留换行符。[谓词算法](tests/libcxx/predicates.cpp) 还覆盖 all_of、none_of、find_if、find_if_not 和 count_if。

[字符串示例](tests/libcxx/string.cpp) 覆盖 `find`、`npos`、`replace`、`+=`、相等比较、深拷贝和移动。可写 `s.replace(0, 6, "").replace(s.find("gamma"), 5, "end");`。第二次查找使用第一次替换后的内容。替换文本可以指向原字符串内部。精简 string 在替换位置越界或分配失败时保留原值。运行 `tcpp -std=c++17 -I include -I libcxx/include -DTCPP_FREESTANDING libc/linux.cpp -run tests/libcxx/string.cpp`。

[精简 memory](libcxx/include/memory) 支持默认删除器的 `std::unique_ptr<T>`、`std::unique_ptr<T[]>` 和 `std::make_unique`。用 `auto p = std::make_unique<int[]>(8);` 创建零初始化数组，用 `auto q = std::move(p);` 转交所有权。支持 get、release、reset 和 swap。暂不提供自定义删除器、shared_ptr 或 weak_ptr。用例见[对象](tests/libcxx/ownership.cpp)、[数组](tests/libcxx/ownership-array.cpp)和[容器迁移](tests/libcxx/vector-objects.cpp)。

`libcxx/include` 提供 new、string、vector、array、utility 中的 pair、make_pair、swap、支持左值和右值的 move 和 forward 及六个 C 包装头子集。[类型特征示例](tests/libcxx/traits.cpp) 覆盖 type_traits 的 is_same、is_class、is_trivial、is_const、is_pointer、is_reference、is_lvalue_reference、is_rvalue_reference 与对应的 _v 变量模板，remove_const、remove_pointer、remove_reference 与对应的 _t 别名，以及 integral_constant 的 value 成员，make_pair 只支持平凡值。[算法示例](tests/libcxx/algorithm.cpp) 覆盖 algorithm 的 min、max、clamp、find、fill、copy、reverse、sort 和 numeric 的 accumulate、iota。当前以普通整数和指针区间为主。示例见 [vector 与 string](tests/libcxx/main.cpp)。支持引用参数和类内返回引用的下标运算符。[普通动态分配](tests/cxx17/allocation.cpp) 无需包含 <new>，例如 `int *p = new int{42}; delete p;`。支持单对象构造实参、聚合列表、从同类或可访问的派生类对象直接初始化（如 `new Pair(flag ? a : b)` 和 `Pair(*p).right`）、带初始化的 const 对象、括号内类型、空列表或空括号初始化数组，以及 delete/delete[]。无自定义构造函数的聚合可写成 `Pair({20,22})`、`Pair p({20,22});` 和 `new Pair({20,22})`。例如 `auto rows = new int[n][3]{};` 的外层长度可在运行时计算，内层长度必须是常量，支持多维类数组的默认构造、默认成员初值和逆序析构，也可用行类型别名分配。自带链接器可直接运行 `tcpp -run tests/cxx17/allocation.cpp`。类数组的非空初始化列表尚未支持。精简 vector 的 reserve 捕获分配异常并返回 false，原有数据保持不变。[容器范围示例](tests/libcxx/ranges.cpp) 演示 array、vector 和 string 的指针区间与算法组合。vector 按实际元素数构造和析构对象，支持仅能移动的元素、列表构造、复制、移动、front、back 和 emplace_back。reserve 与 push_back 保留返回分配成功与否的扩展接口。字符串复制分配失败会抛出 std::bad_alloc，push_back 会将它转为 false 并保留原容器。[嵌套容器示例](tests/libcxx/nested.cpp) 演示 array 和 pair 中 string 成员的默认构造、赋值和清理。暂不兼容完整标准库的隐式拷贝、迭代器、异常及分配器。

```sh
./tcpp-standalone -I include -I libcxx/include -DTCPP_FREESTANDING libc/linux.cpp -run tests/libcxx/main.cpp
```

[按条件删除](tests/libcxx/erase-remove.cpp) 支持 `v.erase(std::remove_if(v.begin(), v.end(), pred), v.end())`。单独调用 remove 或 remove_if 只移动元素，保持保留项的相对顺序。需要调用 erase 才会减小容器长度。

[格式化输入](tests/abi/scan-input.cpp) 通过完整 Linux 运行时支持 `std::scanf` 和 `std::sscanf`。可以用 d、i、u、o、x、X 读取整数，支持 hh、h、l、ll、z、字段宽度和跳过赋值。[条件表达式](tests/abi/narrow-main.cpp) 在字节值和 EOF 之间选择时会保留完整的 int 结果。[窄位域用例](tests/abi/conditional-field.cpp) 分别核对值与类型。在本轮 Linux 环境中，5 位无符号位域和 -1 组成条件表达式时，TinyCPP 与 Clang++ 得到 int 的 -1，G++ 得到 unsigned int 的 4294967295。读取字符用 %c，读取单词应限制宽度，例如给 8 字节数组使用 %7s。未实现浮点、宽字符和字符集合。构建时加上 `-DTCPP_FREESTANDING libc/linux.cpp`。

## 外部测试

[字符串算法回归](tests/external/sa-groups.cpp) 对照固定版本 AtCoder 的两个原版后缀数组程序。用 `banana` 验证 15 种不同的非空子串，另按字节直接计算 36 组输入的后缀排名、相邻最长公共前缀和 Z 数组。空串只验证允许空输入的接口。[0.288.0 验收](https://github.com/ht9-team/tinycpp/actions/runs/53284521513/job/165014682421) 中，普通版、独立版、G++ 和 Clang++ 均通过两个原版示例和独立对照。

[最大流回归](tests/external/maxflow-groups.cpp) 与原版 AtCoder 网格匹配程序共用固定版本的头文件。前者遍历六顶点图的 16 个合法割，逐边验证容量、流量守恒以及分批增广后的最小割。后者通过标准流读取网格，逐字符核对匹配方向。[0.287.0 验收](https://github.com/ht9-team/tinycpp/actions/runs/53278289298/job/164994850661) 中，两代 TinyCPP 与 G++、Clang++ 均得到最大流 6,000,000,008 和预期的网格匹配。

[AtCoder Library 并查集](https://github.com/atcoder/ac-library/tree/864245a00b00dd008d1abfdc239618fdb7d139da) 用作独立项目样本。[验证脚本](tests/external/dsu.sh) 直接编译原版头文件和 dsu_practice.cpp，用 16 次操作核对 9 条查询结果。另用[分组程序](tests/external/dsu-groups.cpp) 检查嵌套 vector 的复制、移动和删除。[0.285.0 的验证](https://github.com/ht9-team/tinycpp/actions/runs/53103429413/job/164441248158) 中，G++、Clang++、普通版和独立版的两个程序都输出了预期结果。此项与 GCC 语法调查分开计数。上游源码只供 CI 验证，未加入开发包。

[图算法测试](tests/external/scc.sh) 直接编译同一版本的 scc_practice.cpp 和 twosat_practice.cpp。除核对原程序的输出，还分别用[传递闭包](tests/external/scc-groups.cpp)验证强连通分量，用[枚举赋值](tests/external/twosat-groups.cpp)验证 256 个两变量公式的可满足性和具体解。[0.286.0 验收](https://github.com/ht9-team/tinycpp/actions/runs/53108025368/job/164455479187) 中，普通版、独立版、G++ 和 Clang++ 的五组输出均符合预期。

从 [GitHub Actions](https://github.com/ht9-team/tinycpp/actions/workflows/ci.yml) 下载 `tinycpp-comparison`。GCC 专项调查选择了 852 份源码，涵盖正例、反例和编译器扩展。以下数字不能换算为 C++17 标准覆盖率。

| 报告 | 用途 |
|---|---|
| `local-guard.json`、`local-cleanup.json`、`local-private.json`、`local-lambda.json` 和 `local-invalid.json` | 局部静态对象身份、私有构造、重试、退出顺序、Lambda 与非法声明 |
| `constructor-noexcept.json`、`implicit-constructors.json` 和 `partial-construction.json` | 核对默认化、按值实参、隐式构造和部分构造的异常清理 |
| `destructor-noexcept.json` 和 `function-try.json` | 调查 GCC 的两份析构异常说明、两份函数 try 块和一份私有析构诊断 |
| `sized-deallocation.json` 和 `aligned-new.json` | 比较带大小释放、定位分配冲突、特性宏和对齐分配的八份原例 |
| `gcc-summary.json` | 按文件查看语法分类，核查必过清单的变化 |
| `gcc-strict.json` | 对参考接受而 TinyCPP 拒绝的原例去掉 `-w` 复查，另列四份移除扩展的运行对照，原例统计保持独立 |
| `gcc-execution-summary.json` | 比较 G++、Clang++ 和两代 TinyCPP 各自成功运行的数量，定位分歧文件与退出码 |
| `gcc-runtime.json` | 逐项查看原始入口或额外驱动、编译状态与实际退出码 |

[0.288.0 的对照报告](https://github.com/ht9-team/tinycpp/actions/runs/53284521513/artifacts/18460792256) 中，四方共同接受 579 份、共同拒绝 225 份，两套参考编译器对 39 份有分歧。另有 9 份源码两套参考均接受而 TinyCPP 拒绝。移除 `-w` 后，两套参考共同拒绝其中 7 份，只有 G++ 接受 nullptr22.C，两套均接受含扩展汇编的 noexcept-type14.C。另取 4 个去掉扩展的可移植对照，四方编译和运行均通过，原调查计数不变。

运行报告按上游目录、文件名和编译器区分，记录提交、输入文件、编译结果和程序退出码。参考编译器在语法阶段已拒绝的例子单列为 `reference-rejected`，不计入成功运行次数。Clang++ 若在 GCC elide2.C 的析构顺序断言中终止，单列为 `reference-aborted`。两代 TinyCPP 始终要求正常退出。0.288.0 的两代 TinyCPP 各运行通过 413 份，其中 408 份四方均通过。部分用例需要附加驱动。

[语法回归清单](tests/external/gcc-required.txt) 列出 581 份必须由普通版和自举独立版同时接受的上游源码。CI 用目录和文件名逐项比对。`gcc-summary.json` 的 `lost` 列出丢失的用例，非空会导致验证失败。`gained` 列出清单以外四方共同接受的用例。

GitHub Actions 固定使用 [Writing a C Compiler](https://github.com/nlsandler/writing-a-c-compiler-tests/tree/ae12014d2dec14488f3f80d14df4b6d8e4634d7d/tests) 前九章和 [GCC 14.2 C++ 回归集](https://github.com/gcc-mirror/gcc/tree/04696df09633baf97cdbbdd6e9929b9d472161d3/gcc/testsuite/g++.dg) 中六个程序。每次运行可下载 tinycpp-comparison 查看逐例判断。以 C++17 模式核对运行结果和诊断，语言差异单列。其中 6 个 C 正例改按 C++ 反例检查，另外 13 组不参与结果比较。另有 64 组自研 C++ 组合，对照普通版、独立版及布局扩展版。详细规则见 [架构](docs/architecture.md)。

852 份源码中的首组 125 个 GCC cpp1z 原始文件用于 C++17 专项语法调查，结果在同一制品的 cpp17.json。分别列出两套参考编译器和两代 TinyCPP 的接受情况。共同拒绝不计为通过，语法接受也不代表运行结果正确。运行子集里 26 份直接使用原始入口，constexpr-if25.C 和 constexpr-if33.C 分别通过驱动调用 foo() 和 d<int>()。auto1.C 另附后备函数定义。decomp23.C、decomp29.C、decomp31.C 与 decomp34.C 另补入口或缺失函数，decomp57.C 直接链接运行，decomp17.C 仅做语法检查。这 33 份运行用例均逐一编译和运行，覆盖选择初始化、表达式求值次序、结构化绑定与泛型 Lambda 的数组引用。

返回值专项见 `move-return.json`。move-return1.C 和 elision_conv.C 附加调用入口，move-return3.C 使用原有 main，G++ 和两代 TinyCPP 必须直接链接原例。Clang++ 的驱动给原例缺失的 X(const T &) 增加一个返回退出码 93 的定义，若选中则单列为 `reference-const-copy`，不计入成功。move-return5.C 检查被删除的移动构造不能回退到复制。ref-qual19.C 与 ref-qual20.C 使用原有 main，在两代 TinyCPP 上包含自研 `<utility>`，比较隐式移动和 std::move 的结果。

另从 GCC cpp0x 目录选取 23 份成员函数引用限定样例和 3 份右值样例，同样按 C++17 模式检查，结果单列于 `references.json`。ref-qual12.C 直接运行原入口，覆盖类外定义的两种成员模板引用限定。ref-qual13.C 另附入口验证函数类型偏特化与未匹配时的回退。自研 [Cell 示例](tests/cxx17/rvalue.h) 通过 TinyCPP、G++ 和 Clang++ 交叉编译调用端与实现端，验证符号兼容性与重载结果。

GCC 14.2 的 19 份 C++17 折叠表达式样例独立记录在 `folds.json`。`fold-mangle.C` 仅检查语法，不核对 GCC 专用符号拼写。`fold10.C` 由独立驱动调用 bar 和空包特化。其中 `fold1.C`、`fold-lambda.C` 和 `fold-lambda4.C` 还用四个编译器分别编译并运行，TinyCPP 使用自带的精简 `<cassert>`。该头文件支持 NDEBUG 和失败终止，尚未输出断言源码信息。

GCC cpp0x 目录下的 32 份变参模板原始样例按 C++17 模式单独统计在 `variadic.json`，包括 variadic1 至 variadic20、五份 sizeof 样例及空包、值参数、常量表达式和显式实参案例。`variadic11.C` 通过数组长度检查递归计数。该组还运行原始的 constexpr-variadic.C、variadic-init.C 和 variadic-init2.C。variadic-init2.C 验证空实参包和只移动成员。variadic-value1.C 用定位构造检查标量成员的空包初始化。variadic-init.C 用类和成员模板的两组实参同步展开，初始化函数内的静态数组。variadic12.C 和 variadic13.C 通过附加入口检查类型逆序和嵌套包相等性生成的数组长度。variadic18.C、variadic19.C 和 variadic-sizeof1.C 检查类型变换、模板包推导和计数。constexpr-initlist4.C 另用独立驱动检查基类列表初始化与受保护字段。

8 份 GCC cpp1z 的 `lambda-this` 样例单独记录在 `lambda-this.json`。其中 `lambda-this2.C` 直接运行，检查普通类和类模板的复制构造。`lambda-this4.C` 与 `lambda-this6.C` 检查成员初值写回与返回对象。`lambda-this7.C` 由驱动创建对象并调用成员函数，验证泛型 Lambda 复制接收对象。

另有 22 份 GCC cpp1y 的 `lambda-init` 原始样例按 C++17 模式调查，逐例结果保存在 `captures.json`。其中 12 份由四种编译器配置分别运行，包括用 lambda-init8.C 检查两次复制和四次析构，以及用独立驱动核对嵌套 Lambda 对外部函数的两次调用。lambda-init12.C 直接执行，lambda-init13.C 仅声明 get，检查语法。另对 lambda-init20.C 单列参考编译器的 decltype 差异，两代 TinyCPP 都必须编译并运行原例。

另有 24 份 GCC cpp1z 的 `nontype-auto` 用例，结果存放在 `nontype-auto.json`。对其中 12 份无 main 的原例另写驱动，第 18 例在驱动内补齐函数模板定义。第 9 例检查混合类型的值包偏特化声明，只做语法验收。第 14 和 22 例直接运行原入口，第 4 例补齐三个模板定义，分别编译、链接和运行。

另有 8 份复制消除原例，语法结果见 `elision.json`。其中 `elide2.C` 直接运行，`elide5.C`、`elide6.C` 和 `elide8.C` 用独立驱动检查带基类的聚合初始化、不可复制子对象的常量构造与不可移动对象的返回。

另有 21 份 GCC init 目录的动态分配原例，见 allocation.json。delete1.C 由独立驱动补齐平凡类并释放数组和空指针。new1.C 和 new8.C 补齐类内声明的分配函数并检查调用，new16.C 运行上游入口。new2.C 的分配函数返回固定整数地址，仅检查语法。new9.C 检查分配结果作为纯右值参与普通成员和引用模板的重载决议。new3.C 和 new4.C 使用独立驱动检查进入 main 前的静态成员和全局数组初始化，再释放数组。new10.C 和 new15.C 的分配表达式未保存结果，仅作语法对照，相应的构造、析构和释放由 allocation.cpp 验证。

另有 18 份 GCC inherit 原例，见 inheritance.json。access1、4、7、9 各附独立驱动，using1 直接编译链接并运行，using8 由驱动补全类外定义，分别传入基类和派生类限定的嵌套模板实例。

GCC cpp1z 另选 class-deduction1 至 30，结果见 deduction.json。第 5、6 例补充复制检查驱动，第 15、16、18、19 例直接运行。第 20 例通过驱动调用两个函数。第 2、13、24、25 例只声明了构造函数，语法检查保留上游原文。第 27、29、30 例补入口验证推导类型。

另选 18 份 GCC cpp1z 命名空间及 using 声明原例，见 namespaces.json。using2.C 补上两个基类方法定义后运行，using4.C 补入口验证基类类型包展开后的类型与成员调用，using7.C 通过回调调用验证异常说明，using8.C 从函数类型偏特化重建两种异常说明的别名并执行。

另选 26 份 noexcept-type 原例，见 noexcept.json。第 5、16、17、18 例使用上游入口，第 2、12、13、15、22、25 例通过驱动验证函数地址、模板推导和声明合并。第 12 例保留原入口，补齐两个函数的定义，不检查 GCC 的汇编符号命名。

另有 28 份 GCC cpp0x 对齐原例，见 alignment.json。其中 alignof、alignof4 使用原入口，alignof5、alignas14 和 alignas19 增加驱动。

另有 31 份覆盖说明符和虚函数原例，见 overrides.json 与 virtual.json。cpp0x/constexpr-virtual3.C 由驱动检查两种基类声明顺序下的动态类型。cpp0x/constexpr-virtual6.C、inherit/virtual5.C、virtual8.C、virtual14.C 和 virtual15.C 直接运行，virtual6.C 和 virtual11.C 由驱动补全定义或入口。

另有 33 份协变返回和调整入口原例，见 covariant.json。覆盖 inherit/covariant1 至 23 和 thunk1 至 10。covariant2、3、4、17 和 18 直接执行，covariant10.C 和 covariant13.C 通过附加驱动验证空指针与跨两层继承的引用返回。thunk7.C 检查经多级限定名调用虚基类实现。另执行 nsdmi-virtual1、nsdmi-virtual1a、virtual9 和 virtual15a，检查默认成员初值、using 声明和菱形继承。

另有 8 份 RTTI 原例，见 dynamic.json。dyncast1 和 dyncast5 通过驱动检查访问权限和数组退化，dyncast2、dyncast3 和 dyncast4 直接运行引用转换、析构过程中的动态转换和重复基类横向转换。G++ 在关闭警告后可能接受 constexpr-virtual5.C 的 C++20 扩展，两代 TinyCPP 均须按 C++17 拒绝。

另有 12 份类型查询原例，见 typeid.json。typeid5 加入口调用原函数，验证不完整数组的类型查询。typeid2、typeid11 和 typeid12 直接运行，分别检查函数指针类型的名称地址、自增下标的求值次数和位域的声明类型。

另有 28 份默认成员初值原例，见 members.json。nsdmi-defer4 直接运行，nsdmi-defer2 和 nsdmi-const1 通过驱动检查静态函数默认实参和运行时读取。nsdmi2、nsdmi4、nsdmi-array1 和 nsdmi-aggr1 覆盖常量构造、按对象求值、类数组与聚合字段。nsdmi1 和 nsdmi-defer1 检查模板成员与常量求值。nsdmi10 检查外层类定义结束前使用嵌套类默认初值的错误。支持 `int const`、`T const &` 和 `int const *` 等后置 const 写法。nsdmi7 另补静态字段定义，检查两个对象的引用能否写回同一地址。nsdmi5、nsdmi8 保留原入口，nsdmi13、nsdmi-defer3 和 nsdmi-array2 由驱动检查 this、实际使用的模板初值和数组清零。

另有 9 份 GCC cpp0x 联合体常量求值原例，见 unions.json。其中 constexpr-union3.C 和 constexpr-union4.C 通过独立入口检查默认构造和匿名联合体的活动字段。constexpr-union6.C 另检查静态引用成员的常量值和地址。constexpr-union7.C 和 constexpr-union7a.C 检查带基类默认初值的类成员构造。constexpr-union5.C 后半段使用非标准匿名结构体，嵌套匿名联合体在 Clang++ 严格模式下也会触发扩展诊断。仅独立兼容用例关闭该项诊断，其余用例继续严格检查。

另有 15 份 cpp0x/lambda 下的 lambda-conv 原例，结果见 lambda-conv.json。第 1、2、6 例直接运行，第 4、5、9、14 例另加调用入口，第 8、11、15 例要求四方拒绝。第 10、12 例只做语法验收，原始函数缺少返回值，执行行为没有保证。

另有 26 份 cpp1z 下的 constexpr-lambda 原例，见 constexpr-lambda.json。第 1、2、3、4、5、9、11、17、21、22、24、26、28 例增加入口，第 15、16、18、19、20、23 例直接运行。constexpr-if20.C 另附入口调用 ao()，在两层泛型 Lambda 中检查模板实参转换。constexpr-if27.C 增加函数组合顺序和空包检查。

另选 cpp0x/enum1 至 15、cpp1z/attributes-enum-1 和两份 direct-enum-init 原例，报告见 scoped-enums.json 和 enum-init.json。enum3.C 和 enum10.C 用原入口检查比较和 bool 底层类型。enum12、13 使用默认 C++17 ABI 执行枚举变参调用，不验证旧版 ABI 警告。enum6、9、14 配驱动检查重载运算与全局初始化。

另选 11 份 forw_enum 原例，见 enum-forward.json。第 1、2、3、5、11 例补入口，读写全局、命名空间和类内枚举。第 14 例保留原入口，四方必须返回枚举值 12。

另有 39 份 GCC 常量数组及指针用例，见 constexpr-arrays.json。constexpr-array27.C 逐元素检查自引用，并在链接前核对两代编译器各自的 1,765 条 ELF 重定位。constexpr-array-ptr3.C 附驱动验证数组引用和函数指针回调，constexpr-array14.C 验证类模板静态数组及继承查找。另为 constexpr-array-ptr、constexpr-array-ptr4 和 constexpr-array3 补入口验证数组长度推导、谓词调用和类数组构造。

函数取址对照见 template-addresses.json 和 overload-addresses.json。overload3.C、overload5.C、overload8.C 和 pmf2.C 另附驱动或补足定义，overload10.C 要求四方拒绝歧义，ref-qual-mangle1.C 用原入口运行。constexpr-pmf1.C 含无效地址解引用，只做语法检查。

转换函数模板的 12 份 GCC 原例见 conversion-templates.json。conv2.C、conv3.C 和 conv19.C 用原始入口运行，conv14.C 另附构造入口。conv1.C、conv10.C 检查转换函数取址，conv6.C、conv9.C 检查目标类型推导，conv4.C、conv11.C、conv12.C、conv13.C 必须拒绝。

GCC cpp0x 的 24 份 decltype 用例见 `decltype.json`。14 份必须通过语法和执行验证，其中一份使用原入口，其余由驱动调用原声明或实例化相关模板。10 份反例要求四方拒绝。测试内容包括成员指针、位域、基类构造、未完成类型和成员查找。

GCC cpp1z 的 15 份继承构造用例见 `constructor-paths.json`。其中 4 份要求四方拒绝，9 份运行原入口或另附驱动，inh-ctor31.C 只做语法检查。inh-ctor30.C 的重载歧义由 G++ 和两版 TinyCPP 拒绝，Clang++ 的结果单列。inh-ctor37.C 验证派生类声明其他构造函数后仍能使用基类的无参构造函数。

GCC cpp0x 的 13 份继承构造用例见 `inherited-constructors.json`。其中 5 份要求四方拒绝，8 份保留原始入口或另附驱动运行。覆盖默认实参、模板、访问权限、不可复制参数和构造异常。

另有 3 份 GCC 常量委托构造原例，见 delegating.json。三份均附加运行入口。第二份检查从静态数组引用和类模板参数包构造的两个对象，确认指针指向同一数组且首尾数值正确。constant-addresses.json 收录 8 份空指针、常量对象及地址比较原例。constexpr-nullptr-1.C 附入口运行原例的三个测试函数。全部 GCC 专项调查共 767 份，gcc-summary.json 逐文件列出分类及总数，互有分歧的参考结果单列。

GCC 的 14 份成员指针用例单列在 `member-pointers.json`，覆盖方法别名、常量表达式、模板参数、列表初始化和错误转换。initlist-pmf1.C 运行原入口，constexpr-ptrmem2.C、4.C、5.C、6.C 使用补充入口。constexpr-ptrmem3.C 验证私有嵌套类型和省略内层花括号的静态数组声明。initlist-pmf2.C 缺少方法定义，仅检查语法，另用 [allocation.cpp](tests/cxx17/allocation.cpp) 验证动态数组首项调用、尾项判空和释放。

GCC cpp0x/nullptr01.C 至 nullptr46.C 全部纳入 `nullptr.json`，不跳过涉及 GNU 扩展、异常或成员函数指针的源码。第 13、20、21、28、32、35、42、45 例运行原入口。第 14、16、18、39 例由独立驱动补齐定义和入口，验证空指针重载、模板推导及嵌套类模板。

[位域布局对照](tests/external/bitfields.py) 遍历 64 位单元内的全部起始位、可用宽度和两种符号，共 4,160 种布局。G++、Clang++ 和两代 TinyCPP 分别核对自增前后的内存字节、表达式旧值和字段新值。每个编译器检查 16,640 项，清单保存在 `bitfields.json`。

[类型特征对照](tests/external/traits.py) 枚举 798 个对象类型组合、42 个数组及不完整类型等组合、160 个函数相关组合、84 个成员指针相关组合、1,152 个成员函数指针分解组合、48 个指针限定转换组合、156 个类和联合体相关组合、32 个析构特征专项组合，216 个固定底层类型的枚举组合和 72 个按值域推导底层类型的枚举组合。函数组合还检查偏特化选择、结果类型和参数包。每个编译器分别核对 34,988 条静态断言，预期值和类型清单写入 `traits.json`。

[浮点按位对照](tests/external/floating.py) 使用固定种子。对每种浮点宽度，G++、Clang++、普通 TinyCPP 和独立 TinyCPP 各核对 1,248 个字面量的原始位模式和 512 项运行时算术结果。舍入边界按相邻浮点数的精确十进制中点构造，汇总写入 `floating.json`。
