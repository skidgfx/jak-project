#pragma once

#if !defined(__aarch64__) && !defined(__arm__)
#include <immintrin.h>
#else
#include "third-party/sse2neon/sse2neon.h"
#endif