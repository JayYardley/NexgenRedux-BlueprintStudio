#include "net/digest.h"

#include <mbedtls/md5.h>
#include <mbedtls/sha1.h>
#include <mbedtls/sha256.h>

namespace nx
{
    void md5(const void* data, size_t size, u8* out)
    {
        mbedtls_md5(static_cast<const unsigned char*>(data), size, out);
    }

    void sha1(const void* data, size_t size, u8* out)
    {
        mbedtls_sha1(static_cast<const unsigned char*>(data), size, out);
    }

    void sha256(const void* data, size_t size, u8* out)
    {
        mbedtls_sha256(static_cast<const unsigned char*>(data), size, out, 0);
    }

    bool sha256Stream(DigestReader reader,void* user,u64 expected,u8* out)
    {
        if(!out)return false;
        for(size_t i=0;i<32;++i)out[i]=0;
        if(!reader)return false;
        mbedtls_sha256_context context;
        mbedtls_sha256_init(&context);
        bool ok=mbedtls_sha256_starts(&context,0)==0;
        u8 buffer[16384];
        u64 remaining=expected;
        while(ok&&remaining)
        {
            const size_t capacity=remaining<sizeof(buffer)?static_cast<size_t>(remaining):sizeof(buffer);
            size_t count=0;
            ok=reader(user,buffer,capacity,count)&&count>0&&count<=capacity;
            if(ok)
            {
                ok=mbedtls_sha256_update(&context,buffer,count)==0;
                remaining-=count;
            }
        }
        if(ok)
        {
            size_t extra=0;
            ok=reader(user,buffer,1,extra)&&extra==0;
        }
        if(ok)ok=mbedtls_sha256_finish(&context,out)==0;
        mbedtls_sha256_free(&context);
        if(!ok)for(size_t i=0;i<32;++i)out[i]=0;
        return ok;
    }
}
