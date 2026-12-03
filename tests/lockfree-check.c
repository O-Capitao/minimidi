#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdatomic.h>

#define CHECK_ATOMIC(name, object)                    \
    do {                                              \
        bool lock_free = atomic_is_lock_free(&(object)); \
        printf("%-24s %s\n", name,                   \
               lock_free ? "lock-free" : "not lock-free"); \
        all_lock_free = all_lock_free && lock_free;    \
    } while (0)

int main(void)
{
    _Atomic(bool) atomic_bool;
    _Atomic(double) atomic_double;
    _Atomic(unsigned int) atomic_unsigned_int;
    _Atomic(size_t) atomic_size;
    _Atomic(uint64_t) atomic_uint64;
    _Atomic(int) atomic_int;
    bool all_lock_free = true;

    atomic_init(&atomic_bool, false);
    atomic_init(&atomic_double, 0.0);
    atomic_init(&atomic_unsigned_int, 0U);
    atomic_init(&atomic_size, 0U);
    atomic_init(&atomic_uint64, 0U);
    atomic_init(&atomic_int, 0);

    CHECK_ATOMIC("_Atomic(bool)", atomic_bool);
    CHECK_ATOMIC("_Atomic(double)", atomic_double);
    CHECK_ATOMIC("_Atomic(unsigned int)", atomic_unsigned_int);
    CHECK_ATOMIC("_Atomic(size_t)", atomic_size);
    CHECK_ATOMIC("_Atomic(uint64_t)", atomic_uint64);
    CHECK_ATOMIC("_Atomic(int)", atomic_int);

    puts(all_lock_free ? "All checked types are lock-free."
                       : "At least one checked type is not lock-free.");
    return all_lock_free ? 0 : 1;
}
