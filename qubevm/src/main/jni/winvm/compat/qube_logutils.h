/*
Copyright (C) Max Kastanas 2012
Copyright (C) Rhn 2026
 */
#ifndef _QUBE_LOGUTILS_H
#define _QUBE_LOGUTILS_H

#ifndef __ASSEMBLER__

#include <stdio.h>
#include <string.h>
#include <android/log.h>

//Reroute print* logging for Android
// Define this to get stdout stderr messages on the adb logcat
#define DEBUG_OUTPUT 1

//Truncate long source filepaths
#define DEBUG_SHOW_BASENAME 1

#ifdef DEBUG_SHOW_BASENAME
#define __FILENAME1__ strrchr(__FILE__, '/') ? strrchr(__FILE__, '/') + 1 : __FILE__
#else
#define __FILENAME1__ __FILE__
#endif

#define STR1(x) #x
#define STR(x) STR1(x)
#define TAG __FILENAME1__ ":" STR(__LINE__)

#ifdef DEBUG_OUTPUT

#define LOGV(...) __android_log_print(ANDROID_LOG_VERBOSE, TAG ,__VA_ARGS__)
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, TAG,__VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG,__VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, TAG,__VA_ARGS__)
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG,__VA_ARGS__)

//fprintf and vfprintf should be rerouted for stdout and stderr only
static inline int qube_fprintf(FILE *stream, const char *format, ...){
    int res = 0;
    va_list ap;
    va_start(ap, format);
    if(stream == stderr) res = __android_log_vprint(ANDROID_LOG_ERROR, TAG, format, ap);
    else if(stream == stdout) res = __android_log_vprint(ANDROID_LOG_DEBUG, TAG,format, ap);
    else res = vfprintf(stream, format, ap);
    va_end(ap);
    return res;
}
#define fprintf(...) qube_fprintf(__VA_ARGS__)

static inline int qube_vfprintf(FILE *stream, const char *format, va_list ap){
    int res = 0;
    if(stream == stderr) res = __android_log_vprint(ANDROID_LOG_ERROR, TAG, format, ap);
    else if(stream == stdout) res = __android_log_vprint(ANDROID_LOG_DEBUG, TAG,format, ap);
    else res = vfprintf(stream, format, ap);
    return res;
}
#define vfprintf(...) qube_vfprintf(__VA_ARGS__)


//Generic
#define printf(...) __android_log_print(ANDROID_LOG_DEBUG, TAG, __VA_ARGS__)
#define vprintf(...) __android_log_print(ANDROID_LOG_DEBUG, TAG, __VA_ARGS__)
#define perror(x) __android_log_print(ANDROID_LOG_ERROR, TAG, x)

#else

// Suppress all logging activity
#define LOGV(...)  ((void)0)
#define LOGD(...) ((void)0)
#define LOGE(...) ((void)0)
#define LOGW(...) ((void)0)
#define LOGI(...) ((void)0)

#endif //end DEBUG_OUTPUT

#endif /* __ASSEMBLER__ */

#endif	/* _QUBE_LOGUTILS_H */

