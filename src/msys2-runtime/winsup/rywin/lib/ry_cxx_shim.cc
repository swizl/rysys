/* ry_cxx_shim.cc -- 无 libstdc++/libc++ 环境下的 C++ 全局分配/异常垫片。
 *
 * 本阶段运行时只使用 compiler-rt builtins，不引入任何 C++ 标准库；但
 * clang 编译的用户代码（如 测试/分配器探针.cc、winsup/utils 的 C++ 工具）
 * 仍会发出标准 Itanium ABI 的 operator new/delete 与 __cxa_* 符号引用。
 *
 * 设计要点（与新日月.dll 的 --wrap 分配接管配合）：
 *  - 普通 new/delete 直接走 musl 的 calloc/free；
 *  - 用户 exe 链接 新日月.dll 导入库时，DLL 导出的是 __wrap__Znwm 等
 *    “被包装”入口，而调用点引用的是未修饰的 _Znwm；这里给出未修饰强定义，
 *    保证 exe 自洽（DLL 内部的 wrap 机制用于接管 DLL 自身与运行时的分配）；
 *  - nothrow 版本按 ABI 转调普通版本，失败返回 0 而不是抛异常；
 *  - sized delete 直接转普通 delete；
 *  - 纯虚函数调用/异常逃逸给一个最小 abort 落点。
 *
 * 该文件同时被编进每个 C++ 工具 exe 与探针（通过 工具C++运行库 变量），
 * 不进入 DLL 本身（DLL 内 cxx.cc 已有自己的 operator 实现）。
 */

#include <stddef.h>
#include <stdlib.h>

namespace std { struct nothrow_t { }; }

/* ---- 全局 operator new / delete（Itanium ABI 修饰名由 clang 发出）---- */

void *
operator new (size_t size)
{
  return calloc (1, size ? size : 1);
}

void *
operator new[] (size_t size)
{
  return ::operator new (size);
}

void
operator delete (void *p) noexcept
{
  free (p);
}

void
operator delete[] (void *p) noexcept
{
  ::operator delete (p);
}

/* C++14 sized deallocation：本运行时分配器不使用尺寸参数。 */
void
operator delete (void *p, size_t) noexcept
{
  ::operator delete (p);
}

void
operator delete[] (void *p, size_t) noexcept
{
  ::operator delete[] (p);
}

/* ---- nothrow 版本：失败返回 NULL，不抛异常 ---- */

void *
operator new (size_t size, const std::nothrow_t &) noexcept
{
  return calloc (1, size ? size : 1);
}

void *
operator new[] (size_t size, const std::nothrow_t &nt) noexcept
{
  return ::operator new (size, nt);
}

void
operator delete (void *p, const std::nothrow_t &) noexcept
{
  free (p);
}

void
operator delete[] (void *p, const std::nothrow_t &) noexcept
{
  ::operator delete (p);
}

/* ---- 异常/RTTI 最小落点：本构建 -fno-exceptions -fno-rtti ---- */

extern "C" void abort (void);

extern "C" void
__cxa_pure_virtual (void)
{
  abort ();
}

/* -fno-exceptions 下若仍有异常类型逃逸，clang 会引用该符号。 */
extern "C" void
__cxa_throw (void *, void *, void (*) (void *))
{
  abort ();
}

extern "C" void *
__cxa_allocate_exception (size_t)
{
  abort ();
  return 0;
}

extern "C" void
__cxa_free_exception (void *)
{
  abort ();
}

extern "C" void
__cxa_begin_catch (void *)
{
  abort ();
}

extern "C" void
__cxa_end_catch (void)
{
}

/* 静态局部变量守卫：单线程工具场景用最简实现（返回 1 表示未初始化，
 * 由编译器生成的代码做一次性初始化；这里只保证符号存在且语义在单线程
 * 下正确）。 */
extern "C" int
__cxa_guard_acquire (unsigned long long *guard)
{
  return *guard == 0;
}

extern "C" void
__cxa_guard_release (unsigned long long *guard)
{
  *guard = 1;
}

extern "C" void
__cxa_guard_abort (unsigned long long *)
{
}
