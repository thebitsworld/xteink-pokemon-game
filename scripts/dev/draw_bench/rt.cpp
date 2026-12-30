// The little a bare rv32 program needs to run in rv32sim.cpp.
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
extern "C" {
int main();
void __libc_init_array();
static inline int call(int n, int a, int b, int c) {
  register int a0 asm("a0") = a;
  register int a1 asm("a1") = b;
  register int a2 asm("a2") = c;
  register int a7 asm("a7") = n;
  asm volatile("ecall" : "+r"(a0) : "r"(a1), "r"(a2), "r"(a7) : "memory");
  return a0;
}
int simMark(int op, const char* name) { return call(1000, op, (int)name, 0); }
int simPrint(const char* format, ...) {  // newlib's stdout needs ESP-IDF's start-up code
  static char line[512];
  va_list args;
  va_start(args, format);
  const int n = vsnprintf(line, sizeof line, format, args);
  va_end(args);
  return call(64, 1, (int)line, n);
}
void _exit(int code) {
  call(93, code, 0, 0);
  for (;;) {
  }
}
void* _sbrk_r(void*, ptrdiff_t n) { return (void*)call(214, n, 0, 0); }
unsigned atomicAdd(volatile void* p, unsigned v, int) asm("__atomic_fetch_add_4");
unsigned atomicAdd(volatile void* p, unsigned v, int) {
  auto* const word = static_cast<volatile unsigned*>(p);
  const unsigned old = *word;
  *word = old + v;
  return old;
}
int pthread_mutex_lock(void*) { return 0; }
int pthread_mutex_unlock(void*) { return 0; }
int pthread_cond_broadcast(void*) { return 0; }
int pthread_cond_wait(void*, void*) { return 0; }
void _init() {}
void _fini() {}
void startC() {
  __libc_init_array();
  _exit(main());
}
__attribute__((naked, section(".text.start"))) void _start() {
  asm(".option push\n.option norelax\nla gp, __global_pointer$\n.option pop\nli sp, 0x7ff0000\nj startC");
}
}
