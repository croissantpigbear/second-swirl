#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#define LWIP_PLATFORM_DIAG(x) do { printf x; } while (0)
#define LWIP_PLATFORM_ASSERT(x) do { printf("lwIP: %s\n", x); abort(); } while (0)
#define LWIP_RAND() ((uint32_t)rand())
