#ifndef EVOBENCH_RELEASES_H
#define EVOBENCH_RELEASES_H
#include "evidence.h"

/* Public release metadata, not payloads. See README for exact tags.
   Only a complete SHA-256 match identifies a release. Filenames are unused. */
typedef struct { uint32_t bytes; Binary project; const char *digest; } Release;
static const Release snapshots[]={
    /* NBT-AndroidAuto-Installer-2026.12.14.exe */
    {19626439u, BIN_JAY, "2b867cc3000cfe3fb5d8217c07d879d415c119f7181204d6025c9868f1076262"},
    /* NBT-AndroidAuto-Python-2026.12.14.zip */
    {2507384u, BIN_JAY, "8d73e42c5c69e4403a22ba83c05d0fe87f92498b71c0b85ef2bce10c5dd96aea"},
    /* NBT-AndroidAuto-Installer-2026.12.14.48-be19f03d-python.zip */
    {2463490u, BIN_VALINET, "793f5c2e52e60ff9a136d98081cee19814d1942316956a8a9bbdb532feb4cdb0"},
    /* NBT-AndroidAuto-Installer-2026.12.14.48-be19f03d.exe */
    {18692654u, BIN_VALINET, "af750f29733a4d6524e5835ffa67f56c4607ba9f8bcd6aeec1967d43686b606b"}
};

static const Release *known_size(uint32_t bytes) {
    for (size_t i=0;i<sizeof(snapshots)/sizeof(snapshots[0]);++i)
        if (snapshots[i].bytes==bytes) return &snapshots[i];
    return NULL;
}
static int digest_matches(const uint8_t *hash,const char *hex) {
    const char digits[]="0123456789abcdef";
    for (unsigned i=0;i<32;++i)
        if (digits[hash[i]>>4]!=hex[2*i] || digits[hash[i]&15]!=hex[2*i+1]) return 0;
    return hex[64]==0;
}
#ifdef _WIN32
/* The calling code has already read the first prefix_len bytes from the
   same handle. BCrypt owns its hash object storage on Windows 11. */
static int hash_stream(HANDLE file,const uint8_t *prefix,DWORD prefix_len,
                       uint32_t expected,uint8_t hash[32]) {
    static unsigned char block[64*1024];
    BCRYPT_ALG_HANDLE algo=NULL;
    BCRYPT_HASH_HANDLE ctx=NULL;
    int ok=0;
    DWORD count=0;
    if (prefix_len>expected || BCryptOpenAlgorithmProvider(&algo,L"SHA256",NULL,0)<0) return 0;
    if (BCryptCreateHash(algo,&ctx,NULL,0,NULL,0,0)<0) goto end;
    if (prefix_len && BCryptHashData(ctx,(unsigned char*)prefix,prefix_len,0)<0) goto end;
    uint32_t left=expected-prefix_len;
    while (left) {
        DWORD n=left<sizeof(block) ? left : (DWORD)sizeof(block);
        if (!ReadFile(file,block,n,&count,NULL) || !count || count>left) goto end;
        if (BCryptHashData(ctx,block,count,0)<0) goto end;
        left-=count;
    }
    if (!ReadFile(file,block,1,&count,NULL) || count) goto end;
    ok=BCryptFinishHash(ctx,hash,32,0)>=0;
end:
    for (volatile size_t i=0;i<sizeof(block);++i) block[i]=0;
    if (ctx) BCryptDestroyHash(ctx);
    BCryptCloseAlgorithmProvider(algo,0);
    return ok;
}
static Binary check_release(HANDLE file,const uint8_t *prefix,DWORD n,Binary fallback) {
    LARGE_INTEGER length;
    uint8_t hash[32];
    if (!GetFileSizeEx(file,&length) || length.QuadPart<=0 || length.QuadPart>UINT32_MAX)
        return fallback;
    const Release *r=known_size((uint32_t)length.QuadPart);
    if (!r) return fallback;
    if (!hash_stream(file,prefix,n,r->bytes,hash) || !digest_matches(hash,r->digest))
        return BIN_UNVERIFIED;
    return r->project;
}
#endif
#endif
