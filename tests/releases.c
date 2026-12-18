#include <assert.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#endif
#include "../src/releases.h"

#ifdef _WIN32
/* No external installer is ever needed or run. */
static void stream_test(void) {
    wchar_t temp[MAX_PATH+1],filename[MAX_PATH+1];
    DWORD length=GetTempPathW(MAX_PATH,temp);
    assert(length && length<MAX_PATH);
    assert(GetTempFileNameW(temp,L"evb",0,filename));
    HANDLE file=CreateFileW(filename,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,
                            FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,NULL);
    assert(file!=INVALID_HANDLE_VALUE);
    static uint8_t data[256*700];
    uint8_t digest[32],prefix[4096];
    DWORD count=0;
    for(size_t i=0;i<sizeof(data);++i) data[i]=(uint8_t)i;
    assert(WriteFile(file,data,sizeof(data),&count,NULL) && count==sizeof(data));
    assert(SetFilePointer(file,0,NULL,FILE_BEGIN)==0);
    assert(ReadFile(file,prefix,sizeof(prefix),&count,NULL) && count==sizeof(prefix));
    assert(hash_stream(file,prefix,count,sizeof(data),digest));
    assert(digest_matches(digest,"5ae0db5b0a20d3b52286f7bd7cc9077915b9a1487d542debeedaa57bee73473c"));
    assert(!hash_stream(file,prefix,count,sizeof(data),digest)); /* truncated stream */
    assert(SetFilePointer(file,0,NULL,FILE_BEGIN)==0);
    assert(!hash_stream(file,NULL,0,sizeof(data)-1,digest)); /* extra data */
    assert(SetFilePointer(file,snapshots[2].bytes,NULL,FILE_BEGIN)==snapshots[2].bytes);
    assert(SetEndOfFile(file));
    assert(SetFilePointer(file,0,NULL,FILE_BEGIN)==0);
    assert(ReadFile(file,prefix,sizeof(prefix),&count,NULL) && count==sizeof(prefix));
    assert(check_release(file,prefix,count,BIN_ARCHIVE)==BIN_UNVERIFIED);
    assert(CloseHandle(file));
}
#endif

int main(void) {
    assert(identify(L"NBTevo_D15252I")==UNIT_D15252I);
    assert(inspect(NULL,0)==BIN_UNKNOWN);
    assert(known_size(0)==NULL && known_size(UINT32_MAX)==NULL);
    for(size_t i=0;i<sizeof(snapshots)/sizeof(snapshots[0]);++i) {
        const Release *r=&snapshots[i];
        assert(known_size(r->bytes)==r);
        assert(!known_size(r->bytes-1));
        assert(r->project==(i<2?BIN_JAY:BIN_VALINET));
        uint8_t bytes[32];
        for(unsigned j=0;j<32;++j) {
            char part[3]={r->digest[2*j],r->digest[2*j+1],0};
            char *end;
            bytes[j]=(uint8_t)strtoul(part,&end,16);
            assert(end==part+2);
        }
        assert(digest_matches(bytes,r->digest));
        for(unsigned b=0;b<32;++b) {
            bytes[b]^=1;
            assert(!digest_matches(bytes,r->digest));
            bytes[b]^=1;
        }
    }
#ifdef _WIN32
    stream_test();
#endif
    return 0;
}
