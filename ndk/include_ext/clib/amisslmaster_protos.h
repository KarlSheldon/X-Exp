#ifndef CLIB_AMISSLMASTER_PROTOS_H
#define CLIB_AMISSLMASTER_PROTOS_H
#include <exec/types.h>
#include <exec/libraries.h>
#include <utility/tagitem.h>
BOOL InitAmiSSLMaster(LONG APIVersion, BOOL UsesOpenSSLStructs);
struct Library *OpenAmiSSL(void);
VOID CloseAmiSSL(void);
struct Library *OpenAmiSSLCipher(LONG Cipher);
VOID CloseAmiSSLCipher(struct Library *CipherBase);
LONG OpenAmiSSLTagList(LONG APIVersion, struct TagItem *tagList);
#endif
