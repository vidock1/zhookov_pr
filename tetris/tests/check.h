// Минимальный "тестовый фреймворк": макрос CHECK и счётчик ошибок.
#pragma once
#include <cstdio>

inline int& failureCount() {
    static int n = 0;
    return n;
}

#define CHECK(cond)                                                      \
    do {                                                                 \
        if (!(cond)) {                                                   \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            ++failureCount();                                            \
        }                                                                \
    } while (0)

// Код возврата для main(): 0 - всё прошло.
inline int finish(const char* name) {
    if (failureCount() == 0) {
        std::printf("%s: OK\n", name);
        return 0;
    }
    std::printf("%s: %d check(s) failed\n", name, failureCount());
    return 1;
}
