/* Lets the preview build with MSVC, which has no GCC atomic builtins. */
#pragma once
#ifdef _MSC_VER
#define __ATOMIC_ACQUIRE 0
#define __ATOMIC_RELEASE 0
#define __ATOMIC_ACQ_REL 0
#define __atomic_exchange_n(p, v, order) _preview_exchange((p), (v))
#define __atomic_load_n(p, order) (*(p))
static unsigned int _preview_exchange(unsigned int *p, unsigned int v)
{
    unsigned int old = *p;
    *p = v;
    return old;
}
#endif
