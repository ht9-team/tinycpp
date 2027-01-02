# TinyCPP 架构

本设计以单仓库、共享 C/C++ 内核为基础。当前已通过 M4 容器验收，后续设计用“规划”标出。用户可见功能和验收次序见 [features.md](../features.md)。

## 字符串子区间和查找

[string](../libcxx/include/string) 的 span 先检查位置，再以剩余长度截断 count，避免 pos 加 npos 回绕。带长度的查找、比较和拼接都保留零字节，C 字符串重载先取 strlen。rfind 先将起点限制在最后一个完整匹配位置，索引为零时结束。erase 在原缓冲区内向前移动后缀和终止符，resize 扩展时先保留容量，再填充新增字符。拼接在独立缓冲区中一次分配，允许输入来自同一字符串。当前查找采用顺序匹配，最坏时间随文本长度与模式长度的乘积增长。

[stdexcept](../libcxx/include/stdexcept) 提供 logic_error、out_of_range、length_error 的窄字符消息构造、复制和 what。单线程运行时以引用计数共享消息，不支持并发跨线程复制。调用 `tcpp -std=c++17 -I include -I libcxx/include -run tests/libcxx/string-operations.cpp` 验证有效区间、越界异常、消息所有权和拼接。上游头的字符串重载由[后缀数组回归](../tests/external/sa-groups.cpp)覆盖，未验证任意元素类型的向量重载。

## 队列、堆与数值范围

[deque](../libcxx/include/deque) 用长度为二次幂的指针数组保存环形索引。两端插入先保证空位，再独立构造元素，成功后才更新队首与长度。扩容只搬指针，保留已有元素的引用。复制失败清理已经构造的元素。代价是每个元素有一次独立分配，暂不提供连续存储、迭代器和中间插入。[queue](../libcxx/include/queue) 默认使用 deque，priority_queue 默认使用 vector 和 less。优先队列通过 emplace_back 让分配失败向外传播，随后沿父节点上浮。弹出时交换首尾，再对剩余范围下沉。make_heap、pop_heap、sort_heap 与 sort 共用下沉算法。只支持现有随机访问迭代器和比较器子集。

[limits](../libcxx/include/limits) 针对目标 LP64 模型实现常用整数、float、double 及 cv 限定类型。浮点 min 是最小正正规值，lowest 是最小有限值。未提供 long double 和完整浮点环境。用 `tcpp -std=c++17 -I include -I libcxx/include -run tests/libcxx/queues.cpp` 检查队列生命周期和堆顺序。最大流程序实际使用上游 simple_queue，标准队列由独立用例验收。

## 花括号实参与返回值

解析 `edges.push_back({from, {to}})` 时，arguments 按实参在参数包展开后的位置查找形参，跳过非静态成员的隐式对象。braced_argument 去掉引用和顶层 cv，重载共享同一类目标时只调用一次 temporary_record。聚合和构造函数路径都能将列表中单个同类或派生类表达式交回引用绑定，避免复制已有左值。其余列表按复制列表初始化处理，选中 explicit 构造函数会报错。临时对象复用调用后的清理链。

标量非空列表保留子表达式的类型和值类别。standard_rank 和 better 按原始类型选择，finish_call 对胜出目标检查窄化并按需转换。标量空列表需要唯一目标类型。返回值复用 scalar_list，拒绝从列表推导 auto。不同类之间的列表转换排序、模板推导中的无类型列表仍有限制。用 `tcpp -std=c++17 -I include -I libcxx/include -run tests/libcxx/braced-overloads.cpp` 检查绑定地址、求值顺序和析构。

精简 cstdlib 提供 int、long 和 long long 的 abs 重载。使用系统 C 头时复用全局 int 版本。自带头为三种宽度提供内联实现，输入的绝对值须能由原类型表示。图算法示例使用的 iostream 包含该头。外部库只在 Actions 的临时目录中作为源码输入，详见[依赖评审](dependencies.md)。

## 回调参数包前的固定形参

依据 C++17 草案的[类型推导](https://timsong-cpp.github.io/cppwp/n4659/temp.deduct.type)和[函数模板偏序](https://timsong-cpp.github.io/cppwp/n4659/temp.deduct.partial)，`R (*)(int, A...)` 先匹配 int，再将剩余形参逐一绑定到 A。callback_parameters 使用 TypeTerm 保存前缀中的具体类型或类型参数位置，保留简单指针、引用和 cv 限定。match_prefix 从候选独有的绑定中检查返回类型、所属类及重复出现的模板参数。signature_pack 只接收剩余形参，仍区分空包和未绑定的包。候选签名和跨文件模板实例标识都包含前缀。

类偏特化选择先找到可能的最优候选，再逐项检查它能否胜过全部其他匹配。相互无法推导的模式产生歧义。用 `tcpp -std=c++17 -I libcxx/include -run tests/cxx17/callback-selection.cpp` 检查短前缀、长前缀、函数指针取址及非类型实参。安装后的 [adapters](../examples/adapters) 工程核对归档定义和客户端未定义符号。当前限定为一个尾部类型包、最多两个用于返回值、所属类或前缀的独立类型参数。复杂的嵌套依赖类型、任意包变换和完整偏序仍待扩展。模板实例使用项目内部符号规则。

## 对齐特征和省略号实参

精简 type_traits 在目标 LP64 下用 unsigned long 作为 alignment_of 的值类型。类模板与变量模板复用 alignof 的完整性检查。integral_constant 提供 constexpr 转换和调用运算符。[对齐样例](../tests/cxx17/align-query.cpp) 从第二个实参推导 T，再代入首个形参的 `decltype(alignof(T))`。

按值传入的具名记录按各自的对齐要求排入栈参数区。x86_64-gen.cpp 将整个传参区向下对齐到最强要求，原栈指针和间接调用目标放在最后一个参数之上。被调方保留原始帧地址，以它为基准读取参数，再复制到自己的对齐栈帧。返回时恢复原栈指针，异常路径从帧指针恢复。局部对象、隐藏返回槽、默认实参、初始化列表后备数组和全局初始化函数均向所属函数传递对齐要求。参见[跨文件调用](../tests/cxx17/alignment-main.cpp)和[异常恢复](../tests/cxx17/exception-main.cpp)。省略号的平凡聚合、异常对象及按值捕获也支持最高 4096 字节对齐。

按 [C++17 函数调用](https://timsong-cpp.github.io/cppwp/n4659/expr.call)，finish_call 对省略号的 nullptr_t 实参生成空 void 指针。调用等含副作用的表达式先执行一次，常量求值也保留这一顺序。整数零和已有类型的指针仍遵循各自的传参规则。[变参用例](../tests/abi/va-arg-main.cpp) 用三种编译器分别生成主调与被调对象，交叉验证寄存器和栈上的取值。

[严格模式对照](../tests/external/strict.py) 对原调查的 unsupported 文件单独复查参考编译器的诊断。另从 GCC 的 alignof7、init-statement2、noexcept-type14 和 nullptr22 中隔离可移植语法并补运行入口。四份对照的改动及退出码写入 gcc-strict.json，原调查的接受和运行计数不变。

## 预处理与源码定位

依据 C++17 草案的[行控制](https://timsong-cpp.github.io/cppwp/n4659/cpp.line)和[预定义宏](https://timsong-cpp.github.io/cppwp/n4659/cpp.predefined)，预处理器按拼接后的逻辑行识别指令，同时用 FilePosition 计算原始行列。反斜杠续行会增加物理行号。宏体使用调用点，代入的实参保留各自位置。展开 `#line` 的参数后，从下一行起应用十进制行号和可选的窄字符串文件名。当前接受 1 至 2147483647，拒绝含 NUL 的文件名。日志将控制字符替换为问号。

IncludeFile.path 供包含搜索、单次包含和依赖输出使用。display 供 `__FILE__` 和诊断使用，返回上层文件时恢复。CLI 通过 PPOptions.timestamp 提供一次时间快照，独立运行时使用 UTC。没有驱动时间时内核固定使用 1970 年元旦零时。内存输入采用 `<buffer>`，C 接口沿用 TCPPResult 的行和列。目标为独立环境，默认分配对齐为 16 字节。

编译时 Unit 在自己的存储区保留文件名和分块的 SourceMap。每条记录保存输出偏移、行号和字节列号。源行和列偏移连续时复用前一条，解析原始翻译单元失败时才反查。此表随本次编译释放。单独的 `-E` 输出不附带行标记。当前报告一个出错位置，尚无完整宏展开栈或内部合成代码的位置映射。

运行 `tcpp -std=c++17 -run tests/pp/locations/main.cpp` 检查嵌套头文件、字符串化与行控制。[回归脚本](../tests/pp/locations.sh) 核对错误列、CRLF 和真实依赖。安装测试中的强制包含文件使用虚拟名称，修改真实头后由 Ninja 和 Unix Makefiles 验证增量重建。

[首轮对照](https://github.com/ht9-team/tinycpp/actions/runs/52987258225/job/164060718285) 中，G++ 的默认对齐宏为 int 字面量，Clang++ 对跨行的 \`#line 800\` 从 801 开始计数。回归脚本将这两项单独对照，要求 TinyCPP 使用目标 size_t 类型并从 800 开始。共同样例继续验证普通行控制和表达式续行。

## 函数模板的尾置返回类型

解析 `template<class T> auto field(T &x) -> decltype((x.value));` 时，skip_trailing_result 保存箭头后的起止位置，把参数名按位置编码，保留成员名。声明和定义可以分别使用 x 与 item。圆括号内的 `T{}` 属于类型查询，顶层分号、删除说明或函数体才结束扫描。模板实例的内部符号包含返回类型模式，升级后应重编相关静态库及客户端。

推导实参后先替换形参类型，再在原型作用域内建立形参和有 cv 限定的 this。valid_result 重读保存的类型，失败可移除候选。取函数地址也要核对具体返回类型和引用类别。只有选中的实例才需要函数体。[声明与定义](../tests/cxx17/trailing-results.cpp) 覆盖定义前调用、引用、删除函数和类外定义，[重载](../tests/cxx17/trailing-overloads.cpp) 检查字段缺失和未选中函数的重定位。用 `tcpp -std=c++17 -run tests/cxx17/trailing-overloads.cpp` 运行。安装工程的 reading_value 在库中显式实例化，在客户端仅使用声明。尚未实现任意表达式等价、全部参数包展开、复杂函数指针返回声明符或完整两阶段查找。

## 全局类对象的纯右值初值

init_value 对同类型的平凡类纯右值先在临时存储中求值。成功后由 write_record 复用 constexpr 对象的字段写入、表和重定位逻辑，全局符号不保留临时常量对象。需要运行时求值的表达式仍生成初始化函数。对于带默认成员初值的同类型纯右值，copy_part 将构造目的地重定向到全局存储，使对象内部的自指针保持有效。当前路径限定为可由现有常量求值器表示的非联合类对象，未扩大 inline 变量和非平凡析构的支持范围。

用 `tcpp -std=c++17 -run tests/cxx17/global-prvalues.cpp` 检查空类、聚合、指针与成员函数指针。CI 用 readelf 检查两处数据重定位和启动段，另以 [global-effects.cpp](../tests/cxx17/global-effects.cpp) 检查默认成员初值与显式调用的实际次数。GCC 的 decltype2.C 和 decltype21.C 另取首个预期错误前的原文，四方必须接受该前缀，加回第一个错误声明后必须拒绝。原始文件仍单独参与语法统计。

## decltype 类名、成员指针与转换

C++17 的 [class.derived](https://timsong-cpp.github.io/cppwp/n4659/class.derived) 和 [class.base.init](https://timsong-cpp.github.io/cppwp/n4659/class.base.init) 允许用 decltype 指定基类和构造初始化目标。扫描类模板头时，scan_query 跳过完整圆括号，避免将 `decltype(T{40})` 的花括号当成类体。base_pattern 仍逐词查找参数包，区分类型查询和随后的实参。重放时 base_type 通过 query_operand 取得类型，恢复栈帧和清理链。类名上下文忽略别名或 decltype 带来的顶层 cv，拒绝直接写出的 cv 和引用基类。沿用原有布局、虚基类初始化、重复检查和委托构造规则。

[类型转换](https://timsong-cpp.github.io/cppwp/n4659/expr.type.conv) 与限定名使用同一段前瞻。type_expression 根据查询右括号后的记号区分声明、转换和作用域限定。member_star 识别 `decltype(obj)::*` 后由 method_owner 解析所属类。对数据字段和方法取址时保留实际声明类及权限。单实参引用转换与 static_cast 共享 reference_cast，类临时对象继续由 temporary_record 构造。暂未覆盖任意嵌套的依赖成员指针声明符、全部引用列表初始化和完整表达式 SFINAE。

运行 [基类](../tests/cxx17/decltype-base.cpp)、[转换](../tests/cxx17/decltype-values.cpp) 和[限定名](../tests/cxx17/decltype-lookup.cpp) 三组用例。以 `tcpp -std=c++17 -run tests/cxx17/decltype-base.cpp` 检查输入及基类构造次数。readelf 检查工厂无重定位。[安装测试](../tests/cxx17/toolchain.sh) 用 Ninja 和 Unix Makefiles 比对 Measured::read 的导入与定义，运行安装后的客户端。外部报告 decltype.json 记录固定 GCC 14.2 的 24 份输入，14 份正例分别执行并记录退出码，10 份反例要求共同拒绝。

[首轮运行](https://github.com/ht9-team/tinycpp/actions/runs/52975656348) 中，TinyCPP 和 Clang++ 均通过原例，G++ 在 `decltype(origin(input())){n}, extra(...)` 的逗号处报错。[对照脚本](../tests/cxx17/bindings.sh) 先编译原文件，仅在 G++ 返回 1 且所有错误都匹配该位置的两条诊断时，单独将基类初值换为 `(n)` 再编译运行。这里的 Root 只有一个接收 int 的构造函数。日志将对照单列为 decltype-base-control，不计作 G++ 原例成功。

## 共享虚基类的继承构造

[C++17 草案](https://timsong-cpp.github.io/cppwp/n4659/class.inhctor.init) 要求按实际基类子对象区分重复继承与共享继承。[菱形继承](../tests/cxx17/inherited-diamond.cpp) 的每条 ConstructorPath 保留直接基类边和原始声明。shared_constructor 沿路径找到最靠近原构造函数的虚继承边。仅当两条路径在该处指向同一构造声明或同一模板时合并为一个候选。不同非虚子对象的同签名候选仍会产生歧义。wrap_specialization 按模板路径及原始实例缓存派生入口。

constructor_for_field 将选中路径映射到完整对象的基类布局。共享虚基类按布局各初始化一次，所有参与的非虚分支仍按声明顺序执行。若中途抛出异常，只逆序销毁已经完成的子对象。[CWG 2504](https://cplusplus.github.io/CWG/issues/2504.html) 明确要求在该分支不负责初始化目标虚基类时，连同构造实参一起省略调用。base_constructor 为这种分支生成只接收 this 和构造上下文的内部入口。[省略测试](../tests/cxx17/inherited-omission.cpp) 使用无定义函数和构造声明，检查目标文件无相应重定位，并运行带计数器的对照。

[首次验收](https://github.com/ht9-team/tinycpp/actions/runs/52967247363) 发现，若把构造函数的 *this 标记为基类投影，访问检查会多走一层，误拒绝成员初值中读取的虚基类字段。fill_defaults 单独接收 base_only 标志，仅跳过当前对象的虚基类初始化。成员对象仍按完整对象处理。

### 虚基类构造模板的偏序差异

[模板路径样例](../tests/cxx17/inherited-shared.cpp) 同时提供 Root(T*) 和 Root(T)。Clang++ 接受原例，首次验收中的 G++ 报告中间分支 Left(int*) 和 Right(int*) 有歧义。TinyCPP 和 Clang++ 必须运行原例。仅当 G++ 退出码为 1 且所有错误均为上述歧义时，才将第二个模板替换为 Root(long) 并执行对照程序。对照保留所有调用和断言，结果不计入原例通过数。

[复制测试](../tests/cxx17/inherited-copy.cpp) 验证继承的引用参数满足单实参排除规则时不参与重载。显式给出第二个参数时仍能调用基类构造。[安装客户端](../examples/measure/client/reader.cpp) 同时构造 SampleWindow 和 SharedWindow，核对两个分支读取同一 Origin 地址。Ninja 与 Unix Makefiles 各对照两个 C2 符号的定义和导入。当前仍使用 TinyCPP 专用的虚基类布局和构造上下文。

## 从直接基类继承构造函数

[普通构造](../tests/cxx17/inherited-ctors.cpp) 的 `using Source::Source;` 先由 inherit_constructors 记录直接基类。类布局完成时 collect_constructors 合并候选，保留不同基类的同名重载，排除被本地签名覆盖的声明。没有用户声明的构造函数时还保留派生类的隐式默认构造。调用时按原始构造函数检查访问权限和 explicit，派生类 using 所处的访问区不改变构造权限。派生类自己的复制和移动继续按子对象处理。

[第二轮 GCC 对照](https://github.com/ht9-team/tinycpp/actions/runs/52968190267) 发现 inh-ctor37.C 中 Bar(void*) 抑制隐式默认构造后，基类 Foo() 仍可通过 using 调用。collect_constructors 仅在隐式默认构造或相同本地签名隐藏无参候选时跳过它。better 按 [over.match.best](https://timsong-cpp.github.io/cppwp/n4659/over.match.best) 只比较实际传入的参数所对应的形参类型。如果这些类型相同且转换序列打平，优先选择派生类自己的普通构造函数。没有实参时也适用。inh-ctor30.C 的 short 和 double 参数类型不同，不能用此规则打破平局。G++ 和两代 TinyCPP 必须拒绝该调用，Clang++ 的接受结果记为参考分歧。

[构造模板](../tests/cxx17/inherited-templates.cpp) 沿 ConstructorPath 回到原始模板推导，只实例化胜者。constructor_view 为派生的 this 建立独立形参和栈槽。选中后 define_constructor 才生成当前翻译单元内部的函数，inherited_initializer 将已经完成转换的参数按 ABI 传给基类子对象入口，保留引用与隐式地址参数。fill_defaults 负责其余基类、虚表和成员初始化，constructor_unwind 在异常时清理已完成的子对象。[生命周期示例](../tests/cxx17/inherited-lifetime.cpp) 通过事件顺序核对这些行为。

[静态库示例](../examples/measure/include/measure.h) 在客户端构造 SampleWindow，Origin 的构造定义由归档提供。[安装验证](../tests/cxx17/toolchain.sh) 比对基类 C2 符号的导入和定义。暂不保证与其他编译器的继承构造包装入口互通。完整隐式 noexcept 推导、所有委托构造组合和 C 风格可变实参转发尚未覆盖。

## 引入基类的成员函数模板

[多层引入](../tests/cxx17/using-templates.cpp) 通过 MemberUsing 的 methods 引用原 Generic 声明。hidden_template 沿 source 逐层检查同签名隐藏。member_candidates 为每个可见模板单独读取显式实参，结构化绑定则由 tuple_get 提供索引。member_group 只解析一次调用实参，bind_candidate 推导签名，排除替换失败的候选。prefer_import 比较转换序列，平局时优先普通函数，再用 covers 比较模板形参模式。只有胜者进入函数体实例化。访问权限按引入路径检查，非静态调用还要定位基类子对象。

[取址](../tests/cxx17/mixed-templates.cpp) 按目标指针签名选择声明，显式模板实参排除普通重载。`&View::slot<int>(n)` 先调用再取地址。[运算符](../tests/cxx17/using-template-ops.cpp) 覆盖下标、加法、调用和泛型闭包混合重载。未实现完整偏序、全部继承构造规则或泛型闭包的成员指针。

[归档客户端](../examples/measure/client/reader.cpp) 通过 Monitor 取静态 normalize 的地址，并在实例上调用指针版本。两者的符号仍属于 Threshold。[安装验证](../tests/cxx17/toolchain.sh) 对照两个弱定义与两个未定义引用，再以 Ninja 和 Unix Makefiles 分别构建和运行安装后的客户端。

### 取址时的访问权限差异

[C++17 草案的 using 规则](https://timsong-cpp.github.io/cppwp/n4659/namespace.udecl) 区分普通成员与构造函数。普通成员先在引入位置检查权限，此后通过派生类名称使用时按引入处权限检查。[首次对照](https://github.com/ht9-team/tinycpp/actions/runs/52959173831) 中，G++ 对公开引入的 protected 成员模板取址报告原类权限错误，对私有引入的 public 成员模板取址却接受。测试保留原程序，要求 TinyCPP 和 Clang++ 执行正例并拒绝反例。仅当 G++ 的编译错误全部为上述 protected 诊断时，另将两个样例的基类成员改为 public 运行对照。超时、其他错误和运行失败仍然阻止验收。

## 泛型 Lambda 的候选与实例

[泛型访问者](../tests/cxx17/visitor-generic.cpp) 使用类模板推导指引构造对象。每个 Lambda 形参借用函数模板的 Pattern，每个 auto 有独立的位置，引用、指针、cv 限定和尾包分别记录。MemberUsing 对泛型闭包保存声明。member_group 用实际的对象和实参生成临时签名，先做转换排序，平局时优先普通重载，两个泛型候选再通过 covers 比较参数模式。替换失败的尾置返回类型移出候选集，未选中函数的实现不参与调用。选中后才解析函数体和分配 ABI 形参位置。无捕获闭包仍在排序时检查 const 和 mutable。

[函数指针转换](../tests/cxx17/lambda-targets.cpp) 由 lambda_entry 根据目标签名构造一组只携带类型和值类别的参数，lambda_method 检查参数、异常说明和返回类型。显式返回类型可直接比较，推导返回时需要实例化函数体。相同特化在两个不同 noexcept 目标下的转换可继续比较。CI 通过 readelf 检查未选中的显式返回函数体没有留下对 unlinked_target 和 unlinked_visitor 的重定位。

[归档示例](../examples/measure/threshold.cpp) 在 visit_sample 内组合带捕获的指针候选和按值的泛型后备候选，客户端只引用函数模板显式实例。安装测试核对导入符号与弱定义，然后运行客户端。当前仅覆盖单层指针模式和末尾参数包，不支持显式 Lambda 模板实参、泛型成员指针或完整的模板偏序。

## 通过 using 合并成员重载

[混合调用](../tests/cxx17/using-mixed.cpp) 以 `using Engine::apply;` 引入静态函数和实例方法。MemberUsing 保留原始声明和前一层引入记录。hidden_overload 逐层按显式参数及对象限定排除被覆盖的方法。member_group 对全部可见候选比较一次解析得到的实参。缺少实际对象时，用假设的左值排序，若实例方法获胜则拒绝调用。显式限定的调用关闭虚派发。通过对象调用静态函数时，sequence_receiver 保留对象表达式的一次求值。

[取址](../tests/cxx17/using-address.cpp) 复用同一可见集合。member_address 区分函数指针与成员函数指针，后者必须显式写出 `&类名::成员`。选定后按引入层检查权限，成员函数指针保留原始声明类。`&View::slot()` 先调用函数再取返回对象地址。[安装测试](../tests/cxx17/toolchain.sh) 从归档加载 Adjustment 的两个重载，核对两个弱定义及客户端的导入符号。

[闭包组合](../tests/cxx17/visitor-packs.cpp) 通过 bind_member 为无捕获闭包建立仅供排序的带隐式对象形参的签名，保留 mutable 的限制。胜出后仍调用原有的无接收者入口，函数指针转换不受影响。暂不支持取这一入口的成员函数指针。

[首轮运行](https://github.com/ht9-team/tinycpp/actions/runs/52951289771) 发现，带数据的基类后面再初始化一个空基类时，按完整对象大小复制会改写前者的首字节。initializer 对直接、嵌套花括号以及包展开的初值保留基类标记。init_value 对平凡空基类只求值一次并检查转换，省去重叠存储上的写入。普通对象和具名成员仍保留自己的存储。

## 多个非类型参数和尾包

[声明与实参](../tests/cxx17/value-prefix.cpp) 按位置对应。value_parameters 沿 Generic 的 value_tail 链保存每一项的类型、名字、引用和占位符属性。最后一项可以是包。read_pack 每产生一个实参才前进一个固定位置，所以 `Channels<V...>` 可以用一次展开填入多个不同类型的参数。template_value 负责常量求值、范围检查和指针身份。类型和值共同参与实例名，声明处的形参改名不影响链接。

[偏特化](../tests/cxx17/value-patterns.cpp) 先按主模板取得完整实参，再用 matches_values 核对固定项及剩余包。covers_values 比较候选所接受的参数长度和类型约束，无法选出唯一候选时报告歧义。bind_value_sequence 将固定项绑定为具名常量，只有后缀进入 bind_pack。主模板的实参记录保持完整，外层函数仍能从特化后的类型推导全部值。当前支持按声明顺序逐项出现的模式，不覆盖任意重排、重复参数和表达式的偏序规则。

[首轮对照](https://github.com/ht9-team/tinycpp/actions/runs/52946367288) 中，对 `Format<1L, 2>`，G++ 和 TinyCPP 选择主模板，Clang++ 匹配首项为 int 的偏特化。按 C++17 草案 [temp.class.spec.match 第 2 段](https://timsong-cpp.github.io/cppwp/n4659/temp.class.spec.match#2) 和 [temp.deduct.type 第 18 段](https://timsong-cpp.github.io/cppwp/n4659/temp.deduct.type#18)，TinyCPP 保留推导时的类型检查。运行例最后单独报告这处差异，同时用未定义主模板检查误选。两代 TinyCPP 和 G++ 均须严格匹配。一个固定值加尾包时，从外层包展开得到的实例与逐项书写的实例共用原有键。

[函数和变量](../tests/cxx17/value-functions.cpp) 的固定前缀保存在 FunctionBinding 的 extra 中，最后的包保存在 items 中。扩展形式要求显式提供固定值，未实现任意位置的默认值。最多读取 256 个实参。[安装测试](../tests/cxx17/toolchain.sh) 比较归档提供的两份 weighted 弱定义与客户端的两个未定义符号，再执行客户端，核对同值 int 和 long 选择不同实例。

## 回调字段和闭包重载

[回调初始化](../tests/cxx17/callback-fields.cpp) 先用 `member(receiver(), name, false)` 取得字段，再把目标签名传给 arguments。这样圆括号由初始化器消费。引用成员仍经 member_reference 绑定。其他标量经 scalar 做直接初始化，已有 lambda_pointer 负责按签名实例化泛型闭包并保留工厂调用的副作用。对[普通无捕获闭包](../tests/cxx17/callback-overloads.cpp)，conversion_rank 只比较现有签名，选中后才生成实参转换。泛型候选见[推导流程](#泛型-lambda-的候选与实例)。

[闭包组合](../tests/cxx17/visitor-packs.cpp) 在函数模板推导完类型包后才计算尾部类型默认值。默认值按声明处名字重新绑定参数包，替换失败会淘汰候选。read_pack 识别形如 `typename A<T>::type...` 的展开。固定首项加尾包的模板在展开完成后划分实参。单项偏特化保留引用属性，优先于通用的非空包模式，指针等更具体的模式仍先匹配。using_item 逐层检查别名访问权限，lookup 让非泛型闭包的调用入口可被导入。聚合初始化与数组初始化共用展开扫描。记录类型按声明顺序分配展开的表达式，保留单个同类对象的复制和末尾字段默认值。已知唯一的按值标量参数可用空列表或单元素列表初始化。多候选的列表重载决议、多个连续尾部默认类型与通用的偏特化排序待完善。

[measure](../examples/measure) 把 Calibration 构造函数放在静态库中，调用方只见声明，通过函数指针执行库中定义的 Lambda。安装后核对库成员弱定义和客户端未定义符号，分别用 Ninja 及 Unix Makefiles 运行测试。

## 类模板的类外定义

[生命周期用例](../tests/cxx17/outside-lifetime.cpp) 演示先调用再定义、转发到另一构造函数、常量初始化和类外默认化。class_member_name 先读取主模板限定名和后面的名字，不展开未知的模板实参。class_member_definition 核对外层形参顺序，保存定义位置。构造和析构没有书写返回类型。构造使用实例名，析构核对波浪号后的类名。构造初值列表、异常说明和函数体分别跳过，避免把花括号初值误当成函数体。

attach_member 在遇到类外定义时补齐已存在的主模板实例，在创建新实例时也重放已有定义。它用定义处的形参名字重新绑定实参。成员的依赖返回类型由 declarator 与类内声明比较，避免把 `Cell<U>&` 当成外层模板头的一部分。运算符名称在声明检查和实际实例化时共用 operator_name。见 [下标与算术运算符](../tests/cxx17/outside-operators.cpp)。

[返回值用例](../tests/cxx17/outside-return.cpp) 同时覆盖尾置类型、auto、引用和 decltype(auto)。request_member 遇到尚未推导返回类型的调用时，即使在 decltype 中也会重放函数体。[首次对照](https://github.com/ht9-team/tinycpp/actions/runs/52937978696) 发现，即使参数个数不同，G++ 和 Clang++ 在对重载集取地址时仍会检查每个候选的占位返回类型。address_result 在匹配目标指针类型前推导候选的返回类型。DefaultExpression 保存已经检查过的函数树与栈帧，仅在实际引用或显式定义时生成代码。这样不会为未选中的函数发出对外部助手函数的重定位。当前仍不支持类外 auto* 形式、任意嵌套类限定和偏特化的类外定义。

[Parcel 提供方](../tests/cxx17/extern-class-lib.cpp) 为仅有声明的头文件提供独立构造、析构、下标与尾置返回成员。[安装后的 Interval](../examples/measure/threshold.cpp) 用整类显式定义提供构造、析构和调用运算符。CI 对照归档对象中的弱定义与调用方的三个未定义符号，并在作用域结束后检查析构写回。

## 模板模板参数和跨文件实例

[首轮对照](https://github.com/ht9-team/tinycpp/actions/runs/52925212664) 中，GCC constexpr-array17.C 在第三个类型形参处停止，measure 的 Raw 实例则在舍弃的分支中查找 factor。现在函数模板使用已有的 type_position 标记第三个及后续固定类型的位置。FunctionBinding 保存每个候选各自的类型、引用和右值信息。默认实参只读此前的绑定，重声明和实例键按位置匹配。函数体沿用 bind_types 绑定声明中的名字。类型形参表与类模板共用 256 项上限，尚未覆盖任意混合的非类型形参和参数包。

dependent_receiver 通过实参对应的形参模式识别依赖模板实例。在 `if constexpr` 舍弃的分支里，访问依赖成员无需在当前实例中查找。选中分支仍须成功查找。见 [function-types.cpp](../tests/cxx17/function-types.cpp) 和 [静态库提供方](../examples/measure/threshold.cpp)。

`template<class T, template<class> class C>` 中的 C 绑定到模板声明。model_argument 查找主模板或别名模板，在传入成员模板时检查继承路径和访问权限。ModelBinding 保存形参名和目标声明，实例化时接到声明处的绑定链。延迟函数体、成员模板与 Lambda 共用这条链。只有使用 C<T> 时才替换 T，因此传递一个未被使用的别名模板不会提前触发它的依赖类型检查。

函数参数中的 C<T> 保存为独立模式。推导从实参的 ClassArguments 读取主模板和内部类型，后续位置必须匹配两者，显式实参与推导结果也须一致。model_key 将模板所属类、名字长度和名字加入实例键。类内同名别名和文件级模板因此有不同的身份。普通整数模板参数原有编码保持不变。运行 `tcpp -std=c++17 -run tests/cxx17/template-deduction.cpp` 可检查两种顺序。安装后静态库示例要求两个 adjusted 弱定义与调用方的两个导入逐项相同。

目前固定模板实参只覆盖一个一元类型模板以及既有的整数模板函数参数。暂不涵盖多个独立模板实参、任意形参表匹配、对别名模板做逆向推导或全部依赖限定名。模板参数包仍走原有展开流程。

## 普通成员的显式实例化

[第二轮对照](https://github.com/ht9-team/tinycpp/actions/runs/52926518196) 发现 rtti/typeid3.C 的显式成员实例化仅匹配签名，漏掉了函数体中的非法操作数。explicit_instantiation 现在区分已保存的定义与已生成的代码。显式定义立即通过 instantiate_member 重放已选成员的定义上下文，其余未用成员保留延迟解析。普通成员的 extern template 声明在使用内联函数时允许检查函数体及常量求值，省去该函数的机器码。若同一翻译单元随后提供显式定义，则复用保存的声明上下文。parse_unit 结束时，仍需由外部提供的成员在 ELF 中保留为未定义符号。

[双文件示例](../tests/cxx17/explicit-main.cpp) 由 check.sh 对照 12 个函数模板实例和 3 个普通成员的导入与弱定义，检验非空代码和两种链接顺序。

## 整类实例化与静态数据

[Ledger 示例](../tests/cxx17/extern-class.h) 先声明 extern template，再定义静态数据和普通成员。explicit_instantiation 按准确的所属类型选择成员，跳过成员模板实例、删除函数和特化。显式声明可重复，先前的完整特化不受影响。整类定义只处理此处已有定义的成员。普通函数保存函数体时就标记为已定义，类外静态数据则在重放初始化式时才分配存储。explicit_member 统一检查这两种情况。显式指定单个静态对象时要求类型匹配，显式定义还要求能找到初始化或存储定义。[远端语法对照](https://github.com/ht9-team/tinycpp/actions/runs/52933979068) 中，A<int>::n 为 int 而 extern template 把它写成 long 时，Clang++ 接受了声明。此例单列参考分歧，TinyCPP 和 G++ 仍须拒绝。

没有返回类型的构造、析构和转换声明从限定名前的类模板实例确定所属类型。转换目标和普通运算符分别复用 conversion_target 和 operator_name，签名比较忽略隐含的 this。已提前生成的成员在 parse_unit 末尾清除外部实例的定义、偏移和大小。ELF 的基对象入口只在有定义时计算前缀偏移。此路径控制符号归属，尚不清除所有提前生成的无用字节。当前用例覆盖普通静态值以及类内、类外定义的特殊成员，尚未覆盖动态初始化的静态对象、静态引用或复杂嵌套限定名。

[双文件测试](../tests/cxx17/extern-class-main.cpp) 检查共享地址、成员模板本地生成、不同类型实例的隔离、常量求值和析构次数。[安装测试](../tests/cxx17/toolchain.sh) 对照 RunningSum 的静态库弱定义与客户端未定义引用。

## 类模板的成员函数模板与友元

类外定义形如 `template<class A> template<class B> bool Range<A>::allows(B n) const`。nested_definition 保存内层模板头，class_member_definition 核对主模板参数顺序、成员名和定义边界。attach_member 处理已经出现及以后生成的主模板实例，按位置绑定类型、整数和参数包。各个定义使用独立的包元素别名。member_qualifier 只跳过已核对的类限定，其余声明和实际调用都复用现有成员模板匹配和替换流程。声明和定义间发生的调用在合并后重新处理。尚未实例化时只做部分检查，不支持任意偏特化的类外定义。

类模板友元记录授权类和带命名空间的模板声明。只由友元引入的名字不加入普通查找。permitted 以当前所属类的特化键查找主模板，匹配后才能访问授权类的非公开成员。派生类不继承友元资格。运行 `tcpp -std=c++17 -run tests/cxx17/template-friends.cpp` 检查主模板、偏特化、显式特化和闭包访问。该机制尚未扩展到所有友元函数模板。

[measure](../examples/measure) 的公共头以 extern template 抑制客户端实例化，静态库单独提供定义。CI 用 Ninja 和 Unix Makefiles 安装库、构建独立客户端，并用 readelf 对照弱定义与未定义符号。

## 多态类的常量构造与静态链接

C++17 允许字面类型含有普通虚函数。literal_record 分开检查虚基类、析构和可用的常量构造函数。对没有用户提供构造函数的多态类，constant_default 递归检查基类和字段是否具备默认初值。虚调用仍不能用于常量表达式。构造调用照常检查参数和用户代码。[首轮对照](https://github.com/ht9-team/tinycpp/actions/runs/52917632034) 发现 G++ 在严格 C++17 模式下接受省略 virtual 关键字的 constexpr 覆写声明。测试逐项记录三方结果，要求 TinyCPP 给出虚函数声明诊断，Clang++ 也须拒绝。

install_table 为运行期生成的虚表写入块设置 table_install 标记。常量求值跳过这些内部写入。constant_definition 写完用户字段后，constant_tables 按完整对象的最终布局为每张表写入一条 ELF 数据重定位。目标是 table_group 的符号加上对应的 address_point。基类沿用整个对象的表组，具名类成员和数组元素各用自己的表组。自动对象仍执行正常的构造代码。当前不支持虚基类的常量构造、非平凡析构或编译期虚调用。

运行 `tcpp -std=c++17 -run tests/cxx17/constant-layout.cpp` 检查默认初始化和嵌套数组。CI 通过 readelf 核对该例的六个虚表指针以及 [constant-dispatch.cpp](../tests/cxx17/constant-dispatch.cpp) 中两个对象的四个指针，检查无重复写入且没有 .init_array。跨编译器组合测试通过次基类指针和引用调用虚方法。[dispatch](../examples/dispatch) 从静态库返回只读预设值，调用方借用引用，无需释放。

## 常量求值中的类作用域与对象身份

[类作用域用例](../tests/cxx17/lambda-scope.cpp) 覆盖静态成员的类内初始化和类外定义。Parser::lambda 保存声明所处的类，嵌套闭包沿用外层上下文。查找成员时先检查局部变量和形参，再查找该类的静态成员及类型别名。访问非静态成员仍需要对象。静态库示例 [adapters](../examples/adapters) 将查表逻辑和调用方分开编译。

ConstantEvaluation::materialize 将临时对象交给调用方的存储区。成员函数访问基类子对象时，视图保留完整对象及字节偏移。update 检查存活期、可写性和边界，直接修改完整对象的字段。按值参数单独复制，返回引用不能延长临时对象的生命周期。下转时保留零偏移转换，按实际布局核对目标类型与起点。仅处理唯一、可访问的非虚基类路径。隐式逐成员复制先把源表达式求值一次，再依次初始化各字段。

运行 `tcpp -std=c++17 -run tests/cxx17/constant-table.cpp` 检查通过引用返回的数组元素写入与静态表复制。另见 [constant-receivers.cpp](../tests/cxx17/constant-receivers.cpp) 中的非零偏移、连续调用和副本隔离。[首次对照](https://github.com/ht9-team/tinycpp/actions/runs/52913997506) 中 G++ 接受了通过成员函数返回引用后跨语句读取已销毁临时对象的反例。该例归入生命周期差异组，仍要求 TinyCPP 和 Clang++ 拒绝，并逐项记录 G++ 退出码。

## 类模板成员的实例化时机

实例化类模板时先建立成员声明、布局和重载集合。类结束后将尚未使用的普通构造函数和非虚方法保存在 Symbol::deferred_body 中。保存的声明上下文包含模板实参、名字查找环境、参数包及对应的形参名。调用和取地址走 instantiate_member，重放前先清除保存的入口，递归调用复用当前符号。显式实例化定义要求重放已有定义。类内定义的全特化、虚方法、析构和显式默认化成员仍走原路径。用例见 [member-instantiation.cpp](../tests/cxx17/member-instantiation.cpp)，另用 readelf 检查未使用的函数不会留下重定位。

这个顺序允许在 T 尚未完整时声明 `std::initializer_list<T>`。构造函数的唯一列表候选提供内层花括号的元素类型，list_values 按源顺序初始化局部后备数组。局部类元素允许隐式转换构造和非平凡析构，静态后备数组仍限常量标量和可重定位地址。cstddef 和 initializer_list 通过 __tc_nullptr 共用 std::nullptr_t。

函数模板的形参默认值在调用方省略实参时才替换。每次使用都在原声明作用域解析，检查转换并在调用帧求值。命名空间作用域的 auto 声明和变量模板复用 direct_initializer 区分函数形参和直接初值。实例化时沿用模板声明的分类，避免把参数包当成初始化表达式。保留 lambda 的单次解析，避免为同一个初始化表达式构造多个闭包类型。常量求值对经 const 引用传递的对象指针保留原始数组和偏移，记录中的 nullptr_t 占用目标类型的实际空间。构造函数复制嵌套对象时，求值器将各层字段的字节偏移累加到正在构造的完整对象上，保留每个字段的独立值。联合体的活跃成员仍单独检查。见[指针与空值](../tests/cxx17/constant-links.cpp)。

## 成员指针声明

`template<class C, class R, R(C::*M)() = nullptr>` 先保存声明位置和按类型形参位置编码的签名。实例化时 resolve_value_declarator 在原声明作用域绑定类型，再复用成员指针和函数原型解析。template_value 用它作为取地址的目标类型，显式实参和默认值遵守相同的重载选择和常量检查。实例身份包含实际类型和目标符号，空成员指针没有目标符号。声明和定义使用不同形参名时仍可在[静态库示例](../examples/adapters)中链接。

对于 `Entry<C, R(C::*)(), M>`，先从第二个实参提取所属类和返回类型，按偏特化的声明顺序绑定，再核对完整签名。比较依据是转换后的成员指针类型，保留 const、引用限定与 noexcept 的区别。默认值示例见 [method-values.cpp](../tests/cxx17/method-values.cpp)。

当前支持简单返回类型、一个尾部值形参和上述三实参偏特化。函数模板在该值之前最多支持两个固定类型形参。无参数的成员函数可直接推导所属类和返回类型，变长原型仍走参数包。任意混合形参序列、通用偏特化排序和需要非零接收者调整的成员指针模板实参尚未覆盖。

## 同一函数模板的两个参数包

template_head 把第一个包的声明和转换规则保存到 Generic::leading，第二个包由原有类型包路径推导。显式实参归入前包，deduce_call 用类模板原始实参核对已给出的前缀，补全其余元素。重复出现同一个包时，从第一次推导开始固定长度，空序列也参与核对。函数实例符号包含模板头、前包长度、两个序列的元素类型、引用类别和非类型值。这样把相同元素分在不同包中的调用也能持有独立静态变量。

prepare_function 先绑定前包，在翻译单元中保存 PackScope，再绑定尾包。read_pack、arguments、fold 和数组长度计算共用来源识别与长度检查，sizeof... 不推进展开游标。重放形参时，声明中的类型包优先消耗省略号，普通形参后的省略号沿用 C 可变参数 ABI。实际用例见 [加权累加器](../examples/weights)、[索引和转发](../tests/cxx17/mixed-packs.cpp) 与 [省略号](../tests/cxx17/ellipsis.cpp)。

当前覆盖两个相邻的模板参数包，尾包为类型包。前包可显式提供或通过单包类模板推导。尚未覆盖任意多包声明、非尾部函数形参包的通用推导和任意别名变换。类、别名和变量主模板仍要求包位于末尾。

## 闭包中的成对展开与折叠形参

fold 和 arguments 扫描表达式时按来源区分当前参数包、外层类模板的包和闭包捕获的包。pack_query 跳过整个 sizeof... 查询，只有实际展开的包才参与长度比较。每轮重放为各来源提供当前元素，嵌套 Lambda 把捕获来源和元素保存在翻译单元内，延迟生成函数体时仍能找到正确的字段。空包遵循折叠运算符的单位元规则。当前一次展开只支持一个来自闭包外层的包，尚不支持任意层次的嵌套展开。

直接推导优先。对于 [形参中的整数表达式](../tests/cxx17/fold-parameters.cpp)，parameter_type_pattern 保存依赖类型，resolve_parameters 在绑定整数包后再计算。首个实参为花括号列表、显式给出模板参数且候选唯一时，template_call 用临时候选求出签名，交给 arguments 构造目标对象，再按正常调用规则检查参数。此路径不支持通用列表重载决议。跨文件示例见 [adapters](../examples/adapters)，运行命令见 [语言特性示例](../README.md#语言特性示例)。

## 函数模板的非推导上下文

`save_type_pattern` 为依赖的限定类型、decltype 和直接定义为这两种形式的别名保存词法位置。实例键和重声明比较使用按形参位置归一化的类型拼写，包含指针、引用和限定信息。deduce_call 先完成其他形参推导和默认模板实参替换，再由 resolve_parameters 用声明时的作用域解析这些形参。即使调用省略了实参，也会检查其类型。失败的候选退出竞争，其他候选继续。每个候选在自己的 FunctionBinding 中记录具体类型，candidate_signature 用它们比较转换和匹配函数地址。函数体只在选中后实例化。

非类型模板实参从条件表达式开始解析。expr 在同层二元和条件操作数内遇到 > 或 >> 时结束，括号、下标和函数调用内采用普通规则。指针实参可使用由空指针常量直接转换的空指针。精简 utility 用 remove_reference_t 提供 move 和 forward，两种 forward 重载依据实参的值类别选择，并禁止将临时对象转成左值引用。utility 和 type_traits 共用仓库的 __tc_reference 头。它只依赖模板偏特化，允许宿主 G++ 在关闭系统 C++ 头文件的条件下检查容器和转发代码。

[静态库示例](../examples/adapters) 验证模板形参改名、显式实例化、函数地址和跨文件链接。当前尚未覆盖依赖成员指针、复杂数组声明符、任意别名链、依赖前置函数形参名的 decltype 和完整的替换失败规则。

## 嵌套类模板的偏特化与成对展开

`wrapper_specialization` 将内层主模板、顶层限定和实参顺序保存到翻译单元。实参可以是固定类型、两个按位置识别的类型参数或一个尾包。实例化时，`match_wrapper` 从 ClassArguments 读取原实参，检查引用类别、重复参数及固定整数索引。匹配结果只在选中候选后绑定。完整特化优先。候选之间用 `wraps_all` 做双向符号推导，最终候选必须比所有其他匹配者都具体。定义可以补全先前声明的偏特化。绑定时复制尾包，避免合成的形参名覆盖原类模板实例。

`read_pack` 在类型列表中识别整个模板标识后跟省略号的形式。若用到两层作用域的包，则先核对长度，再同步推进两个游标。空包不产生元素。形如 `template<int I, class... T>` 的实例把索引和值类型、后续每个类型及引用类别分别写入内部符号。[静态库示例](../examples/weights) 用跨翻译单元的累加结果检查实例身份。源码级用法见 [命令示例](../README.md#语言特性示例)。自定义 tuple 走 tuple_size、tuple_element 和 get 协议，精简库自身的 tuple 才直接读取内部字段。

函数形参以固定数量匹配可变类模板时，deduce_call 检查实际参数个数，保留每一项的引用类别。candidate_signature 以原顺序重建候选类型，固定数量的匹配比接收任意数量的匹配更具体。

当前支持单类型、纯类型包或固定索引加类型的外层模式。尚未覆盖任意递归嵌套、多个独立尾包、所有偏特化形式之间的偏序及完整的模板实参推导。各扩展共用原有解析、符号和内存管理接口，不增加运行时依赖。

## 结构化绑定的限定符与未完成类型

decompose 分开处理隐藏对象与各个名字。引用绑定保留来源的 const 与 volatile。按值分解类对象时，新对象使用声明指定的限定。按值分解数组时，在原数组类型上叠加声明指定的限定，逐层传播到元素。字段保留声明本身的限定，mutable 只屏蔽包含对象的 const，引用成员不继承包含对象的限定。带 volatile 的读取不复用常量值。精简 tuple 没有 volatile get，解析时拒绝此组合。

query_operand 为每层 decltype 单独记录未完成的按值调用结果。finish_call 仍检查重载、参数和访问权限，仅对该结果跳过返回槽分配。外层表达式必须直接保留它，可经括号和内建逗号的右操作数传递。结束时恢复上一层记录、栈帧和清理链。该路径不支持所有条件表达式及临时对象物化规则。

## 弱符号和 GNU 声明扩展

预处理器只在活动分支处理单个名字的 #pragma weak。编译路径把原始拼写复制进翻译单元的持久区，-E 路径保留该指令。ELF 写入器按最终链接名匹配，保持局部符号的绑定。链接器沿用已有弱符号决议，强定义优先，未满足的弱引用取零，单独的弱引用不会从静态库提取成员。暂不支持弱别名赋值和跨平台等价语法。

[可选回调](../examples/hooks) 用同一个静态库构建 basic 和 custom 两个程序。前者缺少可选函数，后者提供强定义。[链接回归](../tests/link/weak.sh) 另检查预处理后再编译、两种目标文件顺序、系统链接器和全局数据覆盖。GNU __null 在 LP64 目标上具有 long 类型和整数零字面量的转换资格。__restrict 和 __restrict__ 可用于普通对象指针和引用形参，不改变重载、名字修饰或优化。

## 前置声明、调用约定与限定名

函数声明和回调签名可以引用未完成的按值类型。parameter_slots 将这类签名标为 pending_abi，保留参数和返回类型。类完成时刷新本类待定成员。函数定义及重载选定后的调用经 require_abi 再分类，仍无法确定布局时给出诊断。这样可以等复制构造和析构信息齐备后，再按 Linux x86-64 SysV 规则确定隐藏指针、寄存器及栈参数。部分不求值表达式仍会过早要求类型完整。

解析前导 :: 时，global_name 从原始词法流读取命名空间路径，跳过局部变量、隐式成员和当前命名空间的同名项。带 class 或 struct 的模板名指向已有特化，不能据此创建缺失的全局类型。GNU noinline 扩展可放在返回类型前或函数名之前，后端本就生成独立函数调用。

sizeof、alignof 和 typeid 的类型操作数中，若类模板实例直接接可选 cv 限定和星号，pending_class 先为实参组合保留类型身份。后续需要对象布局时原地完成。此路径只处理直接的指针类型查询，未推广到任意模板表达式。

[计价示例](../examples/forward) 在同一头文件里先声明回调和库接口，再定义混合浮点与整数的小对象、栈传递的大对象及具有非平凡析构的类。[交叉链接](../tests/cxx17/forward.sh) 用三种编译器分别生成客户与库目标文件，核对九种组合的结果和析构次数。CMake 通过 Ninja 与 Unix Makefiles 构建 libpricing.a 和 invoice，CTest 检查执行结果，readelf 检查静态链接。

## 有序映射、谓词和标准输入

命名空间中的普通函数原型和对象声明共用声明循环。解析完一个函数原型时，逗号交还外层循环处理，后续声明从共同的基础类型重新解析指针和引用。声明列表拒绝函数定义，暂不支持在列表中定义引用变量。检查 constexpr 形参时，引用与指针自身是字面类型，按值传递的类仍须通过字面类型检查。常量求值阶段独立检查能否读取具体对象。

类的字段和普通成员函数使用类内原名。解析器按作用域表恢复成员声明和点、箭头访问中的名字，保留模板实例的内部键。类内非限定名先检查直接成员，显式的命名空间限定名按完整路径查找。这样 map::swap 内部可以调用 std::swap，先包含 algorithm 也不会让 std::find 改变 map::find 的名字。

精简 map 将 AVL 树的旋转和高度维护放入非模板的 __map_link 和 __map_tree。头节点的左链接指向根，根的父链接指回头节点，空树的 begin 和 end 相同。map 只在完整构造 pair<const Key, T> 后连接新节点。删除有两个子节点的元素时移接中序后继，从原父节点向上修复高度。旋转不移动其他元素，迭代器按父子链接双向移动。交换根时同步修复父链接。复制先建立临时树，移动转移整棵树。清空采用后序释放。

[顺序和性能回归](../tests/libcxx/map-order.cpp) 限制顺序插入 2,048 项的比较次数，检查交错删除后地址和迭代器稳定性。另用宿主编译器配合 -nostdinc++ 和 Sanitizer 检查自研头文件。当前接口未实现节点句柄、分配器或异构查找，按迭代器删除仍须按键查找。比较器须形成严格弱序。

libc/linux.cpp 以文件描述符加一表示 FILE 句柄。标准输入对应 1。fgets 每次最多读取容量减一的字节，遇到换行停止并写入终止符。读到部分数据后遇到文件尾仍返回该行，空输入和系统错误返回空指针。read_byte 对 EINTR 重试，不预读下一行，允许与 fread 交错。独立运行时未实现完整的流缓冲和错误标志。

完整运行时的 scanf 和 sscanf 共用 scan_input。ScanInput 在内存中读到零字节时返回 EOF，标准输入则保留完整的 0 至 255。整数转换按进制在无符号数上累积，字段宽度包含符号和进制前缀，最终按长度修饰符取出对应指针。调用方负责提供匹配类型和足够空间，数值须能用目标类型表示。输入失败与匹配失败分开处理，抑制项不取实参。暂不含浮点、字符集合、宽字符和 %n。

[首轮输入回归](https://github.com/ht9-team/tinycpp/actions/runs/53102315740/job/164437820384) 中，空字符串上的 sscanf 未能返回 EOF。条件表达式的两个算术操作数类型不同，先对两侧应用整数提升，再选择公共类型。这样 unsigned char 的 255 与 int 的 -1 可以在同一表达式中区分。相同窄类型的纯右值仍保留原类型，两个相同类型的左值保留左值属性。见 [条件表达式测试](../tests/abi/narrow-main.cpp)。[位域专项](../tests/abi/conditional-field.cpp) 单独核对分支类型和两种操作数顺序。按 C++17 [条件运算符](https://timsong-cpp.github.io/cppwp/n4659/expr.cond) 和 [整数提升](https://timsong-cpp.github.io/cppwp/n4659/conv.prom)，int 能表示 5 位无符号字段的全部取值，TinyCPP 必须得到 int 的 -1。[0.285.0 的运行记录](https://github.com/ht9-team/tinycpp/actions/runs/53103429413/job/164441248158) 中，G++ 得到 unsigned int 的 4294967295，Clang++ 和 TinyCPP 均得到 int 的 -1。脚本单列该参考差异，不接受 TinyCPP 的无符号结果。

从管道读取整数需要预读一个分隔符。运行时在 pending_input 中保存字节加一，下一次读取描述符 0 时先交还该字节。fread 对短读继续填充，ftell 与 fseek 在可定位文件上计入暂存字节，close 清除它。[输入用例](../tests/abi/scan-input.cpp) 以普通文件和管道混合检查格式读取和原始字节读取。

GCC init-statement6.C 中的 Lambda 会读取未经初始化的指针，因此仅检查原文件语法。tests/libcxx/selection.cpp 设置有效的指针，用管道输入验证 if 初始化语句、map 和短路谓词的组合。tests/abi/line-input.cpp 覆盖分段读取、空行、高位字节、零字节及无换行结尾。

## 基类运算符与转换函数

using_item 对普通运算符复用 operator_name，对转换函数复用 conversion_target。转换目标的类型及引用类别共同决定名称。base_pattern 扫描展开边界时区分 operator 后的标点、模板实参分隔符和比较符号。同一展开里的基类限定名及目标类型共享参数绑定。

普通运算符的候选保留 MemberUsing。派生类声明只隐藏同一签名，其他基类候选与非成员函数一起排序。转换函数按目标类型和对象限定选出声明，conversion_import 再按原声明类与转换名称查找派生类的导入。finish_call 检查导入权限并将接收对象调整到实际声明的基类。取址同样检查导入处权限，成员指针仍指向原声明类。只有明确的成员函数指针目标才能排除静态函数，auto 取址要求全部可见候选唯一。

class_member_name 在读取返回类型前识别类模板的类外转换定义。class_member_definition 保存目标类型起始位置，attach_member 绑定每个主模板实例的类型形参后重新生成转换名称，复用既有的函数声明匹配和延迟实例化。tests/external/using-conversions.cpp 为 GCC using-variadic3.C 补充定义和执行入口。当前类外定义限于普通类型形参的主模板，未覆盖转换函数模板的导入或任意嵌套展开。

## 数组初始化中的参数包

Parser::array 在分配存储前扫描顶层子句。array_expansions 按每个包的实际长度修正省略的数组界限，空包抵消一个书写子句。扫描只读词法状态，不执行表达式。多维数组的内层花括号由该层的初始化器处理。

Parser::initializer 向 arguments 传入同一个数组元素类型。展开时每个模式按位置重放，裸花括号按元素类型执行复制列表初始化，带类名的表达式保留自己的构造规则。元素按源顺序交给已有的构造、转换和常量求值逻辑。ConstantEvaluation::invoke 允许返回普通记录的左值引用，保留原数组、行偏移和下标，返回时检查边界与生命周期，读取时再核对元素类型。tests/cxx17/array-packs.cpp 核对非空和空展开、推导长度、指针与副作用次序。GCC constexpr-initlist9.C 覆盖函数模板和普通函数里的常量数组返回值。尚未实现数组行作为整个展开单元，也未实现 std::array 的零长度特化。

## 运算符模板

function_template 保存运算符编码和形参模式。operator_pattern 先检查非依赖的参数个数、默认实参和成员限制，实例化时再由 operator_parameters 校验具体类型。ClassArguments 保留主模板的两个类型及引用限定，deduce_call 按 Pair<T,U> 或 Pair<U,T> 的顺序绑定，重复出现时要求类型与引用一致。

operator_call 合并成员、普通查找和实参关联命名空间的候选，去除重复的重载集。临时签名只用于可行性与转换排序。成员和非成员同时候选时，以引用表示隐式对象。转换同级时优先普通函数，再按形参模式比较模板。仅胜者经 materialize_function 实例化。前置声明按实例名保存待处理绑定，定义出现后重放，复用普通调用和构造函数的缓存。赋值和移位沿用原有求值及清理顺序。

tests/cxx17/operator-templates.cpp 对照显式调用、下标、链式返回、替换失败及偏序。GCC fold8.C 在独立驱动中补齐声明的函数体，检查折叠结果与换行符的调用顺序。暂未实现任意嵌套参数模式、完整关联命名空间集合、分配运算符模板或跨编译器模板实例 ABI。

## 函数模板的依赖返回类型

save_result 仅为依赖的限定名或模板标识保存 ResultPattern，记录起始词法状态和返回声明结束位置。重载比较和实例名使用按参数位置规范化的记号序列，改名后的前置声明仍能与定义合并。普通返回类型保留原解析路径。

deduce_call 得到完整绑定后，由 valid_result 通过 prepare_function 复用函数实例化的别名、值和参数包环境。子解析器只读取返回类型，检查结束位置以及数组和函数的返回限制。替换失败交由已有候选循环处理，内存不足仍会终止编译。胜者在 substitute_function 中解析函数体。目前仅处理前置返回类型中的具名类型、别名模板和直接指针或引用修饰，尚未实现通用表达式 SFINAE。

双类型类模板复用 type_cases 链并记录固定参数位置、类型和引用类别。实例缓存和全特化优先于偏特化。两端固定模式和等型模式互相竞争，命中多个时报告歧义。仅剩的类型参数沿用原实参的引用类别。tests/external/cpp17.py 给四份 GCC 空指针原例增加驱动，原始源码仍单独参与语法调查。

## 从一元类模板推导整型实参

nested_pattern 解析 Box<N> 时保存类模板及 N 的位置。deduce_call 读取 ClassArguments 中已转换的整数和类型，检查主模板身份及多次出现时的一致性。第一个值进入 FunctionBinding，第二个值与显式实参共用单个 PackItem。候选函数比较时重建具体形参类型，保证 Box<N>* 与普通指针重载能按原有规则排序。

如果 N 的类型依赖于前一参数，等本轮类型推导和默认实参解析完再检查。decltype(I) 使用前一值的类型，typename T::type 和别名模板共用子解析器替换。仅覆盖直接具名参数和单层成员类型。GCC nontype-auto14.C 运行原始 main，nontype-auto18.C 的驱动补齐声明对应的定义，检查 main 之前的全局初始化及另一个实例。

## 对象和函数引用作为非类型模板实参

value_parameter_type 记录引用和 auto 的 const 限定。template_value 对具名静态对象检查类型、引用资格与存储期，按其链接符号生成实例标识。引用参数包不走从零开始的整数范围压缩。实例化后引用名恢复为左值，沿用原对象的静态存储和常量数据。禁止把临时对象、字符串字面量、子对象与普通自动变量绑定成此类模板实参。

decltype(auto) 非类型模板参数复用 expression_type。未加括号的变量按声明类型取值，括号内的左值保留引用和对象限定。每个 FunctionBinding、ClassArguments 和 PackItem 分开保存引用信息，组合实例名时引用有独立标识。解析默认实参时把前一个参数的绑定传入子解析器，保证同一模板的按值实例、混合包与写回实例互不干扰。当前仅接受已有静态目标，右值引用和子对象仍然拒绝。混合包单独在 decltype-pack.cpp 中验证，TinyCPP 和 G++ 必须两次读出不同的值。Clang++ 仅在该例对 exact_sum 报告非常量模板实参时单列，其他失败均阻断 CI。

函数引用声明复用 callback_signature 解析参数和 noexcept，模板实参使用函数指示符对应的 FUNCTION_TYPE 和链接符号。固定签名要求类型一致，auto 引用从目标函数推导。实例化时 function_use 复用普通函数调用和取址处理，未调用的函数名保留引用标志供 decltype 使用。template-references.cpp 覆盖函数类型别名、常量调用及混合异常说明的引用包。重复编译测试在不满足 noexcept 的失败后重新生成相同的 ELF 对象。

成员函数模板声明把 operator() 记录为普通调用运算符的内部名字 @cl。隐式调用和显式 operator()<T> 都经 member_template_call 检查对象的 const 与引用限定，实例化时跳过名字中的空括号，保留实际形参列表。GCC nontype-auto22.C 使用带重载取址运算符的对象作为引用包实参。绑定直接读取静态符号，无需执行取址运算符。

成员函数声明也识别 decltype(auto)，通过 exact_return 对每个返回表达式应用 decltype 规则。函数引用返回值使用现有函数地址，调用方把结果标记为函数指示符，可继续调用或取址。

函数返回类型推导单独保存声明时的引用、转发引用和 const 标志。每条未丢弃的 return 重新按声明模式推导，检查引用折叠和各返回路径的一致性。

无字段空类的静态 constexpr 对象允许默认初始化。GCC cpp1z/constexpr-template1.C 和 constexpr-template2.C 各自使用独立驱动，调用普通函数和函数模板中的局部静态对象。template-references.cpp 另检查两次实例化产生的静态对象相互独立、编译期读取及运行期修改。

## 自由函数模板显式特化

template<> 后的自由函数定义读取显式模板实参，按主模板的参数模式生成与调用相同的实例标识。首次特化时仅替换声明，使用现有声明合并逻辑检查参数、结果和异常说明。特化拥有独立的 constexpr 与 inline 属性。只有声明时，后续调用保留外部引用，等待特化定义，主模板的延迟实例化队列不能覆盖它。解析特化时先读取函数类型，按各候选声明匹配显式模板实参，再从函数参数类型补齐剩余实参。只保留替换后的参数类型和引用限定精确匹配的候选，按既有参数模式偏序选出唯一主模板。最后仍由完整声明核对返回类型和异常说明。暂不从返回类型单独推导模板实参，主模板须具有已知返回类型。特化采用 TinyCPP 实例符号，尚未保证函数模板与其他编译器之间的跨文件 ABI。

GCC udlit-template.C 使用原有入口验证主模板定义在调用之后的情形。tests/cxx17/literals-main.cpp 同时检查普通函数推导、显式调用、取址、空参数包与替换后的独立函数体。tests/repeat.cpp 在特化晚于实例化被拒绝后反复编译合法特化，并比较目标文件。

## 自定义字面量

整型声明分别记录符号、宽度与基本类型。long long unsigned 和 unsigned long long 得到相同的形参类型与符号，矛盾的说明符组合会触发错误。Clang++ 接受带省略号的字符字面量声明时，记录这条差异，仍要求 G++ 与 TinyCPP 拒绝。G++ 接受带默认实参的字面量声明时也单列记录，TinyCPP 仍须拒绝。

词法分析保留与引号相邻的下划线后缀，直到宏展开完成。解析器把 operator"" _x 和 operator""_x 统一为内部名 @li_x，按当前命名空间和 using 指令查找。using namespace 通过目标命名空间查找可见成员，块作用域 using ticks::operator"" _ticks 只导入指定名字。暂不合并来自多个命名空间的重载集。仅接受匹配编码的字符与字符串签名。相邻字符串先统一编码和后缀，再解码并传递只读数组及不含终止码元的长度。整数优先使用 unsigned long long，只有原始拼写形参时传递带基数、大小写和分隔符的字符串。调用复用已有函数调用和 constexpr 求值路径。

tcppmangle.cpp 使用 Itanium 的 li 加后缀长度和拼写。tests/cxx17/literals-main.cpp 与 literals-lib.cpp 双向验证目标文件，另外检查 _Zli2_wPKc 及预处理前后的目标文件。原始浮点拼写沿用已有浮点格式检查，跳过数值舍入与范围转换。数字字面量模板用最多 256 个 char 非类型实参记录完整拼写，实例键逐字节编码，显式调用与后缀调用共享实例。声明要求空形参列表，整数优先选择 unsigned long long 重载。暂不支持 long double 的值传递。精简 cstddef 在 std 中补齐 LP64 的 size_t 与 ptrdiff_t。

## 字符与原始字符串

词法分析将普通、u8、u、U 和 L 的字符、字符串及各自的原始字符串作为单个预处理记号。在含反斜杠续行的输入中，Splices 按需同步原文与拼接后的位置。扫描到原始字符串的开引号后，从原文查找最长 16 字符的分隔符及其精确结尾，再回到拼接后的输入。两个位置只向前移动。宏字符串化对换行和引号转义，拼接操作复用词法分析器。

decode 将普通字符串和 u8 字符串的通用字符名转换为 UTF-8 字节，拒绝代理码点、超出 Unicode 范围的值和错误的转义长度。原始字符串保留反斜杠和引号并规范化行尾。strings 先确定所有相邻片段的共同编码，再逐片解码。数组长度和常量下标按码元计算，共用一个结尾零码元。tests/pp/check.sh 对同一文件直接编译和先 -E 后编译，逐字节比较对象文件，并与 G++、Clang++ 对照实际执行结果和非法输入。

wchar_t、char16_t、char32_t 在重载、模板实参和类型查询中保持独立身份。representation 仅在存储和数值转换阶段映射到目标 int、unsigned short 和 unsigned int。Itanium 名称分别写入 w、Ds 和 Di。宽字符串按目标小端格式写入对齐的只读段，每个码元占 2 或 4 字节。源文件使用 UTF-8，转换到 UTF-16 时将补充平面字符拆成高低代理对。八进制和十六进制转义直接指定单个码元。tests/cxx17/unicode-lib.cpp 与 unicode-main.cpp 在两种方向上和 G++、Clang++ 混合链接，核对重载、实参、返回值、符号与只读数据。

## 常量数组

静态对象进入 constant_record 时携带最终存储符号。初始化嵌套子对象时传递根对象和相对根的字节偏移，临时求值帧只保留局部字段。直接保存 this 时，receiver_position 沿类字段、非虚基类和数组布局查找接收对象。数组元素保留所在行的范围和下标，独立对象保留长度为一的范围。指针相减允许所指类型的顶层 const 不同，返回 LP64 的有符号 long，常量求值仍要求同一行。写入 ELF 时通过原有数据重定位还原地址。复制已构造对象时保留源指针的目标，不能重新绑定到副本。

没有用户构造函数的非空基类用空括号初始化时在基类地址清零并执行默认成员初值，避免复制临时对象内部的地址。GCC constexpr-array27.C 另加驱动核对 1×1 和 42×42 两个实例的全部元素。两代编译器还对原始输入单独生成目标文件，readelf 核对每项重定位的位置等于目标符号地址加上元素偏移和指针字段偏移，并按符号检查完整的偏移序列。自研用例还检查行内常量指针差、越过行尾的解引用、自动存储地址和临时对象地址逃逸。联合体活动成员、任意指针转换和从函数间接返回的 this 不在本次扩展内。

临时对象的数组成员和具名数组共用范围检查。表达式直接读取临时对象、调用构造函数或按值接收类结果时，数组视图指向本次求值生成的对象。调用帧在完整表达式结束时使其失效，表达式内可传递给其他函数，保存到下一条语句再解引用会失败。此类地址没有静态符号，不能成为 ELF 数据重定位。

局部聚合及标量数组使用花括号初始化时，解析器用 local_aggregate 标记完整的初始化块。执行该块时按当前参数计算初值，每次进入作用域都在调用帧中分配独立存储。闭包借用类对象时保存有界视图，数组写操作检查元素类型、下标、只读标志和生命周期，再把子数组的相对位置换算成根对象的字节偏移。仅首次写入省略初始化的元素时创建新单元。作用域结束后使根对象失效，静态重定位仍拒绝调用帧地址。

解析闭包中的模板实参时，可对按引用捕获的 constexpr 局部类对象读取持久副本。副本只保留字段值和合法的静态重定位。执行闭包时仍读取实际调用帧，丢弃类返回值也必须执行调用。tests/cxx17/constexpr-lambda.cpp 用可观察的写回和重复调用验证两条路径，tests/repeat.cpp 在越界写失败后重新编译合法用例并比较 ELF。

标量元素的 constexpr 数组在声明时求出各项的值。全局声明同时写入静态数据，局部声明保留运行时的清零与赋值代码。常量调用为每次局部声明绑定独立的数组对象，复用只读初值，省略项按零读取。ConstantEvaluation::array_position 以数组身份和元素下标表示指针，步进只允许到达首项至末项后一位。比较与相减只处理同一数组，读取必须在实际范围内。指针形参、数组引用和闭包借用共享这套检查，复制到返回对象时不能带出借用。

tests/cxx17/constexpr-array.cpp 覆盖全局字符数组、整数数组、引用参数、范围循环、指针传参和模板内的引用捕获。GCC constexpr-lambda22.C 保留原静态断言，运行驱动分别调用两个模板实例。只读数组可包含标量、类元素或受支持的静态指针。

bounded_array 从元素类型继承 const，使 const T[N] 和按整体限定的数组在引用绑定时一致。tests/repeat.cpp 反复在闭包中读取尾后位置，然后重新编译合法下标，逐字节核对 1,000 次目标文件。对长度为 2 的数组，先传 a + 3 再在被调函数读取 p[-2] 超出允许的指针运算范围。CI 单列 G++ 对此项的接受结果，并要求 TinyCPP 和 Clang++ 拒绝。

Itanium 名字编码在数组元素上写入一次 K。tests/cxx17/matrix*.cpp 分别用指向数组的指针和数组引用传递三元素行，nm 比对导出名，TinyCPP 与 G++ 交叉链接后取值。

Node::lexical_scope 区分源码作用域与初始化用的节点组。ConstantEvaluation::execute 在进入作用域时保存对象链表头，在正常退出、break、continue 和 return 时恢复，并使本层创建的数组副本失效。指针及其副本通过同一数组对象检查生存期。前后置步进共用边界检查，前置返回新位置，后置读取原位置。普通退出和 break 退出后读取失效元素的两项反例与中间指针越界一起逐项记录，G++ 允许返回 0 或 1，TinyCPP 与 Clang++ 必须返回 1。

常量指针返回由 ConstantFrame::array_output 传递数组身份，整数结果仅表示下标。调用完成后先结束局部对象的生存期，在销毁求值帧之前检查结果是否仍有效。可以返回静态数组或调用方传入的有效位置，不能把地址作为整数常量。tests/cxx17/constexpr-array.cpp 的 search 和 select_item 验证嵌套调用、条件返回值和尾后位置。可返回指向有效元素的标量左值引用，构造引用时排除尾后位置。暂未覆盖任意地址和类引用返回。

当两个非类型形参都固定时，Generic::value_tail 保存第二个形参的声明类型，second 保存名字，pack 保持为空。第二个实参借用 items 中一个节点保存类型、值和可选目标符号，绑定时直接按名字注册，不展开参数包。默认实参在原始声明的作用域中重放，先绑定第一个值。实例键包含两项各自的类型和值。GCC constexpr-array20.C 用两个枚举实参索引二维 bool 数组，保留上游 main 直接运行。

函数模板的类型、值、类型排列保留中间的长度名，新增 trailing_type 标明独立的最后一个类型名。FunctionBinding 分别绑定两个类型与非类型值。读取显式前缀、匹配形参和重放函数使用同一位置规则，声明合并和实例键也区分第三个参数。tests/libcxx/array-bound.cpp 用函数指针、函数对象和不同累加结果类型验证，check.sh 对长度不符、重复名字和类型冲突分别要求三方拒绝。

精简 iterator 头的原生数组重载返回常量指针，数组长度仍由模板推导。tests/libcxx/array-bound.cpp 在局部和全局数组上验证距离、反向偏移与首地址。GCC 14.2 的 constexpr-arrays.json 覆盖 27 份 constexpr-array、10 份 constexpr-array-ptr 和 2 份 constexpr-ptrsub，固定修订没有 constexpr-array16.C。保留原文的方言标记，不调用 DejaGNU，只比较 C++17 结果。数组负下标与向前越界两个反例要求四方拒绝。constexpr-array-ptr3.C 保留静态断言，运行时传入不同符号组合，检查数组引用转指针后调用函数指针。

类内 static constexpr 标量数组通过 declarator 分配内联数据。全局数组写入过程中标记 constructing，只允许读取已经保存的元素，初始化完成后未列出的元素按零读取。tests/cxx17/inline*.cpp 从两个翻译单元取得同一数组并比对地址。CI 验证 ELF 弱定义，并用两种链接器核对混合对象。GCC constexpr-array14.C 由独立入口验证模板静态成员、继承和枚举常量。仅当 Clang++ 拒绝且复查诊断明确包含 array without known bound 时，记为该参考编译器拒绝。带显式长度的版本三方均须执行。

静态常量数组及静态初始化列表的后备数组保留 array_symbol。指向它们的常量指针保存符号、行偏移与行内下标，在写入 ELF 重定位时换算到字节偏移。函数和普通指针共享 ConstantAddress 存储，函数解析只读取带签名的记录。自动数组的地址不能用于初始化 constexpr 指针。tests/cxx17/inline.h 以 third_limit 指向静态成员数组的第三项，CI 用 readelf 核实绝对重定位和 8 字节加数，交叉链接验证真实地址。GCC constexpr-array13.C 检查指针下溢，constexpr-array-ptr、constexpr-array-ptr4 和 constexpr-array3.C 各配独立驱动。constexpr-array.C 没有验证原始汇编扫描条件，constexpr-array18.C 原文分配后未释放，只检查语法。

多维标量数组的每个子数组在求值期间拥有自己的起始字节偏移、类型和长度。行视图由一次求值共用的 Arena 分配，跨 constexpr 调用时始终检查原数组的生命周期。两个指针相减要求同一原数组和同一行。读取和 ELF 重定位都用行偏移加行内下标乘标量宽度，尾后位置不能移到相邻行读取。tests/cxx17/constexpr-array.cpp 验证三维数组、零填充、局部循环、行指针及 typedef 字符数组，GCC constexpr-array21.C 补充递归字符串长度和负偏移回退。

窄字符串字面量的常量对象通过 ObjectImage 和符号偏移查找原始字节，避免只读段扩容后继续使用旧缓冲区。长度包括末尾的零。静态 constexpr 标量及非联合体中直接声明的普通标量成员采用单元素边界，允许构造尾后指针。成员从属对象的符号与字段偏移决定地址。暂不处理 mutable 字段的常量读取和位域地址。GCC constexpr-ptrsub.C 通过方法取得同一成员的地址并计算差值，另用运行入口检查与直接取址一致。

静态常量类对象的数组字段使用已有字段偏移和子数组视图。ConstantAddress 保存所属范围的类型，使从字段恢复的指针保留行长。write_data 只写显式初始化的元素，未指定部分由零填充区提供。const 下标运算符执行真实的引用返回函数体，检查指向的元素在有效范围内。tests/libcxx/array.cpp 同时测试静态对象、相邻字段、二维行偏移及 256 个 unsigned long 的构造清零。预处理器按 Linux x86-64 目标模型提供 __SIZE_TYPE__ 和 __PTRDIFF_TYPE__，tests/pp/check.sh 检查预处理前后对象相同和 -U 后重新定义。GCC constexpr-array2.C 与 constexpr-array22.C 以原始入口执行。

范围循环的隐藏引用会在当前求值帧中绑定实际类对象，begin 和 end 访问同一份储存。局部常量聚合与原生数组一样，在每次声明时获得独立身份。按值传递普通类对象时复制字段，副本属于被调函数，返回指向副本的地址会被拒绝。按引用传递时保留调用方对象。初始化列表仍只复制描述符。tests/libcxx/array.cpp 检查局部 std::array 的只读遍历、按值读取和按引用返回行首。

普通类对象的常量数组通过 constant_definition 重放局部初始化操作，显式元素和省略元素走相同的默认成员初值及构造规则。write_data 按元素大小写入已清零的静态区。读取一个类元素时先验证行内下标和元素类型，复制采用相对字段偏移，嵌套成员指针则保留根对象和绝对字节偏移。普通指针初值同样可用此路径生成重定位，只有 constexpr 指针会保存可供后续求值的地址。tests/cxx17/constexpr-array.cpp 覆盖相邻字段、默认构造、局部数组和失效地址。GCC constexpr-array8.C 和 9.C 使用原有 main，7.C、10.C 和 24.C 补充运行入口。静态序列化限制为 4096 个类元素，默认填充沿用每维一次最多补齐 1024 个有构造操作的元素的限制。

嵌套类定义返回的类型可直接用作后续字段声明的基础类型。数组长度、指针、访问权限、重名和布局沿用普通字段检查。类数组字段在常量类型检查、元素视图和序列化中逐层处理，字段偏移只在进入子对象时累加一次。GCC constexpr-array4.C 检查空类的数组构造，constexpr-array19.C 结合嵌套类、字符数组和省略字段，constexpr-array26.C 检查基类数组中默认成员初值的实例化。

## 嵌套类型和整数形参

偏特化支持 F<Box<T, N>> 与 G<I, Box<T, N>> 两种形状。bounded_specialization 校验内层主模板、长度类型和形参位置，记录 const 限定。实例化时由 ClassArguments 取回实际元素类型和长度，外层索引与内层长度分别绑定。完整特化优先，固定第二实参与嵌套模式同时匹配时选固定类型，固定索引和嵌套模式冲突时报歧义。tests/cxx17/indexed-specialization.cpp 覆盖前置声明、不同模板、const 和引用的独立匹配。

精简 array 在头文件中偏特化 tuple_size 和 tuple_element，结构化绑定按类模板主声明查找所属命名空间的自由 get，测试中的 company::Sample 刻意按相反顺序读取元素。std::get 按传入对象的值类别转发引用，通过 tuple_element 的内部读函数选择数组下标或递归元组访问，实例化时只解析适用的访问函数。tests/libcxx/array.cpp 检查复制和引用绑定、只读访问、循环写回和常量下标，check.sh 检查越界、重定义、歧义和绑定数量。

## 常量 Lambda

按实例判断调用运算符能否参与常量求值。显式 constexpr 在解析阶段检查局部静态变量、未初始化标量及 goto，隐式候选遇到这些语句后仅保留运行时代码。可求值函数体随编译单元保存。普通调用和已知函数地址的间接调用复用同一求值器。

闭包初始化块以 closure_slot 标记目标。bind_closure 将副本写入当前求值帧，标量引用只能指向生存期内的求值单元。写入 mutable 副本只影响该闭包。跨帧复制拒绝携带借用地址，避免把临时单元序列化。当前不支持任意指针捕获、引用跨帧返回和所有非平凡对象。tests/cxx17/constexpr-lambda.cpp 同时执行编译期断言和运行时计算。

GCC constexpr-lambda 系列跳过指定 C++14 的第 14 例和无需诊断的第 25 例。其余 26 份原文采用四方语法对照，选择 17 份编译运行。第 12 例保留关闭警告时的参考分歧，另行要求 G++ 和 Clang++ 在开启诊断的严格模式下拒绝未初始化局部变量，检查两代 TinyCPP 的错误原因。lambda-conv5 和 lambda-conv9 的额外入口调用模板及解引用回调，后者若发生多余复制将中止。

### 成员初值中的 Lambda

静态 constexpr auto 成员将解析得到的初值和闭包类型一起交给 declarator，防止第二次解析创建不同类型。普通成员的初值先在完整类环境检查，再按对象重放。常量聚合在立即调用期间借用正在构造的对象，仅允许访问偏移早于当前成员的标量字段。借用记录随调用结束释放，不能复制到结果对象。暂不支持嵌套子对象中的任意地址运算和非平凡析构。tests/cxx17/constexpr-lambda.cpp 同时验证模板静态成员、两个独立运行时对象及常量聚合。GCC constexpr-lambda19.C、lambda-this4.C、lambda-this6.C 进入运行矩阵。

### 连续调用与模板实参

postfix 在 Lambda 调用后继续处理返回值上的调用、成员或下标。空闭包按值传递不读取字段，但产生该闭包的工厂仍要完整求值一次。可变闭包按值传参时，求值器为副本分配独立存储。tests/cxx17/constexpr-lambda.cpp 比较编译期和运行时的递归、组合、回调和写入结果。tests/repeat.cpp 在同一编译状态交替提交常量断言失败和成功的源码 1,000 轮，逐字节比对输出。

template_value 针对已确定的整数目标查找非 explicit 的标量转换，再以原始整数宽度检查范围。转换函数必须能够参与常量求值，依赖运行时成员或发生窄化时拒绝。GCC constexpr-if20.C 由独立入口调用 ao()，constexpr-if27.C 检查函数组合顺序和空包，constexpr-lambda17.C 的驱动主动实例化原文中的三个模板。

## 无捕获 Lambda 与函数指针

仅语法上为空的捕获列表可转换。lambda_method 为这类调用生成不携带隐式对象的内部函数，直接调用和回调共享实例及局部静态变量。lambda_pointer 依据目标函数的参数类型与引用类别推导泛型参数，使用普通函数指针兼容规则校验参数、返回值和 noexcept。带副作用的闭包表达式在产生地址前求值一次。条件表达式允许非泛型一侧提供具体签名。尚未支持多候选回调的完整隐式转换排序。

tests/cxx17/lambda-pointer.cpp 和 lambda-pointer-lib.cpp 三种编译器交叉链接九种组合，检查调用约定、泛型特化、静态存储共享、引用返回和字面量地址重定位。另用内置链接器执行纯 TinyCPP 版本，并运行 GCC noexcept-type27.C。

static_cast 与 C 风格转换使用 type_id 读取完整函数指针类型，区分 `(int (*)(int))f` 和 `int(*p)`。一元解引用先查重载，再把无捕获闭包转换为函数地址并保留函数左值。C 式变参保存在函数签名中，由普通变参调用路径处理。具名类参数沿用普通函数的寄存器分类和间接传递规则。宿主编译器对变参 Lambda 转指针的代码生成支持不一致，VARIADIC_CALLBACK 只在 TinyCPP 额外调用该指针，直接调用在三方均运行。

GCC 调查以相对 testsuite/g++.dg 的完整路径标识语法与执行记录，保留 cpp0x/lambda 这一层目录。lambda-conv.C 在 C++17 下运行 main，不套用其 C++11 专用的弱符号扫描。

## 嵌套 Lambda 的参数包

Closure 持久保存定义处的参数包和外层闭包。read_pack 以当前名字为先，再沿词法作用域寻找外层包。每段展开结束后恢复名字，允许空包和不同长度的连续展开。sizeof... 使用选中包的元素数。未捕获形参的展开项只在不求值上下文提供声明类型及引用类别，不分配运行时变量。不同作用域的包在一个模式中同时展开仍待实现。

传给省略号的平凡空类按 SysV 规则执行表达式但不占用寄存器或栈参数槽。tests/cxx17/packs.cpp 检查嵌套类型序列、空包、未捕获值拒绝和空实参的求值次数。GCC constexpr-if24.C 原样运行，constexpr-if35.C 另附省略号函数定义以便链接。

## 控制台输入输出和按需链接

用[词频工程](../examples/wordcount)检验常见项目的完整构建过程。客户端按空白读取单词并更新有序映射，静态库通过 ostream 引用逐项输出。普通 CLI 和独立 SDK 都用原始工程文件构建，CTest 逐字节核对 UTF-8 样本、排序和计数。[安装测试](../tests/cxx17/toolchain.sh) 还检查空输入、无换行的末尾单词、静态归档及 ELF 动态依赖。

精简 [iostream](../libcxx/include/iostream) 直接使用描述符 0、1、2，避免让业务源码依赖特定 C 运行时的 FILE 表示。三个流对象以 inline 变量定义在实现命名空间，通过 using 引入 std。不同翻译单元共享输入位置和状态。cin 在 1 KiB 缓冲区内预读，格式化提取保留第一个未匹配字符。整数累积前检查范围，越界后仍消耗连续数字，写回边界值并置失败状态。最后一个有效字符后读到文件末尾只设置 eof，下一次提取再置失败。getline 单独消耗分隔符。cout 与 cerr 循环处理短写，未缓存输出。输入预读与 C 输入函数不共享位置。

链接器先解析用户目标和归档，只按仍未解析的实际引用补入 read、write 和字节操作。内置描述符入口遇到 EINTR 会重试，其他错误返回内核负值。显式链接 libc/linux.cpp 时沿用 errno 约定。memcpy、memcmp 和 strlen 共用一次可选的运行时编译，逐个开关，已有定义优先。-nostdlib 禁止这些回退。[链接检查](../tests/link/stream-runtime.sh) 比较最简版、自带 libc 和宿主结果，验证用户定义优先级和只声明时的字节一致性。[流检查](../tests/libcxx/streams.sh) 另测写满设备、跨文件缓冲、符号边界、嵌入零、长行与失败恢复。

## 字符串查找、替换与所有权

精简 string 使用长度、容量和独占缓冲区。0.282.0 起新增容量字段，使用旧版布局的目标文件必须重编。逐字节追加从 32 字节开始按需加倍，clear 保留容量，长行读取避免每个字符都分配和复制。splice 按位置截断删除长度、检查新长度和终止字节是否溢出，再依次写入前缀、新文本和后缀，最后释放旧缓冲区。替换参数可以来自原对象。深拷贝使用显式长度保留内嵌零，移动转移指针和容量并清空来源。find 按长度限定搜索范围。当前仅实现部分重载，越界替换或分配失败保留原字符串，未实现异常机制。流在追加未增长时置 bad，防止将截断文本当作正常输入。

tests/libcxx/string.cpp 在两套标准库、TinyCPP 宿主链接与自带运行时中执行。内存任务用 G++ 的 -nostdinc++ 直接编译精简头文件并开启 ASan、LSan 和 UBSan。GCC eval-order2.C 在两代 TinyCPP 中链接 libc/linux.cpp，检查链式调用先计算接收对象再计算参数。

## 结构化绑定的链接名称与匿名命名空间

命名空间作用域的隐藏对象使用 Itanium 的 DC 编码。name_binding 按声明次序收集未限定的名字，binding_linkage 写出作用域和各名字的字节长度。引用绑定额外保留一个带重定位的地址符号，访问原对象的成员仍走固定偏移。std 使用 St 前缀。tests/external/cpp17.py 从固定版本的 GCC decomp13.C 读取 16 项符号要求，在 G++ 和两代 TinyCPP 的目标文件中逐一核对定义，并添加驱动执行读写。

匿名命名空间在同一父作用域内复用内部名称。离开定义时将成员引入父作用域的查找表，生成 ELF 本地符号。tests/cxx17/unnamed-main.cpp 和 unnamed-lib.cpp 用同名的对象、函数和绑定验证重开以及跨文件隔离。仍需扩展同名歧义和 using 指令的通用处理。

## 自定义结构化绑定

局部声明和范围循环共用 decompose。初始化表达式仅求值一次。除数组及精简库内部 tuple 外，先按隐藏对象的限定类型实例化 std::tuple_size。类型不完整或找不到 value 时继续分解字段。找到 value 后检查常量、可访问性及名字数量，并从每个 std::tuple_element<I, E>::type 取声明类型。

tuple_get 为每个下标构造隐藏对象的独立视图。左值引用绑定传左值，副本和右值引用传将亡值。优先选首参数为非类型参数的成员模板，否则在对象所属命名空间查找自由函数模板。合成调用直接传入下标和对象，复用 template_call 的模板推导、重载决议和返回值处理，不推进词法游标。binding 保存引用或物化临时量，decltype 保留元素的声明类型。当前未覆盖包含多个关联命名空间的完整 ADL和通用 cv 转发。验收见 tests/cxx17/tuple-custom.cpp 和 GCC decomp9.C。

命名空间声明先完成隐藏副本初始化，再按顺序为各元素生成地址符号。global_tuple_element 将 get 返回的引用指向实际对象，将按值返回的算术元素保存在独立的静态存储中。后续引用或指针若读取运行时才确定的地址，走有序初始化函数。静态地址仍使用 ELF 重定位，constexpr 引用不能使用运行时地址。符号的声明类型与保存地址的物理指针分开记录。暂不处理返回非平凡临时对象的全局绑定。tests/cxx17/tuple-global.cpp 核对启动顺序、局部静态引用和嵌套命名空间元素符号。GCC decomp58.C 保留原始空 main 作为链接检查。

## 以类型选择下标模板偏特化

对于 `template<int I, class T> struct Index`，解析器分别保存固定下标和固定类型两组偏特化。查找先复用显式特化，再按转换后的整数、第二实参类型和引用类别匹配。两组同时命中时诊断二义性。匹配固定类型后将整数绑定到偏特化的参数名。精简 tuple 库将内部递归取元素操作放入独立模板，防止索引零的内部实现与用户的 tuple_element 偏特化发生冲突。见 tests/cxx17/indexed-specialization.cpp。

## 静态引用成员

类内定义的 `inline static` 与 `static constexpr` 左值引用共用命名空间引用的绑定逻辑。`global_reference` 检查类型和访问权限，将目标符号、字节偏移、联合体字段和 mutable 属性保留在符号表内。引用自身的数据槽含指向目标的 ELF 重定位。`static_object` 在读取时恢复目标左值，允许通过引用写回，也让 decltype 保留声明中的引用类型。只有目标自身支持常量求值时才能在静态断言中读取它。对象表达式的副作用由 sequence_receiver 执行一次。

支持例如 `struct Links { inline static long &right{coords.y}; };`，其中 coords 是静态存储期对象。也可在类中声明 `static long &left;` 后在其他翻译单元定义，命名空间引用则使用 extern 声明。定义出现前，static_object 从外部符号指向的数据槽加载目标地址，再经 DEREF 形成左值。定义可见时保留目标的符号和固定偏移。声明和定义要分别核对引用身份及目标类型，避免误将指针定义当作引用定义。尚不支持临时对象或动态绑定。验收见 tests/cxx17/unions-main.cpp 和 GCC constexpr-union6.C。

## 具名联合体

`ClassInfo::is_union` 保留联合体标签，所有非静态字段从偏移零开始。布局取最大字段长度并满足最大对齐，位域各自从最低位开始。按值传递时合并同一八字节内所有可能成员的 SysV 分类。平凡复制搬运对象表示。显式聚合初值只初始化首个具名成员，空列表可使用一个默认成员初值。构造函数最多选择一个成员。常量求值用字段身份区分同一偏移的不同标量，拒绝读取非活动成员。写入静态数据时只序列化活动字段，跳过非活动的数组变体。类内每层匿名联合体各有一个隐藏字段。嵌套查找递归检查公开成员名和外层冲突，保留最内层具名成员身份。静态序列化按该身份选择每一层的活动分支。名字查找、构造初值和成员指针使用外层偏移和内层字段身份，对多个成员的重复初始化按同一个子对象诊断。模板回放保留 union 标签，前置声明也可查询 is_union。暂不支持需要非平凡复制或析构的变体。

union_bindings 为独立声明的匿名联合体分配一份存储。自动成员名共享同一栈槽，静态局部成员名绑定同一个符号，命名空间成员名通过 Unit::bindings 指向内部链接对象。该路径限公开、无初值的普通标量、指针和标量数组，不允许位域或方法。tests/cxx17/unions-nested.cpp 比较成员地址、遮蔽作用域和跨调用写回。

类成员可以有自己的构造函数。聚合与构造函数的初始值列表在常量对象中记录所选字段及偏移，字段身份独立于第一个标量所存的值。访问子对象和折叠静态引用时都检查活动成员，序列化时只遍历选中分支。构造函数显式指定匿名联合体的字段时，目标地址保留匿名联合体在外层类中的偏移。普通复制沿用对象表示，清理时跳过未激活的分支。

验收由 tests/cxx17/unions-main.cpp 和 unions-lib.cpp 覆盖三种编译器的九种调用组合。嵌套匿名联合体单独使用 unions-nested.cpp，Clang++ 对该组正反例关闭 -Wnested-anon-types。tests/external/cpp17.py 另外调查九份 GCC constexpr-union 原例。

## 数组的类型身份

rank 和 extent 直接遍历 Type 的数组维度。未知长度仍占一维，查询该维或超出范围的维度返回零。remove_extent 和 remove_all_extents 只移除外层数组，保留元素的 const 和指针层次。数组引用不是数组，查询得到零且变换保留引用类别。标准库模板通过内核类型查询实现这些操作，类型对照脚本从声明的维度列表独立生成期望值。

using 和 typedef 都可以保留未知的最外层长度。定义对象时，array 将未知长度别名的元素类型传给同一套初值计数逻辑，按花括号层次或字符串码元数建立新数组类型。每个声明独立补全长度，不修改别名。声明后再次对原别名取 sizeof 仍会报错。[数组回归](../tests/cxx17/constexpr-array.cpp) 检查同一声明中的不同长度、字符终止码元、二维行数以及局部 constexpr 数组。

`Type::extent` 保存数组外层元素数。对 `typeid` 中的数组，元素类可以只有前置声明，最外层也可省略长度。此时 `size` 可以为零，类型名编码仍逐维读取 `extent`，省略的长度编码为零。显式零长度、缺失的内层长度和 void 元素仍拒绝。普通数组对象和 sizeof 路径继续要求可确定的存储大小。跨翻译单元回归在一侧只声明元素类，在另一侧补全定义，再比较描述符。

## 局部静态常量对象

函数内 `static constexpr` 的类对象与全局常量构造共用 `constant_definition`。解析器在临时栈槽上生成初始化动作，常量求值后把字段写入符号的数据区，恢复栈帧大小和清理链。运行时每次进入函数均访问同一份存储。对直接引用静态常量对象的结构化绑定，常量求值使用字段偏移和位域身份。跳过 mutable 字段、引用字段和运行期对象。基类递归查找仅统计有名字的成员，不把匿名位域占用的存储算成可绑定字段。

## 位域的存储和访问

[布局回归](../tests/external/bitfields.py) 用前后两个具名字段填满 64 位单元，使对象内不含未指定的填充位。Python 用整数掩码独立计算自增前后的期望字节。每批最多 60 种布局，用退出码定位失败的布局和检查项。tests/repeat.cpp 在复用同一编译状态时交替访问非活动和活动成员，逐轮检查错误清理和 ELF 字节一致性。

`Parser::bit_field` 用类内的位游标安排各个字段，在声明类型自然对齐的存储单元中从低位起分配。匿名非零位域只消耗空间，匿名零宽位域把游标推进到下个符合对齐的边界。普通字段从下一个可用字节开始。具名字段记录首字节偏移、位移和有效位宽。匿名字段不会参与聚合初始化和结构化绑定。

`Node::bits` 保留字段身份，区分同一字节中的多个常量值。静态数据写入和 x86-64 运行时写入都只更新字段覆盖的位。读取按声明类型扩展符号，算术表达式另做整数提升。绑定常量引用时生成副本。对布局不同的条件位域，后端先取得所选分支的地址，在 r11d 暂存位宽和偏移，按该布局读写，避免重复执行条件或下标表达式。超出底层类型的部分只占空间，按声明宽度可容纳的最大整数类型对齐。暂不支持需要 128 位及以上布局的声明。验收用 `tests/cxx17/bitfields-*.cpp` 在三种编译器间传值、传引用和返回对象，并用 GCC 的 `typeid12.C` 核对类型查询。CI 的 Clang 接受条件位域左值的语法，但无法生成相应指令。该项另用 TinyCPP 与 G++ 运行，普通位域继续覆盖九组交叉链接。G++ 在链式条件写回时报告无法绑定引用。bitfields-chain.cpp 保留这两条原始操作，使用 Clang 检查语法并在 TinyCPP 上验证结果和求值次数。

## 一次编译如何完成

```text
Linux CLI (tcpp.cpp)          嵌入方 (libtcpp.h)
     │ 文件 → Source            │ 调用者提供缓冲区
     └─────────────┬────────────┘
             tcpp_compile                         libtcpp.cpp
                   │
             Lexer → Parser                       tcpplex.cpp / tcppparse.cpp
                   │
             Function ───────────── 可选只读 on_function
                   │
             x86_64_generate                      x86_64-gen.cpp
                   │
             FunctionCode ───────── 可选只读 on_x86_64_code
                   │
             Unit ───────────────── 可选 finish_x86_64
                   │
             write_elf64                          tcppelf.cpp
                   │
             ObjectImage → CLI 原子替换文件，或嵌入方取回 ELF 字节
```

1. 翻译单元包含函数、原型、命名结构体和全局变量。Lexer 借用源缓冲区并跟踪一基行号、字节列号。解析器检查符号、字面量范围、分号及文件结束。出现预处理指令或命令行宏时由 tcpppp.cpp 展开后重新分词。预处理条件共用整数表达式解析器。Linux CLI 为引用头提供当前文件目录和 -I 列表，尖括号头只搜索 -I 列表。C 缓冲区接口没有头文件解析器，明确拒绝读文件。宏定义可用反斜线续行，包含深度上限 32，条件和宏展开深度上限 64。预处理器错误带来源路径，展开后的语法错误坐标仍相对于展开文本。
2. 优先级爬升解析表达式，递归下降解析语句。每个函数的节点和局部作用域在生成代码后释放。符号、重定位和节数据保留到翻译单元输出。后端通过栈保存临时值，按 System V AMD64 约定使用六个整数参数寄存器、后续栈参数及 16 字节调用对齐，整数通过 EAX 返回。
3. ELF 写入器显式写入小端字段，不依赖宿主 ELF 头文件。目标文件含代码节、符号表、共享字符串表和不可执行栈标记。全局变量通过 RIP 相对寻址，调用和变量引用分别生成 PLT32 和 PC32 重定位，记录在 .rela.text 中。CLI 可使用内置链接器或输出目标文件供宿主链接器使用。
4. 内核在出错时返回诊断和空输出。CLI 在内存编译成功后写同目录临时文件，再重命名。拒绝覆盖输入文件、符号链接和非普通文件。嵌入方只在容量充足且编译成功时收到目标字节。

## 类型与寻址

目标数据模型中 int 为 4 字节，long、unsigned long 和 size_t 为 8 字节，char 为有符号单字节，bool 为归一化单字节，指针为 8 字节。结构体字段按声明顺序对齐，末尾补到最大对齐。支持简单结构体复制、常量默认参数、static 函数、void 返回、一维定长数组以及通过指针引用的自引用结构体，支持平凡整数结构体按值传参。

`tcpptype.cpp` 负责类型等价与标量兼容性，`tcppmangle.cpp` 处理基础 Itanium 参数编码和重复类型替换。后端区分取地址、读取和写入，复合赋值只计算一次左值地址。局部变量和参数按字节偏移分配。指针运算按元素大小缩放，指针差在本子集中作为 int 使用。

### 初始化与字符串

聚合初始化按字段或数组元素顺序递归处理。全局常量初始值写入清零的数据节。局部列表在运行时先对目标区域清零，再按顺序计算显式初值。固定长度字符数组复制字符串内容及结尾零字节。字符串表达式使用只读数组类型，字节放在 `.rodata`，局部 ELF 符号排在全局符号之前。

## 对外接口与数据所有权

[libtcpp.h](../libtcpp.h) 是宿主需要的唯一头文件。公共入口固定采用 C 调用约定，普通版和带扩展版使用同一个头文件。内部的 `tcpp.h` 和 `tcpppass.h` 不构成稳定 ABI。库版本由 `tcpp_version()` 读取。

```c
#include "libtcpp.h"

int example(void) {
    const char src[] = "int main(){return 42;}";
    unsigned char object[1024];
    TCPPResult result;
    enum TCPPStatus status = tcpp_compile_buffer(
        src, sizeof(src) - 1, object, sizeof(object), &result);
    if (status != TCPP_OK)
        return 1;
    /* object[0..result.size) 是目标文件。 */
    return 0;
}
```

| 数据 | 所有者及有效期 | 失败约定 |
|---|---|---|
| 输入 | 调用方提供非空地址和准确字节数，同步调用期间保持有效 | 空指针返回 `TCPP_INVALID_ARGUMENT` |
| 编译状态 | 每次公共调用独立构造，内部复用前清空错误和统计 | 诊断字符串为库持有的静态文本，不需要释放 |
| 输出 | 调用方提供独立可写缓冲区，完成后可自由保存 | 空间不足返回 `TCPP_BUFFER_TOO_SMALL` 和所需字节数，传空输出及零容量可以查询大小 |
| 位置信息 | 调用方提供 `TCPPResult` | 语法错误返回 `TCPP_SOURCE_ERROR`，读取行、列和消息 |

查询大小需要执行一次编译。代码节、数据节和目标文件缓冲区按需增长，偏移限定在有符号 32 位范围内。跨语言调用无需共享堆分配器。

## 扩展与后端边界

`WITH_PASSES=0` 的静态库不包含扩展模块和回调路径。配置为 1 时，CLI 仍需显式传入 `-fpass=stats` 或 `-fpass=layout -fseed=N`。模块定义不可变，计数保存在各自实例。函数回调只读且不得保留临时指针。公共 C 入口默认关闭统计。

| 层 | 已实现 | 后续边界 |
|---|---|---|
| 机器无关 | 对完成检查的函数计数 | 读取类型、语句和调用信息，不依赖寄存器编号 |
| 机器相关 | 对 x86-64 机器码计字节 | 目标后端完成编码后检查对齐和重定位，不回写前端结构 |
| 对象格式 | ELF64 封装 | 多函数时使用节、符号和重定位记录，文件写入器最终决定偏移 |

布局模块是针对链接器的可复现实验。前端计数，生成器累计函数长度。写入 ELF 前，finish_x86_64 按稳定的符号表遍历顺序选取一个非零函数边界，把 .text 的两段交换，并同步更新已定义函数和 .rela.text 的偏移。常量、数据、符号名、函数内部字节和相对分支保持不变。种子对函数数目取余，为零时保留原布局。日志记录索引和切分位置。没有函数或只有单函数时不改变布局。仅支持当前连续输出、函数内部无需单独对齐的 x86-64 后端。

普通版、扩展关闭、统计开启、C 调用方四条路径应产生逐字节相同的目标文件。没有运行时动态模块加载器。固定字节码解释器仍处于远期评估阶段，若实现将从类型检查后的函数分流，不影响原生后端和自举。

## 宿主平台和输出目标

宿主描述编译器在哪运行，目标描述它产生哪种机器码和文件。所有现有库都输出 Linux x86-64 ELF64。Windows 库没有 PE 生成能力，Android 库也不会生成 ARM64 程序。

| 宿主 | 当前交付与验证 | 上层应用 |
|---|---|---|
| Linux x86-64 | 纯静态 CLI、静态内核、链接和执行测试 | tcpp-config 与 --config |
| Windows x64 | Windows 运行器以 MinGW-w64 编译静态库并执行 C 接口测试 | `apps/win32/` 采用 Win32 API 与 C++，原生控件、系统字体、DPI 缩放 |
| Android arm64 | NDK API 24 交叉编译静态库 | `apps/android/` 通过窄 JNI 接口复用内核，文件访问由应用处理 |
| macOS | 预留公共 C 接口 | 暂不开发、无构建产物 |

各端共用根目录内核，新增应用和共享组件均置于同一仓库。窗口、生命周期、平台权限、文件选择和网络不进入内核。GUI 在标题或顶部显示版本，耗时编译与同步在工作线程运行。编译内核无需图形框架。

## 配置和同步

`shared/config/` 提供版本化数据模型、校验和导入导出，`shared/sync/` 提供可选 WebDAV 适配器。离线使用无需网络，编译调用不得隐式同步。配置优先级按内置默认值、已保存设置、本次显式参数从低到高排列。同步到达时不更改已开始编译的选项。

- **格式**　UTF-8 JSON，首版字段为 `schemaVersion`、`theme`、`diagnostics.color` 和 `diagnostics.debug`。白名单导出。排除源码、构建产物、路径、账号、服务地址、凭据、脚本及插件加载指令。凭据仅保存在平台安全存储或由调用方临时提供。
- **导入**　限制输入大小，校验版本、字段类型、主题 ID 和允许值。完整校验成功后才原子替换，保留上一版本用于回滚。不支持的高版本保留原件并明确提示。
- **同步**　只同步一份设置文件，HTTPS 校验证书和主机名。首次创建使用 `If-None-Match: *`，更新使用上次保存的强 ETag 和 `If-Match`。服务不提供可靠条件写入时禁止后台覆盖。遇到 412 保留双方副本由用户解决冲突，超时后先读取远端再尝试重传。日志不得包含密码和授权头。
- **界面**　统一主题 ID 映射背景、文字、强调、边框和错误色。提供 16 套预设，分别为系统、浅色、深色、高对比浅色、高对比深色、石墨、午夜蓝、海洋、青绿、森林、橄榄、琥珀、珊瑚、玫瑰、紫罗兰、暖灰。支持即时预览、保存、恢复默认和跨端同步。
- **验收**　先做离线往返、损坏配置回滚和敏感字段排除，再用 Actions 隔离的真实 WebDAV 服务验证创建、更新、两端冲突、网络中断与恢复。Linux 工具的 HTTP 和 TLS 依赖见 dependencies.md。

## Linux 静态链接

`tcpplink.cpp` 接受源码生成的内存对象或磁盘 ELF64 REL 文件。先校验节范围和符号表，解析全局定义，再布局可执行代码、只读数据和可写数据。以 4 KiB 页隔离权限，BSS 在映像中清零，GNU_STACK 不可执行。支持 PC32、PLT32、64、32、32S 重定位，最终映像上限 256 MiB。接受宿主生成的只读 NOTE 节，拒绝可写或可执行的 NOTE 节。动态库、薄归档、TLS、初始化数组和其他重定位仍不支持。

`lib/linux-start.h` 提供 Linux x86-64 进程入口，将 argc、argv 交给 main 并以其返回值退出。按需加入 write 系统调用和由 TinyCPP 即时编译的 puts 源码。使用 `-nostdlib` 时只查找显式入口 _start。此路径也负责独立版编译器自身的链接。

### Linux 运行模式

`-run` 复用静态链接器，在私有临时目录写入仅属主可执行的文件。子进程执行新程序，父进程等待并清理文件及目录。源文件名作为 argv[0]，之后所有参数保持不变。直接执行仅用于可信源码，当前没有进程内 JIT 或安全沙箱。

整数转换根据源类型选择符号扩展或零扩展。unsigned char 加载和截断后零扩展。基本 C 风格显式转换支持整数、指针与 void，拒绝聚合类型的强转。通过 -I include 提供最小目标端声明，静态链接器暂未实现全部 libc 符号。

## 成员函数

成员函数登记所属类型、访问权限和 const 标记。类内定义保存词法游标，到类定义完成后再生成函数体。调用时通过隐藏的第一个参数传入 this，外部方法按 Itanium 嵌套名称规则编码。当前类内定义在本翻译单元中生成局部符号。主机互操作用例在 tests/cpp/ 中。

## 局部自举验证

将类型与字段、词法标记的定义分离，`tcpptype.h` 仅前置声明字段和标记，保留指向元数据的指针。`tcpptype.cpp` 与宿主编译时使用相同源码和头文件。CI 的 `bootstrap-probe` 显式排除宿主构建的九个共享内核对象和链接器对象，链接 TinyCPP 自己产生的对象，并将混合编译器传入回归脚本。词法模块使用 include/stddef.h 中的目标端类型声明。这个检查覆盖内核和链接器的 ABI 与可复现性，完整 stage2/stage3 验收独立进行。

## 构建、依赖与自举

- 当前内核代码自研，使用基础 C 头文件和内存函数。Linux CLI 使用 POSIX 与系统 C 运行库。未引入第三方应用框架、编译器后端或闭源库。GitHub Actions 的构建工具不进入编译器 API。
- 新增第三方 C/C++ 库前记录上游地址、关注度、近期维护、安全响应、许可证、传递依赖、静态链接条件、选定版本和复核人。高关注度仅为筛选依据。
- 仓库只在 GitHub Actions 构建和测试。Linux 发布型 CLI 使用静态链接，检查无解释器及动态依赖，超过 20 MiB 时才压缩并重测。内存检查使用单独的检测构建。Windows 与 Android 的应用静态链接内核和 C++ 运行库，使用各自系统 API。
- M1 验证类型系统、预处理和 ABI。M2 由宿主生成 stage0，依次编译 stage1 至 stage3，比较后两代并运行相同回归。M3 再替换链接器、启动对象和最小 libc。静态链接的宿主编译器与独立自举是两个单独验收项。

### 外部符号与宿主链接

ELF 写入器仅给已定义的符号标注函数或对象类型。外部引用使用全局未定义的 STT_NOTYPE，由最终链接器决定真实类型。自举探针用静态链接的宿主调用方单独验证内存模块，再执行重编和逐字节比较。

### 自举模块依赖

`tcppunit.h` 汇总翻译单元、符号与重定位数据，不依赖预处理器的文件回调。名称修饰器通过 Token 指针传递名字，ELF 写入器使用按字符串推导长度的字符数组。两者和类型、词法、内存模块共用同一条重编与比较路径。

### 局部对象生命周期

解析一个函数时用当前 Arena 保存析构调用链。作用域入口保存链头，离开时按逆序执行新加入的清理。return 先求值并保存返回寄存器，清理完成后恢复。break 和 continue 只清理循环体作用域，for 初始化变量在循环整体结束时清理。标量构造初始化列表按字段偏移排序。析构方法结束后继续清理有析构需求的成员。tests/cpp/lifetime.cpp 在宿主和 TinyCPP 上分别运行。

### 分支与目标代码生成

`tcppast.h` 独立描述函数与节点。switch 只求值一次，按标签生成条件跳转，再依源码顺序绑定标签并输出语句，保留贯穿行为。break 选取最近的循环或 switch，continue 跳过中间的 switch。case 和 default 可作为嵌套语句的标签，调度表与语句树分离。自举探针将 x86-64 后端也纳入替换集合。

Itanium 类型替换表按组成类型完成的次序登记。指向常量结构体的指针依次登记结构体、其 const 限定类型、指针本身。跨翻译单元的 diff 用例混合重复的常量与可写指针，同宿主双向链接。

### 结构体按值传参

System V AMD64 的整数类参数按 8 字节分组，至多两组且寄存器足够时整体放入寄存器，否则整个参数走栈，剩余寄存器留给后续参数。调用端按实参原始大小复制，固定参数槽在被调函数内补齐。tests/abi/values-main.cpp 覆盖 3、16、24 字节对象、寄存器回退、嵌套调用及原对象隔离。

### 文件解析回调

函数指针字段的类型持有返回值与参数签名。通过成员访问调用时不传入 this，生成器在求实参前保存目标地址，计入栈对齐，装载参数寄存器后间接调用。预处理器通过此接口读取外部头文件。自举还重链 C 嵌入用例，验证 C 接口的名称与布局。

### 解析器重编

解析器使用内嵌短字符数组存放关键字和运算符，避免静态指针表。未写明数组长度时先保存词法位置，按顶层逗号计数，恢复位置后仍由普通初始化器逐项验证。do 循环的 continue 跳到尾部条件。局部探针只有命令行驱动由宿主提供，三代自举也会重编驱动。

### 链接器的目标 ABI

include/elf.h 只定义链接器实际读取和写入的 Linux x86-64 ELF 类型、常量与提取宏。16 位字段按两字节访问并零扩展。CI 用宿主头与目标头分别检查五种 ELF 结构的大小和相邻字段写入，然后由自产链接器处理真实的宿主与 TinyCPP 目标文件。

### 宿主辅助三代自举

tests/bootstrap/stages.sh 使用固定顺序编译九个内核模块、链接器和命令行驱动，每代输出独立目录。最终链接使用 cc -static，禁止混入宿主编译的项目对象。compare.sh 比较 stage2 与 stage3 的目标文件及整机，失败定位首个差异对应的 ELF 节并在 CI 保留产物。后两代各跑 smoke、abi、cpp、cxx17、libcxx、pp、link。

目标头覆盖 CLI 实际用到的 Linux x86-64 文件、时间、进程与错误接口。SysV 整数可变参数保留六个通用寄存器槽，va_start 初始化寄存器偏移和栈上溢出区，借助 vfprintf 校验跨寄存器与栈的取参。

### 无宿主工具链的重建

lib/linux-start.h 保存进程入口和 Linux x86-64 系统调用约定的机器码，链接器仅在需要时加入系统调用入口。libc/linux.cpp 直接调用内核，使用匿名映射提供对齐的分配、扩容和释放。输出文件通过排他创建、写入与原子重命名交付。只读文件使用不带缓冲的描述符，临时文件后缀来自 getrandom。运行时只面向单线程编译器，时间按 UTC，格式化支持基本整数、字符、字符串与十进制浮点。

tests/bootstrap/standalone.sh 由第三代编译器从源码编译和链接独立版。在只含源码、头文件与种子程序的 chroot 内以普通用户身份再生成两代，比较三份文件，检查无动态解释器、无共享库和可写可执行段。随后回到 Actions 环境运行涉及宿主对照的测试套件。

Linux 通过 tcpp-config 显式管理配置，编译器只使用 --config 指定文件。shared/config/settings.h 也由独立版重编。解析器只接受本版本所需的 ASCII 键、布尔和预设主题名，拒绝其他键、重复键、额外内容和超长输入。持久化先写入同目录临时文件。同步单独保存服务 URL 和 ETag 到本地 .dav 侧文件，不写凭据。显式拉取会备份本地，推送前后都读取服务端以检测版本变化和确认实际结果。网络失败后下一次操作重新读取，无盲重试。

若刚写入的资源暂时返回弱 ETag，客户端等待 1.2 秒后只重读一次。持续返回弱 ETag 的服务不会进入覆盖路径。

tests/config/concurrency.py 只在 Actions 回环地址上运行 HTTPS 转发器。它在读取和条件写入之间向同一 Apache 资源提交另一份设置，验证后到的更新收到 412，保留本地版本与远端副本。第二种场景在 Apache 接收写入后断开应答，检查下次同步通过读取确认结果，避免重复提交。共享层的重复解析、持久化与同步循环另在内存检测任务执行。

### Windows 原生应用

apps/win32 使用 Win32、GDI、系统文件对话框和 WinHTTP，静态链接编译内核与 MinGW 运行库。系统主题按 AppsUseLightTheme 和 WM_SETTINGCHANGE 更新。UI 主线程处理控件和主题，编译与同步在工作线程执行。任务期间禁用编辑，完成后通过窗口消息回传结果，代码变更立即清除旧目标。--self-test 在临时配置目录中创建实际窗口控件，切换 16 种主题、回滚、编译和检查错误路径。

### Android 应用

系统 Activity 与文件选择器负责展示和用户授权的文档访问，JNI 桥接 C++ 编译、设置模型和条件同步。HTTPS 由 HttpsURLConnection 处理，禁用明文、重定向和缓存。应用只申请网络权限。构建由 SDK 的 javac、d8、aapt2、zipalign 与 apksigner 完成。两个 ABI 的 JNI 库静态纳入内核和 C++ 运行库，由系统加载。CI 使用 API 35 模拟器验证点击编译、可保存状态与主题重启恢复。

Windows 多行 EDIT 的程序化替换单独使已编译对象失效，人工编辑则由 EN_CHANGE 使其失效。两条路径均在真实 Windows runner 上回归。

### 类模板子集

命名空间内的记录类型以作用域和原名共同标识。类模板先保存定义游标，首次使用时子解析器绑定类型参数，复用翻译单元并单独清理临时节点。相同的特化复用已登记类型。该子集的内部限定名尚未承诺宿主模板 ABI。

### 动态对象与容器

new 头检查长度乘法溢出，并在对齐负载之前存放元素数量。解析器将分配、构造和释放降为现有调用、循环和表达式节点，长度只求值一次。释放数组时逆序调用析构，空指针不执行析构。对象支持构造实参，数组支持默认构造及部分构造失败时的前缀清理。vector 扩容时先用入参构造新尾元素，再迁移旧元素。显式深拷贝在临时容器中完成，成功后才替换目标。测试以宿主 libc 和自研运行时分别执行。

文件作用域对象列表共用基础类型，但每项分别解析指针、数组边界和初值。外部声明在遇到分隔符时只登记符号，声明组统一消费分号。

解析未完成的类型时，const 视图登记在当前解析器中。类定义结束后同步完整尺寸和最终字段顺序，确保此前声明的 const 自引用参数可以访问后续声明的字段。

类模板可选第二个参数，绑定为类型别名或局部整数常量。解析嵌套模板时只在结束位置拆分两个右尖括号。局部对象的嵌套成员按声明顺序构造并登记逆序清理。array 与 pair 是聚合类型，array 的下标返回元素引用。引用参数以地址传递，名称修饰与普通指针分别使用 R 和 P，宿主与 TinyCPP 双向链接验证。

### 跳转、块声明和窄整数

命名标签作用域是单个函数，语句分析结束后解析前向跳转。跳转的源和目标保留局部声明与析构链快照。禁止跳过初始化，离开作用域时仅执行跳出部分的析构。switch 分发也执行相同的初始化检查。块内函数原型只在当前块引入名字，与全局函数共享签名。尚不支持局部默认实参。

signed char 与 short 在加载、强转、赋值和接收返回值时符号扩展，名称编码与 char、无符号类型区分。复合移位只计算一次左值，右移的符号性由左操作数决定。逗号表达式按顺序求值，调用和初始化列表的分隔符独立解析。push_macro 和 pop_macro 在预处理实例内按宏名分别保存和恢复定义。

### 差分验证

tests/external/run.py 只在 Linux Actions 运行。固定版本的 Sandler 测试按原始目录类别枚举，同名客户端与库合为一组。两个参考编译器分别使用 C++17、严格诊断、有符号整数回绕及缺少返回值报错。C 与 C++ 对同一文件的有效性判断不同时单列。正例比较退出码和两个输出流。反例要求干净诊断、退出码 1 且没有目标文件。普通版和独立版分别编译，要求对象逐字节一致。

GCC 上游用例使用原始源文件，在需要时补充目标大小类型宏。调用系统库的程序借用宿主链接器。三个 putchar 用例与栈对齐汇编通过 tests/external/abi.S 作尾跳转，保留 C++ 名称修饰和调用现场。其余 Sandler 程序由两版内置链接器分别链接。测试集只供 Actions 使用，不随制品分发。

tests/external/cpp-differences.txt 逐项固定语言分歧。跳过初始化和 for 最外层重复声明共 6 组按 C++ 反例检验。12 组 C 反例在 C++ 下合法，另 1 组缺少返回值，不作为 TinyCPP 通过项。tests/external/cpp_cases.py 以四种窄整数、四种更新表达式和四种退出路径组合 64 个程序，比较模板下标、引用参数和析构轨迹产生的完整十六进制输出。Clang 对这部分开启优化和 UBSan。布局版使用索引 1 比对运行结果。用例数变化、清单外的跳过、异常退出或行为不一致均使 CI 失败。

### C++17 整数与构建模式

宿主与目标数据模型分离。整数词法保留进制、后缀和分隔符，按 LP64 选择可表示的类型，long long 与 long 在 Itanium 修饰中独立。解析器以 64 位保存立即数，x86-64 视值域选择 32 位立即数或 movabs。常量求值、预处理条件与 static_assert 共用检查，尺寸和枚举值另有 32 位上限。内建 __cplusplus 在命令行宏之前定义。-fsyntax-only 复用完整编译路径，跳过文件写入和链接。tests/cxx17/check.sh 通过 Make 进行双文件构建并与 G++ 交叉链接。


### 静态归档与工程构建

Linux 驱动按 -L 的声明顺序解析 -lNAME 为 libNAME.a，将完整路径记入输入保护列表。链接器读取普通 GNU/LLVM ar，检查成员头、大小、对齐和 ELF64 结构，跳过索引和长文件名表。解析结果借用原始字节直到链接结束。所有普通成员都须是受支持的目标文件。初始需求为 main 或 -nostdlib 下的 _start，后续仅由已纳入对象的可装载节重定位引入需求。按输入顺序处理，每个库内部反复提取到没有新成员为止。跨库循环引用可显式重复库。无需调用系统链接器。

examples/cxx17 使用同一组源码验证 Make 直接链接和 CMake/Ninja 的 STATIC 库构建。CMake 自行探测编译器，示例显式设置 -std=c++17，使用 CTest 执行产物。tests/link/check.sh 另测逆序依赖、无用成员中的重复定义、长文件名、缺失库、损坏输入和输出保护。

### 推导、常量与选择语句

auto 按初始化表达式的类型推导，按值时移除顶层 const 并使数组退化，引用保留数组大小和限定。局部引用用地址槽表示，读取经过 DEREF，绑定的整数临时量存放在当前栈帧。const 与 constexpr 整数常量独立保存在所属作用域的 Arena 中，变量保留可寻址的存储。sizeof 和 alignof 使用目标 unsigned long。if constexpr 检查两个分支的语法和类型，仅生成选中分支。未选中分支内的模板函数调用可延后实例化函数体，尚未实现完整依赖表达式处理。选择语句初始化对象的清理覆盖正常退出、return 与 break。64 位 switch 使用完整立即数比较。预处理先拼接反斜线续行，再切分注释和词法单元，诊断使用逻辑行号。

tests/cxx17/deduction.cpp 和反例分别用 TinyCPP、G++ 和 Clang++ 验证。静态库与多代 CTest 的[首次 Linux 验收](https://github.com/ht9-team/tinycpp/actions/runs/52493480709/job/162397234376)成功，续行和后置 const 接入后，CMake 已能自动探测目标 ABI。测试还核对生成配置的指针宽度。遇到类名与函数同名时，选择语句优先按普通名字查找解析调用，显式 struct 仍可指定类型。

### 自动和静态存储期对象对齐

object_alignment 在声明前读取 alignas，按类型或整数常量确定最强请求。自动对象通过 add_local 和 hidden 分配满足对齐的槽，保留类型的自然对齐和数组步长。接受 0 及最高 4096 的二次幂，拒绝非零且比自然对齐弱的最终请求。若 Function::stack_alignment 超过 16，x86-64 System V 序言用 r11 暂存压入旧 rbp 后的栈地址，对齐 rsp 后再建立 rbp 并将原地址保存到独立槽。栈上传入的参数通过 r11 读取，va_start 从保存槽定位调用方的溢出参数。每条返回路径先恢复原帧基址再执行 leave 和 ret。较小对齐沿用原序言。alignment-lib.cpp 覆盖跨单元递归、隐藏返回指针、按值结构化绑定和页对齐数组，tests/abi/va-arg.cpp 验证含栈参数的可变参数函数。按值结构化绑定对齐的是承载对象。非平凡纯右值通过 INITIALIZE_INTO 在对齐槽上构造，沿用原有作用域析构逻辑。显式引用和类内静态成员上的对齐仍待实现。

全局变量、全局按值结构化绑定和受支持的静态局部标量通过 data_offset 选择节内偏移。Symbol 单独记录显式要求，用于同一翻译单元内的重声明检查。Unit 保存最大对齐，tcppelf.cpp 同时设置 .data 的文件偏移和 sh_addralign，最少 8 字节。内置链接器按节头对齐各输入，最高支持一页即 4096 字节。tests/cxx17/alignment-lib.cpp 和 alignment-main.cpp 分别生成定义和地址观察器，分别通过内置链接器、宿主链接器、G++ 和 Clang++ 对象互换验证。

类定义在 class 或 struct 之后读取 alignas，成员在声明开头读取。class_offset 按字段要求搜索满足空基类地址约束的偏移。类的最终对齐取基类、字段和声明中的最强要求，完整大小向上取整，空类也遵循相同规则。类与字段的上限为 4096 字节。16 字节记录若后八字节全是填充，register_bytes 使它只占用一个传参寄存器。内存传参仍保留完整空间，16 字节参数前若有奇数个栈字则留出一个填充字。参数副本和返回值槽使用同样的对齐。alignment.h 覆盖整数、浮点、寄存器耗尽、继承、数组及类前置声明。按值传入的小型空类和仅含空基类的普通对象不占用寄存器或栈参数字，实参求值和独立形参存储仍然保留。使用小于 -8 的参数序号区分多个空形参，避免与浮点参数重叠。非平凡复制和析构仍走不可见引用。alignment-main.cpp 与 alignment-lib.cpp 在整数参数和栈参数之间穿插空对象，检查有副作用的实参只执行一次。

alignment_end 记录最外层右括号及操作数末尾的省略号。类模板定义暂存对齐表达式，实例化时对同一参数包逐项重放，alignment_argument 取各项中最强的有效值。空包不增加对齐要求。alignment-pack.cpp 检查最强项位于中间或首位的两组类型包，要求结果为 8 和 16。G++ 若恰好返回 4 和 4，脚本单列为参考差异。其他组合仍报错，Clang++ 和各代 TinyCPP 均要求 8 和 16。打包后还要用独立编译器执行该例和双翻译单元布局测试。sizeof、alignof、alignas 共用 type_id 对函数指针、定长行指针和数组引用的解析。行指针保留整行步幅，引用按被引用的数组查询。标准 alignof 仅接收类型，允许数组最外层边界未知，兼容 __alignof 与 __alignof__ 的类型形式。成员类模板保留直接外层的包项和数量。解析对齐说明时先确定出现的包，若同时使用两层则先核对长度，再逐项替换。空包也必须参与长度检查。GNU aligned(N) 和 __aligned__(N) 可用于局部声明前缀，支持与 unused 同列。GCC alignas17.C 的附加驱动检查静态和自动对象地址。gnu_alignment 同时处理字段类型前后的 GNU 对齐属性，同一声明的多个字段共享对齐值。GCC alignas5.C 及 alignment-pack.cpp 检查从基类模板引入的对齐常量及不同实例的字段偏移。更深层的同步展开仍未覆盖。

类内静态数据成员将对齐交给 declarator 和 data_offset，由 Symbol::object_alignment 校验声明与定义。上限与全局对象相同，不改变所属类的自然对齐。alignment-main.cpp 与 alignment-lib.cpp 交叉验证类外标量和数组定义，alignment-pack.cpp 检查内联静态成员。

tests/cxx17/range.cpp 比较实际地址和析构次数。GCC decomp15.C 通过独立入口调用 foo，覆盖按类型指定对齐、标准属性及 GNU unused 属性。GNU 属性只识别 unused 与 __unused__，不会把其他属性一律忽略。

### 数组范围循环与结构化绑定

内建定长数组的范围表达式只求值一次。解析器分配匿名的起止指针，把循环转换为已有的 LOOP 节点，逐轮执行元素初始化后进入循环体。continue 指向指针递增，break 指向循环出口。结构化绑定的隐藏对象保存平凡副本或原始对象的地址，绑定名按字段偏移或元素大小引用子对象。检查数组长度、字段数量、访问权限和 const。暂不支持 tuple 协议、自定义迭代器与非平凡复制。tests/cxx17/range.cpp 覆盖嵌套循环、析构、求值次数和复制隔离。

### 增量构建

驱动从 include 回调记录成功打开的头文件，按首次读取顺序去重，路径保存在独立于预处理器的 Arena 中。-c 配合 -MD 或 -MMD 生成 Make 依赖文件。-MF 选择路径，-MT 设置原始目标，-MP 给头文件添加空规则。默认目标和依赖路径转义空格、井号、美元号等字符。两种模式覆盖相同头文件，因为目前只有相对包含和显式 -I 目录。源码、库和头文件受设备号与 inode 检查保护。依赖文件和目标文件各自通过临时文件重命名提交，两者之间没有跨文件事务。

-M/-MM 走与 -E 相同的预处理入口，丢弃展开文本，仅将依赖规则交给标准输出或文件。默认目标取源文件名并把后缀改成 .o。-MT 和 -MQ 保留各自的转义选择与输入次序，-MF - 也可在 -c -MD 下使用。响应文件展开时，紧跟在 -MQ、-MT、-o 等选项之后的独立值保留开头的 @。扫描模式限单源，拒绝同时选择编译、链接、语法检查或两条依赖输出路径。tests/cxx17/check.sh 对比 G++ 和 Clang++ 的扫描结果，使用 Make 实际重建并运行间接头文件变更前后的程序。

examples/cxx17 的 Makefile 引入生成的 .d，CMake 对未知编译器显式提供 Ninja 依赖参数。远端在独立目录改动间接包含的头文件，检查无变动时无任务、变动时只重新编译库源文件、重新链接后运行结果改变以及还原后恢复。

### SysV 变参读取

带省略号的 constexpr 函数和构造函数沿用普通调用的默认实参提升及槽分配。ConstantEvaluation::invoke 按 ABI 槽找到具名形参。其余实参仅允许出现在变参调用中，逐个求值并保留副作用。没有为常量调用分配 va_list 保存区，执行 va_start 的路径不能成为常量表达式。tests/cxx17/constant-constructors.cpp 对照零个和多个匿名实参、浮点参数、越过寄存器数量的调用及非恒定实参诊断。

C++17 的 [*this] 在构造函数体内复制已初始化字段。copy_part 直接读取固定的隐式对象参数，避免为仍在构造中的对象生成多余的临时别名。对可能带副作用的其他源表达式仍只求值一次。Snapshot 改写原对象后再执行闭包，检查闭包里保存的值不变。

每个 Unit 按需建立唯一的 __va_list_tag[1]，布局为两个 32 位偏移和两个 64 位地址。参数中的数组别名退化为元素指针，保留 C++ 链接名。内建函数按元素类型身份检查游标。va_start 核对最后一个具名形参的局部槽位，按该函数实际分配的通用寄存器、向量寄存器与栈字数初始化。va_arg 对游标表达式只求值一次，通用区每次前进 8 字节，向量区前进 16 字节。达到 48 或 176 字节上限后从共享栈区取 8 字节，再按请求类型加载。va_copy 复用记录赋值复制 24 字节，va_end 保留操作数副作用。

using_list 解析带前导 :: 的导入时临时从全局域查找。为已有全局声明保留一个可重复使用的 ScopeName，命名空间引用原声明，重载集和 C 链接名保持不变。tests/cxx17/using-list.cpp 验证重导出、同名冲突和块作用域。

libc/linux.cpp 的 FormatOutput 共用文件和内存两条写入路径。输入和输出共用 integer_length 解析 hh、h、l、ll、z。format_integer 根据提升后的实参类型读取值，在无符号域计算最小负数的幅值，再按符号、进制前缀、精度及字段宽度依次写出。填充按 64 字节分块，沿用宽度 4096 和精度 1024 的上限。format_bytes 按完整长度累计并检查 int 溢出，输出到缓冲区时最多复制剩余容量减一。vsnprintf 在容量非零时追加终止符，包括截断和格式错误路径。tests/abi/buffer-format.cpp 对照宿主及独立运行时，逐容量检查两侧哨兵、内嵌零、指针和混合变参。GCC nullptr20.C 使用未修改的原入口链接独立运行时。打包时使用 dist 中的独立编译器和运行时重新运行缓冲区示例，逐字节检查两行输出。包内另跑全局 using 和双文件 nullptr_t 示例，避免依赖源码目录的头文件。

libc/linux.cpp 的 vfprintf 使用同一组内建函数读取实参。tests/abi/va-arg*.cpp 在 TinyCPP、G++ 和 Clang++ 之间双向转发游标，覆盖寄存器耗尽、栈上具名参数、窄枚举和副本独立推进。GCC enum12、13 使用默认 C++17 ABI 运行。暂不提供旧版 GCC ABI 选择和对应警告。[聚合变参](../tests/abi/va-records.h) 复用具名实参的 ArgumentSlots 分类。每个对象同时检查通用和向量寄存器的容量，两者任一不足时整个对象按栈对齐传递，保留寄存器供后续参数使用。va_record 从两个保存区按字段所在的八字节块重组结果，或从栈区对齐后复制实际对象大小。三种编译器分别作调用方和接收方，九种组合核对寄存器耗尽次序、复制游标、隐藏返回指针、嵌套调用和 32 至 4096 字节的栈对齐。调用方同时考虑具名和匿名的栈上传值对象，va_arg 先将溢出区游标向上对齐再复制，结果槽也采用对象的对齐。最后一个具名参数可以是非平凡的按值对象，va_start 将其隐式地址还原到形参槽核对。仍拒绝用引用、同名局部变量或字段代替最后的具名参数。匿名参数仍不支持 long double 和需间接传递的类。

### GCC C++17 专项语法调查

[专项脚本](../tests/external/cpp17.py) 按固定提交下载 GCC 14.2 的 852 份原始文件，以子目录和文件名构造唯一键。首组 125 份 cpp1z 原例覆盖结构化绑定、常量条件、选择初始化和求值顺序，详见 cpp17.json。其余组按主题写入各自的 JSON。G++ 与 Clang++ 使用 -std=c++17 -pedantic-errors -w -fsyntax-only，TinyCPP 普通版和独立版使用 -std=c++17 -fsyntax-only。调查比较整份文件的接受情况，未处理 DejaGNU 的预期警告、平台限制或特殊选项。共同拒绝不能证明诊断正确。下载失败、异常退出、超时、双方参考均拒绝而 TinyCPP 接受、两代 TinyCPP 不一致都会导致作业失败。

新增的八份分配用例在 G++、Clang++ 下显式传入 -fsized-deallocation，TinyCPP 使用随包头文件和默认 C++17 模式。sized-dealloc2.C 要求拒绝并检查 TinyCPP 的首条错误，feat-sized-dealloc.C 核对宏值，其余六份使用原始入口运行。aligned-new1、2、5 原例没有释放全部存储，仅在独立进程中检查语义。泄漏判定另用 [storage.sh](../tests/cxx17/storage.sh)、[分配跟踪](../tests/cxx17/new-handler.sh) 和 memory 作业。

[回归清单](../tests/external/gcc-required.txt) 逐项列出两代 TinyCPP 都必须接受的文件。清单缺项、重复、低于脚本规定的数量或丢失任一必过项都会令验证失败。参考编译器出现分歧也不能掩盖退步。gcc-summary.json 分别记录 lost 和 gained，后者列出清单外四方共同接受的候选项。

运行验证与语法调查、原有 539 组运行和诊断对照分别统计。脚本为选定源码直接编译原入口，或另写驱动引入原文件并补齐调用和观察点。gcc-runtime.json 在每次执行后保存明细，作业中途失败也能追溯。gcc-execution-summary.json 和 Actions 摘要按编译器汇总，并标出分歧的上游路径、语法退出码或运行退出码。仅在指定参考编译器出现预期分歧时单独记录，不能计为成功运行。两代 TinyCPP 必须逐例编译并返回指定结果。

### 重载集合

同名函数按形参类型、引用、成员 const 及可变参数标记区分，按值形参忽略顶层 const。候选函数沿 Symbol::overload 链保存。调用先按源顺序解析一次实参，再过滤不可行声明。逐实参比较精确匹配、限定转换、整数提升、普通转换和省略号，要求选中的声明优于所有其他可行候选。访问控制在选择后检查。最终根据胜出函数的 System V 参数布局产生调用节点，引用参数可绑定整数临时值。已支持部分函数模板与成员模板的偏序、用户定义转换和非虚基类转换。复杂重载集的取址推导、列表初始化和模板偏序仍有限制。tests/cxx17/overload*.cpp 与 G++ 双向混合链接，反例与两套参考编译器核对。

### 条件声明与控制流边界

if、switch 的标量条件声明复用初始化语句的作用域。while 使用 SEQUENCE 在每次判断时初始化变量。每个 if constexpr 分支都有独立的作用域标记，goto、case 和 default 不得从外部跳入，允许从内部跳出。该检查在选择生成的分支前建立，即使分支被丢弃也保留跳转诊断。空翻译单元可生成空 ELF 对象，链接可执行文件仍须提供入口。专项调查将 8 个接受用例和 4 个控制流错误的具体诊断纳入回归门槛。

### 整数 constexpr 函数

普通函数生成机器码后释放临时 Arena。整数 constexpr 定义继续生成运行时机器码，另把包含其语法树的 Arena 转交翻译单元持有，直到该次编译结束。ConstantEvaluation 只解释受支持的整数节点。每次调用按参数槽映射到独立栈帧，局部变量和参数使用该帧的槽号，嵌套调用返回就释放。使用现有的目标宽度运算和溢出检查，限制单次求值为 64 层调用和 100000 步。支持 if、循环、break、continue、赋值和递归。读取可变全局、溢出、除零、超限或不支持的节点会使常量求值失败。运行时函数使用 inline 链接规则，尚未实现指针、类对象或 switch 的常量解释。tests/cxx17/constant.cpp 同时执行编译期与运行时调用。

### 内联定义与弱符号

外部 inline 变量、inline 和 constexpr 函数及类内定义以 STB_WEAK 输出。内置链接器在两个弱定义中选首个，强定义优先。弱定义所在对象内部的重定位也查询最终符号表，保证跨文件共享地址。归档内弱定义能满足强引用，未解析的弱引用不触发提取。宿主的 STB_GNU_UNIQUE 在单个静态映像中按弱定义选择。仍不做 COMDAT 节组消重、跨单元定义一致性验证或动态初始化。tests/cxx17/inline*.cpp 覆盖 G++ 双向交叉链接和反序链接，tests/link 另测强弱优先级。属性列表支持常见声明位置与语句起始，限定属性不作为标准属性处理。fallthrough 仅支持紧邻目标标签的空语句。专项调查新增 GCC fallthrough1 和 fallthrough2 两个接受门槛。

### 固定底层类型的枚举

enum class 和 enum struct 保留独立的类型名称与枚举作用域。定义体内按指定整数底层类型求值并检查范围，闭合后枚举项取得枚举类型。赋值、比较、重载、case 和返回值遵循枚举身份，可用 static_cast 显式转换。后端按底层类型的大小和符号扩展，名称修饰仍使用枚举名称。全局 EnumTag 保存首次声明的类型和定义状态。前置声明即确定大小，之后可重复声明，定义必须唯一，省略底层类型按 int 处理。bool 和窄整数的显式值、自动递增均检查范围。枚举项可使用属性，预处理器定义 __cpp_enumerator_attributes 为 201411L。

C++17 直接列表通过 enum_input 先核对源枚举身份，再检查向底层类型转换时的窄化，保留运行时表达式的单次求值。赋值式列表、函数传参和聚合子对象不开放整数隐式转换。默认成员初值按每个对象重放转换。全局、命名空间、类和代码块中的普通枚举共用 enum_specifier。GCC direct-enum-init2.C 必须由两代编译器给出类型不匹配诊断。tests/cxx17/enum*.cpp 对照 G++ 的 1、4、8 字节传参和返回，并覆盖长整型模板实参的唯一命名。

未固定底层类型的枚举在右花括号处汇总最大正值与最小负值。目标平台采用 int、unsigned、long 或 unsigned long 存储，Type 的 enum_promotion 独立记录整数提升类型。转换排名、算术和变参使用提升类型，布局与 __underlying_type 仍读取存储类型。整型直接列表初始化只向固定底层类型开放。匿名枚举使用内部序号，不导出类型别名。嵌套类查找普通枚举项时优先采用本层名称，再沿外层类查找。tests/cxx17/enum-inferred.cpp 和 GCC forw_enum5、constexpr-lambda21 验证范围、名称遮蔽和枚举项中的常量 Lambda。暂不支持同时要求负数和大于 INT64_MAX 的枚举值范围。

Unit 的 member_enums 保留每个类和模板特化的枚举定义及枚举项链的首尾位置。MemberAlias 记录真正的枚举声明，类外补定义时只沿嵌套类和原声明解析，不能通过类型别名另行定义。成员查找只引入普通枚举项，执行访问权限与继承检查，生成无存储的常量节点。通过对象取枚举项仍须先求值对象表达式。GCC enum5.C 验证两种依赖底层类型，forw_enum2.C 和 forw_enum11.C 配驱动检查嵌套声明及成员函数。forw_enum14.C 的 main 返回 LENGTH，运行矩阵将该文件的预期退出码明确设为 12，其余为零，并同时记录实际退出码。

函数体在读取 enum 后区分限定枚举、带底层类型的普通枚举声明和已有枚举类型的变量声明。block_enum_name 以函数链接名、原名和函数内序号生成类型名，ScopeName 保存词法层级。同层重复声明复用类型，内层同名声明获取新的类型身份。block 和 scoped_statement 一并恢复别名、限定名、枚举项和枚举声明链。函数模板实例化时仍为枚举项建立限定名。tests/cxx17/enum-local.cpp 复验同名遮蔽、模板底层类型和释放。tests/repeat.cpp 在变参读取后使内层类型赋值失败，再重编合法输入并逐字节对照 1,000 次。

指定底层类型的普通枚举使用 UNSCOPED_ENUM。定义闭合后在所属命名空间引入第二个可见名称，两个名称共用原枚举类型。重载优先匹配枚举本身，再匹配底层类型。算术、移位和一元运算在重载查找后才提升窄整数。直接列表和显式转换可以构造该枚举，赋值禁止从整数反向转换。x86-64 在转换到 bool 底层类型时检查整个输入值。enum-bool.cpp 单独对照直接转换 0、1、256 和 -2，分别记录两个非零边界值的差异位，TinyCPP 和 Clang++ 必须全部通过。仅 G++ 允许两位同时不同。forw_enum10.C 在 G++ 与两代 TinyCPP 上必须拒绝，Clang++ 目前接受。forw_enum8 和 forw_enum10 都要求 TinyCPP 在实例化时报告底层类型冲突。混合链接程序另用显式 bool 步骤复核。GCC forw_enum1 和 forw_enum3 的执行驱动交叉读写两种形式的名称。

嵌套命名空间内的枚举沿用 ScopeName 的限定键。通过类型别名和 using 引入的枚举从原类型查找枚举项，避免同名变量干扰。Itanium 名称修饰为命名空间各级前缀及参数类型共用一张替换表，优先使用最长的已有前缀。测试中的 wire::rx::Code 和 wire::tx::Code 分别参与重载、同类型参数复用、const 引用与跨文件调用。CI 用 G++ 交叉链接，并从静态包运行两个源文件。

非类型模板形参允许固定底层类型的枚举，按枚举身份和常量值构造实例键，不接受整数或不同的限定枚举替代。自研 type_traits 通过 __is_enum 和 __underlying_type 查询枚举身份及其固定或推导出的底层类型，顶层 const 不改变底层类型。

### 函数模板与返回推导

保存模板的词法位置、可见别名和形参模式。调用时只解析一次实参，按形参模式推导类型或读取显式实参。以模板名和类型组成实例键，独立解析器重放定义，复用普通调用、常量解释和机器码生成。模板体在首次实例化时做语义检查，未实例化的函数体还会检查部分非依赖表达式。普通隐式实例可在本文件生成副本，取地址时见[函数模板的内部链接](#函数模板的内部链接)。实例化深度上限为 16 层。泛型 Lambda 的调用也记录实参包是否展开。if constexpr 未选择的依赖调用解析实参后跳过实例化，避免空包触发缺参诊断。auto 返回值从未丢弃的 return 语句推导，先确定返回类型再允许递归调用。整数 constexpr 可复用此路径。测试见 tests/cxx17/functions.cpp。

### 局部 Lambda

分配独立闭包类型和隐藏栈槽。值捕获可调用复制构造函数，引用捕获保存地址。默认捕获按函数体的词法名字匹配可见局部变量，尚未完成嵌套作用域的完整 odr-use 分析。捕获在创建表达式处初始化，调用复用成员函数接收者和常规 ABI。普通 Lambda 在定义时解析，含 auto 参数的 Lambda 在调用点按实参生成实例。当前支持函数内的标量、引用或类值形参、对象捕获、mutable、显式标量或推导返回类型。tests/cxx17/lambda.cpp 验证值副本、引用更新、立即调用及两种泛型实例。

__builtin_abort 发出对 C 符号 abort 的调用。内置链接器仅在仍有引用时编译最小 Linux 实现，向当前进程发送 SIGABRT，若处理程序返回则退出。此实现不提供完整的信号屏蔽处理。CI 检查真实子进程终止信号，并用四个编译器构建执行 GCC init-statement3 和 init-statement7 两份原始输入，统计仍属于 125 份语法调查。

### 宏实参和替换

预处理器保留实参的原始记号范围与空白标记。普通形参先展开，# 使用原始拼写并转义引号和反斜线，## 仅拼接相邻边界记号并重新词法分析，空实参充当占位符。省略号作为单个记号，__VA_ARGS__ 保留尾部参数间的逗号。替换后再次展开，允许函数宏直接通过对象宏别名调用。头名宏在交给原有 include 回调前展开。宏间接递归和跨多层替换边界的重扫描仍不完整。每个翻译单元最多分配一百万个预处理记号或展开步骤，展开深度上限 64。

tests/pp/check.sh 把直接编译与预处理后重编的对象逐字节比较，运行宏示例并与严格 C++17 模式的 G++ 和 Clang++ 逐行对照，另验证无效拼接、参数形状和未闭合调用的诊断。

### C++17 求值顺序与引用返回

函数、成员和函数模板可声明左值引用返回。符号同时记录指针 ABI 和引用标志，调用处解引用，重声明时区分指针与引用。条件、逗号、前置增减与赋值表达式可保留左值，取地址时只执行一次副作用。反向下标先按源顺序计算，再在寄存器中交换指针和索引。成员接收者和间接调用地址先于参数求值，普通实参之间仍按实现选择的次序求值。

局部 typedef 和 using 别名随语句块退出而恢复，函数指针 typedef 复用字段回调签名。匿名形参参与栈布局和名称修饰，只有省略号的参数列表用 z 编码。tests/cxx17/order.cpp 与 order-lib.cpp 交叉链接验证，另将 GCC cpp1z eval-order4 至 eval-order8 原始文件加入四编译器运行回归。

### noexcept 声明与表达式

函数符号和回调签名保存非抛出标志，声明与定义必须一致。函数模板的异常说明在实例化时计算。C++17 函数指针转换可移除 noexcept，反方向拒绝。noexcept 操作符在解析时检查完整操作数的类型和调用，包括短路分支、接收者和参数，结果折叠为 bool 常量，操作数不生成运行代码。测试见 tests/cxx17/noexcept.cpp。

noexcept 查询识别 throw 和可能抛出的调用。省略异常说明时，析构函数按子对象的析构声明推导，首次声明即默认化的构造函数和赋值运算符按生成的操作推导。

## Linux x86-64 异常传播

用 `tcpp -std=c++17 tests/cxx17/exception-lib.cpp -run tests/cxx17/exception-main.cpp` 检查两个翻译单元。解析器在 CALL、RAISE 和 PROTECTED_BLOCK 保存当前自动对象清理链。try 块和每个处理器建立独立的作用域，禁止通过 goto 或 case 跳入。标量操作数先求值再分配。非平凡类先用 calloc 分配异常，在最终地址构造。对象前 32 字节存放类型匹配表地址、填充偏移和引用计数、指针转换暂存字及析构入口。nullptr 转成员函数指针时后两字同时构成空值。每个活动处理器持有一个引用，重抛先增加传播引用，退出处理器恢复原捕获对象并释放引用，最后一个引用调用 free。

普通对象按原大小加 32 字节申请。对齐超过 16 时额外预留对齐值减一，将对象地址向上取整，头仍紧邻对象。第二个字的高 32 位保存头相对于原始分配地址的偏移，低 32 位保存引用计数。最终释放和构造失败都先恢复原地址。按值 catch 使用与局部变量相同的对齐布局。[异常边界测试](../tests/cxx17/exception-aligned-main.cpp) 用故意错开页边界的存储检查八次申请与原址释放、两侧哨兵和普通 int 的 36 字节申请。

抛出点按源类型布局枚举公开无歧义基类，写入类型描述符重定位与偏移。捕获时从前到后按同一类型身份匹配。对象按子对象偏移取址，指针转换保留空值，nullptr 还可以匹配普通指针和成员指针。不同翻译单元由静态链接器合并弱符号。每个程序共用 `__tinycpp_exception_state_v1` 的待传播和当前捕获两个字，暂限单线程异常。普通路径在可能抛出的调用返回时检查待传播字，保留整数和浮点返回寄存器。

生成器按处理器、清理链、调用参数清理及局部静态初始化保护字共享函数末尾的展开代码。异常入口恢复栈顶，保存异常，清空传播字，回退失败的初始化，逆序执行清理并跳到最近的处理器。未匹配时转交外层作用域或调用方。协变返回跳过异常路径的指针调整。异常逃出 main、noexcept 函数或全局初始化及收尾函数，或在清理时再次逸出，默认以 SIGABRT 终止。无当前异常的重抛也终止。

该调用约定独立于宿主的异常展开器。传播路径须全部用同版 TinyCPP 编译。线程局部状态、完整的标准异常库与宿主 ABI 互操作留待后续实现。

### 非平凡异常对象与构造失败

抛出类对象时，exception_destructor 在定义完整类型的翻译单元生成单参数析构函数，最后一个处理器即使只知道基类，也能销毁完整对象。copy_part 将同类型纯右值的初始化地址重定向到异常存储。构造过程中有其他异常逸出时，Rollback 释放未完成的存储。按值捕获的类参数在进入处理器前复制构造，失败即终止，正常离开时先销毁副本再释放异常引用。函数指针和成员函数指针可以在匹配时移除 noexcept。

constructor_unwind 按声明顺序为普通构造函数记录已完成的基类和成员。展开先销毁局部对象，再逆序销毁这个前缀。函数内部的局部处理器保留已构造部分。构造函数的函数 try 块覆盖初始化列表和函数体，进入处理器前完成清理，处理器自然结束时重抛，禁止显式 return。延迟解析的成员和函数模板保存处理器供定义阶段读取。可用 `tcpp -std=c++17 tests/cxx17/exception-objects-lib.cpp -run tests/cxx17/exception-objects-main.cpp` 检查。

析构函数的函数 try 块按 [except.ctor](https://timsong-cpp.github.io/cppwp/n4659/except.ctor) 将成员和基类的销毁放进保护范围。正常返回和展开共用逆序清理链。先销毁尚未开始析构的子对象，再匹配处理器，进入处理器时不再挂着已销毁对象的清理动作。按 [except.handle](https://timsong-cpp.github.io/cppwp/n4659/except.handle)，处理器自然结束时隐式重抛，析构处理器允许显式 return 结束处理。构造与析构处理器都不应访问已销毁对象的成员。见[跨单元用例](../tests/cxx17/destructor-try-main.cpp)。

### 析构异常说明与嵌套清理

按 [C++17 except.spec](https://timsong-cpp.github.io/cppwp/n4659/except.spec)，未写异常说明的析构函数从潜在构造的子对象推导是否可抛。Parser 在类布局和虚函数覆盖完成后才求值，以便识别后声明的成员和抽象类。nothrow_subobjects 遍历按值成员、数组元素、普通基类和去重后的虚基类，跳过引用和抽象类不负责的虚基类。没有独立析构入口时递归检查子对象。显式异常说明优先，析构函数体内的 throw 不参与推导。覆盖多个基类时，任一被覆盖函数的非抛出约束都必须满足。类外定义重新计算说明并核对声明。显式实例化可以省略说明，写出时必须匹配。

自研 type_traits 用 destructible 从无关调用者的角度检查访问权限、删除定义和默认化析构。引用自身不需要销毁目标。定长数组沿元素检查，未知界数组、函数和 void 不可析构。仅有其他虚函数不影响析构平凡性。用户提供的析构函数和虚析构函数非平凡。可运行 `tcpp -std=c++17 -I libcxx/include tests/cxx17/destructor-spec-lib.cpp -run tests/cxx17/destructor-spec-main.cpp`。CMake [静态库示例](../examples/dispatch) 还检查分开编译的客户能收到校准错误。

x86-64 生成器在发射代码时用 ProtectedScope 临时保存嵌套处理器。return、break、continue 和 goto 可能一次清理多层对象。每到 try 入口已有的清理节点，就退出对应保护范围，同一节点可以结束多层保护。处理完该路径后恢复外层代码生成状态。运行时无需另建作用域栈。can_throw 也在清理链的停止节点结束遍历，避免把外围局部对象的析构算进当前 noexcept 表达式。见[逐项顺序检查](../tests/cxx17/cleanup-scope.cpp)。

### 默认化特殊成员和部分构造清理

[except.spec](https://timsong-cpp.github.io/cppwp/n4659/except.spec) 要求区分首次声明就默认化的函数和类外才默认化的函数。class_bodies 在类布局和默认成员初值就绪后优先处理需要推导的成员。definition 在已选定重载并生成初始化或赋值树之后检查 can_throw，从而沿用实际调用的引用限定、默认实参和转换。成员初值折叠成常量时仍保留原表达式的异常属性。显式异常说明优先。继承构造在未求值上下文只检查初始化，不产生额外的函数入口。用 `tcpp -std=c++17 tests/cxx17/constructor-spec-lib.cpp -run tests/cxx17/constructor-spec-main.cpp` 核对声明、类型检查和运行结果。

[默认实参对照](../tests/cxx17/omitted-argument.cpp) 使用带可抛默认实参的 noexcept 成员构造函数。N4659 [except.spec](https://timsong-cpp.github.io/cppwp/n4659/except.spec) 明确计入子对象初始化的默认实参表达式。[首次对照](https://github.com/ht9-team/tinycpp/actions/runs/53081899804/job/164373373386) 中，G++ 和 Clang++ 都将外层默认化构造函数判为不抛。独立用例在该分支返回 3，避免跨越宿主的 noexcept 边界。仅宿主可记录此结果。TinyCPP 必须判为可能抛出、恰好求值一次并捕获 42，打包后也须返回 0。

按 [except.ctor](https://timsong-cpp.github.io/cppwp/n4659/except.ctor)，copy_fields、initializer 和 fill_defaults 为正在构造的每层对象分别保留已经完成的子对象。guard_subobject 在某一步可能抛出时，把之前的逆序清理链交给 ROLLBACK_SCOPE，然后才登记这一步自身的清理。显式列表和省略的尾部共用同一个前缀。构造函数顶层仍由 constructor_unwind 负责，构造函数体异常时不会重复清理成员。普通赋值不会创建这个前缀。

回退清理不参与构造函数的异常说明。生成器从内向外处理回退，在释放 new 或 throw 分配的存储前完成子对象析构。每层保留当时的 Placement，使消除复制后延迟发射的析构访问最终对象。连续数组元素在相同的处理器、外部清理、目标地址和外层回退下共用析构代码。[0.280.0 的检测](https://github.com/ht9-team/tinycpp/actions/runs/53082592120/job/164375580411)中，128 个元素的数组有 255 处析构重定位，其中 128 处用于正常销毁，127 处供失败路径共用。CI 另用[复制移动](../tests/cxx17/transfer-unwind.cpp)与[嵌套数组](../tests/cxx17/aggregate-unwind.cpp)逐项检查析构地址和顺序。

复杂友元下的可析构性、隐式删除的特殊成员、临时实参在完整表达式末尾抛出、联合体活动成员和跨线程传播仍有缺口。

### decltype 与尾置返回

表达式节点对未加括号的名字和成员保存声明类型及其引用属性。括号去掉该标记，普通表达式按左值和纯右值推导。结构化绑定在实现中借用引用槽，但未加括号的 decltype 取得元素类型。类型别名独立记录引用标记，传参与返回仍用指针 ABI。局部和函数返回的 decltype(auto) 共享这套推导。后置返回和 noexcept 的类型检查临时引入已声明形参，检查完恢复原作用域。模板实例保存绑定所需的别名，以便后续闭包解析。
 
tests/cxx17/decltype.cpp 对照括号、成员 const 限定、数组长度、引用别名和未执行的自增。暂不处理完整函数类型、将亡值、全局引用存储或模板替换失败规则。

### 函数模板的类型与整数实参

两个类型参数按位置独立推导，允许显式给出第一个类型。还支持单个整型或 auto 非类型参数、一个类型加一个 int 实参。整数实参先进行常量求值和窄化检查，再用转换后的类型及 64 位数值区分实例。类模板的 int 实参可以为零或负数，数组声明单独验证长度，等值表达式共用同一实例。直接实参支持加减乘除，较低优先级的表达式需加括号。

if constexpr 未选中的调用仍然替换并检查签名。返回类型确定时，只有在实际使用该实例时才解析函数体。推导返回类型仍需检查函数体。tests/cxx17/template-values.cpp 验证常量递归、后续实际调用、错误形参和不同类型的等值实参。GCC constexpr-if10.C 检查未选中调用中的断言不被实例化。

GCC decomp47.C 触发了泛型 Lambda 数组引用的名称编码缺口。Itanium 数组类型使用 A、十进制长度、下划线和元素类型递归编码，替换表比较数组尺寸，缓冲区预估计入每层长度。tests/cxx17/template-values.cpp 在同一闭包上调用两个不同长度的数组实例，纳入内存检测。新增 decomp5、decomp47 和 decomp48 三份原始运行回归。

### 命名空间与精简算法

命名空间内的 typedef 和 using 类型别名通过 ScopeName::binding 指向对应的 Alias。重放模板时，非限定查找只考虑定义时捕获的别名链中可见的声明。后来重开命名空间时引入的同名别名不会遮蔽先前可见的外层类型。tests/cxx17/using-list.cpp 对比声明前后的类模板布局和函数模板返回值，tests/libcxx/nested.cpp 覆盖先包含 array 再经 string 和 new 引入 cstddef 的顺序。该规则只处理类型别名，仍未实现完整的两阶段名字查找。

具名命名空间支持分层嵌套、C++17 连续限定定义和重复打开。声明头逐段读取原名，先登记父子关系，再进入最内层。非限定查找优先选最近的外层声明，限定查找逐段消费已知名字并保留后续类成员限定。类型、全局对象和函数共用限定名表，using_list 逐项检查限定名，块内导入在退出时恢复。具名命名空间把导入登记为指向原声明的 ScopeName，重开命名空间后仍可访问，不复制存储或生成新链接名。命名空间作用域的别名先查找目标再登记，别名链折叠为同一个目标作用域。重复声明必须指向同一命名空间，不能通过别名重新打开定义。尚不支持块内命名空间别名，也不合并不同命名空间的同名重载集。函数模板记录定义时的命名空间和名字所在位置，仅将定义处改写为具体实例名。普通命名空间函数和变量按 Itanium 嵌套名编码，每层前缀分别占用替换索引。tests/cxx17/namespaces.cpp 与 namespaces-lib.cpp 在两套编译器间交叉链接，覆盖同名隔离、重载、重复指针参数和共享变量。暂不支持匿名和内联命名空间、using namespace、完整名字隐藏规则、ADL 及模板跨编译器 ABI。

libcxx/include 的 algorithm、numeric 和 utility 复用函数模板，范围以首指针和尾后指针表示。sort 对平凡值采用原地堆排序，额外存储为常数。tests/libcxx/algorithm.cpp 检查空区间、重复值、排序后的每种元素计数、相等值的返回地址、反转及累加，并用 G++ 和 Clang++ 自带的标准库运行同一份源码。尚无自定义比较器、完整迭代器特征或通用移动语义。

### 指针范围与容器

对拥有 begin 和 end 的左值对象，范围循环先把对象地址保存到隐藏槽，按顺序各调用一次成员函数。两个返回值须为相同类型的元素指针。随后与数组共用比较、递增、解引用和结构化绑定流程。auto&& 限于折叠为左值引用的情形。tests/cxx17/member-range.cpp 记录接收者与方法的调用顺序，验证 const 重载和拒绝错误的范围。

### 独占所有权和容器扩容

`unique_ptr<T>` 持有一个指针。移动时 release 先清空来源，reset 先替换指针再释放旧对象。`unique_ptr<T[]>` 用数组下标和 delete[]，对象版提供解引用和箭头访问。两种 make_unique 通过类模板选择分配方式。对象走参数包转发，未知长度数组接收元素数并值初始化。实例化返回类对象的函数时复用模板声明的分类，允许首个参数直接写成类型包。类模板的 `X<T[]>` 模式只移除最外层未知界限，保留元素限定符及内层维度。标量转换和同类直接初始化共用 arguments 展开参数包，空包执行值初始化，多个实参在 C++17 下被拒绝。

vector 以容量乘元素大小申请原始空间，超过默认对齐时成对使用带 align_val_t 的分配与释放函数。只对已有元素调用析构函数。扩容追加时，参数可能引用旧元素，先在新缓冲区末尾构造，再迁移旧元素。迁移失败会逆序销毁新前缀、尾元素并释放新缓冲区。reserve 和 push_back 保留分配失败时返回 false 的扩展，push_back 在元素复制抛出 bad_alloc 时同样返回 false。其他元素构造异常向外传播。字符串复制无法分配时抛出 bad_alloc，避免把空串当作成功的副本。仅有可抛移动且无法复制时，已移动的源元素可能改变。

数量构造和 resize 复用 build_tail。数量构造只生成新元素的构造路径，支持不可移动的元素。缩小时逆序析构被移除的元素，保留容量。增长需要换缓冲区时先构造新增元素，允许填充值指向原数组。复制前缀失败时，relocate 撤销新前缀，resize_to 清理尾部和新缓冲区。分配前检查乘法溢出。见 [vector-resize.cpp](../tests/libcxx/vector-resize.cpp)。

remove 和 remove_if 按输入顺序移动保留项，返回新的逻辑末尾，容器自身的长度保持不变。vector::erase 把尾部向前移动后才销毁多余元素，返回删除位置或新的 end。移动赋值抛出时，原来的槽位仍能析构，已经移动过的值可能改变。空区间避免自移动和空指针运算。[AtCoder 回归](../tests/external/dsu.sh) 直接编译上游程序，另用 [分组检查](../tests/external/dsu-groups.cpp) 调用原版 groups，逐对比对成员关系，不依赖分组顺序。

两参数 sort 用 less 调用三参数版本。三参数版本按值接收比较器，堆调整过程通过引用复用比较器。先检查空区间，再计算距离。算法使用原地堆排序，要求随机访问迭代器和严格弱序，不保证等价元素的相对顺序。[排名项目](../examples/ranking) 把两条排序规则写在同一个 lambda 中，单独构建 libvotes.a，客户端只接收整理后的索引。

move_if_noexcept 使用同类型的构造查询。前端在 const T& 和 T&& 两种实参下比较复制和移动构造函数，检查选中函数的访问权限、删除状态、异常说明与省略实参的求值，隐式操作递归查询子对象。查询限这两类传参，不提供任意实参列表的通用 is_constructible。可复制且移动可能抛出时选择复制。[扩容测试](../tests/libcxx/vector-values.cpp) 验证 64 字节对齐、抛出后保留旧空间和别名参数。用 [queue](../examples/queue) 验证所有权跨静态库转移、元素地址和析构次数，入口见 [工具链验证](../tests/cxx17/toolchain.sh)。

tests/libcxx/ranges.cpp 用两套系统标准库和无宿主库的 TinyCPP 运行同一程序，检查空范围、扩容、自引用、排序、累加和字符串修改。

### 构建响应文件

Linux CLI 在选项处理前按顺序展开 @FILE。参数缓冲区归驱动的路径 Arena 管理，遇到 -run 后停止展开。单双引号允许嵌入参数，反斜线逐字转义下一字节。限制 16 层、256 个文件、合计 4 MiB 和 4096 个参数，拒绝 NUL 和未闭合引号。编译输入、头文件及响应文件均受输出覆盖保护。响应文件可能由 Ninja 临时创建，依赖规则不记录它。-U 与 -D 共享顺序列表，预处理器逐项处理。

tests/smoke/check.sh 执行真实编译、链接和传参，覆盖循环包含、硬链接及错误输入。tests/cxx17/check.sh 强制 CMake 的 Ninja 生成器使用响应文件并保留文件，检查编译日志、CTest 和可执行文件逐字节一致性。

### 多维数组及行参数

按声明顺序读取维度，递归从内到外构建数组类型，最多 32 维，总大小仍限 16 MiB。只允许推导最外维。下标和指针步长使用下一层的完整大小。多维数组形参只将第一维调整为指针，局部及参数支持指向数组的指针与数组左值引用。指针转换逐维检查行宽和元素限定符。数组初始化允许省略内层花括号，未给出的元素由原有零初始化补足。

tests/cxx17/matrix.cpp 和 matrix-lib.cpp 交叉验证二维、三维、字符数组、部分行、模板引用与 Itanium ABI。当前不覆盖全部带括号的声明器和任意混合省略的大括号初始化推导。

### 函数式转换与平凡临时对象

对简单类型名区分表达式和声明。标量 T(expr) 允许显式转换，T{expr} 检查整数窄化，空初始化产生零值。平凡记录的 T() 清零隐藏栈槽，T{...} 复用聚合初始化器。成员调用、常引用与结构化绑定复用同一临时对象地址。普通可写左值引用不能绑定到临时对象。测试见 tests/cxx17/temporary.cpp 和 GCC decomp53.C。尚未覆盖非平凡临时对象的完整析构时机、重载构造转换和完整的声明歧义消解。

类模板与函数模板均在定义处记录别名和枚举常量的可见范围，先在调用方解析实参，再在定义环境中建立形参。嵌套调用使用同名 T 时，外层参数不会泄漏到内层定义。

### 类作用域与静态成员

类作用域保留在 Symbol::owner 中，is_static 决定是否生成 this 形参。静态数据不进入 Field 链，静态函数复用普通调用和整数常量解释器。解析类内常量与类外静态数据定义时按所属类查找名字。类名限定访问可直接取得符号，通过对象访问则先求值对象表达式一次，再执行静态访问，保留数据左值。

普通静态数据由类外定义提供存储，inline static 与 static constexpr 数据使用 ELF 弱定义。类名进入 Itanium 嵌套名，静态函数从第一个显式形参开始编码。tests/cxx17/check.sh 组合两种编译器生成的主程序与库，验证共享地址、类外定义、模板实例和访问控制。暂不支持同名静态与实例重载混用、非整数 constexpr 求值、类内非 inline 的 static const 整数初始化、静态动态初始化与析构。

### 平凡结构体按值返回

x86-64 SysV 下，当前整数类聚合不超过 16 字节时通过 RAX 和 RDX 返回。被调函数在执行清理前只复制对象的实际字节数，调用方把寄存器写入按 8 字节向上取整的独立栈槽。更大的结果通过 RDI 传入的隐藏缓冲区返回，this 和显式形参依次后移。这个指针不进入源码参数列表与名称修饰。类定义完成或 auto 返回类型确定后重新分配参数位置。表达式中的结果可用于初始化、常引用、成员访问、范围循环和结构化绑定。

tests/cxx17/return-main.cpp 与 return-lib.cpp 在 TinyCPP、G++ 和 Clang++ 之间交叉编译和链接，另走一次内置静态链接器。覆盖 3、8、12、16、24 字节、递归、跨栈实参、类方法与返回前析构。GCC decomp20.C 验证括号直接初始化的结构化绑定。当前仅支持完整、自然对齐、由整数和指针构成的平凡记录，尚不支持浮点寄存器分类及非平凡复制和移动。

### 引用数据成员

字段布局用一个指针槽保存左值引用。聚合初始化和构造函数初始化列表在该槽中写入地址，访问字段时自动解引用。复制对象和按值解构复制这些地址，const 外层对象不改变被引用对象的可写性。decltype 对引用字段和对应的结构化绑定保留声明的引用类型。缺少绑定或整体赋值时报告错误。局部数据类使用随块退出而恢复的类型别名，避免把同名局部记录登记为全局类型。测试见 tests/cxx17/reference-fields.cpp 与上游 GCC decomp19.C。目前不提供静态存储对象中的引用重定位和完整的临时对象生命周期诊断。

GCC decomp52.C 要求同一声明区域的结构化绑定名与局部类名互斥。类型别名记录所属函数与作用域深度，两种声明顺序都检查。外部调查中，若两套参考编译器都拒绝的输入被 TinyCPP 接受，CI 会保留诊断并失败。

### 类模板实参和同类型偏特化

类模板保存主模板和可选的 X<T,T> 偏特化游标。使用时先将类型、左值引用、限定符、指针和整数实参编码，再比较实参类型及引用类别。匹配后才实例化类体。整数与 auto 非类型实参同时保存数值与类型，匿名形参使用源码无法拼写的内部名。前置声明可用于登记主模板，尚不支持任意不完整实例、一般偏特化模式和偏序。类型特征头提供 value 和 _v 查询，make_pair 按值接收平凡元素。见 tests/cxx17/class-patterns.cpp、tests/libcxx/traits.cpp 和 GCC constexpr-if2.C、decomp40.C。

记录函数模板定义时，先检查简单布尔条件中的裸重载函数名。模板形参同名或之前有可能遮蔽名字的声明时，保留到实例化后按正常作用域解析。这个预检查不等价于完整的两阶段名字查找。GCC constexpr-if15.C 和 tests/cxx17/class-patterns.cpp 分别覆盖非法重载条件和有效遮蔽。

### 常量变量模板

形如 template<class T, T N> 的依赖非类型参数先绑定 T，再按目标整数宽度验证 N。类模板、函数模板和 constexpr 变量模板共用转换、边界检查和实例标识。变量模板的初始化器在首次使用时按定义环境求值，产生有地址的只读对象，inline 实例沿用弱定义。tests/cxx17/class-patterns.cpp 检查等值实参地址、不同实例隔离和窄化错误，tests/libcxx/traits.cpp 对照标准库的 integral_constant、is_same_v、is_class_v 与 is_trivial_v。暂不支持完整的 integral_constant 转换接口。

### 常量对象与成员求值

仅含整数字段的平凡记录可用花括号初始化 constexpr 对象。全局初始化时把目标宽度的值按字段偏移保存在翻译单元中，局部对象从初始化语句中提取同样的值。临时对象的初始化表达式在调用方环境中解释，缺省字段读取零。实例方法的常量调用帧单独记录接收对象，嵌套调用在使用 this 时复用接收对象。无需读取字段的方法可在普通具名对象上常量求值。受现有调用深度和步数限制，暂不支持嵌套聚合、非常量对象字段读取或解释器内的成员写入。入口为 tests/cxx17/constant-members.cpp 和 GCC constexpr-if12.C。

### 返回值的隐式移动

`unary` 给局部自动对象和按值形参的名字标记 automatic_name。即使 ABI 通过指针传递按值形参，仍可参与移动。引用形参、静态变量和结构化绑定不设置此标记。括号保留标记，成员访问、解引用、条件表达式和调用不会继承它。

返回类对象时，return_input 在普通初始化之前选择源对象的值类别。对于不同类，先用临时节点按亡值探测 class_choice，构造函数模板只比较替换后的签名。不可行、有歧义或只绑定左值引用时重试左值。选中右值限定的转换函数或匹配的右值构造后，再执行访问控制和删除检查。不能用删除或私有声明触发回退。对同类和派生到基类的复制，保留已有的子对象和隐藏返回槽处理。

该子集以 [CWG 1579](https://cplusplus.github.io/CWG/issues/1579.html) 和 [P1155R3](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p1155r3.html) 讨论的行为及 GCC、Clang 的 C++17 实际对照为依据。尚未统一 throw 的移动选择、标量目标、volatile 和全部隐式删除规则。GCC move-return1.C 还依赖一元偏特化的前置声明。未完成的偏特化保留 ClassArguments 的 pending_type，补充定义后再按原类型身份完成布局。验证入口见 [conversion-return.cpp](../tests/cxx17/conversion-return.cpp)、[外部样例](../tests/external/cpp17.py) 及 [失败恢复](../tests/repeat.cpp)。

GCC move-return3.C 有意省略 X(const T &) 的定义。两代 TinyCPP 和 G++ 必须直接链接运行。Clang++ 驱动单独补充这个构造函数，若被调用则以 93 退出。报告将此结果记录为 reference-const-copy，不归入成功运行。自研样例把构造函数选择放到最后，先验证模板转发和偏特化完成，只有构造结果恰为 -1 才返回 10。其他退出码和所有链接错误仍令作业失败。

### 回调目标类型与重载取址

静态和非静态普通成员可按不同的显式参数列表重载。declarator 在插入 this 前用 same_parameters 匹配类外定义。mixed_call 和普通调用共用 choose_overload，静态候选的隐式对象不参与优劣比较。没有对象时先用假设的左值排序，若选中非静态函数则报错。只有选中函数才能进入访问检查和调用生成。静态目标通过 sequence_receiver 保留对象表达式副作用。通过 using 引入的普通函数也按各自的对象要求参与排序。GCC 的 template/overload5.C 同时覆盖类内外的非类型模板实参，附加驱动分别调用静态和非静态版本。

按照 C++17 草案 N4659 的 [over.over](https://github.com/cplusplus/draft/blob/n4659/source/overloading.tex) 和 [temp.deduct.funcaddr](https://github.com/cplusplus/draft/blob/n4659/source/templates.tex)，初始化、赋值、返回、已知形参、显式转换和非类型模板实参将目标类型传到 unary。address_signature 提取原型，select_address 比对普通重载，普通函数指针和成员指针分别筛选。显式模板实参列表会排除普通函数。

template_address 复用模板调用的候选与实参绑定，按目标形参和直接返回类型推导。address_match 检查替换后的参数、返回类型和成员限定。候选相同时按参数模式偏序选择，实例化后再核实完整原型及 noexcept 转换。取址不会生成调用。依赖 auto 返回类型仍要解析选中函数的定义。暂未对所有复杂依赖返回模式做反向推导。0.243.0 起普通函数模板和成员函数模板的内部符号包含返回类型模式，链接时请重编译旧有模板对象。

对于 `R C::*`，Pattern 存储固定类或所属类型的形参位置，推导时分开处理所属类和成员类型，保留成员函数的限定。显式转换可在唯一、可访问的非虚基类路径上反向调整接收者。常量求值和机器码均使用带符号位移，虚函数选择值保持不变。运行和跨文件测试见 [methods-address.cpp](../tests/cxx17/methods-address.cpp) 与 [explicit-main.cpp](../tests/cxx17/explicit-main.cpp)。

### 固定类型形参与主模板的成员定义

类和别名模板的前两个形参沿用原有存储，第三个起按声明顺序连接 TypeParameter，最多共 256 个。每个默认实参保存其声明上下文。前置声明与定义按位置合并默认值，default_argument 只绑定该位置之前的实参。ClassArguments 保存展开后的类型和引用限定，每个实参均参与实例名称编码。该扩展不处理三种以上固定类型的偏特化与函数模板推导。

class_member_definition 记录类似 `template<class U> U Box<U>::get() const` 的类外定义。attach_member 对已存在和后续创建的主模板实例分别替换签名，与类内声明核对。调用或取址设置 body_requested，尚未用到的普通函数体仅保留解析位置和名称环境。显式实例化也会触发已有定义。ELF 输出忽略尚未实例化的函数体。这里只支持直接以形参列表限定主模板的具名普通或静态成员，尚未覆盖全部类外成员模板和复杂依赖返回类型。

### 静态数据成员与回调初始化

类外定义与普通成员函数共用主模板的 class_members 链。遇到 `(*X<T>::code)` 时保留返回类型与成员名后的词法位置，按实例重新解析函数签名，包括指针限定、引用返回和 noexcept。attach_member 先核对类内声明，保存初始化器的词法环境。static_object 在求值时请求定义，显式实例化也可以请求已有定义。先使用后定义时，通过 body_requested 补做实例化。定义按弱符号输出，链接后同一特化共享存储。尚未处理所有依赖类型、静态引用、动态初始化顺序及模板参数包。

member_default 使用字段的目标类型选择无捕获 Lambda 的入口。直接函数地址只保存持久符号，局部对象初始化时重新生成取址节点，全局对象记录重定位。工厂调用等表达式按对象重放。这里仅保证同一翻译单元内的默认 Lambda 身份。tests/cxx17/lambda-members-main.cpp 还通过按值回调检查非平凡参数和返回值的移动与析构。

### 用户定义转换与重载排序

限定调用 `Base::operator T()` 通过 base_object 调整接收对象，显式限定会取消该次调用的虚分派。取址表达式 `&C<T>::operator U` 不绑定接收对象，conversion_address 依据目标成员指针的常量与引用限定筛选候选。method_address 检查访问权限和删除状态，保留原函数签名，只在指针类型的副本中去掉隐式对象。实测入口见 [conversion-qualified.cpp](../tests/cxx17/conversion-qualified.cpp)。

conversion_target 用 type_key 编码目标，类内声明和类外定义共用同一标识，显式调用按转换类型及引用限定精确匹配。Unit 的 conversions 链只索引转换函数，普通类和普通调用不需要复制候选声明。输出 ELF 时 linkage_name 复用 write_type 编码 Itanium 的 cv 目标类型，包括 nullptr_t 的 Dn 和带限定的指针。tests/cxx17/conversion-main.cpp 与 conversion-lib.cpp 用三个编译器分别编译并交叉链接。

引用返回用 R 和 O 区分左值与右值，按值返回用 V。引用仍沿用普通函数返回地址的约定。重载排序以被引用的类型和值类别为准，防止把返回 int & 的函数选为 int * 转换。reference_input 在临时量归属判断前寻找可直接绑定的引用，finish_call 生成一次调用和一次解引用。若无法直接绑定，只有常量左值引用或右值引用才尝试创建临时量。局部直接初始化和 static_cast 可选择 explicit 成员。类模板中的转换函数覆盖 GCC cpp1z/elide3.C，运行对照见 tests/cxx17/conversion-arguments.cpp。

standard_rank 处理标准转换。conversion_rank 在标准转换不可行时检查隐式转换构造函数和标量转换函数。conversion_method 根据对象限定、继承关系和结果到目标的标准转换选择成员。比较两个重载时，仅在使用同一转换函数时比较后续标准转换。不同转换函数带来的同级转换保留歧义。访问限制和删除状态由胜出的调用检查。explicit 函数仅在匹配的直接初始化等允许的上下文参与。

constructor_rank 只检查首个实参、默认实参及模板替换后的签名。class_choice 在候选探测和实际调用时共用同一排序，比较构造函数首参和转换函数隐式对象的绑定代价。GCC elide7.C 中，非 const 转换函数的匹配优于增加 const 的构造函数形参。两套参考编译器均拒绝此例，TinyCPP 在选中该转换函数后诊断其已被删除。转换构造期间的显式实参只允许标准转换，避免递归串联两个用户定义转换。implicit_object 为选中的形参创建调用方槽，class_prvalue 与显式临时量共用对象生存期逻辑。按值参数可接管该槽，引用形参在调用后清理，局部常量引用延长对象寿命。tests/cxx17/conversion-arguments.cpp 检查禁止复制的参数、模板构造、返回值、间接调用和析构计数。GCC nullptr33.C 和 nullptr34.C 使用原始入口，分别覆盖经 nullptr_t 到 void * 的转换及 false 的类类型重载。

根据 C++17 草案 N4659 的 [conv.bool](https://www.ece.uvic.ca/~frodo/cppdraft/n4659/html/conv.bool)、[dcl.init](https://www.ece.uvic.ca/~frodo/cppdraft/n4659/html/dcl.init) 和 [over.match.conv](https://www.ece.uvic.ca/~frodo/cppdraft/n4659/html/over.match.conv)，nullptr_t 到 bool 的转换限于直接初始化。tests/cxx17/conversion-bool.cpp 在两种初始化上下文中使用同一个转换函数。TinyCPP 必须拒绝隐式传参，直接初始化和布尔条件则检查结果与调用次数。参考编译器的接受情况独立记录。

pointer_operand 在内建解引用、下标、加减和比较中查找隐式指针转换。转换得到的指针保留元素类型与写权限，继续使用现有的偏移和取址逻辑。重载解引用和下标成员先参与查找。测试区分包装指针的普通字段与真正的转换函数，检查写回和多个目标之间的歧义。

转换函数模板按 [temp.deduct.conv](https://www.ece.uvic.ca/~frodo/cppdraft/n4659/html/temp.deduct.conv) 将目标类型与结果模式匹配。Unit 的 conversion_templates 单独保存这些模式。conversion_signature 使用没有左值属性的目标类型做推导，复用 deduce_call 和已有的类模板实参记录。根据 [over.ics.user](https://www.ece.uvic.ca/~frodo/cppdraft/n4659/html/over.ics.user)，转换模板之后的标准转换必须具有精确匹配等级。对象与结果排序相同时优先普通函数，模板之间用 covers 比较结果模式。apply_conversion 只实例化胜者，类外定义沿用 pending_calls 补全。模板实例使用独立的 $cast 内部名称，避免实例化后被再次作为普通转换候选。

class_input 保留类转换的结果槽。copy_part 将间接返回的初始化转入目标空间，普通寄存器返回沿用现有聚合赋值。tests/cxx17/conversion-arguments.cpp 用禁止复制的 Count 检查按值传递、返回和引用延寿。tests/cxx17/conversion-templates.cpp 对照普通函数优先、指针偏序、类模板实参顺序及延迟实例化。上游 template/conv2.C 和 conv3.C 对照命名调用及普通函数和转换模板的竞争。

当前边界包括任意深度的模板嵌套、转换函数和构造函数竞争时的全部排序、完整的内建运算符候选生成和多重继承下的全部转换排序。逻辑短路、constexpr 和显式布尔转换见 tests/cxx17/conversions.cpp。

### 右值引用和转发

引用类型在符号、形参、别名和局部变量中记录左值或右值类别，表达式另存是否为将亡值。具名 T&& 表达式是左值，decltype 的未加括号名字仍返回声明类型。static_cast<T&&> 对已有对象保留原地址，标量纯右值物化到独立槽。转发引用推导将左值实参绑定为左值引用类型，声明时折叠引用。重载区分引用和常量限定，Itanium 参数使用 O 编码并独立记录替换项。

tests/cxx17/rvalue-main.cpp 和 rvalue-lib.cpp 验证九种编译器组合、内置链接、移动构造、类型特征和泛型 Lambda 转发。精简 utility 只实现接受具名左值的 move 与 forward，当前不提供完整的临时对象析构、隐式特殊成员生成和所有转换序列。

### 成员函数引用限定

解析器在成员函数的 const 和 noexcept 之间读取引用限定，存入 Symbol::ref_qualifier。名称修饰在嵌套名的可选 K 之后写入 R 或 O，不改变隐式对象指针的调用约定。同一形参列表不能混用有限定和无限定的成员。类外定义按限定与声明匹配。

单一候选与重载集合共用 accepts_object。非 const 的 & 要求左值，const & 可绑定临时量，&& 要求右值。同为可行候选时，右值优先绑定 &&。函数体中的 this 是指针纯右值，*this 始终是左值。例如 Cell{41}.named() 在 && 成员体内调用 read()，选择 & 版本。尚未支持指向成员的指针及 volatile 限定。

tests/external/cpp17.py 在相同 GCC 提交的 cpp0x 目录另取 ref-qual1 至 21、ref-qual-mangle1、ref-qual-multi-neg、rv-cast、rv-this 和 rv-this2。沿用四编译器调查逻辑，结果独立写入 references.json。指定负例还需两代 TinyCPP 均报告对应的首条诊断。实际符号通过 tests/cxx17/rvalue-* 的九种混合链接和内置链接验证。

### 对象地址与限定转换

libtcpp.cpp 对没有指令的源文件也检查双下划线。遇到预定义宏的可能前缀就进入预处理器，由词法分析决定是否展开。tests/pp/check.sh 对无头文件输入比较直接编译与 -E 后重编的对象，并检查 -U 与 -D 的顺序。

预处理器在用户 -D、-U 之前定义 __INTPTR_TYPE__ 为 long、__UINTPTR_TYPE__ 为 unsigned long，与目标 include/stdint.h 一致。pointer_cast 读取目标类型、引用类别和操作数。reinterpret_cast 支持对象指针与目标字长整数往返、对象指针间转换及已有对象的引用视图，拒绝指针转窄整数与移除 const。const_cast 要求底层对象类型一致。引用转换沿用原地址，保留目标值类别。转换结果可以继续下标或访问成员。

REINTERPRET 与 CONVERT 共用 x86-64 生成路径，常量解释器拒绝已求值的 REINTERPRET。当前不支持函数指针、成员指针、volatile 和完整的多级限定转换。类型检查不能保证整数恢复的地址有效，也不能保证目标对象的对齐和生命周期。tests/cxx17/rvalue-main.cpp 验证合法对象的指针往返、成员访问和别名，GCC ref-qual17.C 验证原始语法。

### 变长模板实参与 C++17 折叠

Generic 保存尾部参数包的名字和形参种类，Pattern 区分函数参数展开与 C 风格省略号。template_call 将显式指定和推导出的实参依次保存为 PackItem。每项的类型、引用类别或转换后的整数值进入特化键。子解析器为每项创建唯一的类型别名或整数常量，展开后的形参按普通函数规则分配寄存器与栈槽。数量上限为 256，另受既有的名字长度、表达式高度和嵌套深度限制。

arguments 在重载及模板推导之前展开调用实参。fold 拆分最外层省略号，逐项重读 cast-expression，再通过 apply_operator 构造左结合或右结合的普通语法树。带初值的折叠只解析一次初值。空的一元折叠只允许逻辑与、逻辑或和逗号。常量求值和 x86-64 生成沿用现有节点，保留短路、引用写回和逗号顺序。当前没有多包同步展开或完整的未实例化模板语义检查。

tests/cxx17/packs.cpp 对照 G++ 与 Clang++，覆盖多种类型、空包、超过六个整数形参、转发、常量计算和副作用。tests/external/cpp17.py 另取 GCC cpp1z 中的 fold1 至 fold13、fold-ice1、四份 fold-lambda 和 fold-mangle。fold1.C 使用精简 cassert 运行，fold3.C 与 fold6.C 检查指定拒绝原因。未实例化模板被接受不代表其实例化可用。

### 泛型 Lambda 参数包和常量地址

闭包保存外层包的类型名、变量名与各项绑定，显式值捕获和引用捕获逐项生成现有闭包字段。Lambda 自己的尾部 auto 包按调用实参个数展开并逐个推导引用类别，生成的调用方法依然以形参签名缓存。每个函数体当前只有一个活动包，不能同时展开外层和内层两个不同的包。

ConstantEvaluation 以解释器单元间的引用表示整型地址。给 constexpr 函数传入当前求值中的局部整数时，多个引用共享同一个单元，嵌套调用可修改它。读取外部整型常量用只读单元，绑定标量临时量由调用帧持有。空指针解引用、读取非常量全局对象、将目标地址当作整数计算都会使常量求值失败。尚未实现指针返回值、数组地址运算及完整的常量指针比较。tests/cxx17/packs.cpp 同时验证编译期和运行期结果，GCC fold4.C 验证全局整型常量的取址和解引用折叠。

### 模板的多文件构建验收

examples/cxx17/wide.h 中的 sum_words 同时在 main.cpp 与 wide.cpp 实例化。前者直接调用，后者经 library_sum 导出普通函数接口。Make 直接链接对象，CMake/Ninja 通过静态归档链接。CI 在临时副本中只改折叠初值，要求两个构建系统都重编两份源码、重链接后得到指定退出码，恢复头文件后再次运行。函数模板特化目前使用翻译单元内的私有符号，尚未保证不同翻译单元的函数地址相同。

tests/link/check.sh 在同一翻译单元以不同 NDEBUG 状态两次包含 cassert，先核对求值次数，再运行失败断言并检查子进程的 SIGABRT。

### 类模板参数包

类模板和函数模板共用 read_pack、pack_key 与 bind_pack。显式实参按声明转换，依赖于首个类型的整数包逐项检查范围。特化键包括包的起始标记、每项的引用类别和类型，以及非类型参数转换后的值。空包也有独立键。前置声明与定义必须使用一致的参数类别和包位置。

在 Layout<T...>、Numbers<sizeof(T)...> 等可变模板的包位置，解析器逐项重放外层模式。每个成员函数声明分别记录自己的形参包名字，延迟编译函数体时再恢复，展开后的参数复用普通 ABI。仅支持单个尾部包，至多有一个固定首参数。尚未支持向固定形参列表分发包或同时展开多个包。tests/cxx17/class-packs.cpp 对照 G++ 与 Clang++ 验证特化身份、常量、引用写回和空包。

### 类模板全特化与递归类型列表

解析 template<> 类定义时，按主模板的形参规则计算规范化的实参键，立即解析具体类并登记类型，拒绝重复定义和实例化之后的全特化。使用时先查已有记录，再匹配重复类型 X<T,T> 和非空列表 X<Head,Tail...>，最后回退到主模板。裸类名指当前实例，带实参的类名重新查找，允许递归缩短参数包。暂不支持全特化前置声明、任意模式偏序或函数全特化。

非 inline 的静态 const 整数成员在类内求出初值，普通读取可以直接生成立即数，取地址仍引用实体符号。类外定义才分配存储并按类型宽度写入初值。static-main.cpp 与 static-lib.cpp 交叉链接验证负 64 位初值和地址唯一性。GCC 的 variadic11.C 用递归计数决定数组长度，属于 32 份独立变参模板语法调查。

array_expansions 识别标量数组顶层的展开项。省略长度时每个模式对书写项数的修正为包长减一。初始化时复用 arguments 按源顺序重放表达式，再由 initializer 做窄化及长度检查。同步使用类模板和成员模板的包时先核对长度，再逐项绑定。sizeof... 查询、嵌套调用的省略号不参与外层计数。class-packs.cpp 验证空包、复合表达式和模板实例隔离，GCC variadic-init.C 运行上游 main。pack-bound.cpp 保留类内数组推断长度的静态断言，Clang++ 若拒绝，只接受一条带有未知数组边界说明的错误。显式长度、函数内推断长度和空包仍要求三方通过。

### 别名模板与类内类型

别名模板保存等号后的词法位置，在绑定模板实参后重读目标类型。替换结果沿用原类型和引用类别，不产生新记录。MemberAlias 按所属类的标识和名字查询，在类定义和成员函数体内可直接使用，对外限定访问检查可见性。遇到限定名时要先区分嵌套类型与静态成员，再选择声明或表达式路径。暂未实现成员别名模板、完整两阶段查找和替换失败时的候选筛选。

函数模板声明保存形参是否带默认实参。推导只使用调用者提供的值，实例化时由普通形参解析器计算常量默认值。tests/cxx17/class-packs.cpp 验证整数、引用别名、索引序列、嵌套类型和默认包长度。GCC variadic-sizeof3.C 检查声明阶段对包长度默认实参的接受情况。

### 从类模板实例推导尾部包

ClassArguments 以规范化记录名保存主模板收到的首项和尾部包，即使选中了偏特化也保留原始实参。函数模板对 List<T...>、List<Head,Tail...> 和带固定整数类型的 Seq<int,I...> 逐项推导，核对显式前缀并复制剩余项，避免改写先前实例的绑定。随后重新解析完整参数类型并按普通调用检查，防止不同类的等长包互相替代。仅覆盖直接出现在形参类型中的这些模式。

精简 utility 的序列生成器使用内核的 __integer_pack(N)...，只在整型包位置接受 0 到 256 的常量长度。同类型且从零递增的序列按类型和长度编码，无论显式列举还是自动生成都复用同一个实例。普通非连续包仍逐项编码并受符号长度限制。tests/cxx17/class-packs.cpp 验证通过索引序列对数组折叠求和、空序列、最大长度和显式前缀推导。

### 浮点标量和 x86-64 SysV 调用

词法器保留预处理数中的小数点和指数符号。tcppfloat.h 以两个 192 字的无符号整数表示有效数字和分母，把 10 的幂拆成 2 和 5 的幂，归一化后按目标尾数宽度取位，以余数比较执行最近偶数舍入。十六进制字面量使用二进制指数。超出工作区、非零输入舍入到零或上溢时返回诊断。常量单元保存 IEEE 754 位模式，常量解释器在支持的宿主上用 memcpy 转换表示，拒绝除零、非有限结果和超出整数范围的转换。运行时使用 SSE2，普通表达式栈继续使用原始位模式，比较处理无序值。

参数槽 0 至 5 表示通用寄存器，-1 至 -8 表示 XMM0 至 XMM7，6 以上表示共享栈区域。调用前先暂存所有实参，再分别恢复两类寄存器，浮点返回值使用 XMM0。可变参数调用提升 float 并设置 AL，va_start 保存两组寄存器。按值聚合体按下面的规则独立分配两类寄存器。测试用 float-main.cpp 与 float-lib.cpp 在 TinyCPP、G++、Clang++ 三个编译器间交叉链接，另用自研链接器运行。覆盖溢出到栈的混合参数、间接调用、引用写回、默认值及无符号 64 位边界。

局部声明中，分组指针后跟圆括号时按回调签名解析，方括号仍按数组指针解析。函数指针字段、typedef 和直接局部声明共用 callback_signature 和 parameter_slots，调用时检查形参与返回类型。

### 浮点聚合体与可变参数互操作

vector_mask 对不超过 16 字节的自然对齐记录递归遍历字段和数组，按每 8 字节分类。一个分块内整数或指针字段优先于 SSE，避免把 float 和 int 共用的寄存器错分到 XMM。parameter_slots 先检查两个寄存器组是否都能容纳整个对象，再给各分块分配独立槽位。任一组空间不足时整体走栈。返回时分别从 RAX、RDX 和 XMM0、XMM1 取值，大对象沿用隐藏结果指针。

tests/cxx17/float-main.cpp 覆盖两个方向的混合记录、三元素 float 数组、寄存器不足时整体走栈和大记录。tests/abi/float-varargs.cpp 把一项具名浮点形参、九项浮点可变实参以及整数交给宿主 vfprintf，另检查 printf 直接调用，并与 G++、Clang++ 输出逐字节比较。同一输入再由自研链接器和独立运行时编译执行。

### 浮点位模式差分

CI 固定随机种子 170046，按 binary32 与 binary64 分组。每组先对目标位模式生成正负两种符号、十进制和十六进制两种表示，再对 64 对相邻值分别构造精确中点与中点两侧的十进制文本。中点按有效数字最低位的奇偶决定目标，避免通过宿主 double 再解析生成预期。四个编译器分别编译同一输入，链接只负责输出字节的宿主驱动，核对字面量静态数据和 128 对普通区间操作数的四则运算。上游运行验收另增加 GCC 原始 decomp1.C、decomp7.C，覆盖结构化绑定对混合浮点字段的值复制和引用。

### 独立运行时的浮点输出

libc/linux.cpp 的 real_argument 从 XMM 保存区按 16 字节步长取出 double 的 8 字节位模式。寄存器用尽后，和整数参数共用按 8 字节递增的栈游标。decimal_text 把有限值分解成整数尾数和二的幂，通过乘 2 或乘 5 与移动小数点得到精确十进制数，再按最近偶数舍入。%g 根据舍入后的指数切换记法。实现使用 C 区域设置，不读取动态舍入模式。

单个数使用 800 个数位和 1400 字节的输出缓冲。最小二进制指数为 -1074，精确尾数乘 5 的幂后最多 767 位。最大整数部分 309 位，含小数点和 1024 位小数时可放入输出缓冲。符号与补齐单独写入。tests/abi/float-format.cpp 比较宿主与独立链接的输出、返回长度、正负零、无穷、NaN、进位、动态格式与混合寄存器溢出，并检查宽度和精度超限返回值。

复合赋值会复用二元运算的类型推导结果。左操作数保留原始地址表达式，后端只求址一次，对读取值做整数提升和必要的符号扩展，运算结束后按目标类型写回。常量求值器使用相同的计算类型。独立运行时组合 unsigned long 尾数和 unsigned long long 掩码时会走这条路径。

### C++17 条件编译与替代记号

__has_include 在 #if 和 #elif 里收集配对括号中的头名，复用 #include 的宏展开、头名校验和搜索次序。内部 include 回调的输出参数为空时，CLI 检查普通文件是否可打开，立即关闭，不读入内容、不记依赖。没有回调的 C 接口对合法探测返回假，显式包含仍报错。当前沿用普通词法切分尖括号内的路径，未覆盖包含任意特殊标点的头名。

预处理条件按目标 intmax_t 和 uintmax_t 的宽度选择整数字面量类型，并在解析字面量时拒绝浮点。next_pp_token 保留 11 个替代运算符和 6 个双字符记号的原始拼写，供字符串化、拼接和 -E 使用。解析器的 next_token 再转换为主记号。%: 可以单独触发预处理，<:: 后面不是 : 或 > 时按小于号与作用域运算符分词。

### 类型参数之后的非类型模板参数

首个类型之后可写具体整数类型、依赖首参的类型或 auto，单个值和尾包走同一路径。template_value 先求值，再检查目标宽度与符号。auto 按各项独立推导类型，实例键同时编码类型和值。tests/cxx17/class-packs.cpp 覆盖无符号边界、异构类型、别名转发和 64 位函数模板参数。GCC variadic-sizeof4a.C 在两个不同位置向 unsigned 包追加元素，借助类型相等性检查展开后的长度。

浮点对象的 const 限定只禁止写入。普通 const 浮点对象保留初始化存储，声明完成后不向常量求值器暴露可直接读取的值。constexpr 浮点对象保留该值，适用于全局变量、类静态成员和局部变量。

### 一元类模板偏特化与类型特征

解析主模板时保存五类独立的偏特化入口，前置声明上的入口会随定义保留。实例化先查按完整实参编码的已有类型和显式特化。单个类型实参或单项类型包可匹配 T &、T &&、T *、T *const 和 const T。引用按值类别匹配，顶层 const 指针优先匹配 T *const，再考虑 const T。绑定给偏特化的 T 只移除本次匹配的外层，类型键始终包含原始限定。尚未实现任意嵌套模式、volatile 和一般偏序。

精简 type_traits 通过普通模板实现引用、指针、const 判断和移除。tests/libcxx/traits.cpp 用两套宿主标准库接口与自研头文件编译同一组断言。tests/cxx17/class-patterns.cpp 检查定义顺序、显式特化优先级、单项参数包和多项回退。

type_identity 读取别名和模板实参时保留未知的数组外层长度。type_key 区分未知长度、固定长度和元素限定。只有完整元素的未知长度数组可查询对齐，sizeof 和分配仍要求完整类型。is_array 和 is_object 保留原类型类别，引用不会继承其目标的类别。is_signed 和 is_unsigned 仅对算术类型读取目标表示，枚举独立于底层类型。Linux x86-64 目标的 char 和 wchar_t 为有符号，bool、char16_t 和 char32_t 为无符号。

nullptr 的类型是 NULLPTR_TYPE，在 LP64 下大小和对齐均为 8，Itanium 名字编码为 Dn。整数零字面量另留来源标记，避免把值相同的 int 变量当作空指针常量。模板键分开记录 0 和 nullptr。转换到数据成员指针时，常量求值器和 x86-64 后端先计算来源，再写入空偏移 -1。tests/cxx17/nullptr-main.cpp 与 nullptr-lib.cpp 检查按值、引用、重载选择和调用次数。GCC 的 46 份 nullptr 原例另存 nullptr.json。保留未支持的扩展和异常用例，独立执行六份上游 main。普通指针和数据成员指针都只接受整数字面量零或 nullptr_t 的空指针转换，字符零和 false 不能替代整数字面量。

tests/external/traits.py 在 CI 按十九种基础类型、零至两层指针、每层独立的 const 和三种引用形式生成 798 个类型。每个类型检查十八项判断和三项移除操作。另有 42 组数组、void、前置声明类及其指针和引用。预期结果由声明的层次直接构造，G++ 和 Clang++ 使用宿主头文件，两代 TinyCPP 使用自研头文件。另为 32 种函数签名各生成五种指针与引用组合。再加入 36 种数据成员指针和 48 种成员函数指针组合和 156 种类、联合体、常量、指针与引用组合，覆盖非多态虚继承、菱形共享、纯虚函数和虚析构。对这 156 组和另外 32 组析构专项类型分别核对可析构性、析构的异常说明和平凡性。限定和非限定枚举分别按九种底层类型各生成十二种包装，比较枚举身份、整数、算术、类和底层类型。另用六组枚举值范围分别检查十二种包装。指针限定转换另有 48 组，成员函数指针分解有 1,152 组，分别带有或省去两个固定形参，分别检查所属类、返回类型、形参包、异常说明和指针自身的 cv 限定。四方分别对相同的预期执行 34,988 条静态断言，结果随对照制品发布。

### 非虚基类子对象

解析器把直接基类作为无名 Field 排在普通数据成员之前。聚合初始化、对齐和 System V AMD64 参数分类复用字段遍历。普通基类按对齐放置，空基类优先放在偏移零。contains_at 检查候选地址上是否已有同类型子对象，包含间接基类和数组成员。派生类布局分别跟踪完整大小与已占数据末端，平凡无基类对象保留尾部填充。

member_owner 先查本类声明，再沿基类查找。不同来源的同名声明产生歧义。base_offset 区分未找到、唯一路径与重复路径。非静态字段与方法先调整对象地址，静态成员允许多条路径指向同一声明。指针转换由 CONVERT 记录有符号字节偏移，x86-64 生成器在空指针时跳过加法。引用与切片按基类子对象生成 MEMBER。结构化绑定只允许一个声明类提供所有数据成员。__is_base_of 独立检查关系，歧义基类仍属于基类。

tests/cxx17/inheritance-main.cpp 与 inheritance-lib.cpp 分别由 TinyCPP、G++ 和 Clang++ 编译，再交叉链接运行，另经自研链接器验收。覆盖不同寄存器类别的基类、非零偏移、大对象返回、同名隐藏、可变地址与空指针、重复空基类、常量对象和模板实例。GCC variadic6.C 至 variadic8.C 检验依赖基类和静态成员。当前要求完整定义的非虚基类。

### 非虚基类的虚函数

解析类体前跳过方法体和嵌套类，检查是否需要给首个虚函数预留八字节表指针。第一个多态直接基类占据偏移零。其余基类按声明顺序布局，继续检查空基地址冲突和可复用的尾部填充。构造与析构仍按声明顺序和逆序执行。ClassInfo 持有主表、各次基类的表和类的 final 标志，按成员名、参数类型、常量限定和引用限定复用基类槽。覆盖可以加强 noexcept，不能放宽。基类虚函数与覆盖函数的删除状态须一致。纯虚槽决定抽象性。精简 type_traits 提供 is_abstract、is_polymorphic 和 is_final。

构造和复制构造在直接基类完成后、普通字段之前安装本类表。析构入口切回当前类，赋值仅复制字段。每个翻译单元按需创建本地表，每个地址点前两个机器字为到完整对象的有符号偏移和当前类的描述符地址，随后由 ELF 数据重定位填入方法地址。调用表达式保留静态声明用于重载、访问和默认参数，显式限定调用清除槽号。普通调用使用完成参数求值后的 RDI 或隐藏返回缓冲之后的 RSI 作为 this，只求值一次。

每张 DispatchTable 独立复制基类的槽链，继承的调整量相对于原地址点保持不变。覆盖时检查所有匹配的槽，调整量变为当前子对象偏移的相反数。仅覆盖次基类方法时在主表追加新槽。写入时按各表物理顺序放置方法，虚析构占两槽。只需调整接收地址时，VIRTUAL_THUNK 对 RDI 或 RSI 加上常量后尾跳，保留隐藏结果地址、浮点寄存器和栈参数。释放析构入口在调用前同样恢复正确地址。所有生成的函数都计入机器码长度与布局统计。

tests/cxx17/virtual-main.cpp 和 virtual-lib.cpp 分别经三种编译器生成目标文件，九组组合使用宿主链接器，再单独验证自研链接器。宿主关闭 RTTI 和异常。完整 Itanium ABI 和需返回调整的 C 式变参函数待补。覆盖返回值检查区分指针、左值引用和右值引用，要求目标类为可访问的唯一基类，且不会增加所指对象的 const 限定。若返回类正在定义中，逆序字段表中的普通字段不能遮住直接基类。

协变返回的每个槽单独保存从最终实现的返回类型到该槽原始返回类型的固定偏移。多层覆盖逐层累加，不能直接复用需要调整返回值的主表槽。VIRTUAL_THUNK 使用 R11 计数，从末尾向前复制调用方的栈参数，按 SysV 要求对齐后调用原方法。返回时恢复栈，只对非空 RAX 加偏移。固定参数的字数来自 parameter_slots，未知数量的省略号参数无法按此方式转发。tests/cxx17/virtual.h 中的 Reader 和 Panel 分别覆盖累积偏移、同时调整接收与返回地址，并跨越零个、一个和两个栈参数。tests/repeat.cpp 先产生次表及 RTTI 重定位，再故意触发覆盖错误，连续 1000 次核对恢复后 ELF 字节。

虚析构声明按顺序占用完整析构和释放析构两个槽，后续虚函数的偏移相应后移。类完成时给继承虚析构的类补齐缺省覆盖，也处理基类中恰好具有派生类复制赋值签名的虚函数。自动对象清理、基类析构和数组逆序清理直接调用对应入口。解析 delete[] 时保留数组标记，即使元素有虚析构也走计数循环，只在循环后释放一次。标量 delete 先保留一次求值得到的指针，跳过空指针，按第二个槽调用包装函数。包装函数先调用完整析构，再按最终类型选择释放函数。显式 ::delete 在析构前读取虚表中的完整对象偏移，保存首地址，虚调用完整析构后调用全局释放函数。与宿主混合链接只验证普通虚调用，不能混用分配器。虚析构与 has_virtual_destructor 的运行验证见 tests/cxx17/virtual-delete.cpp。

### 虚继承和构造阶段的虚表

类声明保留每条继承边及其访问权限。prepare_dispatch 按深度优先、从左到右的顺序汇总共享基类。finish_layout 在非虚部分之后为每种共享类型放置一次存储。Field::sharing 的负值表示原始虚继承边，正值表示共享区对应的虚表槽号。主基类原有槽号保持不变。has_vptr 也包括仅需运行时偏移的类，is_polymorphic 只看虚函数。

对指针、引用、成员访问和协变结果，先确定共享区，再加区内非虚路径的固定偏移。x86-64 从地址点前第 2 + slot 个机器字取得共享区位移。空指针不读表。虚槽合并时比较最终覆盖函数和接收者所属的子对象，类结束前须消除所有冲突。RTTI 每条路径仍有独立的行，偏移高 32 位为共享区槽号，低 32 位为区内偏移。运行时按实际地址区分重复基和共享基。

table_group 根据完整布局为各个构造阶段建立表。VTT 首字标记完整对象，随后保存各基类使用的子表和当前阶段的虚表地址点。C1 和 D1 先用八字节前缀载入自己的 VTT。C2 和 D2 跳过前缀，从 R10 接收调用者的子表，进入函数时保存到局部槽。最派生类独占虚基构造、初始化参数求值和最终清理。中间类使用自己的覆盖函数和类型身份，仍按完整对象中的实际地址寻找虚基。

这套布局没有复用接近空类的虚基作为主基。构造入口及 RTTI 属于 TinyCPP 内部约定。tests/cxx17/virtual-base-main.cpp 和 virtual-base-lib.cpp 分别用三种编译器独立构建运行，TinyCPP 另交换两个目标文件的链接顺序。非虚继承仍保留九组混合链接回归。

### 显式析构和基类限定名

postfix 逐段解析对象上的基类限定名，先检查继承路径并调整接收地址，最后抑制限定调用的虚派发。base_type 识别通过中间类可见的基类名，保留同名成员隐藏和访问限制。GCC inherit/thunk7.C 同时从全局基类指针和最派生类指针进入覆盖函数，再通过两层限定名选择原始实现。

destroy_named 检查析构名与接收类型一致且参数列表为空。未限定的虚析构表达式使用完整析构槽，限定调用直接进入对应实现。两者都不调用释放入口。没有显式析构符号时，先将接收地址保存在临时槽，再复用 schedule 的逆序清理链，恢复外层清理栈。标量别名的伪析构同样保留接收者副作用。

tests/cxx17/virtual-destroy.cpp 检查定位构造、两种派发方式、隐式成员清理、模板参数与标量别名。GCC inherit/virtual8.C 在连续虚继承的对象后保留 16 字节哨兵。TinyCPP 使用包内 libc/linux.cpp 提供 memset。两代运行均须保持哨兵不变。

### 指针和引用动态转换

类型描述符的三个字分别指向子对象表、自身和类型名。多态类在名字后附加八字节对齐的表，每行记录类型身份、对象内偏移和父行位置，负号表示非公开边，最多 65536 行。重复的基类分别占一行。外部类使用 ELF 弱定义，局部多态类使用本地符号。0.228.0 使用新的描述符名称，旧版目标文件需重新编译。

静态向上转换检查唯一性与访问权限。运行时助手 __tcpp_dynamic 从虚表地址点前两字取得完整对象和当前类型，使用源的静态身份和子对象地址锁定起点。先沿公开路径向上查找包含该源的目标对象。若未找到，要求源公开可达且整个对象只有一个公开可达的目标，包含非公开的重复目标也会造成歧义。指针失败返回空值。引用复用同一路径，__tcpp_checked_ref 在失败时抛出 std::bad_cast。

测试 dynamic-main.cpp 和 dynamic-lib.cpp 分别由三种编译器独立构建并执行。TinyCPP 的两个目标文件还会颠倒顺序交给宿主链接器，检查描述符合并。typeid-main.cpp 检查次基类指向最派生类型。宿主的 type_info ABI 与异常尚未接入。

### typeid 和精简 type_info

编译器用类型编码生成描述符键，忽略顶层 const 和引用，保留指针目标的限定和数组长度。数组逐维移除元素的顶层 const。函数指示符保留函数类型，不执行到指针的隐式转换。类型操作数和非多态表达式直接返回描述符左值。多态泛左值通过对象地址调用 __tcpp_typeid，读取当前虚表的类型槽。普通表达式不执行，恢复解析临时栈与清理链。std::type_info 提供不可复制的只读视图，比较和散列使用进程内合并的身份地址，名称仅用于显示。实现没有宿主标准库的虚析构 ABI。空多态解引用由 __tcpp_typeid 抛出 std::bad_typeid。

引用转换可能早于头文件或位于另一个翻译单元。精简 `<exception>`、引用转换和多态类型查询共用 `__builtin_tcpp_standard_exceptions;` 声明。Parser::standard_exceptions 在独立解析器里加载一次普通 C++ 类定义，复用当前翻译单元的类记录、虚表、类型描述符和异常匹配表。各解析器用前置声明分别引入可见名字，只有 `<typeinfo>` 对调用方公开两种派生类。未捕获异常仍走统一的终止路径。示例见 [跨文件异常测试](../tests/cxx17/exception-rtti-main.cpp)。

### 基类构造与析构

C++17 中类内的 static constexpr 数据成员隐含 inline。array_redeclaration 对单形参或单包类模板的标量数组重声明匹配模板头和限定名，按 member_body 保存的词法位置查找原始静态常量成员。当前仅支持省略数组界限、没有初值、元素类型不依赖模板参数的类外声明，直接复用原成员的存储。形如 Series<I...> 的参数模式保留原始类模板，deduce_call 匹配其身份，candidate_signature 用绑定的参数包还原类型以参与构造函数重载。调用实参中遇到模板实参列表末尾的展开，由内层模板处理。

委托初始化器指定本类时，member_initializer 用当前接收者调用 construct，复用已有重载、访问控制、显式构造和列表窄化检查。Symbol::delegates_to 记录已选目标，沿目标链检查当前翻译单元内可见的循环。定义委托构造函数时跳过基类和成员补齐，常量求值在同一个对象上执行内层调用并恢复外层构造状态。tests/cxx17/constant-constructors.cpp 验证多级委托、仅一次成员默认初始化、构造和析构顺序。空括号选中类内默认化的构造函数时，constructor_args 保留 ZERO_FILL 并将调用标记为 value_initialized，求值器先建立标量零值再执行默认成员初值。无初值的默认初始化不会获得这个标记。有默认成员初值时，C++17 中的非平凡默认构造函数仍须初始化全部标量，缺失的初值不能由零填充代替。delegating.json 记录 GCC constexpr-delegating 系列 3 份原例，其中第 1、3 份验证静态常量及局部运行值，第 2 份检查构造模板委托前后静态数组的地址和内容。GCC constexpr-array15.C 使用原入口，constexpr-array25.C 增加运行期的非零首项并检查其余元素的委托默认值。

构造函数按直接基类和字段的声明序号排序初始化操作。未显式指定的基类调用可用的默认构造函数，若没有用户声明的构造函数则继续初始化其基类。局部派生对象支持默认初始化和嵌套聚合列表。作用域清理按相反顺序执行，显式析构函数先执行自身函数体和字段清理，再逆序析构基类。动态分配的非平凡派生对象及异常展开仍待完善。

Itanium ABI 对完整对象使用 C1、D1，对基类子对象使用 C2、D2。无虚基类时两套入口共享函数体，base_entry 创建单独链接名，ELF 写出前再关联最终偏移、大小与绑定，避免别名参与重载查找或重复计入函数布局。tests/cxx17/base-life-main.cpp 故意打乱初始化列表次序，跨编译器链接基类实现并核对构造、提前返回和析构的事件序列。readelf 另检查入口符号与重定位。GCC decomp49.C 直接运行验证空基类下的值初始化与结构化绑定。

### 基类和构造初始化列表中的包展开

base_pattern 在模板实例化时扫描一个完整的基类或初始化器，区分顶层省略号与模板实参或函数实参内部的省略号。Group<T...> 是单个基类，Box<T>... 则按包长度逐一重放，空包不添加任何子对象。每一项经过 add_base 的完整性、重复基类和布局检查。构造函数首次扫描只记录位置，类完成后按替换得到的实际类型查找直接基类。Box<T>(values)... 同步替换类模板类型和对应形参，复用原有声明顺序和析构路径。

tests/cxx17/base-packs.cpp 对照 G++、Clang++ 检验固定基类、嵌套模板、整数包、别名、空包、子对象偏移与初始化结果。base-life-main.cpp 经跨编译器链接检查包展开后的构造析构调用。仍限单个类模板尾包，不支持多组独立包同步展开。

### 函数类型与回调 ABI

type_id 区分别名和模板实参中的函数类型、函数指针和普通对象。FUNCTION_TYPE 没有对象大小，其签名保存返回类型、参数链、引用种类、异常说明和可变参数标记。函数形参中的函数类型调整为指针。声明与函数别名共用 parameter_pattern 和 expand_parameters，能区分 T... 的包展开与另一个省略号表示的 C 风格可变参数。函数签名比较与模板键均忽略按值参数的顶层 const，保留引用指向类型的 const。

Itanium 名字编码递归写入返回类型、形参和 noexcept，并为函数类型及指针分别记录替换项。tests/cxx17/function-types-main.cpp 与 function-types-lib.cpp 交叉链接，检查重载、相同回调类型的重复使用、引用写回、浮点参数和省略号。GCC variadic14.C 至 variadic17.C 直接检查 typedef、具名和匿名包以及省略号组合。暂不支持函数类型别名中的引用返回、按值返回类、成员指针及所有嵌套声明符。

### 默认成员初值与对象内引用

Field 保存转换到目标类型后的标量常量或同一对象内目标字段的标识。构造函数按声明序号合并显式初始化器与默认值，聚合只补齐未提供的尾部字段，数组逐元素处理。每次初始化重新计算引用目标。普通复制保留原来的引用。成员初值与构造函数的显式绑定共用 member_reference，要求能直接取得兼容对象地址。直接字段可生成静态重定位，基类字段、下标、静态成员、已有引用及函数返回的左值按实际接收对象重新绑定。mutable 字段允许通过 const 对象写入，结构化绑定保留这个例外。常量求值器拒绝直接读取 mutable 字段。

全局引用成员的最终地址交给链接器确定。DataRelocation 记录数据段位置、宿主对象符号及目标成员在对象内的偏移，ELF 写入 .rela.data 的 R_X86_64_64。tests/cxx17/member-defaults.cpp 检查自研与宿主链接器、嵌套对象和数组的地址。tests/libcxx/lifetime.cpp 另测 new[]，GCC decomp11.C 检查不同限定符下解构后的类型。运行时标量表达式保留声明环境与记号范围，初始化时按实际对象地址重新解析。类内 this 绑定到正在构造的子对象，显式初始化与复制跳过重放。PendingDefault 按声明顺序记录词法起点、终点与字段。遇到顶层逗号时区分已知模板实参和下一个声明。类布局和成员签名确定后重新解析并核对终点，此时可引用后声明的方法、字段和完整类大小。递归要求当前类提供尚在解析的默认初值会报错。单个数组最多展开 1024 个需补默认值的元素。

类和数组字段保留完整初值语法，包括区分复制初始化的等号。类构造函数直接接收目标地址，普通聚合和数组由 initializer 生成初始化语句，再用 INITIALIZE_INTO 将槽及其偏移映射到真实子对象。常量构造沿用同一目标偏移。构造函数显式提供数组或聚合列表时也复用该路径。暂不支持为 initializer_list 成员延长临时底层数组的生存期。

对于非变参类模板中由首个类型参数直接声明的类字段，记录初值和构造函数体所在的词法环境。构造重载选择后只解析相应函数体，显式实例化定义会要求全部已保存的构造函数。处理递归调用前清除延迟标记。未实例化的构造函数和基类入口不写入 ELF 符号表。tests/cxx17/check.sh 用 readelf 检查三套编译器生成的对象中只有已选构造函数引用的外部调用。tests/repeat.cpp 复用同一状态，交替编译需要无效默认值与显式提供初值的相同模板特化，失败时要求诊断位置有效、输出为空且统计已清零，恢复时逐字节对照独立状态生成的目标文件。其他依赖形式仍按原路径检查。

### 静态回调表和函数引用

声明中 `int (*fn)(int)`、`int fn(int)` 形参均以指针传递，`int (&fn)(int)` 仅绑定函数左值。表达式保留函数名与指针值的区别，供 decltype、取址和引用绑定使用。调用、下标及成员访问按出现次序解析，因此支持 `handlers.items[i](x)` 和返回回调指针后的直接调用。

命名函数、静态对象及成员地址、字符串字面量可初始化全局指针，复用 .rela.data。tests/cxx17/function-types-lib.cpp 的回调表引用由另一翻译单元定义的函数，链接测试核对重定位类型、目标符号和对象字段偏移。仍未实现基于目标签名选择重载函数地址，直接声明的回调表须写明数组长度。

### 模板默认实参与舍弃分支

TemplateDefault 保存默认实参的声明、起始游标及终止记号位置。类模板的前置声明和定义按位置合并默认实参，第二项使用原声明的首参数名。实例化时，default_argument 在独立解析器中先绑定已知首参，再重放所需的类型或常量表达式。函数模板显式实参和实参推导均优先于模板默认值。特化键只使用最终参数，因此常量变量模板省略参数与显式写出同值共享地址。仍受两个固定参数或一个首参加单尾包的限制。

模板中以包展开形成的依赖调用，在 if constexpr 的舍弃分支中不做实参推导。空包递归终止时也适用。tests/cxx17/template-defaults.cpp 与 G++、Clang++ 比较默认值、别名、声明合并、覆写与递归求和。GCC constexpr-if1.C 用四个编译器编译并运行，另有未舍弃的空包调用作为反例。

### 非类型模板实参中的地址

template_value 将对象和函数的静态地址保存为 Symbol 引用。默认值、普通绑定和包元素共用这条路径。value_key 用参数类型、链接名长度和链接名区分实例，空指针使用零长度。生成代码时按目标符号重建取址表达式，常量求值可以对符号做判等和判空。实例名不含宿主进程地址。

tests/cxx17/template-addresses.cpp 覆盖 template<class T, T *P>、函数指针转发、数组衰减、默认 nullptr 和指针包。拒绝自动变量、成员子对象、字符串字面量和不匹配的函数签名。一般地址常量表达式仍待补齐。GCC constexpr-if37.C 在四个编译器下独立运行。

### 显式实例化与跨文件构建

explicit_instantiation 将类实例化交给原有的 instantiate，按实例记录重复定义。函数形式读取声明的参数表，直接以形参类型参与模板推导，随后对照替换所得的函数类型。不会产生调用代码或进行调用时的隐式转换。函数 extern template 只解析签名，让后续调用保留外部引用。显式定义输出 ELF 弱符号，供另一翻译单元解析。

tests/cxx17/explicit-lib.cpp 与 explicit-main.cpp 由 TinyCPP 分别编译。CI 比较十二个导出和导入符号，按两种目标文件顺序静态链接运行，并和 G++、Clang++ 对照。另用 GCC constexpr-if38.C 检查两个函数指针实例的语法。当前仅支持已有函数签名子集、TinyCPP 自身的实例命名。暂不支持 extern 类模板、普通成员的 extern 实例化或变量模板显式实例化。

### 分离函数模板声明与定义

函数模板前置声明保存固定和依赖类型模式。merge_template 和类模板共享默认实参合并逻辑。调用处首先替换签名并建立目标符号，FunctionBinding 只记录持久化的实参、类型和实例键。定义出现后，substitute_function 在定义的环境内按位置绑定实参，编译仍被需要的函数体。未在本文件定义的实例保留外部引用。extern template 不触发延迟生成。

tests/cxx17/template-forward.cpp 检验定义前调用、匿名和改名参数、指针、默认值及参数包。explicit.h 只声明函数模板，调用方无法通过隐式生成函数体绕过链接检查。前置声明要求明确的返回类型。暂不支持跨声明合并函数形参默认值。

### 可写变量模板和值包

变量模板在首次使用时重放全局变量声明。支持零初始化、等号及花括号静态初始化。对外可见的实例输出弱定义，两个翻译单元对相同特化的读写经链接后指向同一对象。仍受现有全局初始化规则限制，尚无动态初始化和非平凡全局析构。

固定非类型实参与尾部非类型包各自保留转换目标。实例键先写首项的类型和值，再写包。tests/cxx17/state-main.cpp 与 state-lib.cpp 交换链接顺序，核对跨文件地址、写入、实例隔离和两种折叠方向。另用 GCC fold-ice1.C 作为原样语法回归。

### 嵌套 Lambda 的捕获来源

内层 Lambda 先查找当前函数的局部变量，再查找外层闭包的捕获字段。外层按值捕获时，内层引用指向闭包副本，非 mutable 外层的副本保持只读。外层按引用捕获时，构造内层闭包先取出被引用对象。捕获名访问静态成员时无需读取对象存储。带调用的接收者仍求值一次。默认捕获仍使用词法扫描，尚未实现完整的 odr-use 分析。

tests/cxx17/lambda.cpp 验证三层写回、独立副本与带副作用的接收者。GCC constexpr-if25.C 保留原文，另一个翻译单元调用 foo() 并检查返回值等于 1。G++、Clang++、宿主版和独立自举版均需实际链接和运行。

### 类内成员函数模板

Unit 按所属类和名称保存成员模板，Generic 同时记录访问权限、对象限定和定义处的类型与常量绑定。调用时先沿公开基类查找声明，为同一名称保留各个候选，复用函数模板的推导与实例缓存。等完整实参可用后再比较隐式对象、参数转换及模板偏序。显式实例化用声明中的对象限定和参数类型逐个筛选，避免按声明顺序覆盖候选。member_instance 把替换后的声明交给普通成员声明器处理，隐式接收者、基类地址调整、参数槽和函数体沿用现有成员调用路径。用对象调用静态模板时仍保留接收者的副作用。

普通成员与同名成员模板共用 template_call 的实参列表。没有显式模板实参时，把符合条件的普通成员和替换后的模板签名一起排序。非静态候选使用隐式对象的 const 和引用限定比较，普通函数只在所有转换同等时优先。只实例化胜出的模板。GCC init/new9.C 仅做语法验收，因为上游只声明了构造函数和普通重载。自有 Dispatcher 用例补齐构造、经基类指针读取、释放及接收者求值次数的运行检查。

tests/cxx17/member-templates.cpp 对照 G++ 和 Clang++ 检查实例隔离、引用写回、默认值、静态常量调用、私有成员和尾部包。GCC decomp56.C 原文由四个编译器构建运行，覆盖结构化绑定后的调用。普通类的成员模板在类外定义时，function_template 依照所属类、模板头、形参模式和对象限定找到声明，复用其权限与静态属性，并在原位置补入定义。早于定义的调用保存已推导实参，定义出现后按所属类和实例名补生成函数体。member_instance 在类作用域中重放限定名和具体参数。

成员模板的 `Cell<T>&` 模式记录原始类模板，ClassArguments 保留应用偏特化前的实参。deduce_call 核对模板身份后才绑定 T，避免同名但无关的嵌套类混用。GCC ref-qual12.C 检查类外引用限定重载，inherit/using8.C 另配驱动，使用不同模板参数名称补入定义并检查两次调用。成员模板的实例符号包含归一化的参数模式，避免 rank<int>(int) 与 rank<int>(int*) 共用同一实例。tests/cxx17/explicit.h 的两个重载必须分别解析到提供方的弱定义。与旧版成员模板实例链接前须重编全部相关翻译单元。双层模板头见[类外成员定义](../tests/cxx17/nested-methods.cpp)，不同显式形参列表支持混合静态与非静态成员模板。

### 带对象限定的显式实例化

instance_signature 读取显式声明中的参数、const、引用限定和异常说明。matches_instance 用临时符号视图跳过隐藏接收者，按声明核对源语言类型，保留原始 ABI 参数和槽位。成员模板根据限定选择定义，显式实例化普通类模板成员时在已生成的同名成员中查找完全匹配的声明。

GCC ref-qual18.C 覆盖两种成员形式。tests/cxx17/explicit-main.cpp 使用四条 extern 成员模板声明，调用可写左值、只读左值、临时对象及静态函数。CI 对比调用方未定义符号和提供方弱定义，再以两种顺序链接运行。现阶段仍限 TinyCPP 实例名编码与类内模板定义。

### 成员函数指针

常量对象的字段由 ConstantCell 按字节偏移保存。成员函数指针的 callback 为目标符号，value 为接收者的有符号调整量。复制记录或数组元素时一起复制这两个值。构造期间重写同一字段会替换已有单元，避免旧目标的重定位覆盖后写入的空值。resolve_method 读取常量对象字段时排除 mutable、过期对象和构造期间尚未赋值的字段。

fill_defaults 先匹配显式成员初始化，再检查类内默认值。C++17 constexpr 构造函数若遗漏成员指针，在合成空值前报错。聚合列表初始化仍为省略项生成空值。

普通静态初始化与常量构造共用 method_data。写入静态数据时仅非虚方法需要函数符号重定位，虚方法写入槽选择值。类内定义的 constexpr 记录和记录数组复用 literal_record 与 constant_definition。类外冗余声明核对类型与已有定义，省略最外层数组长度时比较元素类型，不再分配空间。类外使用私有嵌套类型须有同一所属类的限定声明。

数组边界扫描和初始化共用 flat_fields 与 scalar_start。当一行只含公开标量字段且以字面量、地址或可识别的标量名开头时，按字段数消费省略花括号的元素。完整记录表达式按单个对象初始化。尚未实现任意嵌套聚合的初始化子句归属判断。跨编译器的 methods-main.cpp 从另一翻译单元取得整条记录，同时核对次基类位移、虚调用和空值。

`int (Counter::*op)(int) = &Counter::add;` 产生 MEMBER_POINTER。member_of 记录声明类，base 是不含隐式对象的 FUNCTION_TYPE。成员取址检查访问权限、删除定义及重载签名。类型比较保留 const、引用限定和 noexcept，仅允许从不抛出转换到可能抛出。类、签名、成员符号一同参与非类型模板实参的实例键。当前只支持同一声明类的直接地址、已知常量和空值作此类实参。

目标为 x86-64 SysV，采用 Itanium 双字表示，大小 16 字节，对齐 8 字节。第一字为非虚函数地址或虚表槽的字节偏移加一，第二字为 this 的有符号字节调整量。空值的第一字为零，比较两个空值时忽略第二字。每个函数末尾按需填充一个 NOP，保证函数边界始终为偶地址。静态存储在 .data 使用方法符号重定位或槽常量，自动对象由 METHOD_VALUE 写入栈槽。按值传参时两个通用寄存器不够就整体走栈，返回时使用 RAX 和 RDX。

`(c.*op)(22)` 对应 METHOD_TARGET。先计算接收对象地址，再对指针求值，从第二字调整 this，按第一字低位决定直接地址或查询虚表。生成器保存调用目标后才开始计算显式实参。method_call 复制参数链并前插接收者，重新分配寄存器和栈槽，大对象返回缓冲在 this 前面。通过指针调用不继承默认实参。代码复用现有前端、链接器和运行时，没有新依赖。尚不处理虚继承和跨多个 using 集合的重载选择。

type_expression 在语句起始位置前瞻 C::*，区分局部声明和函数式转换。常量求值器的 resolve_method 分开传递符号和位移，支持按值形参、局部赋值、条件表达式和函数返回。invoke 先解析常量对象与目标，再通过实际方法的参数槽和函数体求值。空调用、虚调用、无常量函数体或基类路径与位移不匹配会使常量求值失败。动态数组通过现有分配器保留零初始化的尾项，仅为显式给出的指针生成赋值。

tests/cxx17/methods-main.cpp 和 methods-lib.cpp 交叉链接九种组合，再用内置链接器运行。methods-template.cpp 检查重载和模板实例身份。methods-constant.cpp 对照编译期与运行期结果。另有 14 份 GCC cpp0x 成员指针用例写入 member-pointers.json。GCC cpp1z/eval-order3.C 保留原入口，分别检查普通函数和模板中接收者、指针、实参的求值顺序。tests/repeat.cpp 在同一编译状态反复交替处理错误和有效的 const 接收者，比较恢复后的 ELF 内容。

### 数据成员指针

MEMBER_POINTER 保存所属类和字段类型。Itanium ABI 使用有符号字节偏移，首字段为 0，空值为 -1。类型比较、模板键和名字编码保留所属类。词法器将 .* 和 ->* 识别为单独的运算符，优先级介于一元和乘法之间。member_access 先调整公开基类子对象，再对字节地址加上成员偏移量。结果保留对象的 const 和值类别，普通表达式与折叠共用实现。

tests/cxx17/data-members-main.cpp 和 data-members-lib.cpp 由三个编译器各自编译，交叉链接九种组合并额外检查独立链接。GCC fold2.C 与 fold-lambda3.C 仅检查编译接受情况，前者含运行时除零，后者的辅助函数没有定义。暂不支持数据成员指针的一般继承转换和完整的常量对象解引用。

非类型模板参数支持 `template<int Point::*M = nullptr>`、`template<class C, int C::*M>`、`template<class T, T M>` 和自动推导包。依赖类名在实例化时绑定。特化键包含所属类、字段类型和偏移，首字段偏移 0 与空值 −1 分开编码。普通指针转换不会把首字段当作空地址。

常量解释器对 `fixed.*M` 先计算偏移，再匹配接收对象已声明的字段并沿用常量对象的字段读取路径。拒绝空值、可变字段和非常量接收对象。普通 const 成员指针不具备 constexpr 资格。类型特征区分成员指针、引用和指向成员指针的普通指针，空值的非零存储表示不改变平凡性。tests/external/traits.py 用四种编译器配置各验证 1,054 种类型和 9,512 条断言。

### 无名类和舍弃分支的成员访问

无名 struct 和 class 使用翻译单元内的独立类型编号，不向标签表添加可见名字。同一声明中的多个对象共用类型，独立声明即使字段相同也不能互相赋值。无名类型的跨翻译单元名字编码尚未实现。

函数模板实例化中，dependent_receiver 按原始形参模式与当前函数的栈槽识别直接依赖的接收者，跳过隐式 this，并防止局部同名变量被当作形参。仅在 if constexpr 的舍弃分支中延迟普通成员查找、依赖下标和调用运算符的选择及依赖返回值的转换。连续的下标、调用和成员访问会继承依赖标记，括号与方括号中的表达式仍须解析。直接返回形参或其解引用结果时也遵循此规则。实参仍经 arguments 解析，未声明的普通名字仍报错。已选择分支执行完整查找和返回类型检查。暂未覆盖一般嵌套依赖表达式与 template 消歧形式。

tests/cxx17/member-templates.cpp 验证按值、引用、指针接收者和同名遮蔽。GCC constexpr-if22.C 使用原有 main，constexpr-if33.C 另由驱动包含原文并实例化 d<int>()，四种编译器配置均须运行成功。

### Lambda 的无名参数和包展开

无名参数保留类型、引用属性和调用约定槽，不引入可见的局部变量。单独的 void 表示空参数表。尾部无名 auto 包使用内部名字生成独立参数。调用时仍检查实参数量和引用绑定。

Closure 保存定义时的枚举常量、模板值参数以及包展开位置。lambda_method 重放原始记号时恢复相应绑定，折叠表达式中的 Lambda 因此可以逐项引用外层类型、值或捕获对象。Lambda 自己声明参数包时使用自己的展开上下文，暂未支持两个独立包同步展开。tests/cxx17/lambda.cpp 覆盖类型转换、整数包、捕获、错误实参数量和空包。GCC fold-lambda.C 和 constexpr-if26.C 使用各自的原始入口执行。

### Lambda 初始化捕获

`[x = x + 1, &target = pair.x]` 的初始化表达式在外层作用域解析。按值捕获使用 auto 推导，按引用捕获要求左值并保留 const。每个闭包字段的类型和布局保存在翻译单元内，CaptureInit 只存在于创建闭包的函数中。表达式在构造闭包时各执行一次，普通调用、泛型实例化和复制均不会重放初始化表达式。圆括号和直接花括号捕获复用实参展开，展开后必须恰有一项。暂不支持复制列表初始化和完整的隐式捕获分析。

同一作用域可重复声明类型和引用限定相同的 using 或 typedef，供 decltype 对照。tests/cxx17/lambda.cpp 覆盖重命名、原名遮蔽、引用写回、嵌套闭包、可变副本、初始化次数和单项包。tests/external/cpp17.py 另取固定 GCC 修订的 cpp1y/lambda-init.C、1 至 20 和 15a 共 22 份，按 C++17 模式执行四方语法对照。lambda-init18.C 用额外翻译单元定义 bar 并调用 foo，核对两次传参。lambda-init20.C 在两代 TinyCPP 上均须编译运行，参考编译器各自报告是否接受非 mutable 初始化捕获的 decltype 断言，接受时运行。

### 捕获成员函数的接收对象

Closure 保存声明所在的类和可选的对象字段。调用运算符的 ABI 接收者仍是闭包本身，lexical_object 从闭包字段恢复源程序的对象。`[this]` 保存引用，`[*this]` 复制平凡对象。`[=]` 和 `[&]` 隐式使用成员时都访问原对象。嵌套闭包从最近一层已捕获的对象取址或复制，缺少中间层捕获时报告错误。const 对象视图保存在翻译单元内，供返回后才实例化的泛型调用使用。

局部变量和捕获名优先于外层类成员。成员访问按 Lambda 的定义位置检查私有权限，复制对象沿用闭包调用方法的 const 或 mutable 限定。默认捕获依据词法扫描，默认成员初值通过 member_receiver 取得正在初始化的对象。tests/cxx17/lambda-this.cpp 验证原对象地址、副本独立性、嵌套捕获和闭包返回。GCC lambda-this1.C 至 lambda-this8.C 单列语法调查，其中第 4、6、7 份使用额外驱动执行。

### Windows 静态内核验收

portable-core 的 Windows 分支复用 windows-2025 预装的 MinGW-w64，通过 Makefile 的 core 目标生成 libtcpp.a。CI 核对宿主三元组，使用 C11 静态链接 tests/embed.c，检查非系统运行库依赖并实际运行程序。示例将标准输出切换到二进制模式，避免 CRT 的换行转换损坏目标文件。运行器检查输出魔数、位宽、字节序、ET_REL 和 EM_X86_64。Android 仍使用 Linux 运行器上的 NDK 交叉编译。

### 局部初始化列表

自研 `<initializer_list>` 以指向只读元素的指针和 unsigned long 长度表示列表。编译器识别 std::initializer_list 的特化名并核对两个字段的布局。list_literal 通过现有 arguments 展开包，对推导列表要求非空且各元素推导类型相同，再复用类模板实例化。显式列表允许空值和非窄化转换。花括号范围循环沿用 begin 与 end 的单次求值逻辑。

列表的元素在当前栈帧建立隐藏数组，按源码顺序各求值一次。复制列表仅复制指针和长度，元素不会重复构造。类元素按复制初始化规则选择构造函数，同类纯右值直接构造到最终槽位。每完成一项，guard_subobject 便把它加入逆序清理链。构造异常只销毁已完成的前缀。局部变量、直接绑定的引用和范围循环的隐藏引用通过 retain_list 接管整个数组的清理。描述符副本不再登记析构。

临时列表的清理保留到完整表达式末尾。例如 `first({S(42)})->value` 要先读取 value 再销毁 S。后端在整个数组构造成功后才设置栈帧内的活动标记，短路跳过的表达式不会执行析构。正常路径保存表达式结果，异常路径在恢复栈后清理未完成的构造和已完成的临时列表。求值后续实参期间，已完成的类参数暂时加入回滚链。所有参数就绪后由调用节点负责清理。见 [list-lifetime.cpp](../tests/libcxx/list-lifetime.cpp)。暂不支持通用的列表重载排序和为成员保留临时数组。tests/libcxx/initializer-list.cpp 对比三套工具链，负例检查空列表推导、混合类型、窄化和越权写入。GCC lambda-init5.C 在四种配置下使用原始入口运行。

## 函数模板的内部链接

[首轮 GCC 对照](https://github.com/ht9-team/tinycpp/actions/runs/53085967060/job/164386280671) 中，普通版与自举版都在 lambda-generic-static2.C 第 5 行拒绝了函数模板前的 static。按 [C++17 链接规则](https://timsong-cpp.github.io/cppwp/n4659/basic.link)，命名空间作用域显式声明为 static 的函数模板具有内部链接。Generic::internal_linkage 保存这个属性和匿名命名空间的归属。成员的 is_static 单独决定是否需要隐含对象。只有匹配相同重载时，后续定义才会继承前置声明的链接属性。

实例化时恢复定义处的名字导入，在重放函数体以前确定链接属性。这样，局部静态对象和初始化保护字才能与函数一起隔离。内部模板的显式实例化定义和显式特化也留在本文件内，不能用 extern template 将实例交给外部文件提供。翻译单元结束时移除只用于类型查询的未定义内部函数声明，代码或数据仍引用未定义内部函数时给出诊断。

普通外部自由函数模板直接调用时仍可在本文件生成副本。实际取地址时通过弱定义合并实例地址。局部类、闭包和内部对象地址作为直接模板实参时保留本文件的副本。复杂嵌套实参的链接归属和跨编译器模板符号兼容仍有限制。[头文件](../tests/link/static-template.h) 和[链接测试](../tests/link/check.sh) 对照两个源文件的函数指针、静态变量模板、泛型 Lambda、局部状态与保护字，并检查 ELF 的 LOCAL 和 WEAK 绑定。

## 局部静态对象的首次初始化

局部名字由当前作用域的 Local 记录，存储由持久 Symbol 和 ELF 数据节提供。函数链接名加函数内声明序号区分嵌套同名变量及不同特化。外部 inline 定义使用弱符号合并变量与初始化标志。Lambda 定义时保留可见静态名字，不生成捕获字段。延迟实例化仅引用持久存储。

局部静态标量数组通过 static_storage 获取独立存储，复用 declared_value 写入常量元素。仅 constexpr 数组允许编译期读取，普通数组只记录静态地址。static-thread.cpp 检查两个独立翻译单元对同一个 inline 函数内的数组取址及写回。

常量初值和静态地址复用 init_value。动态初值生成 STATIC_INIT，x86-64 对齐的 32 位标志从 0 经 lock cmpxchg 变为 2，完成整个初始化语句块后写 1。其他线程以 pause 等待 1，后续调用只读标志。顺序依赖 x86 的内存模型。初始化失败时，先销毁已构造的子对象，再将标志复位为 0。共用异常清理代码时，必须匹配相同的初始化标志。tests/cxx17/static-thread.cpp 用宿主线程驱动两个独立目标文件，检查所有线程读取同一地址、完整初值和访问计数。tests/cxx17/static-local.cpp 检查作用域、重复调用、指针、泛型 Lambda 和模板特化。

## 局部静态对象与退出顺序

按 [C++17 初始化规则](https://timsong-cpp.github.io/cppwp/n4659/stmt.dcl) 和[终止规则](https://timsong-cpp.github.io/cppwp/n4659/basic.start.term)，只有完成初始化的局部静态对象参加退出清理。若全局构造函数先调用一个含局部静态对象的函数，则全局对象先销毁。若首次调用发生在 main 中，顺序就相反。单凭源文件顺序无法判断这两种情况。

static_record 在最终地址直接构造，列表初始化用 INITIALIZE_INTO 把负槽位映射到静态存储。局部变量和实参临时量仍占用正槽位。这样类数组在失败时可用原地址逆序回退，也无需在栈上复制整个数组。static constexpr 类数组走 constant_definition。常量求值、显式列表、默认构造、对齐、析构中的首次调用和异常重试见[静态数组](../tests/cxx17/static-array.cpp)。

register_static 按需生成一个弱链接栈顶 `__tinycpp_exit_top_v1`。每个登记点在目标数据节中预留两个机器字，分别保存前驱和无参清理函数。局部对象的清理函数由独立的 schedule 链生成，不能引用调用者的自动对象。REGISTER_STATIC 在构造完成之后、发布初始化标志之前用 lock cmpxchg 压栈。跨翻译单元的 inline 函数共享对象和标志，只有取得初始化权的定义发布记录。各线程同时登记不同对象时无需分配内存。

每个需要退出析构的全局对象在初始化末尾压入空回调标记，保留原来的 ELF 终止槽。FINISH_STATIC 先调用 DRAIN_STATICS 逐个取下并调用标记之后的局部回调，然后移除本对象的标记并执行原析构。弹出先于回调，因此析构期间首次完成的新对象会在下一轮被处理。每个相关翻译单元的第一个终止槽负责排空剩余的局部回调，覆盖没有全局析构以及首个全局在构造中初始化局部对象的情况。清理函数以 noexcept 边界处理向外传播的异常。

运行 `tcpp -std=c++17 tests/link/static-exit-lib.cpp -run tests/link/static-exit-main.cpp X`，应得到[逐行输出](../tests/link/static-exit.expected)和退出码 42。[链接测试](../tests/link/check.sh)覆盖静态库、两种链接器、并发登记与宿主启动中途退出。上述顺序保证适用于同版 TinyCPP 生成的对象。其他编译器调用 __cxa_atexit 的顺序无法由本栈统一，跨编译器的异常传播、线程局部对象和内置 std::exit 仍未覆盖。

## 静态初始化列表与常量访问

全局及局部 static 列表通过 list_literal 推导类型和收集元素，store_list 为非空列表分配私有 ELF 数据数组。指向元素的指针使用数据重定位，长度写入描述符的第二个机器字。空列表不分配数组。初值允许可静态求值的标量和地址，元素本身也可引用其他静态对象或字符串。

constexpr 列表的长度与数值元素保存在翻译单元的常量对象中。精简标准库的 begin 与 end 均为 constexpr，求值器执行其函数体。只有描述符首字段需要映射到后备数组。数组及列表的范围循环、反向遍历、指针相减和连续偏移统一使用 array_position。范围循环将描述符绑定一次，空列表的起止位置相同。若函数返回迭代器，临时列表实参在调用者的存储中构造，返回位置不得指向被调函数的临时存储。通用指针常量求值与静态列表的动态初始化仍未覆盖。tests/libcxx/static-list.cpp 由 TinyCPP 和宿主链接器分别链接运行。tests/external/cpp17.py 增加固定 GCC 修订的 12 份 cpp0x/constexpr-initlist 样例，其中第二份保留所有断言并由额外入口遍历求和。

常量函数直接初始化局部列表或范围引用时，bind_list 将后备数组的生命周期绑定到当前作用域。复制已有列表只借用同一描述符。普通临时列表在调用者帧登记，表达式语句、条件和步进求值完成时标记失效。先把临时列表传给返回指针的函数再立即解引用是有效的，保存到下一条语句后解引用会被拒绝。tests/libcxx/check.sh 另测局部作用域和 break 离开范围循环的情形。tests/repeat.cpp 增加一千次跨行读取失败后重新编译合法行指针的循环，逐字节检查 ELF。

空的自动存储列表直接对目标清零，常量求值时不需要表示栈地址。模板形参模式保留名字，定义阶段对最外层 constexpr 内置标量和数组声明检查直接读取固定类型标量形参的情形。依赖类型、复合表达式与嵌套作用域留给实例化处理。GCC constexpr-initlist7.C 必须给出相应诊断，constexpr-initlist11.C 必须能链接运行，11a 的非空自动存储常量列表必须被拒绝。

## 自由函数模板重载与替换

同名自由函数模板由 Generic 的 overload 字段串联。解析完整参数模式后再匹配先前的声明，按模板形参种类、位置和函数参数模式合并前置声明。实例键包含模板头、参数模式和具体类型，保证形参改名和声明顺序不会改变同一实例的符号。该编码仅用于 TinyCPP，使用旧版编译的模板目标文件应重新构建。

template_call 对各候选读取显式模板实参，函数调用的表达式列表只解析一次。deduce_call 为每个候选独立推导，默认模板实参的替换失败淘汰当前候选。candidate_signature 在临时内存中构造参数视图，复用普通函数的转换等级。各参数转换必须都不差，完全相同时先比较是否为普通函数，再对固定类型、指针、引用、重复参数与尾部包进行双向模式匹配。若没有唯一胜者则诊断歧义。胜者交由 substitute_function 重放，函数体错误仍须报告。成员模板继续使用原有对象限定选择路径。任意依赖返回类型、复杂嵌套包偏序、完整两阶段查找和按目标类型选择模板地址仍待实现。

对一元类模板参数，Pattern 记录主模板及内部类型绑定到哪个模板参数。deduce_call 核对 ClassArguments 中的模板身份和引用种类。candidate_signature 用原类型及其引用实例化外层参数类型，避免把 Cell<int&> 当作 Cell<int>&。特化键包含外层模板名，偏序区分一般 T 和特定 Cell<T>。GCC lambda-init12.C 直接运行，lambda-init13.C 只声明了 get()，同形的 writer 自研用例另行验证闭包写回。

tests/cxx17/template-overload.cpp 覆盖未选函数体、默认实参替换、参数求值次数与普通函数竞争。overload-provider.cpp 和 overload-consumer.cpp 以不同顺序声明同一组模板，独立编译并链接。GCC cpp1z/auto1.C 保留原始 main，另附无参模板定义，以链接运行验证实际选择了后备声明。

## 条件重载与值在前的模板

类、别名和函数模板可先绑定一个非类型值，再绑定一个类型。第二实参可显式给出，函数调用可以推导，缺省类型在首参数可见的环境中重放。针对固定整数的类偏特化按主模板参数类型进行转换后匹配，主模板的完整键用于缓存，偏特化体只绑定剩余的类型。

当第二个非类型参数由别名模板给出时，记录别名及实参位置，在取得首个类型参数后重放。候选身份保留条件表达式中的记号，按位置规范化类型参数名。enable_if 和 void_t 使用精简标准库内的普通模板，整数和浮点分类只读取目标类型种类及引用状态。tests/libcxx/sfinae.cpp 验证真假分支、无匹配、重复偏特化和跨类型分派。tests/external/traits.py 同时检查指针层级、限定符、函数及成员指针。现阶段仅处理单个依赖别名作为第二非类型参数类型的情形。

## 从值推导偏特化参数

对于 `template<class T, T N> struct Extract<Number<N>>`，解析器保留内层模板的身份，并在实例表 ClassArguments 中记录经转换的值、类型和静态地址。匹配时先查具体的内层实例，再用其类型和数值重放偏特化。值包另有标志，避免把单个非类型实参当作空包。单值包偏特化仅在恰有一个元素时参与选择。

数组类型标识沿用声明的常量维度检查。`Extract<int[N]>` 匹配元素类型后取外层元素数，并按目标 LP64 的 unsigned long 绑定 T。类型键保留每一维的长度。函数模板返回类型识别单个非类型形参的 decltype，其余 decltype 仍交给类型解析器。暂未实现任意嵌套表达式的反向推导和一般偏特化排序。类内 constexpr 或 inline 静态 auto 数据成员先从等号后的表达式推导标量类型，再复用静态数据定义和初始化逻辑。同一声明中的多个成员必须推导为相同类型。G++ 在 CI 中接受 `inline static auto a=1,b=2L;`，故该例单列两套参考结果并核对 TinyCPP 的具体诊断。

tests/cxx17/nontype-auto.cpp 核对转换后类型、引用写回及值。tests/external/cpp17.py 固定下载 GCC cpp1z/nontype-auto1.C 至 24.C，逐份记录四套编译器的诊断，并为 1、2、8、12、15、19 添加运行驱动。

## 函数模板中的数组引用

形如 `T (&a)[N]` 的形参在 Pattern 中单独记录数组界限。推导阶段核对数组左值、相同 N 的多次出现和显式参数，元素类型不进行数组到指针转换。若形如 `template<class T, T N>`，先处理其他形参对 T 的推导，再在没有其他来源时使用目标平台的 size_t。值在绑定到形参类型前检查可表示范围。依据 [N4659 temp.deduct.type](https://timsong-cpp.github.io/cppwp/n4659/temp.deduct.type) 和 [P0127R2](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2016/p0127r2.html)，直接由界限推导的 auto N 采用 size_t。G++ 在首轮未通过该类型断言，对三套工具链增加独立类型探针，TinyCPP 额外保留静态断言。候选签名和普通声明复用 bounded_array 构造数组，类型键和偏序区分数组与普通引用。

自研 iterator 头仅实现原生数组版本。常量求值传入具名数组时允许绑定引用，未提供虚构的元素值，读取非常量数组元素仍要拒绝。tests/libcxx/array-bound.cpp 核对两种形参顺序、同长数组、显式实参、常量长度、迭代器距离与写回。check.sh 核对不同长度、指针、const 丢失和非常量读取。GCC nontype-auto4.C 保留原始 main，追加模板定义核对三次调用推导的界限和类型宽度。暂不推导带运算的界限或同一声明内的多重依赖维度。

## 嵌套类模板和成员别名模板

Unit 的 member_type_templates 保存成员类型模板，成员函数模板仍由 member_templates 查找。声明时保留所属类、访问权限、外层模板和当时的类型及值绑定。实例化期间，显式限定名沿公开基类寻找声明，非限定名按当前类和外层模板的顺序查找。解析 `typename O::template Rebind<T>` 时，未匹配类型的限定部分退回表达式解析。嵌套类实例键以所属类的完整实例名为前缀，别名模板直接返回替换结果及引用类别。

auto 指针非类型参数记录所需的指针层数，实参经静态地址检查后保留实际指针类型。单值指针偏特化只比较能匹配的层数，优先选择层数最多的模式。该路径不处理一般表达式偏序、成员指针占位符或带 cv 的指针模式。类外定义仍待实现。

tests/cxx17/nested-templates.cpp 覆盖多层模板、别名、访问权限、相同名字的类型隔离、静态成员以及地址读写。GCC nontype-auto5.C、10.C、11.C 另加驱动，验证原始声明在实际实例化后的行为。

## 全局动态初始化与 ELF 启动

对普通全局对象优先求常量值和静态地址。遇到依赖调用或运行时状态的直接初值，前端生成内部无参函数，将表达式的结果存入已分配的对象。constexpr 声明必须在编译期完成。auto 对象沿用推导时解析的表达式，保持闭包类型身份。非局部 Lambda 可以使用初始化捕获，不能使用捕获默认值。

每个初始化函数带有翻译单元内的序号。tcppelf.cpp 仅在需要时输出 SHT_INIT_ARRAY 和对应 RELA，使用 R_X86_64_64 将函数地址写入按源码顺序排列的槽。tcpplink.cpp 按输入顺序预留调用代码，完成节布局和重定位后填入相对位移。每次调用从进程入口栈重取 argc、argv 和 envp，之后按原路径调用 main。无启动代码时拒绝需要初始化表的对象。当前不支持按优先级排序和动态 inline 变量去重。

tests/link/init-lib.cpp 与 init-main.cpp 固定链接顺序，分别由 TinyCPP 和 G++ 编译，四种对象组合分别用内置链接器和系统工具链运行。检查初始化次数、全局副作用、捕获对象、命令行参数、只含静态代码的程序与失败后的输出保留。tests/external/cpp17.py 另执行 GCC lambda-init3.C 和 lambda-init4.C 原例。

## 全局构造与正常退出

普通全局类对象的初始化与清理复用 call、schedule 和已有构造析构逻辑。圆括号声明先判断是否为形参列表，空圆括号仍表示函数声明。每个对象的清理由独立内部函数封装，ELF 写入器将地址按声明顺序登记到 SHT_FINI_ARRAY。没有构造函数但需要清理的对象也会产生终止表。内置链接器逆向填入退出调用序列，使文件间和文件内的顺序均与初始化相反。main 返回后先保存返回值并保持栈对齐，全部清理完成后恢复退出码。

tests/link/lifetime-lib.cpp 和 lifetime-main.cpp 用两种编译器、两种链接器检查构造顺序、带初始化捕获的构造实参、跨对象逆序清理、参数和非零退出码。G++ 互操作使用 -fno-use-cxa-atexit -fno-exceptions -fno-pie。另验只有析构动作的对象。GCC lambda-init10.C 以附加 main 驱动。内置启动代码只在 main 正常返回时遍历终止表。

## 固定数组和嵌套成员的生命周期

needs_constructor 递归区分需要执行构造的类型和只需要析构的聚合。initializer 处理显式列表，fill_defaults 按字段声明顺序合并构造函数初始化列表并补齐省略的成员和数组元素。stored_part 在局部栈槽上减去偏移，在全局符号地址上加偏移。基类使用基类入口，普通字段和数组元素调用完整对象入口。全局聚合的构造动作合并为一条初始化表记录。schedule 依次遍历子对象，把清理动作压到链表头部，已有析构函数的成员清理由其自身负责。

tests/cpp/subobjects.cpp 和 tests/cpp/check.sh 对照 G++ 与 Clang++ 验证多维数组、不足的列表、反序书写的成员初始化、提前返回、循环退出和非法初始化。tests/link/lifetime-lib.cpp 检查跨单元的全局数组与聚合，tests/libcxx/nested.cpp 同时运行精简库和宿主库。单层非平凡数组上限为 1024，子对象递归上限为 64。动态分配嵌套的非平凡对象、异常展开和一般非平凡复制仍未实现。

## 构造函数选择与成员运算符

construct 处理声明、数组元素和聚合字段。表达式复制初始化先排除 explicit 构造函数，再比较候选。复制列表初始化先选最优候选，再拒绝 explicit 结果。缺省元素从空列表复制初始化时同样检查。finish_call 在确定整型和浮点形参后检查列表窄化。花括号调用分配 ABI 槽后恢复实参的源码顺序，后端据此逐个求值并保存，保持接收者在最前。普通圆括号调用保留原求值策略。

成员 ++、--、() 和 [] 复用成员查找、限定符、访问控制、重载选择和返回引用处理。后置自增自减传入 int 零，显式调用保留所给参数。类内声明与类外定义使用内部运算符名，tcppmangle.cpp 输出 Itanium 的 pp、mm、cl、ix。支持相同底层类型的左值引用 C 风格转换和平凡类成员从同类对象初始化。暂不支持任意引用重解释。

tests/cxx17/construct.cpp 检查跨寄存器与栈的七个实参、全局和局部对象以及显式重载。overload.cpp 与 overload-main.cpp 在两套工具链间交换对象文件。tests/external/cpp17.py 将 GCC cpp1z/eval-order11.C 纳入原样编译、链接和运行对照。

## 成员与非成员运算符的共同选择

operator_name 将运算符拼写映射到内部名称。operator_parameters 检查元数、成员限制、后置占位参数和类或枚举操作数。相同拼写的一元和二元运算符共用查找入口，tcppmangle.cpp 根据包含隐式对象的总参数数目区分 Itanium 的 ps/pl、ng/mi、de/ml 和 ad/an。

operator_call 同时考虑左操作数的成员、普通非成员和两侧类或枚举直接所属的单层命名空间。先过滤不可行候选，比较成员与非成员时以临时 OperatorView 表示隐式对象的引用和 const 限定，不改写原声明。候选必须优于所有其他可行项，访问检查在选定后执行。选中后复用 finish_call 的参数转换、返回引用和 ABI 槽。运算符写法下，赋值和复合赋值先求右操作数，移位、逗号和逻辑运算先求左操作数，重载逻辑运算两边都求值。显式调用成员函数时先计算接收者。operator-> 逐层求值，递归上限为 64。

tests/cxx17/operators-main.cpp 与 operators.cpp 交换 TinyCPP 和 G++ 的目标文件，operator-lookup.cpp 对照三套编译器验证枚举、命名空间、继承和副作用。GCC cpp0x/ref-qual6.C 的驱动仅定义右值限定的成员候选，误选非成员会链接失败。尚无模板运算符、内置候选排名、一般关联命名空间集合和命名空间类的跨工具链 ABI。

## 嵌套类、友元和范围循环

普通嵌套类使用所属类标识与短名组合的类型键。MemberAlias 按类保存名称、访问权限和嵌套关系，使类内声明可找到自身与外层类型。类内声明的非成员友元沿用延迟函数体解析，Symbol 上的 FriendAccess 按重载记录授权类。首次由友元引入的函数只有在存在关联实参时才参与选择，匹配的命名空间声明解除隐藏。按值使用尚未完成布局的授权类时，类完成后重新分配参数槽。

range_element 只计算一次范围表达式，先绑定范围对象，再依次求 begin 和 end。两者都是成员名时选成员路径，否则按范围所属的单层命名空间查找自由函数。迭代器和哨兵各有独立类型与栈槽，循环条件、递增、解引用使用独立的表达式节点，避免调用参数链和 ABI 槽互相覆盖。比较结果按条件转换，解引用结果保留引用及可写性。

tests/cxx17/iterators.cpp 检查不同类型的结束哨兵、结构化绑定写回、循环退出、自由函数、嵌套同名类型、类内和类外友元。GCC range-for1.C 与 eval-order10.C 按原样运行。暂不涵盖友元模板、嵌套类前置声明和类外成员定义、完整关联查找、非平凡迭代器的复制与清理。

### 显式默认、删除定义与闭包存储

Symbol 按重载记录 deleted、defaulted 和是否在首次声明后才默认定义。删除函数参与候选排序，选中后诊断，ELF 写出跳过它的基类入口、字符串和符号。类内默认定义与普通函数体共用延迟处理，等类布局完整再生成代码。默认构造和析构复用成员初始化和清理链。复制与移动沿基类、字段和定长数组顺序递归，优先选择子对象声明的对应函数，引用字段复制地址，赋值返回当前对象。数组逐项生成上限为 1024。

局部闭包按捕获发现顺序创建字段，逆序清理。SEQUENCE 记录现有栈槽和临时清理块，命名绑定复用栈槽并把清理责任转交给作用域。立即调用时，后端在清理前保存表达式结果。tests/cxx17/special-members.cpp 用计数器、引用地址和 ELF 符号验收，tests/external/cpp17.py 在四种编译器配置下运行原始 GCC lambda-init8.C 和 lambda-this2.C。

当前默认定义在类完成时生成，尚未按需延迟到首次使用。隐式删除、隐式移动抑制、聚合资格、隐含 noexcept 与 constexpr 推导仍不完整。尚未统一处理嵌套表达式中临时对象的完整表达式边界和异常展开。

### Linux x86-64 上的非平凡类值参数

Parameter::type 始终保留声明中的值类型，重载、decltype、函数指针匹配和 Itanium 名称编码均以它为准。parameter_slots 递归检查复制、移动、析构及成员类型。对调用约定要求间接传递的对象设置 abi_pointer，按一个普通指针分配寄存器或栈槽。仅有用户定义默认构造函数的类仍走原有 SysV 分类，例如只含 double 的 Scalar 使用浮点寄存器。

argument_object 在调用者栈帧构造参数，已有同类型临时对象时直接传其地址。被调方按指针落栈，再解引用为参数名对应的左值。调用方在取得结果后，按本次实参求值的逆序销毁参数，后端在清理期间保存结果位。此路径也用于直接绑定临时对象的引用参数及临时接收者。复杂表达式中的完整表达式边界、隐式删除的全部规则和抛出异常时的展开仍待实现。

tests/cxx17/value-abi-main.cpp 与 value-abi-lib.cpp 分别用 TinyCPP、G++、Clang++ 编译，交叉链接并执行九种组合，另用内置链接器执行本机对象。覆盖第七个整数类参数、浮点寄存器、复制和移动计数、参数地址、函数指针、删除复制构造的纯右值及引用参数。C++17 [expr.call] 允许参数在函数退出或所在完整表达式结束时销毁。测试在函数内验证两个对象同时存活，在下一条语句验证只剩原对象。GCC decomp27.C 原例检查包含非平凡成员的值参数与结构化绑定共享子对象地址。

### 范围与逐轮对象的清理边界

range_element 为绑定的临时范围和迭代器保存循环级清理。declaration 或 decompose 在创建本轮绑定前记录清理链位置。正常落到循环体末尾、continue 和 break 均清理本轮新增的值对象，范围本身在整个循环结束时清理。return 可直接沿当前完整清理链逆序退出。普通 for 初始化声明的生存期仍覆盖整个循环。

按值拆分非平凡类及数组时，先构造匿名对象，再把各名字指向对应字段或元素。同类型纯右值复用现有存储。按值捕获定长数组时，复制每一维的元素，闭包复制沿用同一路径。只读闭包的 const 限定递归传到元素。每维最多展开 1024 个元素，暂不处理变长数组或通用 tuple 拆分。tests/cxx17/range-lifetime.cpp 检查迭代期间存活量、退出后的析构数、引用写回、临时对象延寿和两层数组副本。

### 可复核的 GCC 运行报告和制品示例

tests/external/cpp17.py 的 exercise 统一编译并运行选出的上游用例，逐次写出 gcc-runtime.json。键由上游目录和原文件名组成，inputs 标明驱动或直接编译的源码。每个配置记录编译返回码、执行退出码或超时阶段。lambda-init20.C 和 elide8.C 对语法阶段拒绝该文件的参考编译器单列拒绝状态。elide2.C 只将 Clang++ 的运行期 SIGABRT 单列为参考断言失败。报告保留部分失败结果，已有 CI 步骤无论成功或失败均尝试上传。最终检查覆盖至少 94 个文件及每份文件的四列记录。

Linux 打包阶段复制六组 C++17 示例到 dist/tests/cxx17。切换到 dist 后用 tcpp-standalone 逐一执行，验证打包路径、相对头文件查找、多翻译单元链接和运行。示例只包含自研源码，不随制品分发外部测试集。

### 非平凡类的返回存储

parameter_slots 按大小和 Itanium C++ ABI 的非平凡传递规则决定 Symbol::indirect_return。间接返回时调用者先保留 RDI，this 和普通参数后移。被调函数把返回地址保存在局部栈帧之外的保留槽，RESULT_OBJECT 表示该地址指向的对象。return_object 在局部清理之前初始化结果，退出时在 RAX 返回同一地址。仅用户定义默认或转换构造函数的可平凡传递小对象仍经整数或浮点寄存器返回。

同类型纯右值的 INITIALIZE_INTO 语句只在初始化子树内替换临时对象的栈槽地址。后端按字段偏移访问最终位置，并在离开子树时恢复外层目标。该路径支持嵌套函数返回、条件分支、数组元素和成员对象。按值形参或局部变量参与可移动返回时优先选移动构造，按常量引用返回值副本时调用复制构造。未实现可选 NRVO、完整的隐式移动回退和异常清理。

tests/cxx17/result-abi.h、result-abi-lib.cpp 和 result-abi-main.cpp 检查对象保存的 this 指针、成员偏移、析构次数、返回时的复制与移动、回调、寄存器与栈参数。G++ 和 Clang++ 加 -fno-elide-constructors 排除可选优化的影响，三种编译器交叉链接九种组合，另用内置链接器和打包后的独立编译器验证。拒绝用例覆盖删除的构造与析构、显式转换、引用和错误回调类型。

### 逗号表达式、静态调用与引用成员

sequence_before 将前置表达式放入类纯右值初始化块，保留 result_slot 和清理节点。这样 `Anchor a = (++steps, build(42));` 在 a 的地址上构造一次。带副作用的静态成员接收者也使用这条路径。C++17 中仅有类内显式默认或删除的非 explicit 构造函数、且字段公开的类支持空聚合列表，非空列表尚未完整处理。预处理器提供 __cpp_aggregate_bases，GCC elide5.C 的驱动实际引用条件分支内的对象。

Field::rvalue 保存引用类别。引用字段使用指针存储，读取产生左值，成员名和结构化绑定名保留声明类型。复制含右值引用成员的对象时检查隐式删除规则，移动时保留所指地址。局部聚合的花括号初始化把所绑定类临时量的析构登记到外层清理链，成员本身不析构引用目标。tests/cxx17/reference-fields.cpp 检查逆序析构、写回和非法复制，GCC elide2.C 核对 DR 1697 的构造、调用和析构顺序。当前仍缺少静态引用临时量、跨完整表达式的通用清理和所有引用列表转换规则。

[首次拆分对照](https://github.com/ht9-team/tinycpp/actions/runs/52601576710) 中，直接列表初始化在三方通过。复制初始化时 Clang++ 提前析构，TinyCPP 与 G++ 保留临时对象。默认 G++ 在经临时对象调用静态成员时误选删除的移动构造。交叉链接优先从运行器选择 g++-14，原始 GCC 调查继续用默认 g++。两代 TinyCPP 的语法和执行要求保持一致。

### 标量字段的 constexpr 构造

编译期求值器沿用运行时构造函数的初始化顺序和语句树。ConstantEvaluation::invoke 为构造调用绑定独立的 ConstantObject 和调用者的存储区，只有当前构造帧可以修改自身的直接成员。先初始化的成员可供后续表达式读取，尚未初始化的字段读取失败。求值受既有步数、递归和算术检查限制。成功后全局常量按目标字段宽度写入数据段，临时对象和局部对象保留对应的字段表。

tests/cxx17/constant-constructors.cpp 交叉检查静态断言、临时对象、类外构造定义和运行时按地址读取，并用 readelf 排除初始化表。trivial_assignment 递归检查字段是否可平凡赋值，允许仅有默认或转换构造的类通过赋值重置。GCC constexpr-initlist6.C 由单独驱动写入非默认值，再调用上游 foo 并核对两个字段。暂不支持常量对象指针重定位和用户析构函数参与常量构造。

### 嵌套常量对象和按值返回

非平凡类返回时 RETURN 的第三个子节点保存结果初始化，result_slot 标识目标位置。x86-64 后端先生成初始化，再生成返回和清理。常量求值器执行相同的初始化树，调用帧分别保存接收者、参数与局部对象以及调用方的结果存储。子调用完成时按目标字段偏移复制常量值，避免保留指向已释放调用帧的地址。全局对象按嵌套布局和字段宽度写入静态数据，填充字节保持零值。普通寄存器返回和隐藏结果指针均使用这条求值路径。

临时 initializer_list 的描述符与数组分开求值，调用期数组只在当前求值期间有效。begin 和 end 的读取检查符号偏移，不构造宿主指针。tests/cxx17/constant-constructors.cpp 使用多层对象、按值和常量引用传参、递归构造和地址读取交叉验证。tests/libcxx/initializer-list.cpp 检查参数相关的临时列表。外部测试保留 GCC constexpr-initlist3.C 的原始入口，并用独立驱动实例化 elide6.C 的不可复制成员。尚未覆盖数组字段的通用常量布局、复杂引用别名和通用指针返回。

### 受保护成员和列表初始化

Field、Symbol、MemberAlias 和 Generic 记录三种成员访问级别。查找得到声明类，重载选择后再检查访问。对 protected 非静态成员，grants_access 同时检查派生上下文和对象的静态类型。access_object 只回溯编译器插入的基类子对象节点。取数据成员指针时用源码中的限定类检查权限，指针类型仍使用实际声明类。静态成员与类型别名无需接收对象。tests/cxx17/protected.cpp 配合 check.sh 的反例检查兄弟类、基类引用及类外访问。非公开继承的检查见下文。

列表首项为同类或派生类表达式时，单元素列表直接初始化整个对象。否则复用已解析的首项初始化首字段，避免重复求值。GCC eval-order11.C 检查传值后用花括号初始化两个同类成员时的递增次序，constexpr-initlist4.C 的独立驱动检查空基类初始化与显式整数初值。

### 普通动态分配和独立链接

分配运算符沿用 Itanium 名称 nw、na、dl 和 da。storage 先查类及基类，显式全局限定跳过这一步。global_storage 按需加入普通全局声明，request_storage 记录实际引用的重载。parse_unit 在用户定义全部可见后才用 parse_fragment 补齐缺少的弱定义。遍历待生成的重载，直到包装函数和异常类型新引入的依赖也都有定义。只使用定位构造的程序无需堆分配。用户在另一个目标文件中定义的强符号同样可以覆盖默认实现。tests/cxx17/replace-main.cpp 和 replace-lib.cpp 验证两种链接顺序及四个符号的绑定。静态归档仍按未解析符号抽取成员，需要确保包含替换函数的对象参与链接。

按 [C++17 new 表达式](https://timsong-cpp.github.io/cppwp/n4659/expr.new)，元素对齐超过 16 时，先在字节数之后插入 std::align_val_t，只有找不到可行候选时才去掉它重试。默认实现按需生成弱符号，显式调用也能由程序提供全局替换。各解析片段共享同一枚举类型标识。类内普通释放函数优先匹配对齐形式，然后优先不带大小的重载。标准定位数组直接使用传入地址，不写数组头。[重载用例](../tests/cxx17/allocation-aligned.cpp) 验证大小、地址和逆序析构，[直接调用](../tests/cxx17/allocation-direct.cpp) 验证后置替换。[数组构造失败对照](../tests/cxx17/allocation-aligned.cpp) 区分异常值、逆序析构、未调用释放函数、调用重复及传参错误。两种 TinyCPP 均须通过带大小的释放检查。宿主若只缺少该次调用，单独记录退出码 19。不带大小的对照要求三方均成功。

依照 [C++17 delete 表达式](https://timsong-cpp.github.io/cppwp/n4659/expr.delete)，完整单对象和元素具有非平凡析构的数组优先选择全局带大小重载。平凡析构数组使用无大小重载。数组传入请求的完整字节数，包含计数头。默认带大小版本转发到对应的无大小版本，保留已有的用户替换。显式调用和取址能在未包含头文件时找到隐式声明。定位构造失败时按调整后的形参类型精确匹配，忽略按值形参的顶层 cv。如果匹配到通常的带大小释放函数则诊断。参见[直接取址](../tests/cxx17/implicit-storage.cpp)和[跨单元测试](../tests/cxx17/sized-release-main.cpp)。

显式 `::delete` 经带虚析构的基类指针释放对象时，先读取最派生对象的地址、大小和对齐。多态类型描述符的前三字不变，偏移 24 的高低各 32 位分别记录大小和对齐，名称地址移至偏移 32。旧描述符缺少大小时使用无大小版本。虚析构完成或抛出时，都使用事先保存的布局调用全局释放函数，跳过类内释放函数。[跨文件用例](../tests/cxx17/delete-aligned-main.cpp) 通过多继承的第二个基类观察普通对象和 128 字节对齐的对象。[CMake 示例](../examples/dispatch) 由静态库创建按 64 字节对齐的派生对象，客户端经次基类分别执行普通和全局限定的删除。

[Linux 运行时](../libc/linux.cpp)和[链接器内置分配器](../lib/linux-start.h)依赖 x86-64 的 4096 字节页。每块独占匿名映射，页首存长度，返回地址与页首相距 16 到 4096 字节。free 和 realloc 将地址减一后向下取整找回映射，扩容失败保留旧块。aligned_alloc 拒绝零对齐、非二次幂、超出一页和大小非整数倍的请求。默认对齐 new 对任意合法字节数先检查溢出，再向上取整。测试通过 mincore 核对回收页。若程序定义了分配器家族的任一函数，链接器不再补入内置实现。

0.248.0 起单对象直接使用分配器返回的指针，升级时必须重编分配方与释放方。普通数组保留 16 字节计数头。元素对齐超过 16 时，头部扩至元素的对齐值，行数始终放在首个元素前 16 字节处。行数和总字节数分别保存在隐藏槽中，乘加不得超过 LP64 的 PTRDIFF_MAX。无效长度在调用分配器之前抛出 std::bad_array_new_length，非抛出重载则返回空指针。deallocate 为数组恢复原始地址，类内同时有两种普通释放函数时优先选择不带大小的重载，只有带大小的重载时传入完整分配大小。即使对象平凡初始化、没有运行期回退代码，new 表达式仍检查匹配释放函数的可访问性。此时只查找声明，不引入释放调用。delete 空指针不调用析构或释放。数组不能跨用不同编译器的存储布局。

若有未解析的 malloc、calloc 或 free 且没有外部分配器定义，tcpplink.cpp 按需编译 lib/linux-start.h 中的整套分配函数，以 mmap 和 munmap 分配与回收匿名页。-nostdlib 禁用此路径。普通全局单对象分配通过 calloc 请求至少一个字节，默认对齐扩展分配使用 aligned_alloc。默认 nothrow 入口捕获分配函数抛出的异常，构造异常仍向调用者传播。异常对象自身无法分配时仍会终止。

[默认分配函数](https://timsong-cpp.github.io/cppwp/n4659/new.delete.single)每次失败都重新读取 std::new_handler，空值抛出 std::bad_alloc，否则调用处理函数，正常返回后重试。[测试](../tests/cxx17/new-handler-main.cpp) 覆盖替换、清除、抛出派生异常、nothrow 和对齐取整溢出。get/set 和当前回调指针按需生成弱定义，包含头文件的客户端与仅使用 new 表达式的库共享同一槽。x86-64 上自然对齐的指针读取为单条加载，写入由内建 EXCHANGE_POINTER 生成带隐式锁的内存 xchg，返回被换出的旧值。[并发驱动](../tests/cxx17/new-handler-thread.cpp) 核对八个调用者和最终值形成的完整集合，混用宿主和 TinyCPP 调用并检查最终可执行文件中的交换指令。该同步只覆盖处理函数的注册和读取，异常传播仍为单线程。

构造阶段由 ROLLBACK_SCOPE 包裹，分配和保存首地址在进入保护范围前完成。Generator::guarded_init 与异常对象原地构造共用回退链。嵌套分配按从内到外的顺序回退。动态数组每次完整构造后递增索引，失败时 destroy_prefix 从当前索引逆序执行析构。正常 delete[] 复用同一段循环，从分配头读取总数。多维数组按最内层元素计数，不重复求值行数。最后释放初始地址。调用者的自动对象随后按原作用域展开。测试见 [跨单元构造失败](../tests/cxx17/exception-allocation-main.cpp) 与[独立分配计数](../tests/cxx17/allocation-failure.cpp)。

### 单对象与数组定位 new

storage 区分带括号的类型和定位参数。定位调用以目标字节数为首参，之后的实参只求值一次。先查找类及基类中的 operator new，显式 ::new 跳过类作用域。finish_call 执行重载选择和访问检查，分配函数返回非空时才初始化目标。类内分配函数隐式 static。普通无参构造、空括号值初始化、列表初始化采用各自的初始化路径。调用者提供的空间没有私有分配头，不能用普通 delete 释放。精简 new 头实现全局单对象与数组的 void* 定位分配和对应的空操作释放函数。标准定位数组从传入地址直接开始，使用隐藏槽中的行数构造元素，不写计数头。初始化失败时按所选分配函数首参以外的形参类型查找唯一匹配的定位 delete。显式 ::new 只查全局函数。参数转换后的值在分配调用时保存，失败回退从原对应槽位读取，不重复执行有副作用的实参。未匹配时保留调用方存储。暂不支持有非平凡临时清理的定位参数。

标量成员初始化器复用 arguments 展开形参包，空包按值初始化，单项保留表达式，多项拒绝。GCC variadic-value1.C 使用的 GNU SI 模式仅在已有的 32 位 int 或 unsigned int 类型别名上处理，沿用原类型。

tests/libcxx/placement.cpp 验证带哨兵的缓冲区、空指针分支和全局限定。检查目标文件没有引用堆分配函数，并用自研链接器和宿主链接器运行。GCC new1、new8 通过外部驱动补全函数定义，new16 运行原始入口，支持其返回类型之后的 GNU noinline 属性。当前后端始终生成独立调用。new2 仅分析声明及调用。tests/repeat.cpp 分别在定位分配查找失败和空链表指针读取失败后重编合法输入 1,000 次，逐字节核对 ELF。无捕获的空闭包按值传递无需读取可写字段，保留原先的空常量对象。

### 动态数组的类型与全局初始化

带非空列表的一维算术或指针数组用 arguments 解析并展开参数包。常量长度不足时拒绝，动态长度由 __tcpp_array_bound 求值一次，长度不足时进入现有分配溢出路径。分配成功才按源码顺序执行各项赋值，显式清零保证在替换分配器返回非零存储时尾部仍为零。TCPP_CHECK_SHORT_BOUND 单独验证长度不足时可捕获 bad_array_new_length，且列表初值没有副作用。tests/repeat.cpp 在生成自引用重定位后触发跨行读取错误，或在创建分配辅助函数后触发窄化错误。每类反复重编 1,000 次，检查失败后输出清空，恢复后与独立状态生成的 ELF 字节一致。

C++17 模式下，删除指向前置声明类的指针时使用全局释放函数。完整定义必须有平凡析构函数且没有类专属释放函数，否则行为未定义。实现无法在此处证明跨翻译单元的完整定义符合要求。函数指针和 void 指针不能沿用该路径。GCC init/delete1.C 的独立驱动在原始删除语句之后定义平凡类，分别传入动态数组和空指针。

带括号的分配类型使用 type_id 解析，常量数组类型拆分为长度与元素。不带括号时只允许第一维是运行期表达式，余下维度复用固定大小数组的检查，返回行指针。构造过程用可写存储，new 表达式保留声明中的 const 限定。编译期负长度报错。分配头保存行数，分配前按完整行宽检查溢出。仅在构造和析构循环内，将行指针转换为最内层元素指针，用行数乘以每行元素数作为循环次数，跨行正序初始化和逆序析构。零行和空指针跳过循环。分配结果和释放地址保留原来的行类型。动态对象复用普通对象的构造与清理逻辑。delete[] 在每次循环开始时仅递减一次下标，随后按该固定下标逆序清理同一元素的所有成员。

未声明构造函数的类可用 T(source) 或 new T(source) 直接初始化。表达式位置的 type_expression 允许括号内的首个操作符是解引用或取址，语句起始位置仍优先保留分组声明。record_operand 读取单个类表达式，通过 base_object 检查基类路径和访问权限，再由 copy_part 复制字段。条件表达式仅求值所选分支。动态对象的空括号初始化直接在目标上填写默认成员值，花括号初始化复用 INITIALIZE_INTO 将临时槽重定向到分配结果，防止默认引用指向已经失效的临时字段。复制已有对象时，引用字段仍指向原来的对象。单一花括号实参 T({a,b}) 使用列表初始化路径，C++20 的多实参聚合括号初始化 T(a,b) 不在当前语言范围内。

普通类外静态数据成员定义可以使用动态标量初值。用 same_type 匹配声明与定义的指针类型，初始化函数名包含所属类，以便两个类各自定义同名成员。storage 通过隐藏指针槽初始化和清理对象，最后把槽中的地址作为纯右值交给表达式。这样标量和数组分配都不能绑定到指针左值引用。GCC new9.C 与自有 Sink 用例检查普通指针重载和引用模板之间的选择，后者还在 AddressSanitizer 下释放两条路径中的对象。tests/cxx17/allocation.cpp 检查读写、行跨度、外层长度只求值一次、静态初始化和释放。tests/external/cpp17.py 对照 GCC init 目录下 new1 至 new16 及 delete1 至 delete5 的四方语法结果，并单独运行 new3 和 new4 的驱动。

### 非公开非虚继承

base_list 按 class 或 struct 的默认值分别处理每一个基类说明符。每个无名基类 Field 保存路径上的访问级别，展开的基类包沿用同一说明符。base_offset 只计算继承关系与唯一偏移，供 is_base_of、重载排序和布局使用。check_base 独立检查当前成员、友元或 Lambda 上下文是否有权沿该路径访问。静态声明允许多条路径中任意一条可见，非静态对象转换还要求子对象唯一。

指针调整、引用绑定、按值切片、静态地址重定位、显式 static_cast 和结构化绑定均检查继承路径。对非公开基类不能直接提供聚合元素。tests/cxx17/inheritance-main.cpp 与 inheritance-lib.cpp 在三种编译器间交叉链接，检查第二基类的非零偏移、空指针、友元解构与多级访问。GCC decomp38.C 原例包含对未初始化整数的按值解构，只做语法验收，运行用例先构造有效值。虚继承仍未支持。

### 基类成员 using 声明

类内 using 按等号区分别名定义与基类成员引入。引入时先检查基类路径以及原声明的访问级别。引入类型复用 MemberAlias，数据和函数由 Unit 中的 MemberUsing 保存引入类、原声明类、访问级别与字段或符号。普通访问先检查引入类，再按已授权的路径调整 this。原始字段布局、符号与 ELF 重定位不变，公开成员不会公开基类转换。

同名函数来自多个基类或直接基类包时，member_group 解析一次实参，跳过被派生类同签名声明覆盖的候选，然后复用 viable 和 better 检查接收对象与参数转换。最后检查胜出声明的权限。tests/cxx17/member-using.cpp 验证非零偏移、const 重载、静态成员接收者求值次数、静态成员取址、依赖类型和空包。调用与下标运算符沿用内部名称，分别以圆括号和方括号读取实参，保留引用结果。indirect_call 在取址完成后只使用函数签名和 ABI 槽，不再检查原类的权限或补齐默认参数。字段重名的两种声明顺序要求 TinyCPP 和 G++ 诊断，Clang 的接受与拒绝单列记录。GCC inherit/using1.C 刻意不定义不应被选中的候选，错误选择会在链接时暴露。

using_item 和 base_list 共用 base_pattern 定位最外层省略号，逐项重放完整声明符，支持 `using Handler<T>::operator()...;`，空包不引入候选。多级 using 在每一层检查直接可见的声明，由 bind_member 记录原字段和方法。嵌套类模板和别名模板保留引入处的访问级别，instantiate 在校验权限后使用原始模板，因而保留类型身份、默认实参和偏特化。测试通过不同层次的限定名交换相同类型的指针，检查成员写回与多重继承偏移。转换运算符引入见[运算符测试](../tests/cxx17/using-operators.cpp)。继承构造函数仍有限制。

## C++17 类模板实参推导

构造函数模板的隐式指引保留嵌套模板头的词法位置。形成候选时，template_head 复用声明解析器，constructor_head 将构造函数专有参数加入主模板的临时副本。胜出后只将主模板的参数用于类实例化。显式指引通过 prepare_function 恢复声明时的类型、整数、模板与参数包绑定，再解析返回类型。

IntegralPattern 将 Shape<R,C> 或 Slice<T,N> 中的整数按参数位置记录，零号位置表示固定值。推导从 ClassArguments 读取已经转换的实际类型和值，拒绝冲突的重复位置。对 Model<N> 还会核对模板身份与形参类型，具体模板名进入函数实例键。候选排序后，函数体重放通过 bound_model 使用选定的模板。tests/cxx17/deduction-models.cpp 用相同数值和不同模板区分实例缓存。当前只覆盖直接整型实参、两个值或一个类型加一个值，以及单个一元整型模板形参。

class_placeholder 区分没有显式实参的类模板与已有的 template-id。主模板保留构造函数头的词法位置，用户编写的推导指引另外记录参数模式和结果类型位置。deduce_class 将初始化表达式解析到 ClassInit，复用函数模板参数推导、候选签名和转换排序。类模板自身的 T&& 不作转发引用。guide_result 将胜出的绑定交给 instantiate，用户指引则在声明环境内重放目标类型。复制候选查找原始模板身份以及唯一的基类实例，复制前检查访问并调整地址。

init_class 将同一组表达式交给构造函数、复制或聚合初始化，保留列表顺序和全局对象生存期。tests/cxx17/class-deduction.cpp 检查全局和局部对象、constexpr、不同类型参数、显式构造、临时对象、复制切片及 std::pair。tests/external/cpp17.py 使用固定 GCC 版本的 30 份类模板推导原例，将语法与运行证据分开。暂未支持任意嵌套的非类型表达式推导、完整的列表候选选择及复杂偏序。

对非空同型花括号列表，deduce_class 用一个仅带列表类型的节点匹配 std::initializer_list<T> 形参。列表候选可行时优先选择，构造时由 constructor_args 调用 list_values 为原始表达式分配一次后备存储，逐项检查缩窄并按源码顺序求值。圆括号仍按普通实参处理。无显式构造函数又没有实参时，从主模板的默认类型或空包生成候选。ClassInit 保留无初始化器和空花括号的区别。当前要求按值列表构造函数有唯一可行的候选。GCC class-deduction17.C 只有构造声明，检查语法，自研 Series 另行验证全局与局部对象执行结果。

## 精简元组

libcxx/include/tuple 用非空参数包偏特化保存首元素与递归尾部。显式推导指引把实参类型包传给 tuple，tuple_element 以索引 0 为终点，get 和 make_tuple 复用模板实例化。字段声明器处理类型别名中的引用及引用折叠。decompose 核对主模板身份与每一层的首尾字段，再累加实际偏移并复用原有结构化绑定路径。普通二字段类不参与这个布局约定。该约定仅覆盖自带元组，尚未实现用户类型的完整 tuple_size 与 ADL get 协议。

tests/cxx17/tuple.cpp 覆盖复制、引用、传参次序和可写索引。GCC 的 class-deduction16.C 和 decomp12.C 使用原始入口。decomp23.C 追加调用驱动，decomp29.C 补外部函数，decomp17.C 的引用涉及临时对象，仅检查语法，运行时用例使用存活的引用目标。

## 局部类的方法和类型身份

局部类用外层函数链接名、类名和函数内顺序号构造类型键。在词法作用域中仍然通过原拼写查找。类布局完成后，local_methods 取走这一定义新增的待编译函数体，交给共享 Unit 的子解析器处理。外层栈帧、跳转和析构队列保持不变。子解析器可查找外层的静态对象和部分整型常量，拒绝直接读取外层自动对象。静态数据成员和成员模板不允许出现在 C++17 局部类中。

tests/cxx17/local-classes.cpp 验证同名类型的模板实例隔离、成员调用、构造析构及外层方法恢复。class-deduction20.C 用追加入口执行局部调用对象和作用域守卫。当前类型键服务于自研内核，未实现局部类型的标准 ABI 编码及跨翻译单元的内联局部类合并。

## Linux 包的 CMake 工具链

cmake/TinyCPP.cmake 通过 CMAKE_CURRENT_LIST_DIR 定位安装包并选用 tcpp-standalone，源树内默认寻找 build/standalone/tcpp2。可用绝对路径指定 CMAKE_CXX_COMPILER。TinyCPPRules.cmake 设置 C++17 模式和 GCC 格式的头文件依赖选项。保留 CMake 自己的编译、链接与目标指针宽度探测，未设置强制成功标志。工具链只针对原生 Linux x86-64 的 CXX 项目，静态归档由宿主 ar 和 ranlib 生成。它不提供 GNU 扩展、标准库自动链接或完整的 C++17 兼容保证。

examples/measure 通过 install(EXPORT) 导出 TinyMeasure::measure，安装接口只使用相对目录。CI 移动安装目录并隐藏原始库目录，从独立工程用 find_package 导入。reader 把同一批变参的两个游标分别交给静态库，检查窄枚举、浮点和短整数提升、宽枚举返回和重载选择。threshold.cpp 单独提供两个 int 成员模板实例，公共头以 extern template 抑制客户端重复生成。CI 比对调用端未定义符号和提供方弱定义，并检查该归档成员没有强定义，保证链接器确实按模板引用取出它。客户端还使用本地实例化的 long 重载。修改私有校准值后重新安装，threshold.cpp 不重编，客户端只重链接，输出随之改变。单独改动公共头后，库和客户端都要重编。最后检查无改动时不调用编译器。测试分别在 Ninja 和 Unix Makefiles 上执行。

examples/dispatch 将私有 Sensor 类和创建函数放在静态库。应用只看见两个抽象接口。创建函数返回指向第二个接口的指针，客户端用 dynamic_cast 找到第一个接口，通过协变引用返回检查子对象身份，再经第二个接口释放对象。tests/cxx17/toolchain.sh 在 Ninja 和 Unix Makefiles 下验证归档、CTest、输出和静态链接。

examples/records 使用 target_compile_features 传递 cxx_std_17，库中实例化列表构造函数，客户端解构 tuple 并调用局部类。tests/cxx17/toolchain.sh 将工具链和示例放到含空格的独立目录，分别使用 Ninja 与 Unix Makefiles 构建。CTest 检查结果，readelf 排除动态解释器和依赖项，随后触碰 utility，核对只重新编译使用它的客户端并再次执行。limits.cpp 仅导出 Policy::limit 数据符号，其重定位指向本文件私有对象的第二个字段。CI 用 nm 检查定义的符号，修改私有 defaults.h 中的阈值，验证只重新编译 limits.cpp，并在静态库重新链接后核对可执行程序的实际输出。CI 对宿主构建版和最终独立包分别验证。

## 构造函数模板

类模板第一次扫描时为模板构造函数保留独立的形参名和参数包标记。deduce_class 把它们加入隐式指引，只有类自己的类型参数进入实例键。类参数的 T&& 维持右值引用语义，构造函数自己的 U&& 可按左值折叠。对 Outer<int>::Inner 等限定名，先辨识末端声明形态，再实例化外层并查找可访问的成员类模板。

类布局确定后，select_constructor 用具体类环境中的参数模式重新推导构造函数。普通构造函数签名在比较时略过隐式对象参数。选择胜者后再生成函数体，复用成员初始化、访问、删除、constexpr 和对象生存期检查。构造函数模板实例独立命名，不进入普通构造函数链，也不充当复制构造函数。名称编码暂用于内部链接，尚未支持完整跨编译器 ABI 和多层模板参数的任意组合。

tests/cxx17/constructor-templates.cpp 覆盖全局与局部构造、重载、内层类、参数包、引用写回和隐式复制。GCC class-deduction2.C 和 class-deduction13.C 只要求通过语法检查，运行另用自研的完整定义。

## 延迟求值的默认实参

Parameter 对常量标量保存转换后的值，对引用、类对象或非常量表达式保存声明位置、词法环境和结束位置。finish_call 在完成重载选择后才补齐省略实参。default_expression 用子解析器重放默认表达式，将栈帧空间和表达式节点交给调用者，再走已有的引用绑定、参数传递与临时对象清理流程。当前没有覆盖默认实参中的全部名称查找和参数包组合。

普通类的构造函数模板允许在类外定义。调用早于定义时，保留类型绑定，按位置匹配改名后的模板参数并补生成函数体。保留首次声明的 explicit 与访问权限。tests/cxx17/default-expressions.cpp 覆盖提前调用、引用写回、默认临时对象和省略号指引。GCC class-deduction21 至 30 用独立输入沿用相同的四方语法调查，第 27、29、30 例补入口验证推导类型。

## 命名空间结构化绑定和静态引用

decompose 共用数组、继承字段和内置 tuple 的元素遍历。命名空间按值绑定和延长生存期的平凡临时对象在数据段分配一个隐藏对象，由启动函数求值一次。引用绑定从静态左值的 MEMBER 链收集符号及字节偏移。Unit::bindings 仅在前端参与查找，读取名字时用 stored_part 重建左值，避免保存临时语法树或为每个元素建立独立存储。普通全局左值引用另有带重定位的指针符号，decltype 根据声明种类区分元素和引用。块内静态引用使用已有的一次性初始化保护。

tests/cxx17/global-bindings.cpp 检查嵌套字段偏移、数组副本、初始化顺序、decltype、名称遮蔽与引用写回。GCC decomp31.C 通过附加入口观察两个静态初始化结果，decomp57.C 保留原始入口。decomp34.C 的驱动读写两层命名空间中的绑定，未检查 GCC 专有的汇编扫描指令。跨单元分解声明的外部名称、静态绑定的常量求值、含引用字段的对象和非平凡临时对象尚未覆盖。

### GCC 语法调查汇总

tests/external/cpp17.py 按上游目录与文件名去重，将 852 份语法调查的分类汇总到 gcc-summary.json，检查每份运行用例都有对应的语法记录。members.json 保留 nsdmi1 至 17、nsdmi-defer1 至 6 和五份专项输入。对递归初值要求四方拒绝。nsdmi10.C 要求两代编译器明确诊断外层类尚未完成。只有实际需要缺省字段的构造才触发该检查。base_type 在解析限定类型后合并前后 const，重复限定报错，指针自身的 const 仍由 stars 处理。typeid.json 调查 12 份类型查询原例，包含缺失头文件、函数地址比较与数组下标求值次数。dynamic.json 保留 rtti/dyncast1 至 7 和 no-rtti-voidptr 的原始结果，后者没有释放分配，限于语法检查。cpp0x/constexpr-virtual5.C 单列参考差异并核对两代诊断。alignment.json 覆盖 GCC cpp0x 的 alignas1 至 20 和八份 alignof 原例。alignas10.C 要求两代 TinyCPP 报告包长度不一致。alignof2.C 和 alignof3.C 在关闭警告时会出现参考编译器扩展行为，报告保留实际分类，TinyCPP 均须拒绝。先获取并检查 alignof7.C，再并发处理包含它的 alignof8.C 及其余原例。namespaces.json 覆盖 nested-namespace-def1 至 3、using1 至 9 和六份 using-variadic 文件。统一以 C++17 运行，不检查原测试中仅针对 C++11 的警告。using2.C 保留原入口，另补基类方法以检查调用顺序和实参。using4.C 的驱动构造显式实例化的类，调用成员，并把经 using 引入的类型与 int 指针配对。tests/cxx17/using-list.cpp 交叉验证函数、类型、变量和结构化绑定的导入及作用域。

## 未求值操作数与函数原型

query_operand 在 decltype、sizeof 和 noexcept 查询中保留查找、访问控制、值类别和调用的异常信息，解析后恢复栈帧与清理链。没有接收对象时，implicit_member 只为非静态数据成员提供查询所需的左值。在非静态方法声明中，signature_object 按方法的 const 限定提供对象类型，供尾置返回类型和异常说明查询。

signature_parameter 记录不占栈槽的原型形参。后续形参类型与 noexcept 可引用这些名字，结束原型时恢复外层作用域。函数指针、函数类型和类内 typedef 共用 callback_signature。返回引用单独保留在签名上，底层以地址传递，间接调用恢复左值或将亡值。tests/cxx17/type-queries.cpp 验证类型相等性、静态和局部回调、字段调用及引用写回。GCC using7.C 通过独立驱动验证模板成员别名的异常说明。复杂嵌套声明符与完整延迟异常说明仍有缺口。

## Lambda 的异常说明与返回类型

Closure 保存参数列表之后的词法位置、别名和命名空间环境。lambda_method 推导形参、展开参数包后，在子解析器的原型作用域中解析 noexcept 和尾置结果，再按最终结果分配 ABI 参数槽。返回大型对象时的隐藏地址排在闭包对象之前。普通 Lambda 立即检查，泛型 Lambda 按调用签名缓存。尚未实现所有未实例化模板的非依赖诊断。

普通函数可以通过函数类型别名或 decltype(f) 声明。declarator 复制参数类型和引用类别，独立计算 ABI，不继承 f 的默认实参或形参名。函数类型比较和模板缓存区分 const、&、&& 和 noexcept，禁止为限定函数类型生成普通指针。GCC 的 26 份 noexcept-type 文件以 C++17 统一检查，11 和 11a 不检查旧标准告警，16 不检查上游汇编指令。运行与诊断回归见 tests/cxx17/lambda-signatures.cpp 和 tests/cxx17/check.sh。

## 静态数组的地址与指针表

已定义的可写静态标量数组保留符号、类型和元素数量。ConstantObject::address_only 允许求地址和同一行内的位置差，禁止常量读取。指向标量的一维 constexpr 指针表按字节偏移保存 ConstantCell，每个元素携带独立的目标数组和元素下标。子数组视图在翻译单元内重建，不能保存求值器临时内存的地址。写 ELF 时折算成符号、行偏移和元素偏移量。空元素不生成重定位。

array_position 通过单独的 null_value 输出区分已知空指针和未知地址。未完成的表只能读取已出现的元素，完成后省略的元素为空。tests/cxx17/constexpr-array.cpp 检验可写数组、行边界、显式与默认空指针和运行时写回。GCC constexpr-array-ptr9.C 在递归函数内反向检查 15 个含尾后位置的地址。该能力限于命名空间作用域的单层指针表。G++ 在 CI 52704997832 接受了二元素数组的 a + 3 地址。越界构造和跨行读取沿用参考差异规则，记录 G++ 的退出码，要求两代 TinyCPP 和 Clang++ 拒绝。

类对象常量初始化重用 store_position。静态目标的行视图复制到目标对象所属的内存池，复制子对象时保留下标，拒绝借用调用帧中的局部对象。构造函数重新赋值时移除旧的指针记录。write_data 跳过地址槽，constant_definition 在标量序列化后为每个非空地址写一条重定位。tests/cxx17/constant-constructors.cpp 验证委托构造、行内地址复制、字符串初值和运行时读取，并检查没有动态初始化节。GCC constexpr-array28.C 逐个检查四组嵌套对象的空字符串地址。

ConstantFrame::returned_null 标记常量函数显式返回空指针。只有成功完成求值后才向调用方传播，引用返回不允许空值。函数参数、局部赋值和指针转 bool 保留该区分。空指针可以加减零，非零偏移、读取和来自已过期数组的地址均失败。constant-addresses.json 保留 8 个 GCC 专项文件的四方分类。constexpr-67376.C 和 constexpr-ptrcomp1.C 的附加驱动检查数组尾后距离和不同静态对象地址。tests/repeat.cpp 另用两个独立用例反复检查生成过静态重定位或栈对齐信息后报错再编译的结果。

非联合类对象的常量指针使用单元素范围。array_position 通过 object 的 address 参数请求地址，使用原始存储符号和字段的绝对偏移形成重定位。通过指针读取成员时重新检查类型、范围和 address_only，禁止把可写静态对象当作零初始化常量。该路径支持同类型对象及标量成员，基类调整仍走已有的静态转换逻辑。constexpr-array.cpp 验证链式访问、尾后指针回退、静态局部类和写回。constexpr-nullptr-1.C 附加驱动执行三个原函数，比较空指针、数组元素和静态对象的字段地址。条件运算符的两条 void 分支沿用 CHOOSE，只执行选中的操作。

## 常量回调与符号重定位

ConstantAddress 保存目标函数的符号，或者静态数组符号和元素下标。无记录表示值未知，有记录且目标为空表示已知空指针。全局与静态变量的记录分配在翻译单元中，自动变量沿用函数的临时内存。static_address 同时供模板实参、相等比较和常量调用使用。间接调用的 ABI 及 noexcept 依赖指针类型，常量求值必须另行确认目标及其 constexpr 函数体。可写指针不能借用初始化函数的常量结果。

全局指针副本直接生成指向目标函数的 ELF 重定位，空指针保持零初始化。tests/cxx17/template-addresses.cpp 和 GCC noexcept-type2、5、13 分别检验模板身份、转换与实际调用。一般指针运算和任意间接调用仍有限制。

## 从回调推导异常说明

解析直接依赖布尔参数的 noexcept(B) 时，ExceptionPattern 只标记当前函数类型。匹配保留原函数的返回类型、引用、参数、可变参数及成员限定，仅在临时视图中移除待推导的异常说明。多个形参必须推导出相同的 B。显式指定模板实参时按替换后的签名检查转换。类模板偏特化共用匹配规则，以原始模板实参作为缓存键。多层嵌套推导尚未覆盖。

常量求值帧以函数符号保存回调参数。地址比较、间接调用与嵌套转发共享 resolve_address。空值可以比较，调用时必须找到可常量求值的目标函数体。tests/cxx17/exception-deduction.cpp 和 GCC noexcept-type15、18、25 分别覆盖类模板匹配、间接调用与函数模板推导。

## 可变参数回调的函数模板推导

template_callback 将 R (*fn)(A...) noexcept(B) 分解为结果、完整类型包和布尔参数。类型包后的 B 独立于非类型参数包，类模板和别名模板仍要求参数包在末尾。deduce_call 从实参签名恢复结果的引用类别和逐个形参类型，区分已绑定的空包与尚未推导的包，重复出现的包必须一致。显式指定的包前缀按替换后的形参进行调用转换。

packed_signature 仅为重载选择构造候选类型，选中后才重新解析声明及函数体。引用结果可用于类型查询和运行期赋值，常量求值器尚不把引用作为可返回的常量地址。tests/cxx17/callback-packs.cpp 和 GCC noexcept-type4、12 检查推导、转换方向、链接和调用。固定前缀和 C 风格变参可与尾部类型包共存，嵌套回调包的推导仍待扩展。

## 嵌套类型包的类偏特化

解析时在主模板上登记一元或二元模式，对每个容器记录原始类模板。实例化时从 ClassArguments 读取实参序列，匹配容器身份、外层限定和嵌套项的类型及引用类别。空包由有效容器和空链表表示，和容器不匹配分开处理。两边重复使用同一个包的模式比只限定一边更具体，两个互不包含的单侧匹配会报歧义。

选中后复制参数链表，防止 bind_pack 的局部名字改写其他实例。实例缓存键仍使用主模板的完整实参。tests/cxx17/class-packs.cpp 检查匹配、回退、别名转发和运行期成员调用。GCC variadic12、13 另附入口检查原例的数组边界。当前不展开多组独立包、非类型包或任意深度的偏特化模式。

## 命令行预先加载的头文件

CLI 将 -imacros FILE 和 -include FILE 按序存入 PPOptions 的只读列表。每次编译新建预处理器，存在预载列表时即使源文件没有指令也必须经过预处理。命令行宏处理完成后先处理所有宏文件，再处理普通头文件和源文件，各组内部保序。宏文件阶段继续处理条件指令和递归包含，跳过普通声明输出。宏表、pragma once 记录和预处理预算在同一翻译单元内共享。

读取文件仍由宿主回调负责，首层使用空父路径，递归时换为实际文件路径。依赖扫描、输出防覆盖和诊断共用原有路径记录。公开缓冲区 API 不启用文件访问。tests/pp/check.sh 覆盖多源文件、分阶段处理、重复加载、响应文件、缺失文件及输出保护。tests/cxx17/toolchain.sh 验证仅修改库的强制头文件时，Ninja 和 Make 只重编库源并重新链接应用。

## 分解函数类型的类模板偏特化

signature_specialization 解析以 R 和 A... 表示结果与完整参数表的一元偏特化。函数本身的 const、引用限定、异常说明和变参标志来自签名。外层指针、指针的 const 和函数引用是另一组条件。例如 R(A...) & 与 R(&)(A...) 匹配不同的实参。匹配后复用函数模板调用的 signature_pack，按值的形参去除顶层 const，参数及返回值的引用类别保持原样。实例标识沿用原始函数类型。

tests/external/traits.py 将 32 种函数签名与 5 种外层形式交叉，对每种组合验证偏特化标记、结果类型及参数类型列表。GCC ref-qual13 使用上游静态断言和附加入口。tests/cxx17/callback-packs.cpp 验证带引用结果的偏特化及未匹配回退。目前不支持参数表中的多层依赖模式及完整的偏特化偏序。

## 函数地址作为偏特化的实参

单个 auto 值主模板可用 R (*F)(A...) 或带 noexcept 的同形参数声明偏特化。signature_pattern 读取函数指针声明，在偏特化实参位置核对 F。匹配读取实参的指针类型，不从目标符号恢复已经转换掉的异常说明。signature_pack 绑定参数包，结果类型和返回引用独立绑定，F 沿用静态符号或已知空值。缓存键仍包含转换后的类型和符号名，同签名的不同函数不会合并。

function_operand 在常量求值前识别函数指针解引用后再次退化的表达式。静态符号和调用帧都能求解 (*F)(args...)，空指针仍不可调用。tests/cxx17/template-addresses.cpp 验证空包、同签名不同目标、引用写回及 constexpr 结果。GCC nontype-auto13.C 由附加入口调用上游 test 和第二组参数。未支持多个独立函数地址的联合推导。

## 一元模板的参数包

template_pack_head 识别 template<class> class... M 及 typename 写法。read_pack 按模板身份保存 Generic 指针，实参无需提前实例化。pack_key 记录类作用域、名字长度和名称，重复、换序及空包各有确定的实例标识。展开时由当前 PackItem 的临时名字解析回原模板，沿用原始声明的作用域、偏特化及别名替换。

当模板名本身来自包时，预读跨过配平的尖括号，定位 M<T>... 或 typename M<T>::type... 最外层的省略号。普通嵌套实参仍自行消费内部展开。tests/cxx17/class-packs.cpp 及 GCC variadic18 和 variadic-sizeof1 检查转发、空包、计数、变换顺序和引用类别。尚未覆盖有额外默认实参或可变参数的模板形参匹配。

## 从类模板实例序列推导公共类型

List<M<T>...> 的匹配从每个原始类实参查找 ClassArguments。每项必须是未加顶层限定的一元类模板实例，T 的类型及引用类别逐项一致。保留原始列表作为主模板缓存键，按声明顺序单独构造 M 的绑定。空列表无法推导 T，继续匹配其他模式。暂不支持多组相关模板包或任意模式的偏序。

只声明主模板时，ClassArguments 保存一个尚未完成布局的记录。指针和类型匹配可使用该记录，按值对象和大小查询仍需要完整定义。在定义可见后重新解析同一模板标识时使用原记录填充字段，进入类体前清除待完成标记以防递归重入。翻译单元跟踪未完成记录的 const 视图，子解析器完成布局后也可同步先前指针的目标类型。当前不做全局提前实例化。tests/cxx17/class-packs.cpp 和 GCC variadic19.C 检查推导、前置声明和显式特化。

## 函数类型偏特化中的依赖异常说明

对于 template<class R, class... A, bool B> 形式的类偏特化，B 必须能从函数模式的 noexcept(B) 直接推导。主类模板和别名模板仍拒绝非尾部的参数包。signature_pattern 记录待推导位并检查其余签名形状。选中模式后，实例化环境分别绑定返回类型、形参包、布尔常量，供成员别名、静态成员和后续异常说明使用。

tests/cxx17/callback-packs.cpp 比较函数、函数指针和带 const & 限定的函数别名，并执行静态转发函数。GCC cpp1z/using8.C 的独立驱动把重建结果用于指针声明，检查 noexcept 运算符和调用结果。尚未实现任意布尔表达式反推和完整偏序。

## 成员函数指针的类型分解与重载

`signature_pattern` 和 `template_callback` 用已有的两个类型槽记录 C 与 R 的位置，支持两种声明顺序。匹配 `R(C::*)(A...) const & noexcept(B)` 时从成员指针取所属类，从内部函数签名提取返回类型、引用类别、参数包和异常说明。成员接收对象不属于参数包。类偏特化区分成员指针的顶层 const 和方法的 const。方法的引用限定和 C 变参标记也参与匹配及函数模板符号生成。调用继续使用原有的成员调用路径，无需附加运行库。

固定回调参数里的依赖异常说明保留词法位置，比较声明时按模板参数位置统一命名。形成候选签名时，在临时解析器中绑定模板实参并按常量表达式规则求值。替换失败淘汰该候选，内存不足继续报告错误。选中的模板再按原声明实例化。普通未命名函数形参和函数模板内的固定函数形参均调整为函数指针。

[示例](../tests/cxx17/methods-packs.cpp) 同时检查推导和实际调用。GCC ref-qual14.C 与 noexcept-type26.C 使用独立驱动。仍限制为至多两个固定类型后接单个类型包，尚未覆盖多层嵌套回调以及任意依赖表达式的替换。

## 对象和方法的 cv 限定

`Type` 在每一层保存 const 和 volatile，`Symbol` 单独记录隐式对象的限定。解析声明时合并前后位置的限定，诊断同一层的重复限定。数组沿元素类型传播限定。补全前置声明类的布局时，先保留每个限定视图的两个标记，再更新布局。通过对象访问普通字段时继承对象限定，mutable 只抑制继承 const，引用成员仍指向原对象。

按值形参的顶层限定在函数类型比较、参数包分解和 Itanium 参数编码中忽略，在函数体中保留。成员函数和指针目标的 volatile 使用 V 编码，const volatile 使用 VK。引用和指针转换检查两个标记，给深层目标增加限定时，中间目标指针必须带 const。类偏特化分别记录对象与指针四种 cv 组合，选择 const T 或 volatile T 时只移除匹配的限定。

常量求值拒绝通过 volatile 左值读取变量、成员和解引用结果。x86-64 后端对 volatile 对象使用运行期访问。此语义不能取代并发同步，也不承诺特定设备的寄存器访问宽度。当前不支持全部自动推导返回类型。交叉链接测试使用 [调用方](../tests/cxx17/methods-cv-main.cpp) 与 [实现方](../tests/cxx17/methods-cv-lib.cpp)，将 TinyCPP、G++、Clang++ 各自生成的目标文件按九种组合执行。GCC covariant7.C 与 covariant21.C 分别验证限定方法和按值形参的协变虚调用。
