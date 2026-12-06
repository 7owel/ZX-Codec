#ifndef ZXV1_FFMPEG_SDK_H
#define ZXV1_FFMPEG_SDK_H

#define ZXV1_FFMPEG_SDK_VERSION 2u

#if defined(_WIN32) && defined(ZXV1_BUILD_DLL)
#define ZXV1_FFMPEG_API __declspec(dllexport)
#else
#define ZXV1_FFMPEG_API
#endif

#ifdef __cplusplus
extern "C" {
#endif
ZXV1_FFMPEG_API unsigned zxv1_ffmpeg_sdk_version(void);
#ifdef __cplusplus
}
#endif

#endif
