#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <Windows.h>
#include <wincrypt.h>

#pragma comment(lib, "advapi32.lib")

namespace ws_util
{
    inline std::string Base64Encode(const uint8_t* data, size_t len)
    {
        static const char s_b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string res;
        res.reserve(((len + 2) / 3) * 4);

        for (size_t i = 0; i < len; i += 3)
        {
            uint32_t b = (data[i] << 16);
            if (i + 1 < len) b |= (data[i + 1] << 8);
            if (i + 2 < len) b |= data[i + 2];

            res.push_back(s_b64[(b >> 18) & 0x3F]);
            res.push_back(s_b64[(b >> 12) & 0x3F]);
            res.push_back((i + 1 < len) ? s_b64[(b >> 6) & 0x3F] : '=');
            res.push_back((i + 2 < len) ? s_b64[b & 0x3F] : '=');
        }
        return res;
    }

    inline std::string ComputeWebSocketAcceptKey(const std::string& clientKey)
    {
        std::string combined = clientKey + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
        
        HCRYPTPROV hProv = 0;
        HCRYPTHASH hHash = 0;
        std::vector<uint8_t> sha1Digest(20, 0);

        if (CryptAcquireContext(&hProv, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT))
        {
            if (CryptCreateHash(hProv, CALG_SHA1, 0, 0, &hHash))
            {
                CryptHashData(hHash, reinterpret_cast<const BYTE*>(combined.data()), (DWORD)combined.size(), 0);
                DWORD hashLen = 20;
                CryptGetHashParam(hHash, HP_HASHVAL, sha1Digest.data(), &hashLen, 0);
                CryptDestroyHash(hHash);
            }
            CryptReleaseContext(hProv, 0);
        }

        return Base64Encode(sha1Digest.data(), sha1Digest.size());
    }
}
