#ifndef AMIWORK_BUILD_H
#define AMIWORK_BUILD_H

#include <stddef.h>

#define BUILD_LOG_PATH "T:amiwork-build.log"
#define BUILD_STACK_SIZE (8UL * 1024UL * 1024UL)

typedef enum {
    BUILD_LANG_INVALID = -1,
    BUILD_LANG_C = 0,
    BUILD_LANG_CPP,
    BUILD_LANG_OBJC,
    BUILD_LANG_OBJCPP,
    BUILD_LANG_FORTRAN,
    BUILD_LANG_ADA,
    BUILD_LANG_GO,
    BUILD_LANG_D,
    BUILD_LANG_MODULA2,
    BUILD_LANG_COBOL,
    BUILD_LANG_RUST,
    BUILD_LANG_COUNT
} BuildLanguage;

BuildLanguage build_language_named(const char *name);
const char *build_language_name(BuildLanguage language);
int build_output_path(const char *source, char *output, size_t output_size);
int build_command_language(const char *source, BuildLanguage language,
                           char *command, size_t command_size,
                           char *error, size_t error_size);
int build_command(const char *source, int cpp, char *command, size_t command_size,
                  char *error, size_t error_size);
int build_compile_language(const char *source, BuildLanguage language,
                           char *error, size_t error_size);
int build_compile(const char *source, int cpp, char *error, size_t error_size);
int build_make(const char *directory, char *error, size_t error_size);

#endif
