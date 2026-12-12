#if defined(__APPLE__) && !defined(_XOPEN_SOURCE)
// Darwin exposes ucontext only with a feature level set before <ucontext.h>.
#define _XOPEN_SOURCE 700
#endif

#include <rex/platform.h>
#if REX_PLATFORM_LINUX || REX_PLATFORM_MAC

#include <rex/platform/thread.h>

#if defined(__APPLE__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"  // Darwin deprecates the ucontext API
#endif

#include <cassert>
#include <memory>

namespace rex::platform {

namespace {
#if defined(__ANDROID__) && defined(__aarch64__)
// Bionic has no swapcontext. Preserve the AAPCS64 nonvolatile registers,
// stack pointer, FP control and status. Android reserves x18 for the thread.
__attribute__((naked, noinline)) void SwitchFiberArm64(u64*, const u64*) {
  asm volatile(
      "mov x9, sp\n"
      "str x9, [x0, #160]\n"
      "mrs x9, fpcr\n"
      "mrs x10, fpsr\n"
      "stp x9, x10, [x0, #168]\n"
      "stp x19, x20, [x0, #0]\n"
      "stp x21, x22, [x0, #16]\n"
      "stp x23, x24, [x0, #32]\n"
      "stp x25, x26, [x0, #48]\n"
      "stp x27, x28, [x0, #64]\n"
      "stp x29, x30, [x0, #80]\n"
      "stp d8, d9, [x0, #96]\n"
      "stp d10, d11, [x0, #112]\n"
      "stp d12, d13, [x0, #128]\n"
      "stp d14, d15, [x0, #144]\n"
      "ldp x19, x20, [x1, #0]\n"
      "ldp x21, x22, [x1, #16]\n"
      "ldp x23, x24, [x1, #32]\n"
      "ldp x25, x26, [x1, #48]\n"
      "ldp x27, x28, [x1, #64]\n"
      "ldp x29, x30, [x1, #80]\n"
      "ldp d8, d9, [x1, #96]\n"
      "ldp d10, d11, [x1, #112]\n"
      "ldp d12, d13, [x1, #128]\n"
      "ldp d14, d15, [x1, #144]\n"
      "ldr x9, [x1, #160]\n"
      "mov sp, x9\n"
      "ldp x9, x10, [x1, #168]\n"
      "msr fpcr, x9\n"
      "msr fpsr, x10\n"
      "ret\n"
  );
}
#endif
thread_local Fiber* g_current_fiber = nullptr;
}  // namespace

Fiber* Fiber::GetCurrent() {
  return g_current_fiber;
}

Fiber* Fiber::ConvertCurrentThread() {
  auto f = std::make_unique<Fiber>();
#if !defined(__ANDROID__) || !defined(__aarch64__)
  if (getcontext(&f->context_) == -1) {
    return nullptr;
  }
#endif
  f->is_thread_fiber_ = true;
  g_current_fiber = f.get();
  return f.release();
}

Fiber* Fiber::Create(size_t stack_size, void (*entry)(void*), void* arg) {
  auto f = std::make_unique<Fiber>();
  f->entry_ = entry;
  f->arg_ = arg;
  f->stack_.resize(stack_size);

#if defined(__ANDROID__) && defined(__aarch64__)
  if (stack_size < 16) return nullptr;
  f->context_[11] = reinterpret_cast<uintptr_t>(&Fiber::Trampoline);
  f->context_[20] = reinterpret_cast<uintptr_t>(f->stack_.data() + stack_size) & ~uintptr_t(15);
  asm volatile("mrs %0, fpcr" : "=r"(f->context_[21]));
#else
  if (getcontext(&f->context_) == -1) {
    return nullptr;
  }
  f->context_.uc_stack.ss_sp = f->stack_.data();
  f->context_.uc_stack.ss_size = f->stack_.size();
  f->context_.uc_link = nullptr;
  makecontext(&f->context_, &Fiber::Trampoline, 0);
#endif
  return f.release();
}

/*static*/ void Fiber::Trampoline() {
  Fiber* f = g_current_fiber;
  f->entry_(f->arg_);
#if defined(__ANDROID__) && defined(__aarch64__)
  __builtin_trap();  // A fiber entry must switch back before returning.
#endif
}

void Fiber::SwitchTo(Fiber* target) {
  Fiber* from = g_current_fiber;
  g_current_fiber = target;
#if defined(__ANDROID__) && defined(__aarch64__)
  SwitchFiberArm64(from->context_, target->context_);
#else
  swapcontext(&from->context_, &target->context_);
#endif
}

void Fiber::Destroy() {
  if (is_thread_fiber_) {
    if (g_current_fiber == this) {
      g_current_fiber = nullptr;
    }
  } else {
    assert(this != g_current_fiber && "Destroy called on the currently running fiber");
  }
  delete this;
}

}  // namespace rex::platform

#endif  // REX_PLATFORM_LINUX || REX_PLATFORM_MAC
