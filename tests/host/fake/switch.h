// Minimal host stand-in for <switch.h>: just what core/records.cpp needs.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int32_t s32; typedef int64_t s64; typedef u32 Result;
#define R_FAILED(rc) ((rc) != 0)
#define R_SUCCEEDED(rc) ((rc) == 0)
#define R_MODULE(rc) ((rc) & 0x1FF)
#define R_DESCRIPTION(rc) (((rc) >> 9) & 0x1FFF)
typedef struct { int dummy; } Service;
enum { SfBufferAttr_In = 1, SfBufferAttr_Out = 2, SfBufferAttr_HipcMapAlias = 4 };
#define serviceDispatchIn(s, id, in, ...) ((void)(in), 0u)
#define serviceDispatchInOut(s, id, in, out, ...) ((void)(in), (void)(out), 0u)
static inline void serviceClose(Service*) {}
static inline Result nsGetApplicationManagerInterface(Service*) { return 0; }
typedef struct { u8 c[0x10]; } NcmContentId;
typedef struct { u64 id; u32 version; u8 type; u8 install_type; u8 padding[2]; } NcmContentMetaKey;
typedef struct { NcmContentId content_id; u32 size_low; u8 size_high; u8 attr; u8 content_type; u8 id_offset; } NcmContentInfo;
typedef enum { NcmStorageId_None = 0, NcmStorageId_Host = 1, NcmStorageId_GameCard = 2, NcmStorageId_BuiltInSystem = 3,
               NcmStorageId_BuiltInUser = 4, NcmStorageId_SdCard = 5 } NcmStorageId;
enum { NcmContentMetaType_Application = 0x80, NcmContentMetaType_Patch = 0x81 };
enum { NcmContentType_Meta = 0, NcmContentType_Program = 1, NcmContentType_Data = 2, NcmContentType_Control = 3,
       NcmContentType_HtmlDocument = 4, NcmContentType_LegalInformation = 5, NcmContentType_DeltaFragment = 6 };
typedef struct { int dummy; } NcmContentMetaDatabase;
static inline Result ncmOpenContentMetaDatabase(NcmContentMetaDatabase*, NcmStorageId) { return 1; }
static inline void ncmContentMetaDatabaseClose(NcmContentMetaDatabase*) {}
static inline Result ncmContentMetaDatabaseGet(NcmContentMetaDatabase*, const NcmContentMetaKey*, u64*, void*, u64) { return 1; }
static inline Result ncmContentMetaDatabaseListContentInfo(NcmContentMetaDatabase*, s32*, NcmContentInfo*, s32, const NcmContentMetaKey*, s32) { return 1; }
static inline void ncmContentInfoSizeToU64(const NcmContentInfo* info, u64* out) { *out = ((u64)info->size_high << 32) | info->size_low; }
