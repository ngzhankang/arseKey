#ifndef TG_COMPILER_H
#define TG_COMPILER_H

#define TG_ARRAY_LEN(array) (sizeof(array) / sizeof((array)[0]))
#define TG_STATIC_ASSERT(condition, message) _Static_assert((condition), message)
#define TG_UNUSED_VAR(value) ((void)(value))

#if defined(__GNUC__) || defined(__clang__)
#define TG_NORETURN __attribute__((noreturn))
#define TG_PRINTF(format_index, first_arg) __attribute__((format(printf, format_index, first_arg)))
#else
#define TG_NORETURN
#define TG_PRINTF(format_index, first_arg)
#endif

#endif

