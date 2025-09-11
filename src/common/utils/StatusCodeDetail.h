#ifndef RAW_STATUS
#define RAW_STATUS(...)
#endif

#ifndef STATUS
#define STATUS(...)
#endif

#define COMMON_STATUS(...) RAW_STATUS(__VA_ARGS__)

COMMON_STATUS(OK, 0)
COMMON_STATUS(NotImplemented, 1)
COMMON_STATUS(DataCorruption, 2)
COMMON_STATUS(InvalidArg, 3)

#undef STATUS
#undef RAW_STATUS